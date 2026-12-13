#pragma once

#include <QImage>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>

class MediaProvider;

// The scene graph only holds the most recent frame. The image worker never
// decodes another frame until the GUI has dealt with the previous one.
class GifLayer final : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
public:
    GifLayer(QQuickItem *host, MediaProvider *media);
    ~GifLayer() override;
    bool ready() const { return !frame.isNull(); }
    Q_INVOKABLE void play(QUrl source);
signals:
    void readyChanged();
protected:
    QSGNode *updatePaintNode(QSGNode *node, UpdatePaintNodeData *) override;
private:
    QPointer<MediaProvider> media;
    QTimer timer;
    QImage frame;
    quint64 token = 0;
    bool dirty = false;
};
