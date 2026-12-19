#include "media.h"
#include "apng.h"
#include "imagewindow.h"
#include "thumbnail.h"
#include "blossom.h"
#include "giflayer.h"
#include "previewcache.h"
#include "nostr.h"
#include "mediastorage.h"

#include <QBuffer>
#include <QFutureWatcher>
#include <QtConcurrentRun>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QDir>
#include <QHostAddress>
#include <QHostInfo>
#include <QImageReader>
#include <QLockFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QQueue>
#include <QRegularExpression>
#include <QSet>
#include <QSaveFile>
#include <QTimer>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QUuid>
#include <QVideoFrame>
#include <algorithm>
#include <memory>
#include <optional>

namespace {
constexpr qint64 smallImageLimit = 8 * 1024 * 1024; // Animation and cached artwork
constexpr qint64 photoLimit = 50 * 1024 * 1024;

bool secureImage(const QUrl &url) {
    return url.isValid() && url.scheme() == "https" && !url.host().isEmpty()
        && url.port(443) == 443 && url.userInfo().isEmpty();
}

// The transport origin may change between attempts. The original, unmodified
// reference always identifies the bytes in the account's image cache.
struct ImageSource {
    QString raw;
    QUrl url;
    Blossom::Source blob;

    explicit ImageSource(const QString &value) : raw(value), url(QUrl::fromEncoded(value.toUtf8())), blob(Blossom::Source::forMedia(value)) {}
    qint64 limit() const { return blob.isUpload() ? 20 * 1024 * 1024 : photoLimit; }
    QString path(const MediaDisk &disk, const QString &account) const {
        if (blob.valid()) return blob.size > limit() ? QString{} : disk.path(account, raw);
        return secureImage(url) ? disk.path(account, url) : QString{};
    }
    bool verified(QByteArrayView data) const {
        return !data.isEmpty() && data.size() <= limit() && (!blob.valid() || blob.matches(data));
    }
};

// Keep only small transfers in memory while other downloads are in flight.
// The loader verifies and decodes one completed body at a time.
class ImageBody {
    QByteArray small;
    QTemporaryFile spill;
    qint64 received = 0;
    const qint64 limit;
public:
    explicit ImageBody(qint64 limit) : limit(limit) {}

    bool drain(QNetworkReply *reply) {
        while (reply->bytesAvailable() > 0) {
            if (reply->bytesAvailable() > limit - received) return false;
            const auto part = reply->read(64 * 1024);
            if (part.isEmpty()) return false;
            received += part.size();
            if (received <= 1024 * 1024) {
                small.append(part);
                continue;
            }
            if (!spill.isOpen()) {
                if (!spill.open() || spill.write(small) != small.size()) return false;
                small = {};
            }
            if (spill.write(part) != part.size()) return false;
        }
        return true;
    }

    QByteArray take() {
        if (!spill.isOpen()) return std::move(small);
        if (!spill.flush() || !spill.seek(0)) return {};
        auto bytes = spill.read(received);
        if (bytes.size() != received) return {};
        return bytes;
    }
};

// Cached pictures and local draft previews share the same animation budget.
// Keep the compressed bytes and decoder state, never a list
// of decompressed frames. A frozen first frame is the fallback.
struct Gif {
    QBuffer bytes;
    std::unique_ptr<QImageReader> reader;
    std::unique_ptr<Apng> png;
    QSize canvas;
    int frames = 0, index = 0, repeats = 0, delay = 0;
    qint64 pixels = 0;

    bool load(const QByteArray &data, qint64 budget) {
        bytes.setData(data);
        if (bytes.size() > smallImageLimit || !bytes.open(QIODevice::ReadOnly)) return false;
        reader = std::make_unique<QImageReader>(&bytes);
        const auto size = reader->size();
        pixels = qint64(size.width()) * size.height();
        if (size.isEmpty() || pixels > 4000000 || pixels > budget) return false;
        if (reader->format() == "png") {
            reader.reset();
            canvas = size;
            png = std::make_unique<Apng>();
            return bytes.seek(0) && png->open(bytes, canvas, frames, repeats);
        }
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
            if (png) {
                int ignored;
                if (!png->open(bytes, canvas, frames, ignored)) return {};
            } else reader = std::make_unique<QImageReader>(&bytes);
        }
        ++index;
        if (png) return png->next(delay);
        auto frame = reader->read();
        delay = reader->nextImageDelay();
        return frame;
    }
};

