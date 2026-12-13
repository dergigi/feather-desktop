#include <algorithm>
#include "streamcache.h"
#include "streamformat.h"
#include "hlsplayback.h"
#include "hlsmux.h"
#include "webvtt.h"

#include "blossom.h"
#include "nostr.h"
#include "mediastorage.h"
#include <QCache>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QLockFile>
#include <QMimeData>
#include <QQueue>
#include <QRegularExpression>
#include <QGuiApplication>
#include <QHostInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include "progressivedevice.h"
#include "videowarm.h"
#include <QMediaPlayer>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTimer>
#include <QUuid>
#include <memory>

namespace {
constexpr qint64 MiB = 1024 * 1024;
using StreamFormat::fileLimit;

using StreamFormat::mediaUrl;
using StreamFormat::extension;

struct CaptionReader {
    Hls::WebVtt timeline;
    int request = 0;
    qint64 position = 0, offset = 0, oldest = 0;
    bool waiting = false;
    QString current;
};

struct Transfer : QObject {
    std::unique_ptr<CaptionReader> captions;
    qint64 videoPts = -1;
    int seekRequest = 0, seekOffset = 0;
    struct Span { qint64 offset, length; };
    QHash<qint64, Span> segments;
    // A muxed file has no byte spans for the original audio/video parts.
    // Keep a small window of validated inputs shared only by its own seeks.
    using Inputs = QCache<QPair<bool, qint64>, QByteArray>;
    std::shared_ptr<Inputs> inputs;
    qint64 fetchingSegment = -2; // -1 is the initialization segment.
    QList<QPointer<Transfer>> readers;
    int timeline() const {
        if (!hls || hls->live) return 0;
        const auto ms = hls->edgeMs();
        return ms <= INT_MAX ? int(ms) : 0;
    }
    QSet<int> tokens, localOnly;
    QString path, requestPath, suffix, account;
    int generation = 0;
    Blossom::Source blob;
    QCryptographicHash digest{QCryptographicHash::Sha256};
    QTimer connecting;
    int lookupId = -1;
    std::unique_ptr<QTemporaryFile> output;
    std::shared_ptr<ProgressiveFile> growing;
    VideoWarm::Prefix prefix;
    bool ranged = false;
    bool accepted = false;
    qint64 expected = 0;
    QString source;
    QNetworkReply *reply = nullptr;
    QNetworkRequest rangeQuery;
    QNetworkReply *rangeReply = nullptr;
    bool rangeOnly() const { return expected > fileLimit; }
    qint64 rangeBudget = 0;
    QByteArray rangeData;
    int redirects = 0;
    bool complete = false;
    bool failed = false;
    qint64 bytes = 0;
    QByteArray header, block;
    std::unique_ptr<Hls::Playback> hls;
    std::unique_ptr<Hls::Playback> audio;
    std::unique_ptr<Hls::Mux> mux;
    bool encrypted = false;
    // A flat cache hit would lose the audio menu and could serve a
    // previously chosen language as the default on a later visit.
    bool temporary() const { return encrypted || (hls && hls->tracks.separate() && path == requestPath); }
    QString playbackPath() const {
        return temporary() && output ? output->fileName() : path;
    }
    bool fetchingAudio = false;
    Hls::Playback &track() { return fetchingAudio ? *audio : *hls; }
    bool started = false;
    bool windowed = false;
    bool verifyFirst = false;
};

// A cached filename identifies a request, not the contents of the file.
// Check the bytes on every reopen and write those same bytes on export.
bool verifiedFile(QFile &file, const Blossom::Source &blob) {
    const auto length = file.size();
    if (length <= 0 || length > fileLimit || (blob.size && length != blob.size)) return false;
    QCryptographicHash digest(QCryptographicHash::Sha256);
    qint64 count = 0;
    while (count < length) {
        const auto chunk = file.read(512 * 1024);
        if (chunk.isEmpty()) return false;
        count += chunk.size();
        digest.addData(chunk);
    }
    return count == length && file.atEnd() && digest.result() == blob.hash;
}

struct ExportRequest {
    int token;
    quint64 serial;
    bool audio, sharing;
    qint64 budget;
};

// Retain files for receiving applications even after the player closes.
// Only reap our own exports. Never evict a fresh share to make room.
struct ClipExport {
    std::unique_ptr<QLockFile> lock;
    QFile input;
    QTemporaryFile output;
    QCryptographicHash digest{QCryptographicHash::Sha256};
    QString path;
    qint64 bytes = 0;
    int percent = -1;
    bool outOfSpace = false;

    bool reserve(const QString &folder, qint64 budget) {
        if (QFileInfo(folder).isSymLink() || !QDir().mkpath(folder) ||
            !QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner) ||
            !QFileInfo(folder).isReadable()) return false;
        lock = std::make_unique<QLockFile>(folder + "/export.lock");
        if (!lock->tryLock()) return false;
        static const QRegularExpression owned(R"(^Feather-[a-f0-9]{32}\.[a-z0-9]{2,4}(?:\.[a-zA-Z0-9]{6})?$)");
        const auto cutoff = QDateTime::currentDateTimeUtc().addDays(-1);
        qint64 left = budget;
        const auto files = QDir(folder).entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Unsorted);
        for (const auto &file : files) {
            if (!owned.match(file.fileName()).hasMatch()) continue;
            if (file.lastModified() < cutoff && QFile::remove(file.filePath())) continue;
            left -= file.size();
        }
        outOfSpace = bytes > left;
        return !outOfSpace;
    }

    bool begin(const Transfer &job, const ExportRequest &request) {
        if (QFileInfo(job.playbackPath()).isSymLink()) return false;
        input.setFileName(job.playbackPath());
        if (!input.open(QIODevice::ReadOnly) || extension(input.peek(564)) != job.suffix) return false;
        bytes = input.size();
        if (bytes <= 0 || bytes > fileLimit || (job.blob.size && bytes != job.blob.size)) return false;
        const auto cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        const auto shares = cache + "/shared-videos";
        QString folder;
        if (request.sharing) {
            if (cache.isEmpty() || !reserve(shares, request.budget)) return false;
            folder = shares;
        } else {
            if (!request.audio && !cache.isEmpty() && QDir(shares).exists()) {
                // Prune old shares on save too. A full share cache must not
                // prevent saving directly to Movies.
                reserve(shares, request.budget);
                lock.reset();
            }
            const auto base = QStandardPaths::writableLocation(request.audio ? QStandardPaths::MusicLocation
                                                                            : QStandardPaths::MoviesLocation);
            if (base.isEmpty()) return false;
            folder = base + "/Feather";
            if (!QDir().mkpath(folder)) return false;
        }
        path = folder + "/Feather-" + QUuid::createUuid().toString(QUuid::Id128) + "." + job.suffix;
        output.setFileTemplate(path + ".XXXXXX");
        return output.open();
    }

    bool writeChunk(const Transfer &job) {
        const auto chunk = input.read(qMin<qint64>(256 * 1024, bytes - input.pos()));
        if (chunk.isEmpty() || output.write(chunk) != chunk.size()) return false;
        if (job.blob.valid()) digest.addData(chunk);
        return true;
    }

    bool finish(const Transfer &job) {
        if (!input.atEnd() || (job.blob.valid() && digest.result() != job.blob.hash) ||
            !output.flush() || !output.rename(path)) return false;
        output.setAutoRemove(false);
        return true;
    }
};
}

