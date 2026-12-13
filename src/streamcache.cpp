#include "streamcache.h"

#include "nostr.h"
#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QGuiApplication>
#include <QHostInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>

namespace {
constexpr qint64 MiB = 1024 * 1024;
constexpr qint64 fileLimit = 256 * MiB;
constexpr qint64 diskLimit = 768 * MiB;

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
    if (b.startsWith("ID3") || (uchar(b[0]) == 255 && (uchar(b[1]) & 224) == 224))
        return (uchar(b[1]) & 246) == 240 ? "aac" : "mp3";
    return {};
}

struct Transfer : QObject {
    QSet<int> tokens;
    QString path, suffix;
    QSaveFile output;
    QNetworkReply *reply = nullptr;
    int redirects = 0;
    bool complete = false;
    bool failed = false;
    qint64 bytes = 0;
    QByteArray header;
};
}

class StreamWorker : public QObject {
    Q_OBJECT
public:
    QHash<QString, Transfer *> downloads;
    QHash<int, Transfer *> leases;
    QNetworkAccessManager *network = nullptr;

    void acquire(int id, const QString &account, const QString &source) {
        const QUrl url(source, QUrl::StrictMode);
        if (!Nostr::isId(account) || !mediaUrl(url)) {
            emit available(id, {}, tr("Invalid media URL"));
            return;
        }
        const auto folder = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                          + "/streams/" + account;
        const auto digest = QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha256).toHex();
        const auto path = folder + "/" + QString::fromLatin1(digest);
        auto *job = downloads.value(path);
        if (job) {
            leases.insert(id, job);
            job->tokens.insert(id);
            if (job->complete) emit available(id, QUrl::fromLocalFile(path), {});
            else if (job->failed) emit available(id, {}, tr("Media unavailable"));
            return;
        }
        if (downloads.size() >= 3 || !QDir().mkpath(folder)) {
            emit available(id, {}, tr("Media unavailable"));
            return;
        }
        job = new Transfer;
        job->setParent(this);
        job->path = path;
        job->tokens.insert(id);
        leases.insert(id, job);
        downloads.insert(path, job);
        QFile cached(path);
        if (!QFileInfo(path).isSymLink() && cached.open(QIODevice::ReadOnly) && cached.size() <= fileLimit) {
            job->suffix = extension(cached.read(32));
            if (!job->suffix.isEmpty()) {
                cached.setFileTime(QDateTime::currentDateTimeUtc(), QFileDevice::FileModificationTime);
                job->complete = true;
                emit available(id, QUrl::fromLocalFile(path), {});
                return;
            }
        }
        job->output.setFileName(path);
        job->output.setDirectWriteFallback(false);
        if (!job->output.open(QIODevice::WriteOnly)) {
            fail(job, tr("Cannot write media cache"));
            return;
        }
        QTimer::singleShot(180000, job, [this, job] {
            if (!job->complete && !job->failed) fail(job, tr("Media download timed out"));
        });
        lookup(job, url);
    }

    void release(int id) {
        auto *job = leases.take(id);
        if (!job) return;
        job->tokens.remove(id);
        if (!job->tokens.isEmpty()) return;
        downloads.remove(job->path);
        cancel(job);
        job->deleteLater();
    }

    void save(int id, bool audio) {
        auto *job = leases.value(id);
        if (!job || !job->complete) return;
        const auto base = QStandardPaths::writableLocation(audio ? QStandardPaths::MusicLocation : QStandardPaths::MoviesLocation);
        const auto folder = base + "/Feather";
        const auto path = folder + "/Feather-" + QUuid::createUuid().toString(QUuid::Id128).left(12) + "." + job->suffix;
        // QFile::copy never overwrites an existing file.
        const bool ok = !base.isEmpty() && QDir().mkpath(folder) && QFile::copy(job->path, path);
        emit exported(id, ok ? path : QString());
    }

    void shutdown() {
        for (auto *job : std::as_const(downloads)) cancel(job);
    }

signals:
    void available(int token, QUrl local, QString error);
    void progress(int token, qreal fraction);
    void exported(int token, QString path);

