// Adapted from Feather's EventRelays (MIT, Gigi).
#include "eventrelays.h"
#include "nostr.h"
#include "relayplan.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlQuery>
#include <QUuid>
#include <utility>

namespace {
constexpr int batch = 256;
// Leave room for inboxes and reader observations alongside write receipts.
constexpr int perEvent = 24;

QString source(const QUrl &url) {
    return RelayPlan::canonical(url).toString(QUrl::FullyEncoded);
}
}

EventRelays::~EventRelays() { close(); }

void EventRelays::open(const QString &directory, const QString &owner) {
    close();
    if (directory.isEmpty() || !Nostr::isId(owner)) return;
    const auto folder = QDir(directory).filePath("event-relays");
    const auto path = QDir(folder).filePath(owner + ".sqlite");
    if (QFileInfo(folder).isSymLink() || !QDir().mkpath(folder) || QFileInfo(path).isSymLink()) return;
    db = QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString());
    db.setDatabaseName(path);
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=100");
    if (!db.open() || !QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner)
        || !QSqlQuery(db).exec("PRAGMA trusted_schema=OFF")
        || !QSqlQuery(db).exec("CREATE TABLE IF NOT EXISTS sources ("
                               "seq INTEGER PRIMARY KEY, event TEXT NOT NULL, relay TEXT NOT NULL,"
                               "UNIQUE(event,relay))")) {
        close();
        return;
    }
    // Carry the pruning interval across short sessions.
    QSqlQuery query(db);
    if (query.exec("SELECT MAX(seq) FROM sources") && query.next())
        additions = query.value(0).toLongLong() % batch;
}

void EventRelays::close() {
    if (db.isValid()) {
        flush();
        const auto connection = db.connectionName();
        db.close();
        db = {};
        QSqlDatabase::removeDatabase(connection);
    }
    pending.clear();
    recent.clear();
    additions = 0;
}

QStringList EventRelays::value(const QString &id) const {
    if (!Nostr::isId(id)) return {};
    if (const auto *cached = recent.object(id)) return *cached;
    QStringList result;
    if (db.isOpen()) {
        QSqlQuery query(db);
        query.prepare("SELECT relay FROM sources WHERE event=? ORDER BY seq DESC LIMIT ?");
        query.addBindValue(id);
        query.addBindValue(perEvent);
        if (!query.exec()) return {};
        while (query.next()) {
            const auto url = source(QUrl(query.value(0).toString(), QUrl::StrictMode));
            if (!url.isEmpty() && !result.contains(url)) result.append(url);
        }
    }
    for (const auto &item : pending)
        if (item.first == id && result.size() < perEvent && !result.contains(item.second))
            result.prepend(item.second);
    recent.insert(id, new QStringList(result));
    return result;
}

bool EventRelays::record(const QString &id, const QUrl &url) {
    if (!Nostr::isId(id)) return false;
    const auto relay = source(url);
    if (relay.isEmpty()) return false;
    auto list = value(id);
    if (list.size() >= perEvent || list.contains(relay)) return false;
    list.prepend(relay);
    recent.insert(id, new QStringList(list));
    if (db.isOpen()) {
        pending.append({id, relay});
        if (pending.size() >= batch) flush();
    }
    return true;
}

bool EventRelays::flush() {
    if (!db.isOpen()) return false;
    if (pending.isEmpty()) return true;
    // Keep evidence in memory if storage is unavailable. Never block the feed
    // or let failed optional writes build an unbounded retry queue.
    const auto records = std::exchange(pending, {});
    if (!db.transaction()) return false;
    QSqlQuery insert(db);
    insert.prepare("INSERT OR IGNORE INTO sources(event,relay) SELECT ?,? "
                   "WHERE (SELECT COUNT(*) FROM sources WHERE event=?) < ?");
    int added = 0;
    for (const auto &record : records) {
        insert.bindValue(0, record.first);
        insert.bindValue(1, record.second);
        insert.bindValue(2, record.first);
        insert.bindValue(3, perEvent);
        if (!insert.exec()) {
            db.rollback();
            return false;
        }
        added += insert.numRowsAffected();
    }
    const bool prune = additions + added >= batch;
    QSqlQuery trim(db);
    if (prune && !trim.exec(
            "DELETE FROM sources WHERE event IN (SELECT event FROM sources "
            "GROUP BY event ORDER BY MAX(seq) DESC LIMIT -1 OFFSET 16384)")) {
        db.rollback();
        return false;
    }
    if (!db.commit()) {
        db.rollback();
        return false;
    }
    additions = (additions + added) % batch;
    if (prune && trim.numRowsAffected() > 0) recent.clear();
    return true;
}
