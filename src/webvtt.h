#pragma once

#include <QList>
#include <QString>

namespace Hls {
// Times are in the player's timeline, starting at its first video frame.
class WebVtt {
public:
    static qint64 firstPts(QByteArrayView data);
    qint64 origin = -1;
    bool append(const QByteArray &data, bool init, qint64 start, qint64 duration);
    QString at(qint64 position) const;
    void clear() { cues.clear(); }
    void trim(qint64 before);
private:
    struct Cue { qint64 start, end; QString text; };
    QList<Cue> cues;
    QString header;
};
}
