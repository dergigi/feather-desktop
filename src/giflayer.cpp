#include "giflayer.h"
#include "media.h"

#include <QQuickWindow>
#include <QSGImageNode>

GifLayer::GifLayer(QQuickItem *host, MediaProvider *provider)
    : QQuickItem(host), media(provider) {
    setFlag(ItemHasContents);
    const auto fit = [this, host] { setSize(host->size()); };
    connect(host, &QQuickItem::widthChanged, this, fit);
    connect(host, &QQuickItem::heightChanged, this, fit);
    fit();
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, this, [this] {
        if (media && token) media->nextGif(token);
    });
    connect(provider, &MediaProvider::gifFrame, this, [this](quint64 id, const QImage &image, int delay) {
        if (id != token) return;
        const bool first = !ready();
        frame = image;
        dirty = true;
        update();
        if (first) emit readyChanged();
        if (delay > 0 && token == id) timer.start(delay);
    });
}

GifLayer::~GifLayer() {
    if (media && token) media->stopGif(token);
}

void GifLayer::play(QUrl source) {
    timer.stop();
    if (media && token) media->stopGif(token);
    token = media && !source.isEmpty() ? media->startGif(source) : 0;
    if (ready()) {
        frame = {};
        update();
        emit readyChanged();
    }
}

QSGNode *GifLayer::updatePaintNode(QSGNode *old, UpdatePaintNodeData *) {
    if (!ready() || width() <= 0 || height() <= 0) {
        delete old;
        return nullptr;
    }
    auto *node = static_cast<QSGImageNode *>(old);
    if (!node || dirty) {
        auto *texture = window()->createTextureFromImage(frame);
        if (!texture) return old;
        if (!node) {
            node = window()->createImageNode();
            node->setOwnsTexture(true);
            node->setFiltering(QSGTexture::Linear);
        }
        node->setTexture(texture);
        dirty = false;
    }
    const auto fitted = QSizeF(frame.size()).scaled(size(), Qt::KeepAspectRatio);
    node->setRect((width() - fitted.width()) / 2, (height() - fitted.height()) / 2,
                  fitted.width(), fitted.height());
    return node;
}