class Request : public QQuickImageResponse {
public:
    QString key, source;
    QSize size;
    int generation = 0;
    bool avatar = false, grid = false, placeholder = false, speculative = false, cacheOnly = false;
    QString cacheKey() const { return avatar ? "avatar:" + source : source; }
    QString thumbnail;
    std::function<void(QString, QUrl)> exported;
    bool browser = false;
    bool sharing = false;
    QByteArray original;
    QString suffix;
    QImage image;
    std::atomic_bool canceled{false};

    QQuickTextureFactory *textureFactory() const override {
        return QQuickTextureFactory::textureFactoryForImage(image);
    }
    void cancel() override { canceled = true; }
    void finish() {
        if (avatar && !image.isNull()) image = Thumbnail::circle(image);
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
        if (format != "jpeg" && format != "png" && format != "webp" && format != "gif"
            && format != "avif" && format != "heic" && format != "heif")
            return false;
        const QSize pixels = reader.size();
        if (pixels.isEmpty()) return false;
        const auto area = qint64(pixels.width()) * pixels.height();
        // Full-resolution phone JPEGs can be downsampled during decoding.
        // Keep the existing pixel budget for formats that decode a full frame.
        if (area > 24000000 && (area > 64000000 || format != "jpeg"
            || !reader.supportsOption(QImageIOHandler::ScaledSize)
            || (!avatar && (size.isEmpty() || qint64(size.width()) * size.height() > 24000000))))
            return false;
        reader.setAutoTransform(true);
        if (avatar || grid) Thumbnail::prepare(reader, pixels);
        else if (size.isValid() && (pixels.width() > size.width() || pixels.height() > size.height()))
            reader.setScaledSize(pixels.scaled(size, Qt::KeepAspectRatio));
        image = reader.read();
        if (exported && !browser && !image.isNull()) {
            original = data;
            suffix = format == "jpeg" ? QStringLiteral("jpg") : QString::fromLatin1(format);
        }
        return !image.isNull();
    }
};

// Lives on the loader thread. One slot covers discovery, DNS and every
// download attempt, including fallbacks after a size or hash mismatch.
struct Fetch : QObject {
    Request *request;
    ImageSource source;
    QString file;
    int lookup = -1;
    int redirects = 0;
    QNetworkReply *reply = nullptr;
    QDeadlineTimer deadline{30000};

    Fetch(QObject *parent, Request *request, const MediaDisk &disk)
        : QObject(parent), request(request), source(request->source), file(source.path(disk, request->key)) {}
};
}

class MediaLoader : public QObject {
public:
    MediaLoader(const QString &path, Blossom::Directory *directory)
        : directory(directory), disk(this, path, 1280) {
        connect(&disk, &MediaDisk::cleared, this, [this] {
            gridWrites.clear();
            pending.clear();
            recent.clear();
            origins.clear();
            for (auto *job : active.values())
                if (job->request->speculative) job->request->cancel();
        });
        watch.setInterval(250);
        connect(&watch, &QTimer::timeout, this, [this] {
            // Scrolling can cancel many delegates while the network is busy.
            queue.removeIf([](Request *request) {
                if (!request->canceled) return false;
                request->finish();
                return true;
            });
            for (auto *job : active.values())
                if (job->request->canceled || job->deadline.hasExpired()) finish(job);
        });
    }
    Blossom::Directory *directory;
    QTimer watch{this};
    MediaDisk disk;
    PreviewCache previews{this, disk};
    QString key;
    QQueue<Request *> queue;
    std::unique_ptr<Request> nextExport;
    QSet<Fetch *> active;
    QList<ImageCandidate> pending;
    QCache<QString, QDeadlineTimer> recent{128};
    // A cached image alone says nothing about which server delivered it.
    // Redirect targets may expire, so remember them briefly and only in RAM.
    struct Origin { QUrl url; QDeadlineTimer until{300000}; };
    QCache<QString, Origin> origins{128};
    std::function<void(QString, QString, qreal)> remember;
    QNetworkAccessManager *network = nullptr;

