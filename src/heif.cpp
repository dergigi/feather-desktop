// Register inside Feather so Qt Quick draft previews and the account image
// provider use the same decoder even without a system HEIF plugin.
#define QT_STATICPLUGIN
#include "heifupload.h"
#include <QFile>
#include <QImageIOPlugin>
#include <QImageWriter>
#include <QIODevice>
#include <QTransform>
#include <QVariant>
#include <avif/avif.h>
#include <memory>
#include <cstring>
#include <libheif/heif.h>

namespace {
bool isAvif(QIODevice *device) {
    if (!device || !device->isReadable()) return false;
    const auto header = device->peek(256);
    const avifROData data{reinterpret_cast<const uint8_t *>(header.constData()), size_t(header.size())};
    return avifPeekCompatibleFileType(&data);
}

bool isHeic(QIODevice *device) {
    if (!device || !device->isReadable()) return false;
    const auto header = device->peek(12);
    const auto brand = header.mid(8, 4);
    return header.mid(4, 4) == "ftyp" && (brand == "heic" || brand == "heix" || brand == "mif1");
}

class HeicHandler final : public QImageIOHandler {
    // libheif reference-counts its decoder plugins across concurrent readers.
    struct Library {
        const bool ready = heif_init(nullptr).code == heif_error_Ok;
        ~Library() { if (ready) heif_deinit(); }
    } library;
    mutable QByteArray bytes;
    mutable std::unique_ptr<heif_context, decltype(&heif_context_free)> context{nullptr, heif_context_free};
    mutable std::unique_ptr<heif_image_handle, decltype(&heif_image_handle_release)> handle{nullptr, heif_image_handle_release};
    mutable QSize dimensions;

    bool parse() const {
        if (context) return dimensions.isValid();
        constexpr int maxBytes = 50 * 1024 * 1024;
        if (!library.ready || !isHeic(device()) || device()->size() > maxBytes) return false;
        bytes = device()->read(maxBytes + 1);
        if (bytes.isEmpty() || bytes.size() > maxBytes) return false;
        context.reset(heif_context_alloc());
        if (!context) return false;
        heif_context_set_max_decoding_threads(context.get(), 2);
        auto *limits = heif_context_get_security_limits(context.get());
        limits->max_image_size_pixels = 24000000;
        limits->max_number_of_tiles = 1024;
        limits->max_memory_block_size = 128 * 1024 * 1024;
        limits->max_total_memory = 384 * 1024 * 1024;
        if (heif_context_read_from_memory_without_copy(context.get(), bytes.constData(), bytes.size(), nullptr).code
            != heif_error_Ok) return false;
        heif_image_handle *primary = nullptr;
        if (heif_context_get_primary_image_handle(context.get(), &primary).code != heif_error_Ok) return false;
        handle.reset(primary);
        const int w = heif_image_handle_get_width(primary), h = heif_image_handle_get_height(primary);
        if (w <= 0 || h <= 0 || w > 32768 || h > 32768 || qint64(w) * h > 24000000) return false;
        dimensions = QSize(w, h);
        return true;
    }

public:
    bool canRead() const override { return context ? dimensions.isValid() : isHeic(device()); }
    bool supportsOption(ImageOption option) const override { return option == Size; }
    QVariant option(ImageOption option) const override {
        return option == Size && parse() ? QVariant(dimensions) : QVariant();
    }
    int imageCount() const override { return parse() ? heif_context_get_number_of_top_level_images(context.get()) : 0; }

    bool read(QImage *result) override {
        if (!parse()) return false;
        const bool alpha = heif_image_handle_has_alpha_channel(handle.get());
        const auto chroma = alpha ? heif_chroma_interleaved_RGBA : heif_chroma_interleaved_RGB;
        heif_image *decoded = nullptr;
        if (heif_decode_image(handle.get(), &decoded, heif_colorspace_RGB, chroma, nullptr).code != heif_error_Ok)
            return false;
        std::unique_ptr<heif_image, decltype(&heif_image_release)> image(decoded, heif_image_release);
        // The decoded plane can differ from the container's declared dimensions.
        const auto plane = heif_channel_interleaved;
        if (heif_image_get_width(decoded, plane) != dimensions.width()
            || heif_image_get_height(decoded, plane) != dimensions.height()) return false;
        size_t stride = 0;
        const auto *pixels = heif_image_get_plane_readonly2(decoded, plane, &stride);
        const size_t row = size_t(dimensions.width()) * (alpha ? 4 : 3);
        if (!pixels || stride < row || !allocateImage(dimensions, alpha ? QImage::Format_RGBA8888
                                                                        : QImage::Format_RGB888, result)) return false;
        for (int y = 0; y < dimensions.height(); ++y)
            std::memcpy(result->scanLine(y), pixels + y * stride, row);
        return true;
    }
};

class AvifHandler final : public QImageIOHandler {
    mutable QByteArray bytes;
    mutable std::unique_ptr<avifDecoder, decltype(&avifDecoderDestroy)> decoder{nullptr, avifDecoderDestroy};
    mutable QRect crop;

