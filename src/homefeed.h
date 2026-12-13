#pragma once

#include "nostr.h"
#include <QCache>
#include <QElapsedTimer>
#include <QSet>

class HomeFeed {
public:
    struct Group {
        QString id;
        qint64 activityTime;
        QStringList reposters;
    };

    static constexpr int window = 120;
    void remember(const QList<Group> &groups, const QList<const Nostr::Event *> &shares,
                  const QHash<QString, Nostr::Event> &view);
    bool protects(const Nostr::Event &event) const;
    void begin(const QString &scope, bool refresh);
    void clear();
    QList<Group> compose(const QList<Nostr::Event> &posts, const QList<const Nostr::Event *> &shares,
                         const QHash<QString, Nostr::Event> &cache, const QString &scope,
                         bool postsPage, bool loading);

private:
    // Only keep IDs. Every projection reapplies the current content filters.
    QCache<QString, QStringList> orders{24};
    QSet<QString> homeIds, homeAuthors;
    QElapsedTimer opening;
    bool initial = false;
};
