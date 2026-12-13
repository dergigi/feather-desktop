#pragma once

#include "nostr.h"
#include <QHash>
#include <QSet>

// Reader worker only. The caller verifies incoming events before put() and
// supplies the same verified objects to resolve() and hides().
class Deletions {
public:
    void open(QString directory, QString account);
    void close();
    bool put(const Nostr::Event &verified);
    QSet<QString> resolve(const QHash<QString, Nostr::Event> &cache);
    bool hides(const Nostr::Event &event) const;
    bool save();

private:
    struct Request {
        QJsonObject raw;
        qsizetype bytes;
        qint64 expires;
    };
    struct Scope { qint64 through, expires; };
    struct Resolved { QString author; qint64 expires; };
    using Key = QPair<QString, QString>;

    QString path;
    QByteArray fingerprint;
    QMap<QPair<qint64, QString>, Request> requests;
    qsizetype bytes = 2;
    bool dirty = false;
    mutable bool indexed = false;
    mutable QHash<Key, qint64> ids;
    mutable QHash<Key, QList<Scope>> addresses;
    QHash<QString, Resolved> resolved;
    QStringList order;

    bool load();
    void expire(qint64 now);
    void index() const;
    qint64 deletedUntil(const Nostr::Event &event, qint64 now) const;
};
