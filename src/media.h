#pragma once

#include <QQuickAsyncImageProvider>
#include <QThread>
#include <QCache>
#include <QQuickItem>

namespace Blossom { class Directory; }
class MediaDisk;
class MediaLoader;
class QVideoFrame;
class MediaProvider : public QQuickAsyncImageProvider {
    Q_OBJECT
    Q_PROPERTY(int avatarWeek READ avatarWeek NOTIFY avatarWeekChanged)
public:
    MediaProvider(const QString &path, Blossom::Directory *directory);
    ~MediaProvider() override;
    int avatarWeek() const { return week; }
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &size) override;
    void session(QString key);
    void prefetchImages(QString account, QVariantList rows = {}, int first = 0, int last = -1, bool previews = false);
    Q_INVOKABLE qreal aspect(const QString &url, qreal hint = 0) const;
    static QString source(QString key, QString url);
    void requestArtwork(quint64 token, const QString &account, const QString &url,
                        const QString &poster, const QString &avatar, bool light,
                        const QVideoFrame &frame, bool last);
    void clearArtwork();
    void stopExport();
    void savePhoto(QString account, QString url, bool sharing, bool browser = false);
    MediaDisk *disk() const;
    void watchPreview(int token, QVariantMap reference);
    void cancelPreview(int token);
    Q_INVOKABLE QObject *gifLayer(QQuickItem *host);
signals:
    void avatarWeekChanged();
    void gifFrame(quint64 token, const QImage &frame, int delay);
    void previewReady(int token, QVariantMap metadata);
    void artworkReady(quint64 token, QString url);
    void photoSaved(QString path, QUrl browserUrl);
private:
    friend class GifLayer;
    quint64 startGif(const QUrl &source);
    void nextGif(quint64 token);
    void stopGif(quint64 token);
    QCache<QString, qreal> ratios{256};
    QString owner;
    int week;
    quint64 serial = 0, sessionId = 0;
    MediaLoader *loader;
    QThread thread;
};
