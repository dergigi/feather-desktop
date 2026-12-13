#pragma once

#include <QIODevice>
#include <QMutex>
#include <QWaitCondition>
#include <memory>

class QTemporaryFile;

// The downloader owns the writer. Each decoder leases a read cursor on the
// same inode, even while the worker renames the completed file into the cache.
class ProgressiveFile final {
public:
    static std::shared_ptr<ProgressiveFile> create(QTemporaryFile &file, qint64 total);
    ~ProgressiveFile();

    // Publish the cumulative length only after flushing the writer.
    void publish(qint64 bytes);
    void cancel();

private:
    friend class ProgressiveDevice;
    ProgressiveFile(int fd, qint64 total) : descriptor(fd), length(total) {}
    const int descriptor;
    const qint64 length;
    QMutex mutex;
    QWaitCondition changed;
    qint64 available = 0;
    bool cancelled = false;
};

// One device per player. Cancel the lease before stopping its player so a
// decoder waiting for a distant seek can leave immediately.
class ProgressiveDevice final : public QIODevice {
public:
    ProgressiveDevice(std::shared_ptr<ProgressiveFile> file, QObject *parent);
    void cancel();
    qint64 size() const override;
    bool seek(qint64 offset) override;

protected:
    qint64 readData(char *data, qint64 maxSize) override;
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    const std::shared_ptr<ProgressiveFile> file;
    bool cancelled = false; // protected by file->mutex
};
