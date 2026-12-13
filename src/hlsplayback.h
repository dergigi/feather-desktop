#pragma once

#include "hls.h"
#include <QDeadlineTimer>
#include <climits>

// Worker-local cursor. A playlist is control data only. The decoder sees
// complete media segments, never a manifest or its network locations.
namespace Hls {
class Playback {
public:
    ~Playback();
    Playback() = default;
    Q_DISABLE_COPY_MOVE(Playback)
    QString load(const QByteArray &manifest, const QUrl &base);
    QString validate(QByteArray &data) const;
    bool needsKey() const { return !readingList() && !part().encryption.key.isEmpty() && key.isEmpty(); }
    bool receiveKey(QByteArray &bytes);
    void clearKey();
    bool readingList() const { return queue.isEmpty(); }
    const Part &part() const { return queue.first(); }
    qint64 limit() const;
    void consumed();
    bool live = false, ended = false;
    QUrl playlist, audio;
    Soundtracks tracks;
    bool soundtrack = false, captions = false;
    qint64 edgeMs() const;
    QList<int> segmentStarts() const {
        QList<int> starts;
        qint64 time = 0;
        for (const auto &part : recording) {
            if (part.init) continue;
            if (time > INT_MAX) return {};
            starts.append(int(time));
            time += part.durationMs;
        }
        return starts;
    }
    bool startAt(const Playback &source, qint64 position, bool nextBoundary = false);
    void seekCaptions(qint64 position);
    qint64 elapsedMs = 0;
    bool done() const { return readingList() && ended; }
    QDeadlineTimer refresh;
    bool needsManifest() const { return !started; }
    int total = 0;
    int remaining() const { return queue.size(); }
private:
    QByteArray key;
    QList<Part> queue, recording;
    Part init;
    qint64 last = -1;
    int depth = 0, unchanged = 0;
    bool started = false;
};
}
