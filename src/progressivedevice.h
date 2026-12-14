#pragma once

#include <QIODevice>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QWaitCondition>
#include <memory>
#include <functional>

class QTemporaryFile;
class ProgressiveDevice;

// Each decoder leases an independent cursor. A file stays readable while
// the worker renames it into the cache. Live segments stay in memory only.
class ProgressiveFile final {
public:
    // Pass -1 for a segmented file whose final length isn't known yet.
    static std::shared_ptr<ProgressiveFile> create(QTemporaryFile &file, qint64 total);
    static std::shared_ptr<ProgressiveFile> live();
    ~ProgressiveFile();

    // Publish the cumulative length only after flushing the writer.
    void publish(qint64 bytes);
    // A decoder may need a distant keyframe or the MP4 index at EOF.
    // Ask the network worker for one bounded range at a time.
    void requestRanges(bool onDemand, std::function<void(qint64)> request);
    void supplyRange(qint64 start, QByteArray bytes);
    void setInit(const QByteArray &data);
    void append(const QByteArray &segment, bool joinable = true);
    // Continue an oversized recording past its immutable disk prefix.
    void appendTail(const QByteArray &bytes);
    bool needsTail(int readers);
    void finish();
    void cancel();

private:
    friend class ProgressiveDevice;
    ProgressiveFile(qintptr fd, qint64 total) : descriptor(fd), length(total) {}
    const qintptr descriptor;
    const qint64 length;
    QMutex mutex;
    QWaitCondition changed;
    struct Segment { qint64 start; QByteArray bytes; bool joinable; };
    QList<Segment> segments;
    std::function<void(qint64)> requestRange;
    QList<Segment> ranges;
    bool requesting = false, rangeOnly = false;
    QByteArray init;
    QHash<const ProgressiveDevice *, qint64> cursors;
    qint64 diskBytes = 0;
    qint64 available = 0;
    bool finished = false;
    bool cancelled = false;
};

// One device per player. Cancel the lease before stopping its player so a
// decoder waiting for a distant seek can leave immediately.
class ProgressiveDevice final : public QIODevice {
public:
    ProgressiveDevice(std::shared_ptr<ProgressiveFile> file, QObject *parent);
    ~ProgressiveDevice() override;
    void cancel();
    bool isSequential() const override;
    bool atEnd() const override;
    qint64 bytesAvailable() const override;
    qint64 size() const override;
    bool seek(qint64 offset) override;

protected:
    qint64 readData(char *data, qint64 maxSize) override;
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    const std::shared_ptr<ProgressiveFile> file;
    // Sequential cursors, guarded by file->mutex. Keep one partial segment
    // per reader so eviction during a pause can't truncate a packet.
    qint64 unread() const;
    qint64 cursor = 0;
    QByteArray pending;
    qsizetype consumed = 0;
    bool cancelled = false; // protected by file->mutex
};
