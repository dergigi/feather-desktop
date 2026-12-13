#pragma once

#include <QHash>
#include <QJsonArray>
#include <QSet>
#include <QStringList>
#include <QUrl>

namespace RelayPlan {
struct List {
    QList<QUrl> read, write;
};

QUrl canonical(QUrl url);
List parse(const QJsonArray &tags);
QList<QUrl> seeds();

struct Plan {
    QList<QUrl> base;
    // Empty values keep priority routes available for discovery and account requests.
    QHash<QUrl, QStringList> authors;
    QList<QUrl> replies;
};

Plan choose(const QList<QUrl> &seeds, int offset, const QSet<QUrl> &unavailable,
            const QHash<QString, List> &lists, const QString &account, const QStringList &authors,
            const QString &profile, const QString &threadAuthor, int capacity);
}