class StreamWorker : public QObject {
    Q_OBJECT
public:
    explicit StreamWorker(Blossom::Directory *directory) : directory(directory), warm(this, &disk, directory) {}
    Blossom::Directory *directory;
    MediaDisk disk{this, QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/streams", 768};
    VideoWarm warm;
    QHash<QString, Transfer *> downloads;
    QHash<int, Transfer *> leases, subtitles, seeks;
    QNetworkAccessManager *network = nullptr;

    void prefetch(const QString &account, QStringList sources) {
        for (auto *job : std::as_const(downloads))
            if (job->account == account) sources.removeAll(job->source);
        warm.update(account, sources);
    }

    void selectCaption(int request, int token, int index, int position) {
        if (auto *old = subtitles.take(token)) {
            old->tokens.clear();
            cancel(old);
            old->deleteLater();
        }
        if (index < 0) return;
        const auto *parent = leases.value(token);
        if (!parent || !parent->hls || index >= parent->hls->tracks.subtitles.urls.size())
            return emit captionChanged(request, {}, true);
        auto *job = new Transfer;
        job->setParent(this);
        job->tokens.insert(token);
        job->captions = std::make_unique<CaptionReader>();
        job->captions->request = request;
        job->captions->position = position;
        job->captions->timeline.origin = parent->videoPts;
        job->hls = std::make_unique<Hls::Playback>();
        job->hls->captions = true;
        subtitles.insert(token, job);
        lookup(job, parent->hls->tracks.subtitles.urls.at(index));
    }

    void captionPosition(int token, int position) {
        auto *job = subtitles.value(token);
        if (!job || job->failed) return;
        job->captions->position = position;
        updateCaption(job);
        if (job->captions->waiting) advanceCaptions(job);
    }

    void switchAudio(int id, int previous, int index) {
        const auto *job = leases.value(previous);
        if (!job || !job->hls || index < 0 || index >= job->hls->tracks.urls.size())
            return emit available(id, {}, tr("Audio track unavailable"));
        auto tracks = job->hls->tracks;
        tracks.selected = index;
        acquire(id, job->account, job->source, tracks);
    }

    void acquire(int id, const QString &account, const QString &source, const Hls::Soundtracks &tracks = {}) {
        const QUrl url(source, QUrl::StrictMode);
        auto blob = Blossom::Source::forMedia(source);
        if (!Nostr::isId(account) || (!blob.valid() && !mediaUrl(url))) {
            emit available(id, {}, tr("Invalid media URL"));
            return;
        }
        if (blob.valid() && blob.size > (1LL << 40)) {
            emit available(id, {}, tr("Clip exceeds 512 MiB"));
            return;
        }
        const bool switching = !tracks.urls.isEmpty();
        const auto path = switching ? disk.path(account, QStringLiteral("hls:%1:").arg(id) + source)
            : blob.valid() ? disk.path(account, source)
            : url.path().endsWith(".m3u8", Qt::CaseInsensitive)
                ? disk.path(account, "playlist-v2:" + QString::fromLatin1(url.toEncoded()))
                : disk.path(account, url);
        warm.takeOver(account, source);
        auto *job = downloads.value(path);
        if (job) {
            leases.insert(id, job);
            job->tokens.insert(id);
            if (job->hls && !job->hls->tracks.subtitles.names.isEmpty())
                emit subtitleOptions(id, job->hls->tracks.subtitles.names);
            if (job->hls && job->hls->tracks.urls.size() > 1)
                emit soundtracks(id, job->hls->tracks.names, job->hls->tracks.selected);
            if (job->complete) emit available(id, QUrl::fromLocalFile(job->playbackPath()), {});
            else if (job->failed) emit available(id, {}, tr("Media unavailable"));
            else if (job->growing && (!job->hls || job->started)) {
                if (job->hls) emit segmented(id, job->hls->live, job->timeline());
                // New readers cannot join a tail whose earlier bytes may
                // have been released. Give them an independent first segment.
                if (job->windowed) seekRecording(id, -1, 0, false);
                else emit playable(id, job->growing);
            }
            return;
        }
        if (downloads.size() >= 3 || !disk.prepare(path)) {
            emit available(id, {}, tr("Media unavailable"));
            return;
        }
        job = new Transfer;
        job->setParent(this);
        job->requestPath = job->path = path;
        job->generation = disk.generation();
        job->account = account;
        job->source = source;
        job->blob = std::move(blob);
        job->tokens.insert(id);
        leases.insert(id, job);
        downloads.insert(path, job);
        disk.hold(path);
        if (switching) {
            job->hls = std::make_unique<Hls::Playback>();
            job->hls->tracks = tracks;
            job->hls->playlist = tracks.video;
            job->hls->audio = tracks.urls.at(tracks.selected);
            emit soundtracks(id, tracks.names, tracks.selected);
            return begin(job, tracks.video);
        }
        if (reuse(job)) return;
        if (qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) {
            fail(job, tr("Media unavailable"));
            return;
        }
        job->prefix = warm.prefix(account, source);
        QTimer::singleShot(180000, job, [this, job] {
            if (!job->complete && !job->failed && !job->hls && !(job->rangeOnly() && job->growing))
                fail(job, tr("Media download timed out"));
        });
        if (job->blob.valid()) {
            job->connecting.setSingleShot(true);
            connect(&job->connecting, &QTimer::timeout, job, [this, job] { nextServer(job); });
            nextServer(job);
        } else begin(job, url);
    }

    void discardSeek(int id) {
        if (auto *job = seeks.take(id)) {
            job->tokens.clear();
            cancel(job);
            job->deleteLater();
        }
    }

    void seekRecording(int id, int request, int position, bool nextBoundary) {
        discardSeek(id);
        const auto *source = leases.value(id);
        if (!source || source->complete || source->failed || !source->timeline()) return;
        // A seek gets a private, auto-removed tail. The original lease stays
        // in order for other players, captions, exports and the final cache.
        auto *job = new Transfer;
        job->setParent(this);
        job->tokens.insert(id);
        job->seekRequest = request;
        seeks.insert(id, job);
        job->output = std::make_unique<QTemporaryFile>(source->path + ".XXXXXX");
        job->hls = std::make_unique<Hls::Playback>();
        if (!job->output->open() || !job->hls->startAt(*source->hls, position, nextBoundary))
            return fail(job, tr("Media unavailable"));
        job->seekOffset = int(job->hls->elapsedMs);
        if (source->audio && !splitAudio(job, source->audio.get())) return fail(job, tr("Audio track unavailable"));
        job->inputs = source->inputs;
        const auto &track = *job->hls;
        nextPart(job, track.needsKey() ? track.part().encryption.key : track.part().url);
    }

    void waitForFile(int id) {
        discardSeek(id);
        auto *job = leases.value(id);
        if (!job || job->failed) return;
        if (job->complete) emit available(id, QUrl::fromLocalFile(job->playbackPath()), {});
        else if (job->rangeOnly() || job->windowed) emit available(id, {}, tr("Media unavailable"));
        else if (job->hls && job->hls->live) emit available(id, {}, tr("Cannot play this live stream"));
        else job->localOnly.insert(id);
    }

    void release(int id) {
        discardSeek(id);
        selectCaption(0, id, -1, 0);
        auto *job = leases.take(id);
        if (!job) return;
        job->tokens.remove(id);
        job->localOnly.remove(id);
        if (!job->tokens.isEmpty()) return;
        downloads.remove(job->requestPath);
        cancel(job);
        disk.release(job->path);
        job->deleteLater();
    }

    void enqueue(ExportRequest request) {
        const auto *job = leases.value(request.token);
        if (job && (job->rangeOnly() || job->windowed))
            return emit finishedExport(request.token, request.serial, request.sharing, {}, false, true);
        if (job && job->growing && !job->complete && !job->failed && !(job->hls && job->hls->live)) {
            waiting.insert(request.token, request);
            return;
        }
        pending.enqueue(request);
        schedule();
    }

    void cancelExport(int token) {
        waiting.remove(token);
        if (!pending.isEmpty() && pending.head().token == token) current.reset();
        pending.removeIf([token](const auto &request) { return request.token == token; });
    }

    void shutdown() {
        for (const int id : seeks.keys()) discardSeek(id);
        for (const int token : subtitles.keys()) selectCaption(0, token, -1, 0);
        warm.update({}, {});
        waiting.clear();
        pending.clear();
        current.reset();
        for (auto *job : std::as_const(downloads)) {
            job->tokens.clear();
            cancel(job);
            disk.release(job->path);
        }
    }

signals:
    void subtitleOptions(int token, QStringList names);
    void captionChanged(int request, QString text, bool failed);
    void soundtracks(int token, QStringList names, int selected);
    void segmented(int token, bool live, int duration);
    void recordingIndex(int token, QList<int> starts);
    void independentPlayback(int token);
    void withdrawn(int token);
    void playable(int token, std::shared_ptr<ProgressiveFile> file, int request = 0, int offset = 0);
    void available(int token, QUrl local, QString error);
    void progress(int token, qreal fraction);
    void copying(int token, quint64 serial, int percent);
    void finishedExport(int token, quint64 serial, bool sharing, QString path, bool outOfSpace, bool oversized = false);

private:
    QHash<int, ExportRequest> waiting;
    QQueue<ExportRequest> pending;
    std::unique_ptr<ClipExport> current;
    bool scheduled = false;

    // Yield to playback, cache maintenance and cancellation between chunks.
    // The active lease keeps the cache entry pinned throughout the copy.
    void schedule() {
        if (scheduled || pending.isEmpty()) return;
        scheduled = true;
        QMetaObject::invokeMethod(this, [this] {
            scheduled = false;
            if (pending.isEmpty()) return;
            step();
            schedule();
        }, Qt::QueuedConnection);
    }

    void step() {
        const auto request = pending.head();
        const auto *job = leases.value(request.token);
        bool ok = job && job->complete;
        if (ok && !current) {
            current = std::make_unique<ClipExport>();
            ok = current->begin(*job, request);
        }
        if (ok) ok = current->writeChunk(*job);
        if (ok && current->input.pos() < current->bytes) {
            const int percent = int(current->input.pos() * 100 / current->bytes);
            if (percent != current->percent) {
                current->percent = percent;
                emit copying(request.token, request.serial, percent);
            }
            return;
        }
        if (ok) ok = current->finish(*job);
        emit finishedExport(request.token, request.serial, request.sharing, ok ? current->path : QString(),
                            request.sharing && current && current->outOfSpace);
        current.reset();
        pending.dequeue();
    }

    void cancelRange(Transfer *job) {
        job->rangeData.clear();
        job->rangeQuery = QNetworkRequest();
        if (auto *reply = std::exchange(job->rangeReply, nullptr)) {
            reply->disconnect(job);
            reply->abort();
            reply->deleteLater();
        }
    }

    void cancel(Transfer *job) {
        wakeReaders(job);
        cancelRange(job);
        job->connecting.stop();
        if (job->mux) job->mux->stop();
        if (job->hls) job->hls->clearKey();
        if (job->audio) job->audio->clearKey();
        job->block.clear();
        if (job->lookupId >= 0) {
            QHostInfo::abortHostLookup(job->lookupId);
            job->lookupId = -1;
        }
        if (job->reply) {
            job->reply->disconnect(job);
            job->reply->abort();
            job->reply->deleteLater();
            job->reply = nullptr;
        }
        if (job->growing && !job->complete) {
            job->growing->cancel();
            if (job->blob.valid()) {
                // A failed preview must not keep playing from decoder buffers.
                // Verify any replacement in full before opening a fresh player.
                job->growing.reset();
                job->verifyFirst = true;
                for (int id : std::as_const(job->tokens)) emit withdrawn(id);
            }
        }
        job->output.reset(); // Discard any uncommitted attempt.
    }

    void fail(Transfer *job, const QString &message) {
        if (job->failed || job->complete) return;
        job->failed = true;
        cancel(job);
        // If a speculative jump fails, the original recording will still
        // open at the requested time once the full file is ready.
        if (job->seekRequest) {
            for (int id : std::as_const(job->tokens)) {
                const auto *source = leases.value(id);
                if (source && source->windowed) emit available(id, {}, message);
            }
            return;
        }
        if (job->captions) return emit captionChanged(job->captions->request, {}, true);
        for (int id : std::as_const(job->tokens)) {
            if (waiting.contains(id)) enqueue(waiting.take(id));
            discardSeek(id);
            emit available(id, {}, message);
        }
    }

    void begin(Transfer *job, const QUrl &url) {
        job->accepted = false;
        job->expected = 0;
        job->output = std::make_unique<QTemporaryFile>(job->path + ".XXXXXX");
        if (!job->output->open()) {
            fail(job, tr("Cannot write media cache"));
            return;
        }
        lookup(job, url);
    }

    void nextServer(Transfer *job) {
        // Never append a replacement server's bytes to a failed download.
        // Keep the current leases and the original overall deadline.
        cancel(job);
        job->header.clear();
        job->digest.reset();
        job->redirects = 0;
        job->bytes = 0;
        job->blob.next(directory, job, job->account, [this, job](QUrl url) {
            if (job->failed || job->tokens.isEmpty()) return;
            if (url.isEmpty()) fail(job, tr("Media unavailable"));
            else begin(job, url);
        });
    }

    void unavailable(Transfer *job, const QString &message) {
        if (job->blob.valid()) nextServer(job);
        else fail(job, message);
    }

    static bool publicHost(const QHostInfo &host) {
        const auto addresses = host.addresses();
        return !addresses.isEmpty() && std::all_of(addresses.begin(), addresses.end(), [](const auto &ip) {
            return ip.isGlobal() && !ip.isPrivateUse() && !ip.isLoopback();
        });
    }

    void lookup(Transfer *job, const QUrl &url) {
        if (!mediaUrl(url)) {
            unavailable(job, tr("Invalid media URL"));
            return;
        }
        if (job->blob.valid()) job->connecting.start(4000);
        job->lookupId = QHostInfo::lookupHost(url.host(), job, [this, job, url](const QHostInfo &host) {
            if (job->failed || job->tokens.isEmpty() || host.lookupId() != job->lookupId) return;
            job->lookupId = -1;
            if (!publicHost(host)) {
                unavailable(job, tr("Media host unavailable"));
                return;
            }
            download(job, url);
        });
    }

    void retryWhole(Transfer *job, const QUrl &url) {
        cancel(job);
        job->prefix = {};
        job->header.clear();
        job->digest.reset();
        job->bytes = 0;
        begin(job, url);
    }

    void rangeFailed(Transfer *job) {
        // Smaller files still have a sequential writer to fall back to.
        if (job->rangeOnly()) fail(job, tr("Media unavailable"));
        else job->growing->supplyRange(0, {});
    }

    // Only the original reply can reach the disk cache or an exported file.
    void seekRange(Transfer *job, qint64 start) {
        if (job->failed || job->complete || !job->growing || job->tokens.isEmpty()) return;
        // Reuse nearby reads and bound the number of short requests at EOF.
        start -= start % (64 * 1024);
        const auto size = qMin(MiB, job->expected - start);
        if (size <= 0 || size > job->rangeBudget) return rangeFailed(job);
        const auto url = job->rangeQuery.url();
        const auto tag = job->rangeQuery.rawHeader("If-Range");
        job->rangeBudget -= qMax(size, MiB / 2);
        QHostInfo::lookupHost(url.host(), job, [this, job, start, size, tag](const QHostInfo &host) {
            if (job->failed || job->complete || !job->growing || job->tokens.isEmpty()) return;
            if (!publicHost(host)) return rangeFailed(job);
            // Inherit the same HTTPS URL, manual redirect, cookie and auth policies.
            auto query = job->rangeQuery;
            const auto span = QByteArray::number(start) + "-" + QByteArray::number(start + size - 1);
            const auto expected = "bytes " + span + "/" + QByteArray::number(job->expected);
            query.setRawHeader("Range", "bytes=" + span);
            query.setTransferTimeout(10000);
            auto *reply = job->rangeReply = network->get(query);
            reply->setReadBufferSize(128 * 1024);
            const auto valid = [reply, expected, tag, size] {
                const auto encoding = reply->rawHeader("Content-Encoding").toLower();
                return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 206
                    && reply->rawHeader("Content-Range") == expected && reply->rawHeader("ETag") == tag
                    && (encoding.isEmpty() || encoding == "identity")
                    && (!reply->hasRawHeader("Content-Length") || reply->rawHeader("Content-Length").toLongLong() == size);
            };
            connect(reply, &QIODevice::readyRead, job, [job, reply, size, valid] {
                if (!valid() || reply->bytesAvailable() > size - job->rangeData.size()) return reply->abort();
                job->rangeData += reply->readAll();
            });
            connect(reply, &QNetworkReply::finished, job, [this, job, reply, start, size, valid] {
                job->rangeReply = nullptr;
                reply->deleteLater();
                auto data = std::exchange(job->rangeData, {});
                const bool ok = reply->error() == QNetworkReply::NoError && valid() && data.size() == size;
                if (!ok) return rangeFailed(job);
                job->growing->supplyRange(start, std::move(data));
            });
        });
    }

    void append(Transfer *job, const QByteArray &data) {
        job->bytes += data.size();
        if (job->bytes > fileLimit) return unavailable(job, tr("Clip exceeds 512 MiB"));
        if (job->expected > 0 && job->bytes > job->expected)
            return unavailable(job, tr("Invalid media size"));
        if (job->blob.valid()) {
            if (job->blob.size && job->bytes > job->blob.size) return nextServer(job);
            job->digest.addData(data);
        }
        // Sniff the response rather than trusting a suffix, MIME tag or redirect.
        // Never follow a playlist inside a hash-addressed Blossom object.
        const auto before = job->header.size();
        if (before < 32) job->header += data.left(32 - before);
        if (!job->blob.valid() && job->header.startsWith("#EXTM3U")) {
            if (job->bytes > 512 * 1024 || job->expected > 512 * 1024)
                return fail(job, tr("Playlist too large"));
            if (job->block.isEmpty() && before) {
                job->block = job->header.left(before);
                if (!job->output->resize(0) || !job->output->seek(0))
                    return fail(job, tr("Cannot write media cache"));
            }
            job->block += data;
            return;
        }
        if (job->header.size() >= 12 && extension(job->header).isEmpty())
            return unavailable(job, tr("Unsupported media"));
        if (job->output->write(data) != data.size()) return fail(job, tr("Cannot write media cache"));

        // Public Blossom clips follow the sequential hash calculation. Draft
        // receipt checks and replacement copies must verify before playback.
        if (job->blob.isUpload() || job->verifyFirst || job->expected <= 0 || job->bytes < 256 * 1024) return;
        const bool start = !job->growing && job->bytes < job->expected;
        if (!start && !job->growing) return;
        if (!job->output->flush()) return fail(job, tr("Cannot write media cache"));
        if (start) job->growing = ProgressiveFile::create(*job->output, job->expected);
        if (!job->growing) {
            if (job->rangeOnly()) fail(job, tr("Clip exceeds 512 MiB"));
            return;
        }
        if (start && job->reply && StreamFormat::strongETag(job->reply->rawHeader("ETag"))
            && job->reply->rawHeader("Accept-Ranges").toLower() != "none") {
            job->rangeQuery = job->reply->request();
            job->rangeQuery.setRawHeader("If-Range", job->reply->rawHeader("ETag"));
            job->rangeBudget = job->rangeOnly() ? 2 * job->expected : job->expected;
            job->growing->requestRanges(job->rangeOnly(), [this, job](qint64 offset) {
                QMetaObject::invokeMethod(job, [this, job, offset] { seekRange(job, offset); }, Qt::QueuedConnection);
            });
        }
        if (start && job->rangeOnly()) {
            // Keep just the sniffed prefix via the decoder's duplicated fd.
            // No partial file can be committed, shared or saved.
            if (!job->rangeQuery.url().isValid()) return fail(job, tr("Clip exceeds 512 MiB"));
            auto *reply = std::exchange(job->reply, nullptr);
            reply->disconnect(job);
            reply->abort();
            reply->deleteLater();
            job->output.reset();
        }
        // Release the last bytes only after both length and digest match.
        if (!job->blob.valid() || job->bytes < job->expected) job->growing->publish(job->bytes);
        if (start) for (int id : std::as_const(job->tokens)) emit playable(id, job->growing);
    }

    void download(Transfer *job, const QUrl &url) {
        if (!network) network = new QNetworkAccessManager(this);
        QNetworkRequest query(url);
        query.setTransferTimeout(job->blob.valid() ? 8000 : 15000);
        query.setRawHeader("Accept-Encoding", "identity");
        job->ranged = !job->hls && !job->prefix.data.isEmpty()
            && job->prefix.url == url && StreamFormat::strongETag(job->prefix.etag);
        if (job->ranged) {
            query.setRawHeader("Range", "bytes=" + QByteArray::number(job->prefix.data.size()) + "-");
            query.setRawHeader("If-Range", job->prefix.etag);
        }
        query.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        query.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        query.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        query.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
        if (job->hls) return fetchPart(job, query);
        auto *reply = job->reply = network->get(query);
        reply->setReadBufferSize(512 * 1024);
        connect(reply, &QNetworkReply::metaDataChanged, job, [this, job, reply] {
            const auto code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (job->accepted || code < 200 || (code >= 300 && code < 400)) return;
            job->connecting.stop();
            const auto length = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
            const auto encoding = reply->rawHeader("Content-Encoding").toLower();
            if (!encoding.isEmpty() && encoding != "identity")
                return unavailable(job, tr("Unsupported media"));
            if (code == 206 && job->ranged) {
                // A server ignoring If-Range must never join two different files.
                static const QRegularExpression range(R"(^bytes ([0-9]+)-([0-9]+)/([0-9]+)$)");
                const auto match = range.match(QString::fromLatin1(reply->rawHeader("Content-Range")));
                const auto offset = job->prefix.data.size();
                const auto total = match.captured(3).toLongLong();
                if (!match.hasMatch() || match.captured(1).toLongLong() != offset ||
                    total <= offset || total > fileLimit || match.captured(2).toLongLong() != total - 1 ||
                    (job->prefix.total > 0 && total != job->prefix.total) ||
                    (job->blob.size && job->blob.size != total) ||
                    reply->rawHeader("ETag") != job->prefix.etag ||
                    (length > 0 && length != total - offset))
                    return retryWhole(job, reply->url());
                job->expected = total;
                job->accepted = true;
                const auto prefix = std::exchange(job->prefix, {});
                append(job, prefix.data);
            } else if (code == 200) {
                job->prefix = {};
                job->ranged = false;
                if ((job->blob.size > fileLimit && length <= 0)
                    || (length > fileLimit && (job->verifyFirst || length > (1LL << 40)
                    || !StreamFormat::strongETag(reply->rawHeader("ETag"))
                    || reply->rawHeader("Accept-Ranges").toLower() == "none")))
                    return unavailable(job, tr("Clip exceeds 512 MiB"));
                if (job->blob.size && length > 0 && length != job->blob.size)
                    return unavailable(job, tr("Invalid media size"));
                job->expected = length > 0 ? length : job->blob.size;
                job->accepted = true;
            } else if (job->ranged) retryWhole(job, reply->url());
            else unavailable(job, tr("Media unavailable"));
        });
        connect(reply, &QIODevice::readyRead, job, [this, job, reply] {
            const auto data = reply->readAll();
            if (job->accepted && !data.isEmpty()) append(job, data);
        });
        connect(reply, &QNetworkReply::downloadProgress, job, [this, job](qint64, qint64) {
            if (job->expected > 0) for (int id : std::as_const(job->tokens))
                emit progress(id, qBound(0., double(job->bytes) / job->expected, 1.));
        });
        connect(reply, &QNetworkReply::finished, job, [this, job, reply] {
            job->connecting.stop();
            job->reply = nullptr;
            reply->deleteLater();
            const auto next = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            if (!job->blob.isUpload() && !next.isEmpty() && job->bytes == 0 && ++job->redirects <= 3) {
                lookup(job, reply->url().resolved(next));
                return;
            }
            job->suffix = extension(job->header);
            if (!job->block.isEmpty()) {
                if (!job->accepted || reply->error() != QNetworkReply::NoError
                    || (job->expected > 0 && job->bytes != job->expected))
                    return fail(job, tr("Media unavailable"));
                job->hls = std::make_unique<Hls::Playback>();
                job->bytes = 0;
                job->header.clear();
                return processPart(job, reply->url());
            }
            const bool mismatch = job->blob.valid() &&
                ((job->blob.size && job->bytes != job->blob.size) || job->digest.result() != job->blob.hash);
            if (reply->error() != QNetworkReply::NoError || job->suffix.isEmpty() || mismatch ||
                !job->accepted || (job->expected > 0 && job->bytes != job->expected)) {
                if (job->ranged && (!job->growing || job->blob.valid())) return retryWhole(job, reply->url());
                return unavailable(job, tr("Media unavailable"));
            }
            commit(job);
        });
    }

    bool reuse(Transfer *job) {
        QFile cached(job->path);
        if (QFileInfo(job->path).isSymLink() || !cached.open(QIODevice::ReadOnly) ||
            cached.size() > fileLimit) return false;
        job->suffix = extension(cached.peek(564));
        if (job->suffix.isEmpty() || (job->blob.valid() && !verifiedFile(cached, job->blob))) return false;
        if (job->hls && !job->hls->tracks.subtitles.urls.isEmpty())
            job->videoPts = Hls::WebVtt::firstPts(cached.peek(128 * 1024));
        disk.touch(cached);
        job->output.reset();
        job->complete = true;
        for (int id : std::as_const(job->tokens))
            emit available(id, QUrl::fromLocalFile(job->path), {});
        return true;
    }

    // Re-read the playlists to recover the current menu and distinguish
    // recordings from live streams. Hash both final URLs and both lists so
    // different languages and changed segment lists never share a file.
    bool reuseSoundtrack(Transfer *job, const QUrl &base, const QByteArray &manifest) {
        const auto &video = *job->hls;
        if (!video.tracks.separate() || video.live || job->track().readingList()
            || job->generation != disk.generation()) return false;
        job->digest.addData(base.toEncoded() + '\0');
        job->digest.addData(manifest);
        job->digest.addData(QByteArrayView("\0", 1));
        if (!video.audio.isEmpty() && !job->fetchingAudio) return false;
        const auto path = disk.path(job->account, "soundtrack:" + QString::fromLatin1(job->digest.result().toHex()));
        if (!disk.prepare(path)) return false;
        for (const auto *other : std::as_const(downloads))
            if (other->path == path) return false; // Another lease owns the cache entry.
        disk.release(job->path);
        job->path = path;
        disk.hold(path);
        return reuse(job);
    }

    void commit(Transfer *job) {
        if (!job->output->flush() || !disk.prepare(job->path))
            return fail(job, tr("Cannot write media cache"));
        if (job->temporary()) {
            // Keep a seekable, auto-removed file only until the last player
            // releases it. A later request must obtain the keys anew.
            if (job->output->fileName().isEmpty()) return fail(job, tr("Cannot write media cache"));
        } else {
            // An existing file here failed the cache validation in acquire().
            if (QFileInfo::exists(job->path) && !QFile::remove(job->path))
                return fail(job, tr("Cannot write media cache"));
            if (!job->output->rename(job->path))
                return fail(job, tr("Cannot write media cache"));
            job->output->setAutoRemove(false);
            job->output.reset();
        }
        job->complete = true;
        job->inputs.reset();
        cancelRange(job);
        if (!job->hls && job->growing) {
            if (job->blob.valid()) job->growing->publish(job->bytes);
            job->growing->finish();
        }
        const auto starts = job->hls && job->suffix == "ts" ? job->hls->segmentStarts() : QList<int>{};
        for (int id : std::as_const(job->tokens)) {
            discardSeek(id);
            if (!starts.isEmpty()) emit recordingIndex(id, starts);
            if (job->hls || !job->growing || job->localOnly.contains(id))
                emit available(id, QUrl::fromLocalFile(job->playbackPath()), {});
            if (waiting.contains(id)) enqueue(waiting.take(id));
        }
        if (!job->temporary()) disk.stored(job->path, job->bytes);
    }

    void fetchPart(Transfer *job, QNetworkRequest query) {
        const auto &hls = job->track();
        const auto part = hls.readingList() || hls.needsKey() ? Hls::Part{} : hls.part();
        if (hls.needsKey()) {
            query.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
            query.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
        }
        if (part.length > hls.limit()) return fail(job, tr("Video segment too large"));
        if (part.length) query.setRawHeader("Range", "bytes=" + QByteArray::number(part.offset)
            + "-" + QByteArray::number(part.offset + part.length - 1));
        auto *reply = job->reply = network->get(query);
        reply->setReadBufferSize(512 * 1024);
        QTimer::singleShot(45000, reply, &QNetworkReply::abort);
        connect(reply, &QIODevice::readyRead, job, [this, job, reply] {
            const auto bytes = reply->readAll();
            // Redirect pages can be larger than the 16-byte key itself.
            // Only count the final response toward the resource limit.
            const auto code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (code != 200 && code != 206) return;
            if (job->block.size() + bytes.size() > job->track().limit())
                return fail(job, job->track().needsKey() ? tr("Invalid HLS key") : tr("Video segment too large"));
            job->block.append(bytes);
        });
        connect(reply, &QNetworkReply::finished, job, [this, job, reply, part] {
            job->reply = nullptr;
            reply->deleteLater();
            const auto code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const auto next = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            if (code >= 300 && code < 400 && !next.isEmpty() && ++job->redirects <= 3) {
                job->block.clear();
                return lookup(job, reply->url().resolved(next));
            }
            const auto encoding = reply->rawHeader("Content-Encoding").toLower();
            const auto length = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
            if (reply->error() != QNetworkReply::NoError || code != (part.length ? 206 : 200)
                || (!encoding.isEmpty() && encoding != "identity")
                || (length > 0 && length != job->block.size()))
                return fail(job, tr("Video segment unavailable"));
            if (part.length) {
                const auto expected = "bytes " + QByteArray::number(part.offset) + "-"
                    + QByteArray::number(part.offset + part.length - 1) + "/";
                if (part.length != job->block.size() || !reply->rawHeader("Content-Range").startsWith(expected))
                    return fail(job, tr("Invalid video byte range"));
            }
            processPart(job, reply->url());
        });
    }

    void writeMedia(Transfer *job, const QByteArray &bytes, bool init, bool progressive, bool joinable = true) {
        const auto &video = *job->hls;
        if (video.live) {
            if (init) job->growing->setInit(bytes);
            else job->growing->append(bytes, joinable);
        } else if (job->windowed || (job->seekRequest && job->started) || job->bytes + bytes.size() > fileLimit) {
            // A private seek never becomes a cache entry. Keep only its
            // initial media segment on disk and stream the rest on demand.
            if (!job->windowed) {
                if (!job->growing || !job->timeline()) return fail(job, tr("Clip exceeds 512 MiB"));
                job->windowed = true;
                bool first = true;
                for (int id : std::as_const(job->tokens)) {
                    if (job->seekRequest) continue;
                    if (waiting.contains(id)) enqueue(waiting.take(id));
                    if (job->localOnly.contains(id) || (seeks.contains(id) && seeks.value(id)->failed)) {
                        emit available(id, {}, tr("Clip exceeds 512 MiB"));
                    } else if (!seeks.contains(id)) {
                        // Pausing one copy must not stall another decoder
                        // watching the same recording in a different column.
                        if (!first) emit independentPlayback(id);
                        first = false;
                    }
                }
            }
            job->growing->appendTail(bytes);
        } else {
            if (!job->bytes) job->suffix = extension(bytes);
            if (job->suffix.isEmpty()) return fail(job, tr("Unsupported media"));
            if (job->output->write(bytes) != bytes.size() || !job->output->flush())
                return fail(job, tr("Cannot write media cache"));
            job->bytes += bytes.size();
            if (!job->growing && !init && (progressive || job->seekRequest))
                job->growing = ProgressiveFile::create(*job->output, -1);
            if (job->growing) job->growing->publish(job->bytes);
        }
        if (!job->started && job->growing && !init) {
            job->started = true;
            for (int id : std::as_const(job->tokens)) {
                if (!job->seekRequest) emit segmented(id, video.live, job->timeline());
                emit playable(id, job->growing, qMax(0, job->seekRequest), job->seekOffset);
            }
        }
    }

    void finishMedia(Transfer *job) {
        if (job->growing) job->growing->finish();
        if (!job->seekRequest && !job->hls->live && !job->windowed) commit(job);
    }

    bool splitAudio(Transfer *job, const Hls::Playback *source = nullptr) {
        if (!source && !job->hls->live) job->inputs = std::make_shared<Transfer::Inputs>(8 * MiB);
        job->audio = std::make_unique<Hls::Playback>();
        job->audio->soundtrack = true;
        job->audio->playlist = job->hls->audio;
        if (source && !job->audio->startAt(*source, job->seekOffset)) return false;
        job->mux = std::make_unique<Hls::Mux>(job->hls->live, job->seekOffset - int(job->audio->elapsedMs));
        connect(job->mux.get(), &Hls::Mux::output, job, [this, job](const QByteArray &data, bool joinable) {
            if (!job->failed && !job->tokens.isEmpty()) writeMedia(job, data, false, true, joinable);
        });
        connect(job->mux.get(), &Hls::Mux::finished, job, [this, job](bool ok) {
            if (job->failed || job->tokens.isEmpty()) return;
            if (!ok) return fail(job, tr("Unsupported video segment"));
            finishMedia(job);
        });
        return true;
    }

    void updateCaption(Transfer *job) {
        auto &reader = *job->captions;
        const auto line = reader.timeline.at(reader.position);
        if (line == reader.current) return;
        reader.current = line;
        emit captionChanged(reader.request, line, false);
    }

    void advanceCaptions(Transfer *job) {
        auto &reader = *job->captions;
        auto &track = *job->hls;
        if (!track.live) {
            // Load near the playhead. A seek should not fetch the intervening
            // segments, and a paused player shouldn't fetch the whole film.
            if (reader.position < reader.oldest || reader.position > track.elapsedMs + 15000) {
                track.seekCaptions(reader.position);
                reader.oldest = track.elapsedMs;
                reader.timeline.clear();
            }
            reader.waiting = track.done() || track.elapsedMs > reader.position + 15000;
            if (reader.waiting) return;
        }
        if (track.done()) return;
        job->redirects = 0;
        if (track.readingList()) {
            QTimer::singleShot(int(track.refresh.remainingTime()), job, [this, job] {
                if (!job->failed && !job->tokens.isEmpty()) lookup(job, job->hls->playlist);
            });
        } else lookup(job, track.needsKey() ? track.part().encryption.key : track.part().url);
    }

    void readCaption(Transfer *job, const QUrl &base, QByteArray &bytes) {
        auto &track = *job->hls;
        auto &reader = *job->captions;
        if (track.readingList()) {
            const bool first = track.needsManifest();
            const auto error = track.load(bytes, base);
            if (!error.isEmpty()) return fail(job, error);
            if (first && track.live) {
                const auto *video = leases.value(*job->tokens.cbegin());
                if (!video || !video->hls) return fail(job, {});
                reader.offset = video->hls->edgeMs() - track.edgeMs();
            }
        } else {
            const auto error = track.validate(bytes);
            if (!error.isEmpty()) return fail(job, error);
            const auto start = reader.offset + track.elapsedMs;
            reader.oldest = qMax(reader.oldest, start - 90000);
            reader.timeline.trim(reader.oldest);
            if (!reader.timeline.append(bytes, track.part().init, start, track.part().durationMs))
                return fail(job, {});
            track.consumed();
            updateCaption(job);
        }
        advanceCaptions(job);
    }

    void wakeReaders(Transfer *job) {
        job->fetchingSegment = -2;
        for (auto reader : std::exchange(job->readers, {})) {
            if (!reader) continue;
            QTimer::singleShot(0, reader, [this, reader] {
                if (reader && !reader->failed && !reader->tokens.isEmpty())
                    nextPart(reader, reader->track().part().url);
            });
        }
    }

    // Both cursors use the same immutable playlist. Reuse complete, flushed
    // parts in either direction without moving the other writer's file offset.
    // Encrypted parts require their own key and never enter the input cache.
    void nextPart(Transfer *job, const QUrl &url) {
        if (job->windowed) {
            int readers = 0;
            for (int id : std::as_const(job->tokens))
                if (job->seekRequest || (!seeks.contains(id) && !job->localOnly.contains(id))) ++readers;
            const bool ready = job->growing->needsTail(readers);
            if (job->mux) job->mux->throttle(!ready);
            if (!ready) {
                if (readers) QTimer::singleShot(250, job, [this, job, url] {
                    if (!job->failed && !job->tokens.isEmpty()) nextPart(job, url);
                });
                return;
            }
        }
        const auto &track = job->track();
        if (track.live || track.readingList() || !track.part().encryption.key.isEmpty())
            return lookup(job, url);
        const auto key = track.part().init ? -1 : track.part().sequence;
        if (job->inputs) {
            if (const auto *bytes = job->inputs->object({job->fetchingAudio, key})) {
                job->block = *bytes;
                return processPart(job, url);
            }
        }
        for (const int id : std::as_const(job->tokens)) {
            auto *other = job->seekRequest ? leases.value(id) : seeks.value(id);
            if (!other || !other->output) continue;
            if (other->fetchingAudio == job->fetchingAudio && other->fetchingSegment == key) {
                other->readers.append(job);
                return;
            }
            const auto span = other->segments.value(key, {0, 0});
            if (!span.length) continue;
            auto *data = other->output->map(span.offset, span.length);
            if (!data) continue;
            job->block = QByteArray(reinterpret_cast<const char *>(data), span.length);
            other->output->unmap(data);
            return processPart(job, url);
        }
        job->fetchingSegment = key;
        lookup(job, url);
    }

    void processPart(Transfer *job, const QUrl &base) {
        wakeReaders(job);
        auto &track = job->track();
        auto &video = *job->hls;
        auto bytes = std::exchange(job->block, {});
        if (track.needsKey()) {
            if (!track.receiveKey(bytes)) return fail(job, tr("Invalid HLS key"));
            job->encrypted = true;
            job->redirects = 0;
            return lookup(job, track.part().url);
        }
        if (job->captions) return readCaption(job, base, bytes);
        if (track.readingList()) {
            const bool hadTracks = !video.tracks.urls.isEmpty();
            const bool hadSubtitles = !video.tracks.subtitles.urls.isEmpty();
            const auto error = track.load(bytes, base);
            if (!error.isEmpty()) return fail(job, error);
            if (!hadSubtitles && !video.tracks.subtitles.urls.isEmpty())
                for (int id : std::as_const(job->tokens))
                    emit subtitleOptions(id, video.tracks.subtitles.names);
            if (!hadTracks && video.tracks.urls.size() > 1)
                for (int id : std::as_const(job->tokens))
                    emit soundtracks(id, video.tracks.names, video.tracks.selected);
            if (video.live && !job->growing) {
                job->output.reset();
                job->growing = ProgressiveFile::live();
            }
            if (!video.audio.isEmpty() && !job->audio && !video.readingList()) splitAudio(job);
            if (job->fetchingAudio && track.live != video.live)
                return fail(job, tr("Invalid video playlist"));
            if (reuseSoundtrack(job, base, bytes)) return;
            if (job->mux && track.done()) job->mux->finish(job->fetchingAudio);
        } else {
            const auto error = track.validate(bytes);
            if (!error.isEmpty()) return fail(job, error);
            const auto init = track.part().init;
            if (!job->fetchingAudio && !init && !video.elapsedMs && !video.tracks.subtitles.urls.isEmpty())
                job->videoPts = Hls::WebVtt::firstPts(bytes);
            if (!video.live && track.part().encryption.key.isEmpty()) {
                const auto key = init ? -1 : track.part().sequence;
                if (!job->mux && !job->windowed && !(job->seekRequest && job->started)
                    && job->bytes + bytes.size() <= fileLimit)
                    job->segments.insert(key, {job->bytes, bytes.size()});
                else if (job->inputs && !job->inputs->contains({job->fetchingAudio, key}))
                    job->inputs->insert({job->fetchingAudio, key}, new QByteArray(bytes), qMax<qsizetype>(4096, bytes.size()));
            }
            track.consumed();
            if (job->mux) {
                if (!job->mux->push(job->fetchingAudio, bytes, track.done()))
                    return fail(job, tr("Unsupported video segment"));
            } else writeMedia(job, bytes, init, track.remaining() > 0);
            if (job->failed) return;
            if (!job->seekRequest && !video.live && !job->fetchingAudio)
                for (int id : std::as_const(job->tokens))
                    emit progress(id, double(video.total - video.remaining()) / video.total);
        }

        if (video.done() && (!job->audio || job->audio->done())) {
            // The final packets can arrive after both input pipes have closed.
            if (!job->mux) finishMedia(job);
            return;
        }
        if (job->audio) {
            const auto &audio = *job->audio;
            // Sequence numbers are local to each rendition. Fetch the shorter
            // timeline first and let packet timestamps control interleaving.
            if (audio.done()) job->fetchingAudio = false;
            else if (video.done() || audio.needsManifest()) job->fetchingAudio = true;
            else if (audio.readingList() && video.readingList())
                job->fetchingAudio = audio.refresh < video.refresh;
            else if (audio.readingList() != video.readingList())
                job->fetchingAudio = video.readingList();
            else job->fetchingAudio = audio.elapsedMs == video.elapsedMs
                ? !job->fetchingAudio : audio.elapsedMs < video.elapsedMs;
        }
        const auto &cursor = job->track();
        job->redirects = 0;
        const auto next = cursor.readingList() ? cursor.playlist
            : cursor.needsKey() ? cursor.part().encryption.key : cursor.part().url;
        QTimer::singleShot(cursor.readingList() ? int(cursor.refresh.remainingTime()) : 0, job, [this, job, next] {
            if (!job->failed && !job->tokens.isEmpty()) nextPart(job, next);
        });
    }

};

StreamCache::StreamCache(Blossom::Directory *directory, QObject *parent)
    : QObject(parent), worker(new StreamWorker(directory)) {
    worker->moveToThread(&thread);
    connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(worker, &StreamWorker::subtitleOptions, this, &StreamCache::subtitleOptions);
    connect(worker, &StreamWorker::captionChanged, this, &StreamCache::captionChanged);
    connect(worker, &StreamWorker::soundtracks, this, &StreamCache::soundtracks);
    connect(worker, &StreamWorker::recordingIndex, this, [this](int id, const QList<int> &starts) {
        if (active.contains(id)) segmentStarts.insert(id, starts);
    });
    connect(worker, &StreamWorker::withdrawn, this, [this](int id) {
        if (!active.contains(id)) return;
        streams.remove(id);
        if (auto device = devices.take(id)) device->cancel();
        emit withdrawn(id);
    });
    connect(worker, &StreamWorker::independentPlayback, this, &StreamCache::independentPlayback);
    connect(worker, &StreamWorker::segmented, this, &StreamCache::segmented);
    connect(worker, &StreamWorker::playable, this, [this](int id, std::shared_ptr<ProgressiveFile> file, int request, int offset) {
        if (!active.contains(id) || seeks.value(id) != request) return;
        streams.insert(id, std::move(file));
        if (request) emit recordingStart(id, offset);
        emit available(id, {}, {});
    });
    connect(worker, &StreamWorker::available, this, [this](int id, const QUrl &local, const QString &error) {
        if (!active.contains(id)) return;
        // A complete segmented download supersedes its sequential device,
        // even if the asynchronous player loader has yet to attach to it.
        if (!local.isEmpty() || !error.isEmpty()) {
            seeks.remove(id);
            streams.remove(id);
            if (auto device = devices.take(id)) device->cancel();
        }
        emit available(id, local, error);
    });
    connect(worker, &StreamWorker::progress, this, &StreamCache::progress);
    connect(worker, &StreamWorker::copying, this, [this](int id, quint64 serial, int percent) {
        if (exports.value(id).serial == serial) emit exportProgress(id, percent);
    });
    connect(worker, &StreamWorker::finishedExport, this,
            [this](int id, quint64 serial, bool sharing, QString path, bool outOfSpace, bool oversized) {
        // A queued result must never replace the clipboard after cancellation.
        const auto pending = exports.value(id);
        if (pending.serial != serial) return;
        exports.remove(id);
        if (path.isEmpty()) {
            if (pending.open) emit videoAborted("video:" + QString::number(id));
            const auto message = oversized ? tr("Clip exceeds 512 MiB")
                : outOfSpace ? tr("Temporary video storage is full. Press S to save directly.")
                : pending.open ? tr("Could not prepare video file")
                : sharing ? tr("Could not copy video file") : tr("Could not save clip");
            return emit exportEnded(id, message);
        }
        if (pending.open) {
            emit exportEnded(id, {});
            return emit videoPrepared("video:" + QString::number(id), path);
        }
        if (!sharing) return emit exportEnded(id, path);
        auto *data = new QMimeData;
        data->setUrls({QUrl::fromLocalFile(path)});
        QGuiApplication::clipboard()->setMimeData(data);
        emit exportEnded(id, tr("Video file copied"));
    });
    thread.start();
}

MediaDisk *StreamCache::disk() const { return &worker->disk; }

StreamCache::~StreamCache() {
    QMetaObject::invokeMethod(worker, &StreamWorker::shutdown, Qt::BlockingQueuedConnection);
    thread.quit();
    thread.wait();
}

int StreamCache::selectCaption(int token, int index, int position) {
    const auto request = ++serial;
    QMetaObject::invokeMethod(worker, [this, request, token, index, position] {
        worker->selectCaption(request, token, index, position);
    });
    return request;
}

void StreamCache::captionPosition(int token, int position) {
    QMetaObject::invokeMethod(worker, [this, token, position] { worker->captionPosition(token, position); });
}

int StreamCache::switchAudio(int token, int index) {
    const auto id = ++serial;
    active.insert(id);
    QMetaObject::invokeMethod(worker, [this, id, token, index] { worker->switchAudio(id, token, index); });
    return id;
}

int StreamCache::acquire(QString account, QString source) {
    const auto id = ++serial;
    active.insert(id);
    QMetaObject::invokeMethod(worker, [this, id, account, source] { worker->acquire(id, account, source); });
    return id;
}

void StreamCache::prefetch(QString account, QStringList sources) {
    QMetaObject::invokeMethod(worker, [this, account, sources] { worker->prefetch(account, sources); });
}

bool StreamCache::attach(int id, QObject *object) {
    auto *player = qobject_cast<QMediaPlayer *>(object);
    if (!player || !streams.contains(id) || devices.value(id)) return false;
    auto *device = new ProgressiveDevice(streams.take(id), player);
    devices.insert(id, device);
    player->setSourceDevice(device);
    return true;
}

// MPEG-TS has no seek index. Start just before the segment's first
// keyframe so Qt can decode the picture as well as the sound on handoff.
int StreamCache::decoderStart(int id, int position) const {
    const auto starts = segmentStarts.value(id);
    const auto next = std::upper_bound(starts.cbegin(), starts.cend(), position);
    if (next == starts.cbegin()) return position;
    return qMax(0, *(next - 1) - 500);
}

void StreamCache::seekRecording(int id, int position, bool nextBoundary) {
    if (!active.contains(id)) return;
    if (auto device = devices.take(id)) device->cancel();
    streams.remove(id);
    const int request = ++serial;
    seeks.insert(id, request);
    QMetaObject::invokeMethod(worker, [this, id, request, position, nextBoundary] {
        worker->seekRecording(id, request, position, nextBoundary);
    });
}

void StreamCache::waitForFile(int id) {
    seeks.remove(id);
    if (!active.contains(id)) return;
    if (auto device = devices.take(id)) device->cancel();
    streams.remove(id);
    QMetaObject::invokeMethod(worker, [this, id] { worker->waitForFile(id); });
}

void StreamCache::release(int id) {
    seeks.remove(id);
    active.remove(id);
    segmentStarts.remove(id);
    streams.remove(id);
    if (auto device = devices.take(id)) device->cancel();
    cancelExport(id);
    QMetaObject::invokeMethod(worker, [this, id] { worker->release(id); });
}

void StreamCache::save(int id, bool audio) {
    startExport(id, audio, false);
}

void StreamCache::share(int id) {
    startExport(id, false, true);
}

void StreamCache::openVideo(int id) {
    if (!active.contains(id) || exports.contains(id))
        return emit videoPrepared("video:" + QString::number(id), {});
    startExport(id, false, true, true);
}

void StreamCache::startExport(int id, bool audio, bool sharing, bool open) {
    if (!id || exports.contains(id)) return;
    const ExportRequest request{id, ++exportSerial, audio, sharing, qMin(fileLimit, budgetMiB * MiB)};
    exports.insert(id, {request.serial, open});
    emit exportProgress(id, -1);
    QMetaObject::invokeMethod(worker, [this, request] { worker->enqueue(request); });
}

void StreamCache::cancelExport(int id) {
    if (!exports.contains(id)) return;
    const auto pending = exports.take(id);
    QMetaObject::invokeMethod(worker, [this, id] { worker->cancelExport(id); });
    if (pending.open) emit videoAborted("video:" + QString::number(id));
    emit exportEnded(id, {});
}

void StreamCache::copy(QString source) {
    if (mediaUrl(QUrl(source, QUrl::StrictMode)) || Blossom::Source(source).valid())
        QGuiApplication::clipboard()->setText(source);
}

#include "streamcache.moc"
