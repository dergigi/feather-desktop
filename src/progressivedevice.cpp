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
#elif defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#endif

std::shared_ptr<ProgressiveFile> ProgressiveFile::create(QTemporaryFile &file, qint64 total) {
    if (total < -1 || total == 0 || !file.isReadable() || file.handle() < 0) return {};
#ifdef Q_OS_UNIX
    const int fd = ::fcntl(file.handle(), F_DUPFD_CLOEXEC, 0);
    if (fd < 0) return {};
    return std::shared_ptr<ProgressiveFile>(new ProgressiveFile(fd, total));
#elif defined(Q_OS_WIN)
    // Keep an independent read handle, including while the writer moves
    // the completed file into the cache. Never reopen by temporary path.
    const auto writer = reinterpret_cast<HANDLE>(_get_osfhandle(file.handle()));
    if (writer == INVALID_HANDLE_VALUE) return {};
    const auto reader = ReOpenFile(writer, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0);
    if (reader == INVALID_HANDLE_VALUE) return {};
    return std::shared_ptr<ProgressiveFile>(new ProgressiveFile(reinterpret_cast<qintptr>(reader), total));
#else
    return {};
#endif
}

std::shared_ptr<ProgressiveFile> ProgressiveFile::live() {
    return std::shared_ptr<ProgressiveFile>(new ProgressiveFile(-1, -1));
}

ProgressiveFile::~ProgressiveFile() {
#ifdef Q_OS_UNIX
    if (descriptor >= 0) ::close(descriptor);
#elif defined(Q_OS_WIN)
    if (descriptor >= 0) CloseHandle(reinterpret_cast<HANDLE>(descriptor));
#endif
}

void ProgressiveFile::publish(qint64 bytes) {
    QMutexLocker lock(&mutex);
    if (cancelled || finished || descriptor < 0 || bytes <= available) return;
    if (length >= 0 && bytes > length) cancelled = true;
    else diskBytes = available = bytes;
    changed.wakeAll();
}

void ProgressiveFile::requestRanges(bool onDemand, std::function<void(qint64)> request) {
    QMutexLocker lock(&mutex);
    if (cancelled || finished || length <= 0) return;
    rangeOnly = onDemand;
    requestRange = std::move(request);
}

void ProgressiveFile::supplyRange(qint64 start, QByteArray bytes) {
    QMutexLocker lock(&mutex);
    if (!requesting || cancelled || finished) return;
    requesting = false;
    if (bytes.isEmpty() || bytes.size() > 1024 * 1024 || start < 0 || start > length - bytes.size()) {
        // An unsupported or inconsistent response disables the shortcut.
        // Leave the original transfer and any confirmed bytes intact.
        requestRange = {};
    } else if (start + bytes.size() > available) {
        if (ranges.size() == 4) ranges.removeFirst();
        ranges.append({start, std::move(bytes), true});
    }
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

void ProgressiveFile::appendTail(const QByteArray &bytes) {
    QMutexLocker lock(&mutex);
    if (cancelled || finished || bytes.isEmpty()) return;
    segments.append({available, bytes, true});
    available += bytes.size();
    changed.wakeAll();
}

bool ProgressiveFile::needsTail(int readers) {
    QMutexLocker lock(&mutex);
    // A delegate may still be creating its decoder. Unlike live playback,
    // a recording must never skip unread bytes to catch up with the writer.
    if (!readers || cursors.size() < readers || cancelled || finished) return false;
    auto first = available;
    for (auto cursor : std::as_const(cursors)) first = qMin(first, cursor);
    while (!segments.isEmpty() && segments.first().start + segments.first().bytes.size() <= first)
        segments.removeFirst();
    return available - first < 8 * 1024 * 1024;
}

void ProgressiveFile::finish() {
    QMutexLocker lock(&mutex);
    finished = true;
    requestRange = {};
    ranges.clear();
    changed.wakeAll();
}

void ProgressiveFile::cancel() {
    QMutexLocker lock(&mutex);
    cancelled = true;
    requestRange = {};
    ranges.clear();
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
    } else if (file->length < 0) {
        QMutexLocker lock(&file->mutex);
        file->cursors.insert(this, 0);
    }
    open(ReadOnly | Unbuffered);
}

bool ProgressiveDevice::isSequential() const {
    return file && file->length < 0;
}

qint64 ProgressiveDevice::unread() const {
    if (file->descriptor >= 0) return file->available - cursor;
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

ProgressiveDevice::~ProgressiveDevice() { cancel(); }

void ProgressiveDevice::cancel() {
    if (!file) return;
    QMutexLocker lock(&file->mutex);
    cancelled = true;
    file->cursors.remove(this);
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
        if (!sequential) {
            for (const auto &range : std::as_const(file->ranges)) {
                const auto from = offset - range.start;
                if (from < 0 || from >= range.bytes.size()) continue;
                const auto count = qMin(maxSize, range.bytes.size() - from);
                std::memcpy(data, range.bytes.constData() + from, size_t(count));
                return count;
            }
        }
        if (QThread::isMainThread()) return 0;
        if (file->requestRange && !file->requesting
            && (file->rangeOnly || offset - file->available >= 128 * 1024)) {
            file->requesting = true;
            // Only post work here. Cancellation takes this same lock before
            // destroying the transfer that receives the queued request.
            file->requestRange(offset);
        }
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
    if (sequential && offset >= file->diskBytes) {
        for (const auto &part : std::as_const(file->segments)) {
            const auto from = offset - part.start;
            if (from < 0 || from >= part.bytes.size()) continue;
            const auto count = qMin(maxSize, part.bytes.size() - from);
            const auto chunk = part.bytes;
            cursor += count;
            file->cursors[this] = cursor;
            lock.unlock();
            std::memcpy(data, chunk.constData() + from, size_t(count));
            return count;
        }
        return -1;
    }
    const auto count = qMin(maxSize, file->diskBytes - offset);
    lock.unlock();

    // Use positioned reads so multiple visible players can share the download.
    qint64 result = -1;
#ifdef Q_OS_UNIX
    do {
        result = ::pread(file->descriptor, data, size_t(count), off_t(offset));
    } while (result == -1 && errno == EINTR);
#elif defined(Q_OS_WIN)
    // A synchronous handle accepts an explicit offset and completes the
    // read before returning. The writer has a separate file position.
    OVERLAPPED position{};
    position.Offset = DWORD(offset);
    position.OffsetHigh = DWORD(offset >> 32);
    DWORD received = 0;
    if (ReadFile(reinterpret_cast<HANDLE>(file->descriptor), data,
                 DWORD(qMin<qint64>(count, MAXDWORD)), &received, &position))
        result = received;
#endif
    if (sequential && result > 0) {
        lock.relock();
        cursor += result;
        if (!cancelled) file->cursors[this] = cursor;
    }
    return result > 0 ? result : -1;
}
