#include "hlsmux.h"
#include "runtimepaths.h"
#include "streamformat.h"
#ifdef Q_OS_UNIX
#include <sys/socket.h>
#include <fcntl.h>
#include <unistd.h>
#elif defined(Q_OS_WIN)
#include <QUuid>
#endif

namespace Hls {
static constexpr qsizetype maxPending = 40 * 1024 * 1024;

Mux::Mux(bool streaming, int trim) : live(streaming), skipAudioMs(trim) {
    watchdog.setSingleShot(true);
    watchdog.setInterval(90000);
    connect(&watchdog, &QTimer::timeout, this, [this] { emit finished(false); });
    connect(&process, &QProcess::readyReadStandardOutput, this, [this] { drain(false); });
    connect(&process, &QProcess::errorOccurred, this, [this] { if (!stopped) emit finished(false); });
    connect(&process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (stopped) return;
        watchdog.stop();
        drain(true);
        if (!stopped) emit finished(code == 0 && status == QProcess::NormalExit && produced
                                    && closed[0] && closed[1] && buffer.isEmpty());
    });
}

Mux::~Mux() {
    stop();
    // Reap the terminated child on the media worker before QProcess dies.
    if (process.state() != QProcess::NotRunning) process.waitForFinished(1000);
}

void Mux::throttle(bool paused) {
    if (throttled == paused || stopped) return;
    throttled = paused;
    if (paused) watchdog.stop();
    else watchdog.start();
}

void Mux::stop() {
    stopped = true;
    watchdog.stop();
#ifdef Q_OS_WIN
    audioPipe.close();
#endif
    if (sound) sound->abort();
    if (process.state() != QProcess::NotRunning) process.kill();
}

bool Mux::start() {
    QString audioSource;
    QString audioProtocol = "pipe";
#ifdef Q_OS_UNIX
    int pair[2];
#ifdef SOCK_CLOEXEC
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) != 0) return false;
#else
    // Darwin accepts only the socket type here. Keep both ends out of
    // other children, just as on systems with atomic SOCK_CLOEXEC.
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, pair) != 0) return false;
    if (::fcntl(pair[0], F_SETFD, FD_CLOEXEC) < 0 || ::fcntl(pair[1], F_SETFD, FD_CLOEXEC) < 0) {
        ::close(pair[0]);
        ::close(pair[1]);
        return false;
    }
#endif
    sound = new QLocalSocket(this);
    if (!sound->setSocketDescriptor(pair[0])) {
        ::close(pair[0]);
        ::close(pair[1]);
        return false;
    }
    const int fd = pair[1];
    process.setChildProcessModifier([fd] {
        if (::fcntl(fd, F_SETFD, 0) < 0) ::_exit(1);
    });
    audioSource = "pipe:" + QString::number(fd);
#elif defined(Q_OS_WIN)
    // FFmpeg opens the second input after probing stdin. Queue audio
    // until it connects so the media worker can keep feeding video.
    audioPipe.setSocketOptions(QLocalServer::UserAccessOption);
    if (!audioPipe.listen("feather-audio-" + QUuid::createUuid().toString(QUuid::Id128))) return false;
    audioProtocol = "file";
    audioSource = "file:" + audioPipe.fullServerName();
    connect(&audioPipe, &QLocalServer::newConnection, this, [this] {
        if (stopped || sound) return;
        sound = audioPipe.nextPendingConnection();
        audioPipe.close();
        if (!sound || sound->write(pending[1]) < 0) return emit finished(false);
        pending[1].clear();
        if (closed[1]) finish(true);
    });
#else
    return false;