    QHash<quint64, std::shared_ptr<Gif>> playing;
    std::unique_ptr<QTemporaryFile> sessionCover;

    bool openGif(quint64 token, const QUrl &source) {
        if (playing.size() >= 6 || key.isEmpty()) return false;
        QFile file;
        std::optional<ImageSource> image;
        if (source.isLocalFile()) {
            // The draft preview has already loaded this local poster. Never
            // copy its contents into the network cache or resolve a host.
            if (!source.host().isEmpty() || source.hasQuery()) return false;
            const auto path = source.toLocalFile();
            if (!QDir::isAbsolutePath(path) || !QFileInfo(path).isFile()) return false;
            file.setFileName(path);
        } else {
            if (source.scheme() != "image" || source.host() != "media") return false;
            const auto path = source.path();
            if (path.section('/', 1, 1) != key) return false;
            const auto raw = QByteArray::fromBase64(path.section('/', 2, 2).toLatin1(), QByteArray::Base64UrlEncoding);
            image.emplace(QString::fromUtf8(raw));
            file.setFileName(image->path(disk, key));
        }
        if (file.fileName().isEmpty() || QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly)
            || file.size() > smallImageLimit) return false;
        // VP8X flag 1 identifies an animation. Avoid reading static WebP
        // posters back from disk each time the viewport moves.
        const auto header = file.peek(21);
        const bool animatedWebp = header.size() == 21 && header.startsWith("RIFF")
            && header.mid(8, 8) == "WEBPVP8X" && (header[20] & 0x02);
        if (!header.startsWith("GIF") && !animatedWebp && !Apng::animated(file)) return false;
        qint64 budget = 8000000;
        for (const auto &activeGif : std::as_const(playing)) budget -= activeGif->pixels;
        auto gif = std::make_shared<Gif>();
        const auto data = file.read(smallImageLimit + 1);
        if ((image && !image->verified(data)) || !gif->load(data, budget)) return false;
        playing.insert(token, gif);
        return true;
    }

    void session(QString account) {
        playing.clear();
        writes.clear();
        gridWrites.clear();
        sessionCover.reset();
        previews.session(account);
        key.clear();
        nextExport.reset();
        origins.clear();
        pending.clear();
        recent.clear();
        while (!queue.isEmpty())
            queue.dequeue()->finish();
        for (auto *job : active.values()) finish(job);
        key = account;
    }

    QImage cachedArtwork(const QString &path, const ImageSource *image = nullptr) {
        QFile file(path);
        if (path.isEmpty() || QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly)
            || file.size() > (image ? smallImageLimit : 512000)) return {};
        const auto bytes = file.read(smallImageLimit + 1);
        Request decoded;
        decoded.size = QSize(512, 512);
        if ((image && !image->verified(bytes)) || !decoded.decode(bytes)
            || decoded.image.width() > 512 || decoded.image.height() > 512) return {};
        disk.touch(file);
        return decoded.image;
    }

    QImage providerArtwork(const QUrl &source) {
        if (source.scheme() != "image" || source.host() != "media"
            || source.path().section('/', 1, 1) != key) return {};
        const auto encoded = source.path().section('/', 2).toLatin1();
        const ImageSource image(QString::fromUtf8(QByteArray::fromBase64(encoded, QByteArray::Base64UrlEncoding)));
        return cachedArtwork(image.path(disk, key), &image);
    }

    // Only the image worker touches the LRU, encodes JPEGs and owns the
    // short-lived MPRIS file. Never hand a client the original cache path,
    // a source URL or embedded image metadata.
    QString artwork(const QString &url, const QString &poster, const QString &avatar,
                    bool light, QVideoFrame frame, bool last) {
        const auto path = disk.path(key, QStringLiteral("video-frame-512-v1:") + url);
        QImage image = providerArtwork(QUrl(poster));
        if (image.isNull()) image = cachedArtwork(path);
        bool captured = false;
        if (image.isNull() && frame.isValid() && !frame.size().isEmpty()
            && qint64(frame.width()) * frame.height() <= 24000000) {
            auto size = frame.size();
            if (frame.rotation() == QtVideo::Rotation::Clockwise90
                || frame.rotation() == QtVideo::Rotation::Clockwise270) size.transpose();
            if (size.width() > 512 || size.height() > 512) size.scale(512, 512, Qt::KeepAspectRatio);
            image = QImage(size, QImage::Format_RGB32);
            if (!image.isNull()) {
                image.fill(Qt::black);
                QPainter painter(&image);
                painter.setRenderHint(QPainter::SmoothPixmapTransform);
                QVideoFrame::PaintOptions options;
                options.paintFlags = QVideoFrame::PaintOptions::DontDrawSubtitles;
                frame.paint(&painter, image.rect(), options);
                captured = true;
            }
        }
        if (image.isNull() && !last) return {};
        if (image.isNull()) image = providerArtwork(QUrl(avatar));
        const auto background = light ? QColor(232, 244, 252) : QColor(15, 24, 29);
        if (!captured) {
            const bool fallback = image.isNull();
            QImage canvas(fallback ? QSize(512, 512) : image.size(), QImage::Format_RGB32);
            canvas.fill(background);
            QPainter painter(&canvas);
            if (fallback) {
                QImageReader reader(":/feather-desktop.svg");
                reader.setScaledSize(QSize(256, 256));
                painter.drawImage(128, 128, reader.read());
            } else painter.drawImage(0, 0, image);
            painter.end();
            image = canvas;
        }
        QByteArray bytes;
        QBuffer buffer(&bytes);
        if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "JPEG", 85)
            || bytes.size() > 512000) return {};
        if (captured) save(path, bytes);
        auto file = std::make_unique<QTemporaryFile>(QDir::tempPath() + "/feather-XXXXXX.jpg");
        if (!file->open() || file->write(bytes) != bytes.size() || !file->flush()) return {};
        const auto result = QUrl::fromLocalFile(file->fileName()).toString(QUrl::FullyEncoded);
        file->close();
        sessionCover = std::move(file);
        return result;
    }

    QString exportPhoto(const Request &request) {
        const auto &bytes = request.original;
        if (bytes.isEmpty() || request.suffix.isEmpty()) return {};
        const auto base = QStandardPaths::writableLocation(request.sharing
            ? QStandardPaths::CacheLocation : QStandardPaths::PicturesLocation);
        const auto folder = base + (request.sharing ? "/shared-images" : "/Feather");
        if (base.isEmpty() || QFileInfo(folder).isSymLink() || !QDir().mkpath(folder)) return {};
        QLockFile lock(folder + "/export.lock");
        if (request.sharing) {
            // File managers may paste after the gallery or app has closed.
            // Keep fresh copies for a day, even when the cache is full.
            if (!QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)
                || !lock.tryLock()) return {};
            static const QRegularExpression owned(R"(^Feather-[a-f0-9]{32}\.(?:jpg|png|gif|webp|avif|heic|heif)$)");
            const auto cutoff = QDateTime::currentDateTimeUtc().addDays(-1);
            qint64 left = 128 * 1024 * 1024;
            const auto files = QDir(folder).entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Unsorted);
            for (const auto &file : files) {
                if (!owned.match(file.fileName()).hasMatch()) continue;
                if (file.lastModified() < cutoff && QFile::remove(file.filePath())) continue;
                left -= file.size();
            }
            if (bytes.size() > left) return {};
        }
        const auto target = folder + "/Feather-" + QUuid::createUuid().toString(QUuid::Id128) + "." + request.suffix;
        // Export the exact bytes that passed validation, without re-encoding
        // or overwriting another image in the user's Pictures directory.
        QTemporaryFile output(folder + "/.feather-XXXXXX");
        if (!output.open() || output.write(bytes) != bytes.size() || !output.flush() || !output.rename(target))
            return {};
        output.setAutoRemove(false);
        return target;
    }

    struct ThumbnailWrite {
        QImage square;
        int week;
        int generation;
    };
    QHash<QString, ThumbnailWrite> writes;

    // Keep at most four optional encodes behind the display path. If an
    // old original and a network result race, prefer the refreshed image.
    void thumbnail(Request *request, int refreshed) {
        const auto path = request->thumbnail;
        const ThumbnailWrite next{request->image, refreshed, disk.generation()};
        if (writes.contains(path)) {
            if (refreshed) writes.insert(path, next);
            return;
        }
        if (writes.size() >= 4) return;
        writes.insert(path, next);
        QTimer::singleShot(0, this, [this, path] {
            const auto write = writes.take(path);
            if (write.square.isNull() || write.generation != disk.generation()) return;
            const auto bytes = Thumbnail::encode(write.square, write.week);
            if (!bytes.isEmpty()) save(path, bytes);
        });
    }

    // Local placeholders must not wait behind four slow network requests.
    bool cachedAvatar(Request *request) {
        if (request->canceled || key.isEmpty() || request->key != key) return true;
        const ImageSource source(request->source);
        const auto original = source.path(disk, key);
        if (original.isEmpty()) return true;
        request->thumbnail = disk.path(key, "avatar-256-v1:" + request->source);
        request->image = Thumbnail::load(disk, request->thumbnail, request->placeholder);
        if (!request->image.isNull()) return true;
        if (!request->placeholder) return false;

        // A full-size gallery image or a pre-thumbnail cache is still a
        // useful placeholder. It does not establish this week's freshness.
        QFile file(original);
        if (!QFileInfo(file).isSymLink() && file.open(QIODevice::ReadOnly) && file.size() <= smallImageLimit) {
            const auto bytes = file.read(smallImageLimit + 1);
            if (source.verified(bytes) && request->decode(bytes)) {
                disk.touch(file);
                thumbnail(request, 0);
            }
        }
        return true;
    }

    // One encoder keeps CPU and memory bounded even when expanding a
    // window onto hundreds of locally cached originals. Pending squares
    // can already serve a second request before the file is written.
    QHash<QString, QImage> gridWrites;
    bool encoding = false;
    void encodeGrid() {
        if (encoding || gridWrites.isEmpty()) return;
        encoding = true;
        const auto path = gridWrites.cbegin().key();
        const auto square = gridWrites.cbegin().value();
        auto *watcher = new QFutureWatcher<QByteArray>(this);
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, path, square] {
            watcher->deleteLater();
            encoding = false;
            // Logout and cache clearing discard outstanding writes.
            if (gridWrites.value(path).cacheKey() == square.cacheKey()) {
                gridWrites.remove(path);
                const auto bytes = watcher->result();
                if (!bytes.isEmpty()) save(path, bytes);
            }
            encodeGrid();
        });
        watcher->setFuture(QtConcurrent::run([square] { return Thumbnail::encode(square, 0); }));
    }

    bool cachedOriginal(Request *request, const ImageSource &source, const QString &path) {
        QFile file(path);
        if (path.isEmpty() || QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly)
            || file.size() > source.limit()) return false;
        const auto bytes = file.read(source.limit() + 1);
        if (!source.verified(bytes) || !request->decode(bytes)) return false;
        disk.touch(file);
        return true;
    }

    bool cachedGrid(Request *request) {
        if (request->canceled || key.isEmpty() || request->key != key) return true;
        const ImageSource source(request->source);
        const auto original = source.path(disk, key);
        if (original.isEmpty()) return true;
        const auto id = source.blob.valid()
            ? QString::fromLatin1(source.blob.hash.toHex()) + "/" + QString::number(source.blob.size)
            : request->source;
        const auto path = disk.path(key, "grid-256-v1:" + id);
        request->image = gridWrites.value(path);
        if (request->image.isNull()) request->image = Thumbnail::load(disk, path, true);
        if (!request->image.isNull()) return true;
        request->thumbnail = path;
        return cachedOriginal(request, source, original);
    }

    void updateWindow(ImageWindow window) {
        pending = std::move(window.upcoming);
        auto useful = std::move(window.visible);
        for (const auto &image : std::as_const(pending)) useful.insert(image.key());
        for (auto *job : active.values()) {
            if (job->request->speculative && !useful.contains(job->request->cacheKey())) {
                job->request->cancel();
                finish(job, false);
            }
        }
        pump();
    }

    // Only the Fetch owns the background request. Hand its connection to
    // Qt's response before decoding, so the delegate gets its requested size.
    bool promote(Request *request) {
        if (request->canceled || request->key != key) return false;
        for (auto *job : std::as_const(active)) {
            auto *old = job->request;
            if (old->speculative && !old->canceled && old->cacheKey() == request->cacheKey()) {
                job->request = request;
                delete old;
                pump();
                return true;
            }
        }
        return false;
    }

    Request *background() {
        if (key.isEmpty()) return nullptr;
        while (!pending.isEmpty()) {
            const auto image = pending.takeFirst();
            const auto id = image.key();
            const auto *until = recent.object(id);
            if (until && !until->hasExpired()) continue;
            if (std::any_of(active.cbegin(), active.cend(), [&](Fetch *job) {
                return job->request->cacheKey() == id;
            })) continue;
            auto *request = new Request;
            request->speculative = true;
            request->generation = disk.generation();
            request->key = key;
            request->source = image.url;
            request->avatar = image.avatar;
            request->grid = image.grid;
            request->size = image.grid ? QSize(Thumbnail::edge, Thumbnail::edge)
                          : image.small ? QSize(128, 128) : QSize(1024, 1536);
            return request;
        }
        return nullptr;
    }

    void complete(Request *request) {
        if (!request->canceled && request->key == key && request->generation == disk.generation()) {
            const auto size = request->image.size();
            if (!size.isEmpty() || request->speculative)
                recent.insert(request->cacheKey(), new QDeadlineTimer(size.isEmpty() ? 30000 : 300000));
            if (request->grid && !request->thumbnail.isEmpty() && !size.isEmpty()
                && gridWrites.size() < 128 && !gridWrites.contains(request->thumbnail)) {
                gridWrites.insert(request->thumbnail, request->image);
                encodeGrid();
            }
            if (!request->avatar && !request->grid && size.width() > 1 && size.height() > 1)
                remember(key, request->source, qreal(size.width()) / size.height());
        }
        if (request->exported) {
            const bool valid = !request->canceled && request->key == key && request->generation == disk.generation();
            if (request->browser) {
                const auto *origin = valid ? origins.object(request->source) : nullptr;
                request->exported({}, origin && !origin->until.hasExpired() ? origin->url : QUrl{});
            } else request->exported(valid ? exportPhoto(*request) : QString(), {});
            delete request;
        } else if (request->speculative) delete request;
        else request->finish();
    }

    void pump() {
        // A grid has many more visible images. Reserve two additional
        // slots for look-ahead without increasing ordinary feed traffic.
        while (active.size() < 10) {
            const int limit = !queue.isEmpty() && queue.head()->grid ? 8 : 4;
            const auto speculative = std::count_if(active.cbegin(), active.cend(),
                [](Fetch *job) { return job->request->speculative; });
            Request *request = nullptr;
            if (active.size() - speculative < limit && (!queue.isEmpty() || nextExport))
                request = !queue.isEmpty() ? queue.dequeue() : nextExport.release();
            else if (speculative < 2 && queue.isEmpty())
                request = background();
            if (!request) return;
            if (request->speculative) {
                // Yield between cached decodes for new visible requests and cancellations.
                QTimer::singleShot(0, this, &MediaLoader::pump);
                if (request->grid && cachedGrid(request)) return complete(request);
                if (request->avatar && cachedAvatar(request)) return complete(request);
            }
            if (request->canceled || key.isEmpty() || request->key != key) {
                complete(request);
                continue;
            }
            if (request->browser) {
                const auto *origin = origins.object(request->source);
                if (origin && !origin->until.hasExpired()) {
                    complete(request);
                    continue;
                }
            }
            auto *job = new Fetch(this, request, disk);
            if (!request->browser && !request->avatar && !request->grid
                && cachedOriginal(request, job->source, job->file)) {
                delete job;
                if (request->speculative) return complete(request);
                complete(request);
                continue;
            }
            if (request->cacheOnly || job->file.isEmpty() || qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) {
                delete job;
                if (request->speculative) return complete(request);
                complete(request);
                continue;
            }
            active.insert(job);
            if (!watch.isActive()) watch.start();
            if (job->source.blob.valid()) next(job);
            else lookup(job, job->source.url);
        }
    }

    void finish(Fetch *job, bool refill = true) {
        if (!active.remove(job)) return;
        if (active.isEmpty()) watch.stop();
        if (job->lookup >= 0) QHostInfo::abortHostLookup(job->lookup);
        if (job->reply) {
            job->reply->disconnect(job);
            job->reply->abort();
            job->reply->deleteLater();
        }
        complete(job->request);
        job->deleteLater();
        if (refill) pump();
    }

    void next(Fetch *job) {
        if (!job->source.blob.valid() || job->request->canceled || job->deadline.hasExpired())
            return finish(job);
        job->source.blob.next(directory, job, key, [this, job](QUrl url) {
            if (!active.contains(job)) return;
            if (job->request->canceled || job->deadline.hasExpired() || url.isEmpty()) return finish(job);
            job->redirects = 0;
            lookup(job, url);
        });
    }

    void lookup(Fetch *job, const QUrl &url) {
        if (!secureImage(url)) return next(job);
        job->lookup = QHostInfo::lookupHost(url.host(), job, [this, job, url](const QHostInfo &host) {
            if (!active.contains(job) || job->lookup != host.lookupId()) return;
            job->lookup = -1;
            const auto addresses = host.addresses();
            const bool external = !addresses.isEmpty() && std::all_of(addresses.begin(), addresses.end(),
                [](const auto &ip) { return ip.isGlobal() && !ip.isPrivateUse() && !ip.isLoopback(); });
            if (external && !job->request->canceled) download(job, url);
            else next(job);
        });
        if (job->source.blob.valid()) {
            QTimer::singleShot(4000, job, [this, job, id = job->lookup] {
                if (!active.contains(job) || job->lookup != id) return;
                QHostInfo::abortHostLookup(id);
                job->lookup = -1;
                next(job);
            });
        }
    }

    void download(Fetch *job, const QUrl &url) {
        if (!network) network = new QNetworkAccessManager(this);
        QNetworkRequest query(url);
        query.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        query.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        query.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        query.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
        const auto &blob = job->source.blob;
        if (blob.valid()) query.setRawHeader("Accept-Encoding", "identity");
        query.setTransferTimeout(blob.valid() ? 8000 : 20000);
        auto *reply = job->reply = network->get(query);
        const auto limit = blob.size > 0 ? blob.size : job->source.limit();
        auto body = std::make_shared<ImageBody>(limit);
        reply->setReadBufferSize(128 * 1024);
        connect(reply, &QIODevice::readyRead, job, [job, reply, body] {
            if (job->request->canceled || !body->drain(reply)) reply->abort();
        });
        connect(reply, &QNetworkReply::finished, job, [this, job, reply, body] {
            job->reply = nullptr;
            reply->disconnect(job);
            reply->deleteLater();
            auto *request = job->request;
            if (request->canceled) return finish(job);
            if (reply->error() != QNetworkReply::NoError) return next(job);
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
                // Recheck each CDN hop. Draft previews stay on the server in the upload receipt.
                const auto target = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
                if (job->source.blob.isUpload() || target.isEmpty() || ++job->redirects > 3)
                    return next(job);
                return lookup(job, reply->url().resolved(target));
            }
            if (status != 200 || !body->drain(reply)) return next(job);
            const auto bytes = body->take();
            if (!job->source.verified(bytes)) return next(job);
            if (request->decode(bytes) && request->generation == disk.generation()) {
                if (job->source.blob.valid() && !job->source.blob.isUpload() && secureImage(reply->url()))
                    origins.insert(request->source, new Origin{reply->url()});
                save(job->file, bytes);
                if (request->avatar) thumbnail(request, Thumbnail::week());
            }
            finish(job);
        });
    }

    void save(const QString &path, const QByteArray &bytes) {
        if (!disk.prepare(path)) return;
        QSaveFile file(path);
        if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit())
            disk.stored(path, bytes.size());
    }
};

