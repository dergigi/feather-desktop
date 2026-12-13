#pragma once

#include <QQuickAsyncImageProvider>
#include <QThread>

class MediaDisk;
class MediaLoader;
class MediaProvider : public QQuickAsyncImageProvider {
    Q_OBJECT
public:
    explicit MediaProvider(const QString &path);
    ~MediaProvider() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &size) override;
    void session(QString key);
    static QString source(QString key, QString url);
    void savePhoto(QString account, QString url);
    MediaDisk *disk() const;
    void watchPreview(int token, QVariantMap reference);
    void cancelPreview(int token);
signals:
    void previewReady(int token, QVariantMap metadata);
    void photoSaved(QString path);
private:
    MediaLoader *loader;
    QThread thread;
};
