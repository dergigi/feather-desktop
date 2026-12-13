#pragma once

#include "nostr.h"
#include <QHash>
#include <QSet>
#include <QStringList>

namespace ThreadGraph {
struct Row {
    QString id, gap;
    bool moreBranch = false, railAbove = false, railBelow = false;
};

struct Projection {
    QList<Row> rows;
    QStringList discover;
};

Projection build(const QString &selected, const QHash<QString, Nostr::Event> &cache,
                 const QHash<QString, QString> &parents, const QSet<QString> &hidden,
                 const QSet<QString> &deleted, int ancestorLimit,
                 const QStringList &expanded, int focus);
}