#endif
    QStringList args{"-nostdin", "-v", "error", "-xerror"};
    // Packed AAC has no container clock. For timestamped tracks preserve
    // their relative start offsets, including those in live playlists.
    if (format[1] != "aac") args << "-copyts";
    for (int i = 0; i < 2; ++i) {
        if (i && audioProtocol == "file") args << "-seekable" << "0";
        args << "-protocol_whitelist" << (i ? audioProtocol : QStringLiteral("pipe")) << "-f" << format[i]
             << "-analyzeduration" << "500000" << "-probesize" << "262144"
             << "-i" << (i ? audioSource : QStringLiteral("pipe:0"));
    }
    if (skipAudioMs > 0) {
        // Audio and video playlists can cut segments at different times.
        // Drop leading audio packets without decoding or modifying the rest.
        // Packed AAC needs its own zero-based clock after the trim.
        auto filter = QStringLiteral("noise=drop='lt((pts-startpts)*tb*1000,%1)'").arg(skipAudioMs);
        if (format[1] == "aac") filter += ",setts=ts=TS-STARTPTS";
        args << "-bsf:a" << filter;
    }
    args << "-map" << "0:v:0" << "-map" << "1:a:0" << "-c" << "copy"
         << "-mpegts_start_pid" << "256" << "-muxdelay" << "0" << "-flush_packets" << "1" << "-f" << "mpegts" << "pipe:1";
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(RuntimePaths::executable("ffmpeg"), args);
#ifdef Q_OS_UNIX
    ::close(fd);
#endif
    running = true;
    return !stopped;
}

bool Mux::push(bool audio, const QByteArray &data, bool last) {
    if (stopped || closed[audio]) return false;
    if (!running || (audio && !sound)) {
        if (pending[audio].size() + data.size() > maxPending) return false;
        if (format[audio].isEmpty()) {
            const auto type = StreamFormat::extension(data);
            if (type == "ts") format[audio] = "mpegts";
            else if (type == "mp4" || type == "m4a") format[audio] = "mov";
            else if (audio && type == "aac") format[audio] = type;
            else return false;
        }
        pending[audio].append(data);
        if (running || format[!audio].isEmpty()) {
            closed[audio] = last;
            return true;
        }
        if (!start()) return false;
        if (process.write(pending[0]) < 0) return false;
        pending[0].clear();
        if (sound) {
            if (sound->write(pending[1]) < 0) return false;
            pending[1].clear();
        }
        if (closed[!audio]) finish(!audio);
    } else {
        QIODevice &input = audio ? static_cast<QIODevice &>(*sound) : process;
        if (input.bytesToWrite() + data.size() > maxPending || input.write(data) < 0)
            return false;
    }
    if (!produced) watchdog.start();
    if (last) finish(audio);
    return true;
}

void Mux::finish(bool audio) {
    closed[audio] = true;
    if (!running) return;
    if (!audio) process.closeWriteChannel();
    else if (sound) sound->disconnectFromServer();
}

void Mux::drain(bool final) {
    if (stopped) return;
    buffer += process.readAllStandardOutput();
    // Bound the segment count in the live rewind buffer and never split
    // a TS packet at a point the player may resume after a long pause.
    const auto size = buffer.size() / 188 * 188;
    if (size < (final ? 188 : 188 * 128)) return;
    if (!produced && !StreamFormat::transportStream(buffer)) {
        emit finished(false);
        return;
    }
    const bool first = !produced;
    produced = true;
    if (!final && !throttled) watchdog.start();
    const auto chunk = buffer.left(size);
    buffer.remove(0, size);
    bool joinable = !live || first;
    if (live) {
        // FFmpeg maps video to PID 256. At each random access point keep
        // the program tables immediately before it for a newly joined viewer.
        qsizetype table = -1, boundary = -1;
        for (qsizetype i = 0; i < chunk.size(); i += 188) {
            const auto *packet = reinterpret_cast<const uchar *>(chunk.constData() + i);
            const int pid = ((packet[1] & 31) << 8) | packet[2];
            if (pid == 0) table = i;
            if (pid == 256 && (packet[3] & 32) && packet[4] && (packet[5] & 64) && table >= 0)
                boundary = table;
        }
        if (boundary >= 0) {
            if (boundary) emit output(chunk.left(boundary), joinable);
            if (!stopped) emit output(chunk.mid(boundary), true);
            return;
        }
    }
    emit output(chunk, joinable);
}
}
