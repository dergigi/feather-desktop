#include "media.h"
#include "giflayer.h"
#include "previewcache.h"
#include "nostr.h"
#include "mediastorage.h"

#include <QBuffer>
#include <QDir>
#include <QHostAddress>
#include <QHostInfo>
#include <QImageReader>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QQueue>
#include <QSaveFile>
#include <QTimer>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QUuid>
#include <memory>

namespace {
constexpr qint64 maxDownload = 8 * 1024 * 1024;

// Only cached GIFs which have already passed the normal photo pipeline
// are eligible. Keep the compressed bytes and decoder state, never a list
// of decompressed frames. A frozen first frame is the fallback.
struct Gif {
    QBuffer bytes;
    std::unique_ptr<QImageReader> reader;
    int frames = 0, index = 0, repeats = 0;
    qint64 pixels = 0;

    bool load(QFile &file, qint64 budget) {
        bytes.setData(file.read(maxDownload + 1));
        if (bytes.size() > maxDownload || !bytes.open(QIODevice::ReadOnly)) return false;
        reader = std::make_unique<QImageReader>(&bytes, "gif");
        const auto size = reader->size();
        pixels = qint64(size.width()) * size.height();
        if (size.isEmpty() || pixels > 4000000 || pixels > budget) return false;
        frames = reader->imageCount();
        repeats = reader->loopCount();
        return frames > 1;
    }

    QImage next() {
        if (index == frames) {
            if (repeats > 0) --repeats;
            index = 0;
            reader.reset();
            if (!bytes.seek(0)) return {};
            reader = std::make_unique<QImageReader>(&bytes, "gif");
        }
        ++index;
        return reader->read();
    }
};

class Request : public QQuickImageResponse {
public:
    QUrl url;
    QString key, file;
    QSize size;
    int generation = 0;
    QImage image;
    std::atomic_bool canceled{false};

    QQuickTextureFactory *textureFactory() const override {
        return QQuickTextureFactory::textureFactoryForImage(image);
    }
    void cancel() override { canceled = true; }
    void finish() {
        // A missing avatar should leave the initials visible.
        if (image.isNull()) {
            image = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
        }
        emit finished();
    }
    bool decode(QByteArray data, QString *suffix = nullptr) {
        QBuffer buffer(&data);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer);
        const auto format = reader.format();
        if (format != "jpeg" && format != "png" && format != "webp" && format != "gif" && format != "avif")
            return false;
        const QSize pixels = reader.size();
        if (!pixels.isValid() || qint64(pixels.width()) * pixels.height() > 24000000)
            return false;
        reader.setAutoTransform(true);
        if (size.isValid() && (pixels.width() > size.width() || pixels.height() > size.height()))
            reader.setScaledSize(pixels.scaled(size, Qt::KeepAspectRatio));
        image = reader.read();
        if (suffix) *suffix = format == "jpeg" ? QStringLiteral("jpg") : QString::fromLatin1(format);
        return !image.isNull();
    }
};
}

class MediaLoader : public QObject {
public:
    explicit MediaLoader(const QString &path) : disk(this, path, 256) {}
    MediaDisk disk;
    PreviewCache previews{this, disk};
    QString key;
    QQueue<Request *> queue;
    QHash<Request *, int> lookups;
    QHash<Request *, QNetworkReply *> active;
    QNetworkAccessManager *network = nullptr;

    QHash<quint64, std::shared_ptr<Gif>> playing;