    bool parse() const {
        if (decoder) return !crop.isEmpty();
        constexpr int maxBytes = 50 * 1024 * 1024;
        if (!isAvif(device()) || device()->size() > maxBytes) return false;
        bytes = device()->read(maxBytes + 1);
        if (bytes.isEmpty() || bytes.size() > maxBytes) return false;
        decoder.reset(avifDecoderCreate());
        if (!decoder) return false;
        decoder->imageSizeLimit = 24000000;
        decoder->imageDimensionLimit = 32768;
        decoder->ignoreExif = decoder->ignoreXMP = AVIF_TRUE;
        if (avifDecoderSetIOMemory(decoder.get(), reinterpret_cast<const uint8_t *>(bytes.constData()),
                                   bytes.size()) != AVIF_RESULT_OK
            || avifDecoderParse(decoder.get()) != AVIF_RESULT_OK) return false;
        const auto *image = decoder->image;
        avifCropRect rect{0, 0, image->width, image->height};
        if ((image->transformFlags & AVIF_TRANSFORM_CLAP)
            && !avifCropRectConvertCleanApertureBox(&rect, &image->clap, image->width, image->height,
                                                    image->yuvFormat, &decoder->diag)) return false;
        crop = QRect(rect.x, rect.y, rect.width, rect.height);
        return !crop.isEmpty();
    }

public:
    bool canRead() const override { return decoder ? !crop.isEmpty() : isAvif(device()); }
    bool supportsOption(ImageOption option) const override { return option == Size; }
    QVariant option(ImageOption option) const override {
        if (option != Size || !parse()) return {};
        const auto *image = decoder->image;
        return (image->transformFlags & AVIF_TRANSFORM_IROT) && (image->irot.angle % 2)
            ? crop.size().transposed() : crop.size();
    }

    bool hasAlpha() const { return decoder->alphaPresent; }
    int imageCount() const override { return parse() ? decoder->imageCount : 0; }

    bool read(QImage *result) override {
        if (!parse() || avifDecoderNextImage(decoder.get()) != AVIF_RESULT_OK) return false;
        const auto *image = decoder->image;
        QImage frame;
        if (!allocateImage(QSize(image->width, image->height), QImage::Format_RGBA8888, &frame)) return false;
        avifRGBImage rgb;
        avifRGBImageSetDefaults(&rgb, image);
        rgb.depth = 8;
        rgb.format = AVIF_RGB_FORMAT_RGBA;
        rgb.pixels = frame.bits();
        rgb.rowBytes = frame.bytesPerLine();
        if (avifImageYUVToRGB(image, &rgb) != AVIF_RESULT_OK) return false;
        if (crop != frame.rect()) frame = frame.copy(crop);
        if (image->transformFlags & AVIF_TRANSFORM_IROT)
            frame = frame.transformed(QTransform().rotate(-90 * image->irot.angle));
        if (image->transformFlags & AVIF_TRANSFORM_IMIR)
            frame = frame.transformed(QTransform::fromScale(image->imir.axis ? -1 : 1, image->imir.axis ? 1 : -1));
        *result = std::move(frame);
        return !result->isNull();
    }
};
}

// Only decode the private staged copy. The bridge applies its normal photo
// compression and size limits to the oriented pixels, never the source metadata.
bool decodeHeifUpload(const QString &input, const QString &output) {
    QFile source(input), destination(output);
    if (!source.open(QIODevice::ReadOnly)) return false;
    QImage frame;
    if (isAvif(&source)) {
        AvifHandler handler;
        handler.setDevice(&source);
        if (handler.imageCount() != 1 || !handler.read(&frame)) return false;
        if (!handler.hasAlpha()) frame = frame.convertToFormat(QImage::Format_RGB888);
    } else {
        HeicHandler handler;
        handler.setDevice(&source);
        if (handler.imageCount() != 1 || !handler.read(&frame)) return false;
    }
    if (!destination.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return false;
    QImageWriter writer(&destination, "png");
    writer.setCompression(10);
    return writer.write(frame) && destination.flush();
}

class FeatherHeifPlugin final : public QImageIOPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QImageIOHandlerFactoryInterface_iid FILE "heif.json")
public:
    Capabilities capabilities(QIODevice *device, const QByteArray &format) const override {
        if (format == "avif" || format == "heic" || format == "heif"
            || (format.isEmpty() && (isAvif(device) || isHeic(device)))) return CanRead;
        return {};
    }
    QImageIOHandler *create(QIODevice *device, const QByteArray &format) const override {
        const bool avif = isAvif(device) || (!device && format == "avif");
        QImageIOHandler *handler;
        if (avif) handler = new AvifHandler;
        else handler = new HeicHandler;
        handler->setDevice(device);
        handler->setFormat(avif ? "avif" : "heic");
        return handler;
    }
};

#include "heif.moc"
Q_IMPORT_PLUGIN(FeatherHeifPlugin)
