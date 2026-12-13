#pragma once

#include "nostr.h"
#include <QLockFile>
#include <memory>

// Reader-worker storage only. Relay acknowledgements and retry scheduling
// belong to the caller, never to the timeline cache.
class DeliveryJournal {
public:
    bool open(QString directory, QString account, bool worker = false);
    void close();
    bool enqueue(const Nostr::Event &event, const QJsonObject &context = {});
    bool confirm(const QString &id);
    bool contains(const QString &id) const;
    QList<Nostr::Event> events() const;
    QJsonObject context(const QString &id) const;
    void yieldForeground();
    bool foregroundWaiting() const;
    bool available() const { return lock && lock->isLocked(); }

private:
    struct Record {
        Nostr::Event event;
        QJsonObject context;
    };

    std::unique_ptr<QLockFile> foreground, lock;
    QString owner, path;
    QByteArray fingerprint;
    QList<Record> records;
    QStringList retired;
    bool load();
    bool save(QList<Record> next, QStringList removed);
};