    bool openGif(quint64 token, const QUrl &source) {
        if (playing.size() >= 6 || key.isEmpty() || source.scheme() != "image" || source.host() != "media")
            return false;
        const auto path = source.path();
        if (path.section('/', 1, 1) != key) return false;
        const auto url = QUrl::fromEncoded(QByteArray::fromBase64(path.section('/', 2).toLatin1(), QByteArray::Base64UrlEncoding));
        if (!url.isValid() || url.scheme() != "https") return false;
        QFile file(disk.path(key, url));
        if (file.fileName().isEmpty() || QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly)
            || file.size() > maxDownload || file.peek(3) != "GIF") return false;
        qint64 budget = 8000000;
        for (const auto &activeGif : std::as_const(playing)) budget -= activeGif->pixels;
        auto gif = std::make_shared<Gif>();
        if (!gif->load(file, budget)) return false;
        playing.insert(token, gif);
        return true;
    }

    void session(QString account) {
        playing.clear();
        previews.session(account);
        key.clear();
        while (!queue.isEmpty())
            queue.dequeue()->finish();
        for (auto *request : lookups.keys()) {
            QHostInfo::abortHostLookup(lookups.take(request));
            request->finish();
        }
        for (auto *reply : active.values())
            reply->abort();
        key = account;
    }

    QString exportPhoto(const QString &account, const QUrl &url) {
        if (account != key || !Nostr::isId(account) || !url.isValid() || url.scheme() != "https")
            return {};
        const auto file = disk.path(account, url);
        if (file.isEmpty()) return {};
        QFile cached(file);
        if (QFileInfo(cached).isSymLink() || !cached.open(QIODevice::ReadOnly) || cached.size() > maxDownload)
            return {};
        const auto bytes = cached.read(maxDownload + 1);
        Request decoded;
        decoded.size = QSize(256, 256);
        QString suffix;
        if (bytes.size() > maxDownload || !decoded.decode(bytes, &suffix)) return {};

        const auto base = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        const auto folder = base + "/Feather";
        if (base.isEmpty() || !QDir().mkpath(folder)) return {};
        const auto target = folder + "/Feather-" + QUuid::createUuid().toString(QUuid::Id128).left(12) + "." + suffix;
        // Export the exact bytes that passed validation, without re-encoding
        // or overwriting another image in the user's Pictures directory.
        QTemporaryFile output(folder + "/.feather-XXXXXX");
        if (!output.open() || output.write(bytes) != bytes.size() || !output.flush() || !output.rename(target))
            return {};
        output.setAutoRemove(false);
        return target;
    }

    void pump() {
        while (active.size() + lookups.size() < 4 && !queue.isEmpty()) {
            auto *request = queue.dequeue();
            const auto url = request->url;
            if (request->canceled || key.isEmpty() || request->key != key || !url.isValid()
                || url.scheme() != "https" || url.host().isEmpty() || url.port(443) != 443 || !url.userInfo().isEmpty()) {
                request->finish();
                continue;
            }
            request->file = disk.path(key, url);
            QFile file(request->file);
            if (!request->file.isEmpty() && !QFileInfo(file).isSymLink() && file.open(QIODevice::ReadOnly)
                && file.size() <= maxDownload && request->decode(file.readAll())) {
                disk.touch(file);
                request->finish();
                continue;
            }
            lookups.insert(request, QHostInfo::lookupHost(url.host(), this, [this, request](const QHostInfo &host) {
                if (!lookups.remove(request))
                    return;
                const auto addresses = host.addresses();
                const bool external = !addresses.isEmpty() && std::all_of(addresses.begin(), addresses.end(),
                    [](const auto &ip) { return ip.isGlobal() && !ip.isPrivateUse() && !ip.isLoopback(); });
                if (external && !request->canceled && request->key == key)
                    download(request);
                else
                    request->finish();
                pump();
            }));
        }
    }

    void download(Request *request) {
        if (!network)
            network = new QNetworkAccessManager(this);
        QNetworkRequest query(request->url);
        query.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        query.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        query.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        auto *reply = network->get(query);
        active.insert(request, reply);
        reply->setReadBufferSize(maxDownload + 1);
        QTimer::singleShot(12000, reply, &QNetworkReply::abort);
        connect(reply, &QIODevice::readyRead, reply, [request, reply] {
            if (request->canceled || reply->bytesAvailable() > maxDownload)
                reply->abort();
        });
        connect(reply, &QNetworkReply::finished, this, [this, request, reply] {
            active.remove(request);
            if (request->key == key && !request->canceled && reply->error() == QNetworkReply::NoError
                && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
                && reply->bytesAvailable() <= maxDownload) {
                const auto bytes = reply->readAll();
                if (request->decode(bytes) && request->generation == disk.generation())
                    save(request->file, bytes);
            }
            reply->deleteLater();
            request->finish();
            pump();
        });
    }

    void save(const QString &path, const QByteArray &bytes) {
        if (!disk.prepare(path)) return;
        QSaveFile file(path);
        if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit())
            disk.stored(path, bytes.size());
    }
};

