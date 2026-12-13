#pragma once

#include "nostr.h"
#include <QHash>
#include <QJsonArray>
#include <QSet>
#include <QUrl>

namespace Issues {
QString feather();
QList<QUrl> grasp();
bool valid(const QString &address);
bool isStatus(int kind);
QStringList repositories(const Nostr::Event &issue);
QStringList hints(const Nostr::Event &issue);
QString link(const Nostr::Event &issue, const QUrl &relay = {});
QVariantMap presentation(const Nostr::Event &issue);
QJsonObject repositoryFilter(const QString &address);
QJsonObject issueFilter(const QString &address, int limit);

// A snapshot of verified announcements and status events from one reader visit.
class Index {
public:
    Index(const QHash<QString, Nostr::Event> &events, const QSet<QString> &hidden);
    int status(const Nostr::Event &issue) const;
    QList<QUrl> writeRelays(const QString &address) const;
    QList<QUrl> relays(const QString &address, const QStringList &hints = {}) const;
    QJsonArray statusFilters(const QList<Nostr::Event> &issues) const;

private:
    QStringList authors(const Nostr::Event &issue) const;
    QHash<QString, Nostr::Event> announcements;
    QHash<QString, QStringList> maintainers;
    struct Status {
        QString id, author;
        qint64 time;
        int kind;
    };
    QHash<QString, QList<Status>> updates;
};
}
