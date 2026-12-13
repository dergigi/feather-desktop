#include "streamcache.h"

#include "blossom.h"
#include "nostr.h"
#include "mediastorage.h"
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
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTimer>
#include <QUuid>
#include <memory>

namespace {
constexpr qint64 MiB = 1024 * 1024;
constexpr qint64 fileLimit = 256 * MiB;

bool mediaUrl(const QUrl &url) {
    return url.isValid() && url.scheme() == "https" && !url.host().isEmpty()
        && url.port(443) == 443 && url.userInfo().isEmpty() && url.toEncoded().size() <= 2048;
}

// Only hand standalone media to the native player. In particular an HTML
// response or a playlist must never cause the decoder to open another URL.
QString extension(QByteArrayView b) {
    if (b.size() < 12) return {};
    if (b.sliced(4, 4) == "ftyp") return b.sliced(8, 3) == "M4A" ? "m4a" : "mp4";
    if (b.startsWith("\x1a\x45\xdf\xa3")) return "webm";
    if (b.startsWith("OggS")) return "ogg";
    if (b.startsWith("fLaC")) return "flac";
    if (b.startsWith("RIFF") && b.sliced(8, 4) == "WAVE") return "wav";
    if (b.startsWith("FORM") && (b.sliced(8, 4) == "AIFF" || b.sliced(8, 4) == "AIFC")) return "aiff";
    if (b.startsWith("#!AMR\n") || b.startsWith("#!AMR-WB\n")) return "amr";
    if (b.startsWith("ID3") || (uchar(b[0]) == 255 && (uchar(b[1]) & 224) == 224))
        return (uchar(b[1]) & 246) == 240 ? "aac" : "mp3";
    return {};
}

struct Transfer : QObject {
    QSet<int> tokens;
    QString path, suffix, account;
    Blossom::Source blob;
    QCryptographicHash digest{QCryptographicHash::Sha256};
    QTimer connecting;
    int lookupId = -1;
    std::unique_ptr<QSaveFile> output;
    QNetworkReply *reply = nullptr;
    int redirects = 0;
    bool complete = false;
    bool failed = false;
    qint64 bytes = 0;
    QByteArray header;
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

