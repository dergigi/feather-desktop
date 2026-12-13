#pragma once

#include <QObject>

class MprisPlayer;

class Mpris final : public QObject {
    Q_OBJECT
public:
    explicit Mpris(QObject *parent = nullptr);
    ~Mpris() override;

    Q_INVOKABLE void update(const QString &trackId, const QString &title, const QString &artist,
                            double durationMs, double positionMs, bool playing, bool canSeek,
                            double rate, double volume);
    Q_INVOKABLE void seeked(double positionMs);
    Q_INVOKABLE void clear();

signals:
    void playRequested();
    void pauseRequested();
    void toggleRequested();
    void stopRequested();
    void seekRequested(double positionMs);
    void rateRequested(double rate);
    void volumeRequested(double volume);
    void raiseRequested();

private:
    MprisPlayer *player;
    QString service;
};
