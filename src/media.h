#pragma once

#include <QQuickAsyncImageProvider>
#include <QThread>
#include <QQuickItem>

namespace Blossom { class Directory; }
class MediaDisk;
class MediaLoader;
class MediaProvider : public QQuickAsyncImageProvider {
    Q_OBJECT
public:
    MediaProvider(const QString &path, Blossom::Directory *directory);
    ~MediaProvider() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &size) override;
    void session(QString key);
    static QString source(QString key, QString url);
    void savePhoto(QString account, QString url);
    MediaDisk *disk() const;
    void watchPreview(int token, QVariantMap reference);
    void cancelPreview(int token);
    Q_INVOKABLE QObject *gifLayer(QQuickItem *host);
signals:
    void gifFrame(quint64 token, const QImage &frame, int delay);
    void previewReady(int token, QVariantMap metadata);
    void photoSaved(QString path);
private:
    friend class GifLayer;
    quint64 startGif(const QUrl &source);
    void nextGif(quint64 token);
    void stopGif(quint64 token);
    quint64 serial = 0;
    MediaLoader *loader;
    QThread thread;
};
