#pragma once
#include "nostr.h"
#include "relayplan.h"
#include <QHash>
#include <QJsonArray>

// Keep signed, replaceable relay lists separate from the timeline eviction budget.
class RelayBook {
public:
    static constexpr int maxBytes = 4 * 1024 * 1024;
    void read(const QJsonArray &records);
    QJsonArray save() const;
    bool knows(const QJsonObject &raw) const;
    bool remember(const Nostr::Event &event);
    void expire();
    QHash<QString, RelayPlan::List> lists() const { return parsed; }
private:
    struct Record {
        QJsonObject raw;
        qint64 time, expires, size;
    };
    qint64 bytes = 0;
    QHash<QString, Record> signedLists;
    QHash<QString, RelayPlan::List> parsed;
    QStringList order;
    void remove(const QString &author);
};
