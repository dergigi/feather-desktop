#include "avatarthumbnail.h"
#include "mediastorage.h"
#include <QBuffer>
#include <QDateTime>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>

namespace AvatarThumbnail {
int week() {
    return int(QDateTime::currentSecsSinceEpoch() / (7 * 86400));
}

void prepare(QImageReader &reader, const QSize &pixels) {
    // Crop before resizing. Fitting an entire panorama into a 256px box
    // would leave very few pixels in the portrait at its center.
    const int side = qMin(pixels.width(), pixels.height());
    reader.setClipRect(QRect((pixels.width() - side) / 2, (pixels.height() - side) / 2, side, side));
    reader.setScaledSize(QSize(edge, edge));
}

QImage circle(const QImage &square) {
    if (square.isNull()) return {};
    QImage result(edge, edge, QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QBrush(square));
    painter.drawEllipse(QRectF(0, 0, edge, edge));
    return result;
}

// One stable entry per URL can serve last week's picture offline. Its
// refresh date must be independent of the modification time used by the LRU.
QImage load(MediaDisk &disk, const QString &path, bool allowPrevious) {
    QFile file(path);
    if (path.isEmpty() || QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly)
        || file.size() > 512 * 1024) return {};
    bool ok = false;
    const auto created = file.readLine(16).trimmed().toInt(&ok);
    if (!ok || (!allowPrevious && created != week())) return {};
    QBuffer bytes;
    bytes.setData(file.read(512 * 1024));
    bytes.open(QIODevice::ReadOnly);
    QImageReader reader(&bytes);
    if ((reader.format() != "webp" && reader.format() != "png") || reader.size() != QSize(edge, edge)) return {};
    const auto image = reader.read();
    if (!image.isNull()) disk.touch(file);
    return image;
}

QByteArray encode(const QImage &square, int refreshed) {
    if (square.size() != QSize(edge, edge)) return {};
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    if (!square.save(&buffer, "WEBP", 85)) {
        buffer.buffer().clear();
        buffer.seek(0);
        if (!square.save(&buffer, "PNG")) return {};
    }
    return QByteArray::number(refreshed) + '\n' + buffer.data();
}
}
