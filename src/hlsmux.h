#pragma once

#include <QLocalSocket>
#ifdef Q_OS_WIN
#include <QLocalServer>
#endif
#include <QProcess>
#include <QTimer>

namespace Hls {
// Two validated byte streams in, one interleaved transport stream out.
// Neither the manifest nor any media URL reaches the child process.
class Mux : public QObject {
    Q_OBJECT
public:
    explicit Mux(bool live, int skipAudioMs = 0);
    ~Mux() override;
    bool push(bool audio, const QByteArray &data, bool last);
    void finish(bool audio);
    void stop();
    void throttle(bool paused);
signals:
    void output(QByteArray bytes, bool joinable);
    void finished(bool success);
private:
    bool start();
    void drain(bool final);
    bool throttled = false;
    const bool live;
    const int skipAudioMs;
    QProcess process;
#ifdef Q_OS_WIN
    QLocalServer audioPipe;
#endif
    QLocalSocket *sound = nullptr;
    QTimer watchdog;
    QByteArray pending[2], buffer;
    QString format[2];
    bool closed[2]{}, running = false, stopped = false, produced = false;
};
}
