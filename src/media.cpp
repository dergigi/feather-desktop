#include "media.h"
#include "nostr.h"

#include <QBuffer>
#include <QCryptographicHash>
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

namespace {
constexpr qint64 maxDownload = 8 * 1024 * 1024;
constexpr qint64 maxDisk = 128 * 1024 * 1024;

class Request : public QQuickImageResponse {
public:
    QUrl url;
    QString key, file;
    QSize size;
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
    bool decode(QByteArray data) {
        QBuffer buffer(&data);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer);
        const auto format = reader.format();
        if (format != "jpeg" && format != "png" && format != "webp" && format != "gif")
            return false;
        const QSize pixels = reader.size();
        if (!pixels.isValid() || qint64(pixels.width()) * pixels.height() > 24000000)
            return false;
        reader.setAutoTransform(true);
        if (size.isValid() && (pixels.width() > size.width() || pixels.height() > size.height()))
            reader.setScaledSize(pixels.scaled(size, Qt::KeepAspectRatio));
        image = reader.read();
        return !image.isNull();
    }
};
}

class MediaLoader : public QObject {
public:
    QString directory, key;
    QQueue<Request *> queue;
    QHash<Request *, int> lookups;
    QHash<Request *, QNetworkReply *> active;
    QNetworkAccessManager *network = nullptr;

    void session(QString account) {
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

    void pump() {
        while (active.size() + lookups.size() < 4 && !queue.isEmpty()) {
            auto *request = queue.dequeue();
            const auto url = request->url;
            if (request->canceled || key.isEmpty() || request->key != key || !url.isValid()
                || url.scheme() != "https" || url.host().isEmpty() || url.port(443) != 443 || !url.userInfo().isEmpty()) {
                request->finish();
                continue;
            }
            const auto hash = QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha256).toHex();
            request->file = directory + "/" + key + "/" + QString::fromLatin1(hash);
            QFile file(request->file);
            if (file.open(QIODevice::ReadOnly) && file.size() <= maxDownload && request->decode(file.readAll())) {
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
                if (request->decode(bytes))
                    save(request->file, bytes);
            }
            reply->deleteLater();
            request->finish();
            pump();
        });
    }

    void save(const QString &path, const QByteArray &bytes) {
        QDir folder(QFileInfo(path).absolutePath());
        if (!folder.mkpath("."))
            return;
        const auto files = folder.entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Time);
        qint64 total = bytes.size();
        int count = 0;
        for (const auto &file : files) {
            if (!Nostr::isId(file.fileName()))
                continue;
            if ((total += file.size()) > maxDisk || ++count >= 1024)
                QFile::remove(file.filePath());
        }
        QSaveFile file(path);
        if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size())
            file.commit();
    }
};

MediaProvider::MediaProvider(const QString &path) : loader(new MediaLoader) {
    loader->directory = path;
    connect(&thread, &QThread::finished, loader, &QObject::deleteLater);
    loader->moveToThread(&thread);
    thread.start();
}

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

QQuickImageResponse *MediaProvider::requestImageResponse(const QString &id, const QSize &size) {
    auto *request = new Request;
    request->key = id.section('/', 0, 0);
    request->url = QUrl::fromEncoded(QByteArray::fromBase64(id.section('/', 1).toLatin1(), QByteArray::Base64UrlEncoding));
    request->size = size;
    QMetaObject::invokeMethod(loader, [this, request] {
        if (loader->queue.size() >= 48)
            loader->queue.dequeue()->finish();
        loader->queue.enqueue(request);
        loader->pump();
    });
    return request;
}