    bool reserve(const QString &folder, qint64 budget) {
        if (QFileInfo(folder).isSymLink() || !QDir().mkpath(folder) ||
            !QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner) ||
            !QFileInfo(folder).isReadable()) return false;
        lock = std::make_unique<QLockFile>(folder + "/export.lock");
        if (!lock->tryLock()) return false;
        static const QRegularExpression owned(R"(^Feather-[a-f0-9]{32}\.[a-z0-9]{3,4}(?:\.[a-zA-Z0-9]{6})?$)");
        const auto cutoff = QDateTime::currentDateTimeUtc().addDays(-1);
        qint64 left = budget;
        const auto files = QDir(folder).entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Unsorted);
        for (const auto &file : files) {
            if (!owned.match(file.fileName()).hasMatch()) continue;
            if (file.lastModified() < cutoff && QFile::remove(file.filePath())) continue;
            left -= file.size();
        }
        return bytes <= left;
    }

    bool begin(const Transfer &job, const ExportRequest &request) {
        if (QFileInfo(job.path).isSymLink()) return false;
        input.setFileName(job.path);
        if (!input.open(QIODevice::ReadOnly) || extension(input.peek(32)) != job.suffix) return false;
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
    explicit StreamWorker(Blossom::Directory *directory) : directory(directory) {}
    Blossom::Directory *directory;
    MediaDisk disk{this, QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/streams", 768};
    QHash<QString, Transfer *> downloads;
    QHash<int, Transfer *> leases;
    QNetworkAccessManager *network = nullptr;

    void acquire(int id, const QString &account, const QString &source) {
        const QUrl url(source, QUrl::StrictMode);
        Blossom::Source blob(source);
        if (!Nostr::isId(account) || (!blob.valid() && !mediaUrl(url))) {
            emit available(id, {}, tr("Invalid media URL"));
            return;
        }
        if (blob.valid() && blob.size > fileLimit) {
            emit available(id, {}, tr("Clip exceeds 256 MiB"));
            return;
        }
        const auto path = blob.valid() ? disk.path(account, source) : disk.path(account, url);
        auto *job = downloads.value(path);
        if (job) {
            leases.insert(id, job);
            job->tokens.insert(id);
            if (job->complete) emit available(id, QUrl::fromLocalFile(path), {});
            else if (job->failed) emit available(id, {}, tr("Media unavailable"));
            return;
        }
        if (downloads.size() >= 3 || !disk.prepare(path)) {
            emit available(id, {}, tr("Media unavailable"));
            return;
        }
        job = new Transfer;
        job->setParent(this);
        job->path = path;
        job->account = account;
        job->blob = std::move(blob);
        job->tokens.insert(id);
        leases.insert(id, job);
        downloads.insert(path, job);
        disk.hold(path);
        QFile cached(path);
        if (!QFileInfo(path).isSymLink() && cached.open(QIODevice::ReadOnly) && cached.size() <= fileLimit) {
            job->suffix = extension(cached.peek(32));
            if (!job->suffix.isEmpty() && (!job->blob.valid() || verifiedFile(cached, job->blob))) {
                disk.touch(cached);
                job->complete = true;
                emit available(id, QUrl::fromLocalFile(path), {});
                return;
            }
        }
        cached.close();
        if (qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) {
            fail(job, tr("Media unavailable"));
            return;
        }
        QTimer::singleShot(180000, job, [this, job] {
            if (!job->complete && !job->failed) fail(job, tr("Media download timed out"));
        });
        if (job->blob.valid()) {
            job->connecting.setSingleShot(true);
            connect(&job->connecting, &QTimer::timeout, job, [this, job] { nextServer(job); });
            nextServer(job);
        } else begin(job, url);
    }

    void release(int id) {
        auto *job = leases.take(id);
        if (!job) return;
        job->tokens.remove(id);
        if (!job->tokens.isEmpty()) return;
        downloads.remove(job->path);
        cancel(job);
        disk.release(job->path);
        job->deleteLater();
    }

    void enqueue(ExportRequest request) {
        pending.enqueue(request);
        schedule();
    }

    void cancelExport(int token) {
        if (!pending.isEmpty() && pending.head().token == token) current.reset();
        pending.removeIf([token](const auto &request) { return request.token == token; });
    }

    void shutdown() {
        pending.clear();
        current.reset();
        for (auto *job : std::as_const(downloads)) {
            job->tokens.clear();
            cancel(job);
            disk.release(job->path);
        }
    }

signals:
    void available(int token, QUrl local, QString error);
    void progress(int token, qreal fraction);
    void finishedExport(int token, quint64 serial, bool sharing, QString path);

private:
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
        if (ok && current->input.pos() < current->bytes) return;
        if (ok) ok = current->finish(*job);
        emit finishedExport(request.token, request.serial, request.sharing, ok ? current->path : QString());
        current.reset();
        pending.dequeue();
    }

    void cancel(Transfer *job) {
        job->connecting.stop();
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
        job->output.reset(); // Discard any uncommitted attempt.
    }

    void fail(Transfer *job, const QString &message) {
        if (job->failed || job->complete) return;
        job->failed = true;
        cancel(job);
        for (int id : std::as_const(job->tokens)) emit available(id, {}, message);
    }

    void begin(Transfer *job, const QUrl &url) {
        job->output = std::make_unique<QSaveFile>(job->path);
        job->output->setDirectWriteFallback(false);
        if (!job->output->open(QIODevice::WriteOnly)) {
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

    void lookup(Transfer *job, const QUrl &url) {
        if (!mediaUrl(url)) {
            unavailable(job, tr("Invalid media URL"));
            return;
        }
        if (job->blob.valid()) job->connecting.start(4000);
        job->lookupId = QHostInfo::lookupHost(url.host(), job, [this, job, url](const QHostInfo &host) {
            if (job->failed || job->tokens.isEmpty() || host.lookupId() != job->lookupId) return;
            job->lookupId = -1;
            const auto addresses = host.addresses();
            if (addresses.isEmpty() || !std::all_of(addresses.begin(), addresses.end(), [](const auto &ip) {
                return ip.isGlobal() && !ip.isPrivateUse() && !ip.isLoopback();
            })) {
                unavailable(job, tr("Media host unavailable"));
                return;
            }
            download(job, url);
        });
    }

    void download(Transfer *job, const QUrl &url) {
        if (!network) network = new QNetworkAccessManager(this);
        QNetworkRequest query(url);
        query.setTransferTimeout(job->blob.valid() ? 8000 : 15000);
        if (job->blob.valid()) query.setRawHeader("Accept-Encoding", "identity");
        query.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        query.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        query.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        query.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
        auto *reply = job->reply = network->get(query);
        reply->setReadBufferSize(512 * 1024);
        connect(reply, &QNetworkReply::metaDataChanged, job, [this, job, reply] {
            const auto code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (!job->blob.valid() || code < 200) return;
            job->connecting.stop();
            bool known = false;
            const auto length = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong(&known);
            if (code != 200) {
                // Redirects are resolved and checked again in finished().
                if (code < 300 || code >= 400) nextServer(job);
                return;
            }
            if (known && length >= 0 && (length > fileLimit || (job->blob.size && job->blob.size != length)))
                nextServer(job);
        });
        connect(reply, &QIODevice::readyRead, job, [this, job, reply] {
            if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
                reply->readAll();
                return;
            }
            const auto data = reply->readAll();
            const auto total = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
            job->bytes += data.size();
            if (job->bytes > fileLimit || total > fileLimit) {
                unavailable(job, tr("Clip exceeds 256 MiB"));
                return;
            }
            if (job->blob.valid()) {
                if (job->blob.size && job->bytes > job->blob.size) return nextServer(job);
                job->digest.addData(data);
            }
            if (job->header.size() < 32) job->header += data.left(32 - job->header.size());
            if (job->header.size() >= 12 && extension(job->header).isEmpty()) {
                unavailable(job, tr("Unsupported media"));
                return;
            }
            if (job->output->write(data) != data.size()) fail(job, tr("Cannot write media cache"));
        });
        connect(reply, &QNetworkReply::downloadProgress, job, [this, job](qint64 bytes, qint64 total) {
            if (total > 0) for (int id : std::as_const(job->tokens))
                emit progress(id, qBound(0., double(bytes) / total, 1.));
        });
        connect(reply, &QNetworkReply::finished, job, [this, job, reply] {
            job->connecting.stop();
            job->reply = nullptr;
            reply->deleteLater();
            const auto next = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            if (!next.isEmpty() && job->bytes == 0 && ++job->redirects <= 3) {
                lookup(job, reply->url().resolved(next));
                return;
            }
            job->suffix = extension(job->header);
            const bool mismatch = job->blob.valid() &&
                ((job->blob.size && job->bytes != job->blob.size) || job->digest.result() != job->blob.hash);
            if (reply->error() != QNetworkReply::NoError || job->suffix.isEmpty() || mismatch ||
                reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
                unavailable(job, tr("Media unavailable"));
                return;
            }
            if (!job->output->commit()) {
                fail(job, tr("Cannot write media cache"));
                return;
            }
            job->complete = true;
            for (int id : std::as_const(job->tokens)) emit available(id, QUrl::fromLocalFile(job->path), {});
            disk.stored(job->path, job->bytes);
        });
    }
};

StreamCache::StreamCache(Blossom::Directory *directory, QObject *parent)
    : QObject(parent), worker(new StreamWorker(directory)) {
    worker->moveToThread(&thread);
    connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(worker, &StreamWorker::available, this, &StreamCache::available);
    connect(worker, &StreamWorker::progress, this, &StreamCache::progress);
    connect(worker, &StreamWorker::finishedExport, this, [this](int id, quint64 serial, bool sharing, QString path) {
        // A queued result must never replace the clipboard after cancellation.
        if (exports.value(id) != serial) return;
        exports.remove(id);
        if (!sharing) return emit exported(id, path);
        if (!path.isEmpty()) {
            auto *data = new QMimeData;
            data->setUrls({QUrl::fromLocalFile(path)});
            QGuiApplication::clipboard()->setMimeData(data);
        }
        emit shared(id, !path.isEmpty());
    });
    thread.start();
}

MediaDisk *StreamCache::disk() const { return &worker->disk; }

StreamCache::~StreamCache() {
    QMetaObject::invokeMethod(worker, &StreamWorker::shutdown, Qt::BlockingQueuedConnection);
    thread.quit();
    thread.wait();
}

int StreamCache::acquire(QString account, QString source) {
    const auto id = ++serial;
    QMetaObject::invokeMethod(worker, [this, id, account, source] { worker->acquire(id, account, source); });
    return id;
}

void StreamCache::release(int id) {
    cancelExport(id);
    QMetaObject::invokeMethod(worker, [this, id] { worker->release(id); });
}

void StreamCache::save(int id, bool audio) {
    startExport(id, audio, false);
}

void StreamCache::share(int id) {
    startExport(id, false, true);
}

void StreamCache::startExport(int id, bool audio, bool sharing) {
    if (!id || exports.contains(id)) return;
    const ExportRequest request{id, ++exportSerial, audio, sharing, qMin(512, budgetMiB) * MiB};
    exports.insert(id, request.serial);
    QMetaObject::invokeMethod(worker, [this, request] { worker->enqueue(request); });
}

void StreamCache::cancelExport(int id) {
    if (exports.remove(id))
        QMetaObject::invokeMethod(worker, [this, id] { worker->cancelExport(id); });
}

void StreamCache::copy(QString source) {
    if (mediaUrl(QUrl(source, QUrl::StrictMode)) || Blossom::Source(source).valid())
        QGuiApplication::clipboard()->setText(source);
}

#include "streamcache.moc"
