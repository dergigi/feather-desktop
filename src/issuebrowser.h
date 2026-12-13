#pragma once

#include "nostr.h"
#include <QHash>
#include <QMap>

// Keep the latest repository visit while opening a conversation. Its window
// may be larger than the ordinary 300-issue disk cache.
class IssueBrowser {
public:
    using Events = QHash<QString, Nostr::Event>;
    void open(const QString &address, const Events &cache);
    void observe(const Nostr::Event &event);
    void merge(Events &view);
    Nostr::Event lookup(const QString &id) const;
    QStringList hints() const;
private:
    QString repository;
    Events events;
    QMap<QPair<qint64, QString>, QString> order;
    qint64 bytes = 0;
};
