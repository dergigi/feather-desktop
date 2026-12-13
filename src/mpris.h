#pragma once

#include <QObject>
#include <QPointer>

class MediaProvider;
class QVideoSink;
class QQmlEngine;
class MprisPlayer;

class Mpris final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString coverUrl READ coverUrl NOTIFY coverChanged)
public:
    QString coverUrl() const { return cover; }
    static int command(const QString &action);
    explicit Mpris(QObject *parent = nullptr);
    ~Mpris() override;
    void setupMedia(QQmlEngine &engine);
    Q_INVOKABLE void artwork(const QString &trackId, const QString &account, const QString &sourceUrl,
                             const QString &poster, QObject *videoSink, const QString &avatar, bool light);

    Q_INVOKABLE void update(const QString &trackId, const QString &title, const QString &artist,
                            double durationMs, double positionMs, bool playing, bool canSeek,
                            double rate, double volume);
    Q_INVOKABLE void seeked(double positionMs);
    Q_INVOKABLE void clear();

signals:
    void coverChanged();
    void controlsRequested();
    void skipRequested(bool forward);
    void cycleSpeedRequested();
    void playRequested();
    void pauseRequested();
    void toggleRequested();
    void stopRequested();
    void seekRequested(double positionMs);
    void rateRequested(double rate);
    void volumeRequested(double volume);
    void raiseRequested();

private:
    void resetArtwork();
    void captureArtwork();
    void notify(const QVariantMap &changed);

    MprisPlayer *player;
    QPointer<MediaProvider> media;
    QPointer<QVideoSink> sink;
    QString owner, source, thumbnail, portrait, cover;
    bool lightTheme = false;
    int attempts = 0;
    quint64 generation = 0;
    QString service;
};
