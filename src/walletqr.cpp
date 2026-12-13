// Adapted from Feather's WalletQrScanner (MIT, Gigi).
#include "walletqr.h"
#include "accountbridge.h"

#include <QFile>
#include <QImageReader>
#include <QVideoSink>
#include <QVideoFrame>
#include <ZXing/ReadBarcode.h>

namespace {
QImage readImage(const QString &path) {
    QFile file(path);
    if (!QFileInfo(file).isFile() || !file.open(QIODevice::ReadOnly) || file.size() > 16 * 1024 * 1024) return {};
    QImageReader reader(&file);
    reader.setDecideFormatFromContent(true);
    const auto type = reader.format();
    if (type != "png" && type != "jpeg" && type != "webp") return {};
    const auto size = reader.size();
    if (size.isEmpty() || size.width() > 8192 || size.height() > 8192
        || qint64(size.width()) * size.height() > 16000000) return {};
    return reader.read();
}

QString scan(QImage image) {
    if (image.width() > 2560 || image.height() > 2560)
        image = image.scaled(2560, 2560, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    image = image.convertToFormat(QImage::Format_Grayscale8);
    if (image.isNull()) return {};
    const ZXing::ImageView view(image.constBits(), image.width(), image.height(),
                                ZXing::ImageFormat::Lum, int(image.bytesPerLine()));
    const auto options = ZXing::ReaderOptions().setFormats(ZXing::BarcodeFormat::QRCode).setMaxNumberOfSymbols(2);
    const auto codes = ZXing::ReadBarcodes(view, options);
    if (codes.empty()) return {};
    if (codes.size() != 1 || !codes.front().isValid()) return QStringLiteral("invalid");
    return QString::fromStdString(codes.front().text(ZXing::TextMode::Plain)).trimmed();
}
}

WalletQr::WalletQr(AccountBridge *bridge) : helper(bridge) {
    worker.setMaxThreadCount(1);
    deadline.setSingleShot(true);
    connect(&deadline, &QTimer::timeout, this, [this] { reject(tr("Could not check the wallet QR code.")); });
    connect(helper, &AccountBridge::walletChecked, this, [this](int ticket, bool valid) {
        if (ticket != generation || pending.isEmpty()) return;
        if (!valid) return reject(tr("This QR code isn’t a valid Nostr Wallet Connect link."));
        const auto link = pending;
        cancel();
        emit scanned(link);
    });
}

WalletQr::~WalletQr() {
    cancel();
    worker.waitForDone();
}

void WalletQr::cancel() {
    ++generation;
    worker.clear();
    deadline.stop();
    pending.clear();
    busy = false;
}

void WalletQr::reject(const QString &reason) {
    cancel();
    emit failed(reason);
}

void WalletQr::image(const QUrl &file) {
    cancel();
    if (!file.isLocalFile() || !file.host().isEmpty() || file.toLocalFile().isEmpty())
        return reject(tr("Choose a local QR image."));
    decode(file.toLocalFile(), {});
}

void WalletQr::sample(QObject *sink) {
    if (busy) return;
    auto *video = qobject_cast<QVideoSink *>(sink);
    if (!video) return;
    const auto frame = video->videoFrame();
    if (frame.isValid()) decode({}, frame);
}

void WalletQr::decode(const QString &file, const QVideoFrame &frame) {
    // At most one frame in flight. Late frames and helper replies cannot fill
    // the field after a camera switch, focus loss or a change of account.
    busy = true;
    const int ticket = ++generation;
    worker.start([this, ticket, file, frame] {
        QString result;
        try {
            result = scan(file.isEmpty() ? frame.toImage() : readImage(file));
        } catch (const std::exception &) {
            // Decoder errors can contain input data. Keep them out of the log.
        }
        QMetaObject::invokeMethod(this, [this, ticket, result, camera = file.isEmpty()] {
            if (ticket != generation) return;
            if (result.isEmpty()) {
                busy = false;
                if (!camera) reject(tr("Couldn’t read a QR code. Choose a clear PNG, JPEG or WebP image."));
                return;
            }
            if (!result.startsWith("nostr+walletconnect://", Qt::CaseInsensitive)
                && !result.startsWith("nostrwalletconnect://", Qt::CaseInsensitive))
                return reject(tr("This QR code isn’t a valid Nostr Wallet Connect link."));
            pending = result;
            deadline.start(5000);
            helper->send({{"action", "validateWalletQr"}, {"ticket", ticket}, {"value", pending}});
        }, Qt::QueuedConnection);
    });
}
