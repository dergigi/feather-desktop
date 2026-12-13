#pragma once
#include "nostr.h"
#include <QHash>
#include <QJsonArray>
#include <QSet>

// An index into the verified event cache. It never contains note bodies.
class ThreadHistory {
public:
    void load(const QJsonArray &recent);
    QJsonArray save() const;
    bool touch(const QString &selected);
    bool remember(const QString &selected, QStringList ids);
    QSet<QString> protectedIds(const QHash<QString, Nostr::Event> &cache) const;
    void forget(const QSet<QString> &deleted);
private:
    struct Visit { QString selected; QStringList ids; };
    QList<Visit> visits;
};
