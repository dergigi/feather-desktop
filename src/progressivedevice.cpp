#include "progressivedevice.h"

#include <QDeadlineTimer>
#include <QTemporaryFile>
#include <QThread>
#include <cstring>
#include <utility>
#ifdef Q_OS_UNIX
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

std::shared_ptr<ProgressiveFile> ProgressiveFile::create(QTemporaryFile &file, qint64 total) {
#ifdef Q_OS_UNIX
    if (total < -1 || total == 0 || !file.isReadable() || file.handle() < 0) return {};
    const int fd = ::fcntl(file.handle(), F_DUPFD_CLOEXEC, 0);
    if (fd < 0) return {};
    return std::shared_ptr<ProgressiveFile>(new ProgressiveFile(fd, total));
#else
    Q_UNUSED(file)
    Q_UNUSED(total)
    return {};
#endif
}

std::shared_ptr<ProgressiveFile> ProgressiveFile::live() {
    return std::shared_ptr<ProgressiveFile>(new ProgressiveFile(-1, -1));
}

ProgressiveFile::~ProgressiveFile() {
#ifdef Q_OS_UNIX
    if (descriptor >= 0) ::close(descriptor);
#endif
}

void ProgressiveFile::publish(qint64 bytes) {
    QMutexLocker lock(&mutex);
    if (cancelled || finished || descriptor < 0 || bytes <= available) return;
    if (length >= 0 && bytes > length) cancelled = true;
    else available = bytes;
    changed.wakeAll();
}

void ProgressiveFile::setInit(const QByteArray &data) {
    QMutexLocker lock(&mutex);
    if (descriptor >= 0 || cancelled || finished) return;
    if (data.size() > 2 * 1024 * 1024 || (available && init != data)) {
        cancelled = true;
        changed.wakeAll();
    } else init = data;
}

void ProgressiveFile::append(const QByteArray &segment, bool joinable) {
    constexpr qint64 budget = 32 * 1024 * 1024;
    QMutexLocker lock(&mutex);
    if (descriptor >= 0 || cancelled || finished || segment.isEmpty()) return;
    if (segment.size() > budget) {
        cancelled = true;
    } else {
        segments.append(Segment{available, segment, joinable});
        available += segment.size();
        while (segments.size() > 64 || available - segments.first().start > budget)
            segments.removeFirst();
    }
    changed.wakeAll();
}

void ProgressiveFile::finish() {
    QMutexLocker lock(&mutex);
    finished = true;
    changed.wakeAll();
}

void ProgressiveFile::cancel() {
    QMutexLocker lock(&mutex);
    cancelled = true;
    changed.wakeAll();
}

ProgressiveDevice::ProgressiveDevice(std::shared_ptr<ProgressiveFile> source, QObject *parent)
    : QIODevice(parent), file(std::move(source)) {
    if (!file) return;
    if (file->descriptor < 0) {
        QMutexLocker lock(&file->mutex);
        pending = file->init;
        // Pipe reads can split one live segment across several chunks.
        // Start at a decodable boundary, even if a newer chunk is available.
        for (auto it = file->segments.crbegin(); it != file->segments.crend(); ++it) {
            cursor = it->start;
            if (it->joinable) break;
        }
    }
    open(ReadOnly | Unbuffered);
}

bool ProgressiveDevice::isSequential() const {
    return file && file->length < 0;
}

qint64 ProgressiveDevice::unread() const {
    const auto first = file->segments.isEmpty() ? cursor : qMax(cursor, file->segments.first().start);
    return pending.size() - consumed + (file->available - first);
}

bool ProgressiveDevice::atEnd() const {
    if (!isSequential()) return QIODevice::atEnd();
    const auto buffered = QIODevice::bytesAvailable();
    QMutexLocker lock(&file->mutex);
    return cancelled || file->cancelled || (file->finished && unread() == 0 && buffered == 0);
}

qint64 ProgressiveDevice::bytesAvailable() const {
    const auto buffered = QIODevice::bytesAvailable();
    if (!isSequential()) return buffered;
    QMutexLocker lock(&file->mutex);
    return cancelled || file->cancelled ? 0 : buffered + unread();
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
    return !isSequential() && offset >= 0 && offset <= size() && QIODevice::seek(offset);
}

qint64 ProgressiveDevice::readData(char *data, qint64 maxSize) {
    if (!file || maxSize <= 0) return 0;
    const bool sequential = isSequential();
    const QDeadlineTimer deadline(sequential ? 60000 : 20000);
    QMutexLocker lock(&file->mutex);
    const auto offset = sequential ? cursor : pos();
    if (!sequential && offset >= file->length) return 0;
    while (!cancelled && !file->cancelled && pending.isEmpty() && offset >= file->available) {
        if (file->finished) return 0;
        if (QThread::isMainThread()) return 0;
        if (!file->changed.wait(&file->mutex, deadline)) return -1;
    }
    if (cancelled || file->cancelled) return -1;
    if (file->descriptor < 0) {
        if (pending.isEmpty()) {
            // Resume at the next retained boundary if a long pause outlived
            // the ring. Never splice in the middle of an MPEG-TS or MP4 unit.
            for (const auto &part : std::as_const(file->segments)) {
                if (part.start < cursor) continue;
                pending = part.bytes;
                cursor = part.start + part.bytes.size();
                break;
            }
        }
        if (pending.isEmpty()) return -1;
        const auto chunk = pending;
        const auto start = consumed;
        const auto count = qMin(maxSize, qint64(chunk.size() - start));
        consumed += count;
        if (consumed == pending.size()) {
            pending.clear();
            consumed = 0;
        }
        lock.unlock();
        std::memcpy(data, chunk.constData() + start, size_t(count));
        return count;
    }
#ifdef Q_OS_UNIX
    const auto count = qMin(maxSize, file->available - offset);
    lock.unlock();

    // A duplicated fd shares the writer's file offset. Only positioned reads
    // are safe, including when two visible players share this download.
    ssize_t result;
    do {
        result = ::pread(file->descriptor, data, size_t(count), off_t(offset));
    } while (result == -1 && errno == EINTR);
    if (sequential && result > 0) {
        lock.relock();
        cursor += result;
    }
    return result > 0 ? result : -1;
#else
    Q_UNUSED(data)
    Q_UNUSED(maxSize)
    return -1;
#endif
}