private:
    void cancel(Transfer *job) {
        if (job->reply) {
            job->reply->disconnect(job);
            job->reply->abort();
            job->reply->deleteLater();
            job->reply = nullptr;
        }
        if (job->output.isOpen()) {
            job->output.cancelWriting();
            job->output.commit();
        }
    }

    void fail(Transfer *job, const QString &message) {
        if (job->failed || job->complete) return;
        job->failed = true;
        cancel(job);
        for (int id : std::as_const(job->tokens)) emit available(id, {}, message);
    }

    void lookup(Transfer *job, const QUrl &url) {
        if (!mediaUrl(url)) {
            fail(job, tr("Invalid media URL"));
            return;
        }
        QHostInfo::lookupHost(url.host(), job, [this, job, url](const QHostInfo &host) {
            if (job->failed || job->tokens.isEmpty()) return;
            const auto addresses = host.addresses();
            if (addresses.isEmpty() || !std::all_of(addresses.begin(), addresses.end(), [](const auto &ip) {
                return ip.isGlobal() && !ip.isPrivateUse() && !ip.isLoopback();
            })) {
                fail(job, tr("Media host unavailable"));
                return;
            }
            download(job, url);
        });
    }

    void download(Transfer *job, const QUrl &url) {
        if (!network) network = new QNetworkAccessManager(this);
        QNetworkRequest query(url);
        query.setTransferTimeout(15000);
        query.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        query.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        query.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        query.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
        auto *reply = job->reply = network->get(query);
        reply->setReadBufferSize(512 * 1024);
        connect(reply, &QIODevice::readyRead, job, [this, job, reply] {
            if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
                reply->readAll();
                return;
            }
            const auto data = reply->readAll();
            const auto total = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
            job->bytes += data.size();
            if (job->bytes > fileLimit || total > fileLimit) {
                fail(job, tr("Clip exceeds 256 MiB"));
                return;
            }
            if (job->header.size() < 32) job->header += data.left(32 - job->header.size());
            if (job->header.size() >= 12 && extension(job->header).isEmpty()) {
                fail(job, tr("Unsupported media"));
                return;
            }
            if (job->output.write(data) != data.size()) fail(job, tr("Cannot write media cache"));
        });
        connect(reply, &QNetworkReply::downloadProgress, job, [this, job](qint64 bytes, qint64 total) {
            if (total > 0) for (int id : std::as_const(job->tokens))
                emit progress(id, qBound(0., double(bytes) / total, 1.));
        });
        connect(reply, &QNetworkReply::finished, job, [this, job, reply] {
            job->reply = nullptr;
            reply->deleteLater();
            const auto next = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            if (!next.isEmpty() && job->bytes == 0 && ++job->redirects <= 3) {
                lookup(job, reply->url().resolved(next));
                return;
            }
            job->suffix = extension(job->header);
            if (reply->error() != QNetworkReply::NoError || job->suffix.isEmpty() ||
                reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
                fail(job, tr("Media unavailable"));
                return;
            }
            if (!job->output.commit()) {
                fail(job, tr("Cannot write media cache"));
                return;
            }
            job->complete = true;
            for (int id : std::as_const(job->tokens)) emit available(id, QUrl::fromLocalFile(job->path), {});
            prune(QFileInfo(job->path).dir());
        });
    }

    void prune(const QDir &folder) {
        const auto files = folder.entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Time);
        qint64 held = 0;
        int count = 0;
        for (const auto &file : files) {
            if (!Nostr::isId(file.fileName()) || !downloads.contains(file.filePath())) continue;
            held += file.size();
            ++count;
        }
        for (const auto &file : files) {
            if (!Nostr::isId(file.fileName()) || downloads.contains(file.filePath())) continue;
            if (held + file.size() > diskLimit || count >= 1024) QFile::remove(file.filePath());
            else { held += file.size(); ++count; }
        }
    }
};

StreamCache::StreamCache(QObject *parent) : QObject(parent), worker(new StreamWorker) {
    worker->moveToThread(&thread);
    connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(worker, &StreamWorker::available, this, &StreamCache::available);
    connect(worker, &StreamWorker::progress, this, &StreamCache::progress);
    connect(worker, &StreamWorker::exported, this, &StreamCache::exported);
    thread.start();
}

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
    if (mediaUrl(QUrl(source, QUrl::StrictMode))) QGuiApplication::clipboard()->setText(source);
}

#include "streamcache.moc"
