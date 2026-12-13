#pragma once

#include <QQuickAsyncImageProvider>
#include <QThread>

class MediaLoader;
class MediaProvider : public QQuickAsyncImageProvider {
public:
    explicit MediaProvider(const QString &path);
    ~MediaProvider() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &size) override;
    void session(QString key);
    static QString source(QString key, QString url);
private:
    MediaLoader *loader;
    QThread thread;
};
