#pragma once

#include <QImage>

class MediaDisk;
class QImageReader;

namespace AvatarThumbnail {
constexpr int edge = 256;
int week();
void prepare(QImageReader &reader, const QSize &pixels);
QImage circle(const QImage &square);
QImage load(MediaDisk &disk, const QString &path, bool allowPrevious);
QByteArray encode(const QImage &square, int refreshed);
}
