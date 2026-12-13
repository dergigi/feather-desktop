#include "progressivedevice.h"

#include <QDeadlineTimer>
#include <QTemporaryFile>
#include <QThread>
#include <utility>
#ifdef Q_OS_UNIX
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

std::shared_ptr<ProgressiveFile> ProgressiveFile::create(QTemporaryFile &file, qint64 total) {
#ifdef Q_OS_UNIX
    if (total <= 0 || !file.isReadable() || file.handle() < 0) return {};
    const int fd = ::fcntl(file.handle(), F_DUPFD_CLOEXEC, 0);
    if (fd < 0) return {};
    return std::shared_ptr<ProgressiveFile>(new ProgressiveFile(fd, total));
#else
    Q_UNUSED(file)
    Q_UNUSED(total)
    return {};
#endif
}

ProgressiveFile::~ProgressiveFile() {
#ifdef Q_OS_UNIX
    ::close(descriptor);
#endif
}

void ProgressiveFile::publish(qint64 bytes) {
    QMutexLocker lock(&mutex);
    if (cancelled || bytes <= available) return;
    if (bytes > length) cancelled = true;
    else available = bytes;
    changed.wakeAll();
}

void ProgressiveFile::cancel() {
    QMutexLocker lock(&mutex);
    cancelled = true;
    changed.wakeAll();
}

ProgressiveDevice::ProgressiveDevice(std::shared_ptr<ProgressiveFile> source, QObject *parent)
    : QIODevice(parent), file(std::move(source)) {
    if (file) open(ReadOnly | Unbuffered);
}

void ProgressiveDevice::cancel() {
    if (!file) return;
    QMutexLocker lock(&file->mutex);
    cancelled = true;
    file->changed.wakeAll();
}

qint64 ProgressiveDevice::size() const {
    return file ? file->length : 0;
}

bool ProgressiveDevice::seek(qint64 offset) {
    return offset >= 0 && offset <= size() && QIODevice::seek(offset);
}

qint64 ProgressiveDevice::readData(char *data, qint64 maxSize) {
#ifdef Q_OS_UNIX
    const auto offset = pos();
    if (maxSize <= 0 || offset >= size()) return 0;
    const QDeadlineTimer deadline(20000);
    QMutexLocker lock(&file->mutex);
    while (!cancelled && !file->cancelled && offset >= file->available) {
        if (QThread::isMainThread()) return 0;
        if (!file->changed.wait(&file->mutex, deadline)) return -1;
    }
    if (cancelled || file->cancelled) return -1;
    const auto count = qMin(maxSize, file->available - offset);
    lock.unlock();

    // A duplicated fd shares the writer's file offset. Only positioned reads
    // are safe, including when two visible players share this download.
    ssize_t result;
    do {
        result = ::pread(file->descriptor, data, size_t(count), off_t(offset));
    } while (result == -1 && errno == EINTR);
    return result > 0 ? result : -1;
#else
    Q_UNUSED(data)
    Q_UNUSED(maxSize)
    return -1;
#endif
}
