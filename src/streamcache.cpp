#include "streamcache.h"

#include "blossom.h"
#include "nostr.h"
#include "mediastorage.h"
#include <QClipboard>
#include <QCryptographicHash>
#include <QDir>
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
bool verifiedFile(QFile &file, const Blossom::Source &blob, QIODevice *destination = nullptr) {
    const auto length = file.size();
    if (length <= 0 || length > fileLimit || (blob.size && length != blob.size)) return false;
    QCryptographicHash digest(QCryptographicHash::Sha256);
    qint64 count = 0;
    while (count < length) {
        const auto chunk = file.read(512 * 1024);
        if (chunk.isEmpty()) return false;
        count += chunk.size();
        digest.addData(chunk);
        if (destination && destination->write(chunk) != chunk.size()) return false;
    }
    return count == length && file.atEnd() && digest.result() == blob.hash;
}

bool exportClip(const Transfer *job, const QString &path) {
    if (QFileInfo(job->path).isSymLink()) return false;
    if (!job->blob.valid()) return QFile::copy(job->path, path);
    QFile file(job->path);
    QTemporaryFile temporary(path + ".XXXXXX");
    if (!file.open(QIODevice::ReadOnly) || !temporary.open() || !verifiedFile(file, job->blob, &temporary)
        || !temporary.flush() || !temporary.rename(path)) return false;
    temporary.setAutoRemove(false);
    return true;
}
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

    void save(int id, bool audio) {
        auto *job = leases.value(id);
        if (!job || !job->complete) return;
        const auto base = QStandardPaths::writableLocation(audio ? QStandardPaths::MusicLocation : QStandardPaths::MoviesLocation);
        const auto folder = base + "/Feather";
        const auto path = folder + "/Feather-" + QUuid::createUuid().toString(QUuid::Id128).left(12) + "." + job->suffix;
        const bool ok = !base.isEmpty() && QDir().mkpath(folder) && exportClip(job, path);
        emit exported(id, ok ? path : QString());
    }

    void shutdown() {
        for (auto *job : std::as_const(downloads)) {
            job->tokens.clear();
            cancel(job);
            disk.release(job->path);
        }
    }

signals:
    void available(int token, QUrl local, QString error);
    void progress(int token, qreal fraction);
    void exported(int token, QString path);

private:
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
    connect(worker, &StreamWorker::exported, this, &StreamCache::exported);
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
    QMetaObject::invokeMethod(worker, [this, id] { worker->release(id); });
}

void StreamCache::save(int id, bool audio) {
    QMetaObject::invokeMethod(worker, [this, id, audio] { worker->save(id, audio); });
}

void StreamCache::copy(QString source) {
    if (mediaUrl(QUrl(source, QUrl::StrictMode)) || Blossom::Source(source).valid())
        QGuiApplication::clipboard()->setText(source);
}

#include "streamcache.moc"
