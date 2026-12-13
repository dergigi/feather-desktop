#pragma once

#include "hls.h"

// Worker-local cursor. A playlist is control data only. The decoder sees
// complete media segments, never a manifest or its network locations.
namespace Hls {
class Playback {
public:
    QString load(const QByteArray &manifest, const QUrl &base);
    QString validate(QByteArray &data) const;
    bool readingList() const { return queue.isEmpty(); }
    const Part &part() const { return queue.first(); }
    qint64 limit() const;
    void consumed();
    bool live = false, ended = false;
    QUrl playlist, audio;
    bool soundtrack = false;
    qint64 elapsedMs = 0;
    bool done() const { return readingList() && ended; }
    int delayMs = 0;
    int total = 0;
    int remaining() const { return queue.size(); }
private:
    QList<Part> queue;
    Part init;
    qint64 last = -1;
    int depth = 0, unchanged = 0;
    bool started = false;
};
}
