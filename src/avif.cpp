// Register inside Feather so Qt Quick draft previews and the account image
// provider use the same decoder even without a system AVIF plugin.
#define QT_STATICPLUGIN
#include "avifupload.h"
#include <QFile>
#include <QImageIOPlugin>
#include <QImageWriter>
#include <QIODevice>
#include <QTransform>
#include <QVariant>
#include <avif/avif.h>
#include <memory>

namespace {
bool isAvif(QIODevice *device) {
    if (!device || !device->isReadable()) return false;
    const auto header = device->peek(256);
    const avifROData data{reinterpret_cast<const uint8_t *>(header.constData()), size_t(header.size())};
    return avifPeekCompatibleFileType(&data);
}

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
    bool singleFrame() const { return parse() && decoder->imageCount == 1; }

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
bool decodeAvifUpload(const QString &input, const QString &output) {
    QFile source(input), destination(output);
    if (!source.open(QIODevice::ReadOnly)) return false;
    AvifHandler handler;
    handler.setDevice(&source);
    QImage frame;
    if (!handler.singleFrame() || !handler.read(&frame)) return false;
    if (!handler.hasAlpha()) frame = frame.convertToFormat(QImage::Format_RGB888);
    if (!destination.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return false;
    QImageWriter writer(&destination, "png");
    writer.setCompression(10);
    return writer.write(frame) && destination.flush();
}

class FeatherAvifPlugin final : public QImageIOPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QImageIOHandlerFactoryInterface_iid FILE "avif.json")
public:
    Capabilities capabilities(QIODevice *device, const QByteArray &format) const override {
        if (format == "avif" || (format.isEmpty() && isAvif(device))) return CanRead;
        return {};
    }
    QImageIOHandler *create(QIODevice *device, const QByteArray &) const override {
        auto *handler = new AvifHandler;
        handler->setDevice(device);
        handler->setFormat("avif");
        return handler;
    }
};

#include "avif.moc"
Q_IMPORT_PLUGIN(FeatherAvifPlugin)
