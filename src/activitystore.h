#pragma once

#include "nostr.h"
#include <QCache>
#include <QHash>
#include <QSet>
#include <QSqlDatabase>

class Deletions;

// Confined to Reader's worker. Only pass verified events to observe() and
// cache. Results exclude cache hits and still need Reader's visibility rules.
class ActivityStore {
public:
    using Events = QHash<QString, Nostr::Event>;
    ActivityStore() = default;
    ~ActivityStore();
    bool open(QString directory, QString account);
    void close();
    void observe(const Nostr::Event &verified);
    void touch(const QList<Nostr::Event> &targets);
    bool flush();

    Events notifications(const Events &cache, const Deletions &deletions, QSet<QString> *hidden = nullptr);
    Events evidence(const QList<Nostr::Event> &targets, const Events &cache, const Deletions &deletions);
    Events lookup(const QStringList &ids, const Events &cache, const Deletions &deletions,
                  QSet<QString> *hidden = nullptr);

private:
    QSqlDatabase db;
    QString account;
    Events pending;
    qsizetype bytes = 0;
    QSet<QString> sources, displayed, touched;
    qint64 nextExpiry = 0, lastTouch = 0;
    // Allow room for all 18k retained objects plus their signed payloads.
    QCache<QString, Nostr::Event> verified{96 * 1024 * 1024};
    QCache<QString, Nostr::Event> recentNotes{16 * 1024 * 1024};

    void queue(const Nostr::Event &event);
    bool writeBatch(qint64 now);
    bool readSources();
};
