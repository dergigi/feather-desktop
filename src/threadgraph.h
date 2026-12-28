#pragma once

#include "nostr.h"
#include <QHash>
#include <QSet>
#include <QStringList>

namespace ThreadGraph {
struct Row {
    QString id, gap;
    bool moreBranch = false, railAbove = false, railBelow = false;
    bool mutedSection = false;
};

struct Projection {
    QList<Row> rows;
    QStringList discover, candidates;
};

Projection build(const QString &selected, const QHash<QString, Nostr::Event> &cache,
                 const QHash<QString, QString> &parents, const QSet<QString> &hidden,
                 const QSet<QString> &deleted, const QSet<QString> &mutedRows,
                 const QSet<QString> &trusted, const QSet<QString> &flagged, int ancestorLimit,
                 const QStringList &expanded, int focus);
}