MediaProvider::MediaProvider(const QString &path) : loader(new MediaLoader(path)) {
    connect(&loader->previews, &PreviewCache::ready, this, &MediaProvider::previewReady);
    connect(&thread, &QThread::finished, loader, &QObject::deleteLater);
    loader->moveToThread(&thread);
    thread.start();
}

MediaDisk *MediaProvider::disk() const { return &loader->disk; }

MediaProvider::~MediaProvider() {
    QMetaObject::invokeMethod(loader, [this] { loader->session({}); }, Qt::BlockingQueuedConnection);
    thread.quit();
    thread.wait();
}

QString MediaProvider::source(QString key, QString url) {
    if (!Nostr::isId(key) || url.isEmpty())
        return {};
    return "image://media/" + key + "/" + QString::fromLatin1(url.toUtf8().toBase64(QByteArray::Base64UrlEncoding));
}

void MediaProvider::session(QString key) {
    QMetaObject::invokeMethod(loader, [this, key] { loader->session(key); });
}

void MediaProvider::savePhoto(QString account, QString url) {
    QMetaObject::invokeMethod(loader, [this, account, url] {
        const auto path = loader->exportPhoto(account, QUrl::fromEncoded(url.toUtf8()));
        QMetaObject::invokeMethod(this, [this, path] { emit photoSaved(path); });
    });
}

QQuickImageResponse *MediaProvider::requestImageResponse(const QString &id, const QSize &size) {
    auto *request = new Request;
    request->key = id.section('/', 0, 0);
    request->url = QUrl::fromEncoded(QByteArray::fromBase64(id.section('/', 1).toLatin1(), QByteArray::Base64UrlEncoding));
    request->size = size;
    QMetaObject::invokeMethod(loader, [this, request] {
        if (loader->queue.size() >= 48)
            loader->queue.dequeue()->finish();
        request->generation = loader->disk.generation();
        loader->queue.enqueue(request);
        loader->pump();
    });
    return request;
}

void MediaProvider::watchPreview(int token, QVariantMap ref) {
    QMetaObject::invokeMethod(loader, [this, token, ref] { loader->previews.watch(token, ref); });
}

void MediaProvider::cancelPreview(int token) {
    QMetaObject::invokeMethod(loader, [this, token] { loader->previews.cancel(token); });
}

QObject *MediaProvider::gifLayer(QQuickItem *host) {
    return host ? new GifLayer(host, this) : nullptr;
}

quint64 MediaProvider::startGif(const QUrl &source) {
    const auto token = ++serial;
    QMetaObject::invokeMethod(loader, [this, token, source] { loader->openGif(token, source); });
    nextGif(token);
    return token;
}

void MediaProvider::nextGif(quint64 token) {
    QMetaObject::invokeMethod(loader, [this, token] {
        const auto gif = loader->playing.value(token);
        if (!gif) return;
        const auto frame = gif->next();
        const bool finished = frame.isNull() || (gif->index == gif->frames && gif->repeats == 0);
        if (finished) loader->playing.remove(token);
        if (frame.isNull()) return;
        const int delay = finished ? 0 : qMax(30, gif->reader->nextImageDelay());
        emit gifFrame(token, frame, delay);
    });
}

void MediaProvider::stopGif(quint64 token) {
    QMetaObject::invokeMethod(loader, [this, token] { loader->playing.remove(token); });
}