MediaProvider::MediaProvider(const QString &path, Blossom::Directory *directory) : week(Thumbnail::week()), loader(new MediaLoader(path, directory)) {
    loader->remember = [this](QString account, QString url, qreal ratio) {
        QMetaObject::invokeMethod(this, [this, account, url, ratio] {
            if (owner == account && ratio >= 1.0 / 16 && ratio <= 16)
                ratios.insert(url, new qreal(ratio));
        });
    };
    connect(&loader->disk, &MediaDisk::cleared, this, [this] { ratios.clear(); });
    auto *rollover = new QTimer(this);
    connect(rollover, &QTimer::timeout, this, [this] {
        const int current = Thumbnail::week();
        if (week == current) return;
        week = current;
        emit avatarWeekChanged();
    });
    rollover->start(60000);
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

qreal MediaProvider::aspect(const QString &url, qreal hint) const {
    const auto *ratio = ratios.object(url);
    return ratio ? *ratio : hint >= 1.0 / 16 && hint <= 16 ? hint : 16.0 / 9;
}

void MediaProvider::prefetchImages(QString account, QVariantList rows, int first, int last, bool previews) {
    QMetaObject::invokeMethod(loader, [this, account, rows, first, last, previews] {
        if (!account.isEmpty() && account == loader->key)
            loader->updateWindow(ImageWindow(rows, first, last, previews));
    });
}

void MediaProvider::session(QString key) {
    ++sessionId;
    owner = key;
    ratios.clear();
    QMetaObject::invokeMethod(loader, [this, key] { loader->session(key); });
}

void MediaProvider::requestArtwork(quint64 token, const QString &account, const QString &url,
                                   const QString &poster, const QString &avatar, bool light,
                                   const QVideoFrame &frame, bool last) {
    QMetaObject::invokeMethod(loader, [this, token, account, url, poster, avatar, light, frame, last] {
        if (!Nostr::isId(account) || account != loader->key) return;
        emit artworkReady(token, loader->artwork(url, poster, avatar, light, frame, last));
    });
}

void MediaProvider::clearArtwork() {
    QMetaObject::invokeMethod(loader, [this] { loader->sessionCover.reset(); });
}

void MediaProvider::stopExport() {
    QMetaObject::invokeMethod(loader, [this] {
        if (loader->nextExport) {
            loader->nextExport->cancel();
            loader->complete(loader->nextExport.release());
            return;
        }
        for (auto *job : loader->active.values()) {
            if (!job->request->exported) continue;
            job->request->cancel();
            loader->finish(job);
            return;
        }
    });
}

void MediaProvider::savePhoto(QString account, QString url, bool sharing, bool browser) {
    QMetaObject::invokeMethod(loader, [this, account, url, sharing, browser, session = sessionId] {
        if (account != loader->key || !Nostr::isId(account)) return;
        auto request = std::make_unique<Request>();
        request->key = account;
        request->source = url;
        request->sharing = sharing;
        request->browser = browser;
        request->generation = loader->disk.generation();
        request->size = QSize(256, 256);
        request->exported = [this, session](QString path, QUrl browserUrl) {
            QMetaObject::invokeMethod(this, [this, session, path, browserUrl] {
                if (sessionId == session) emit photoSaved(path, browserUrl);
            });
        };
        // Keep one explicit export pending independently of scrolling delegates.
        if (loader->promote(request.get())) {
            request.release();
            return;
        }
        loader->nextExport = std::move(request);
        loader->pump();
    });
}

QQuickImageResponse *MediaProvider::requestImageResponse(const QString &id, const QSize &size) {
    auto *request = new Request;
    request->key = id.section('/', 0, 0);
    request->source = QString::fromUtf8(QByteArray::fromBase64(id.section('/', 1, 1).toLatin1(), QByteArray::Base64UrlEncoding));
    request->cacheOnly = id.section('/', 2, 2) == "cached";
    request->grid = id.section('/', 2, 2) == "grid";
    request->avatar = id.section('/', 2, 2) == "avatar";
    request->placeholder = request->avatar && id.section('/', 3, 3) == "cached";
    request->size = size;
    QMetaObject::invokeMethod(loader, [this, request] {
        if (request->avatar && loader->cachedAvatar(request)) {
            request->finish();
            return;
        }
        request->generation = loader->disk.generation();
        if (request->grid && loader->cachedGrid(request)) return loader->complete(request);
        if (!request->cacheOnly && loader->promote(request)) return;
        // Qt owns live responses. Completing one early leaves a transparent
        // placeholder in its image cache even when the tile is still visible.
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
        const int delay = finished ? 0 : qMax(30, gif->delay);
        emit gifFrame(token, frame, delay);
    });
}

void MediaProvider::stopGif(quint64 token) {
    QMetaObject::invokeMethod(loader, [this, token] { loader->playing.remove(token); });
}
