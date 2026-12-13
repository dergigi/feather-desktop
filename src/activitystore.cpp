#include "activitystore.h"
#include "content.h"
#include "deletions.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSqlQuery>
#include <QUuid>
#include <utility>

namespace {
constexpr int maxEvent = 512 * 1024;
constexpr int maxBatch = 4 * 1024 * 1024;

QString subject(const Nostr::Event &e) {
    switch (e.kind) {
    case 1: case 1111: case 1244:
        if (!e.parentAddress.isEmpty()) return e.parentAddress;
        return e.parent;
    case 6: case 16: case 7: return e.parent;
    case 9735: return e.zap.value("id").toString();
    default: return {};
    }
}

QString original(const Nostr::Event &e) {
    return e.zap.isEmpty() ? e.parent : e.zap.value("id").toString();
}

bool notification(const Nostr::Event &e, const QString &account) {
    static const auto kinds = Content::kinds("notifications");
    if (!kinds.contains(e.kind) || e.author == account || e.zap.value("sender") == account
        || (!e.zap.isEmpty() && e.zap.value("recipient") != account)) return false;
    for (const auto &entry : e.raw["tags"].toArray()) {
        const auto tag = entry.toArray();
        if (tag.at(0) == "p" && tag.at(1) == account) return true;
    }
    return false;
}

QSet<QString> subjects(const QList<Nostr::Event> &targets) {
    QSet<QString> result;
    for (const auto &e : targets) {
        if (!e.id.isEmpty()) result.insert(e.id);
        if (!e.address.isEmpty()) result.insert(e.address);
    }
    return result;
}

QByteArray signedData(const Nostr::Event &e) {
    QJsonObject raw;
    for (const auto *key : {"id", "pubkey", "created_at", "kind", "tags", "content", "sig"})
        raw.insert(key, e.raw.value(key));
    return QJsonDocument(raw).toJson(QJsonDocument::Compact);
}
}

ActivityStore::~ActivityStore() {
    close();
}

bool ActivityStore::open(QString directory, QString key) {
    close();
    if (directory.isEmpty() || !Nostr::isId(key)) return false;
    const auto folder = QDir(directory).filePath("activity");
    const auto path = QDir(folder).filePath(key + ".sqlite");
    if (QFileInfo(folder).isSymLink() || !QDir().mkpath(folder) || QFileInfo(path).isSymLink()) return false;
    db = QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString());
    db.setDatabaseName(path);
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=300");
    if (!db.open() || !QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner)) {
        close();
        return false;
    }
    for (const auto *sql : {
        "PRAGMA trusted_schema=OFF",
        "CREATE TABLE IF NOT EXISTS activity (id TEXT PRIMARY KEY, created INTEGER, expiry INTEGER,"
        " alert INTEGER, source TEXT, target TEXT, size INTEGER, raw BLOB)",
        "CREATE INDEX IF NOT EXISTS alerts ON activity(alert,created DESC,id)",
        "CREATE INDEX IF NOT EXISTS originals ON activity(source) WHERE source IS NOT NULL",
        "CREATE INDEX IF NOT EXISTS evidence ON activity(target,created DESC,id) WHERE target IS NOT NULL",
        "CREATE INDEX IF NOT EXISTS previews ON activity(id) WHERE alert=0 AND target IS NULL",
        "CREATE INDEX IF NOT EXISTS expiry ON activity(expiry) WHERE expiry>0",
        "CREATE INDEX IF NOT EXISTS payload ON activity(size)",
        "CREATE TABLE IF NOT EXISTS targets (target TEXT PRIMARY KEY, seen INTEGER)"
    }) {
        if (!QSqlQuery(db).exec(sql)) {
            close();
            return false;
        }
    }
    account = key;
    nextExpiry = 1; // Sweep expired rows on first use, including after a long absence.
    return flush();
}

void ActivityStore::close() {
    if (!account.isEmpty()) flush();
    const auto name = db.connectionName();
    db.close();
    db = {};
    if (!name.isEmpty()) QSqlDatabase::removeDatabase(name);
    account.clear();
    bytes = nextExpiry = lastTouch = 0;
    sources.clear();
    pending.clear();
    displayed.clear();
    touched.clear();
    recentNotes.clear();
    verified.clear();
}

void ActivityStore::queue(const Nostr::Event &e) {
    if (pending.contains(e.id) || e.bytes <= 0 || e.bytes > maxEvent) return;
    pending.insert(e.id, e);
    bytes += e.bytes;
}

void ActivityStore::observe(const Nostr::Event &e) {
    if (account.isEmpty() || e.id.isEmpty() || e.bytes <= 0 || e.bytes > maxEvent) return;
    // Either side of a notification can arrive first.
    const bool note = Content::readable(e.kind) && !Content::collection(e.kind);
    if (note) recentNotes.insert(e.id, new Nostr::Event(e), e.bytes + 1024);
    if (notification(e, account)) {
        const auto id = original(e);
        if (Nostr::isId(id)) {
            sources.insert(id);
            if (const auto *ref = recentNotes.object(id)) queue(*ref);
        }
    } else if (subject(e).isEmpty() && !(note && sources.contains(e.id))) return;
    queue(e);
    if (bytes >= maxBatch || pending.size() >= 256) flush();
}

void ActivityStore::touch(const QList<Nostr::Event> &targets) {
    if (account.isEmpty()) return;
    const auto keys = subjects(targets);
    const auto now = QDateTime::currentSecsSinceEpoch();
    if (keys == displayed && now - lastTouch < 60) return;
    lastTouch = now;
    displayed = keys;
    touched.unite(keys);
}

bool ActivityStore::readSources() {
    QSqlQuery query(db);
    if (!query.exec("SELECT source FROM activity a WHERE source IS NOT NULL AND NOT EXISTS "
                    "(SELECT 1 FROM activity b WHERE b.id=a.source)")) return false;
    sources.clear();
    while (query.next()) sources.insert(query.value(0).toString());
    if (!query.exec("SELECT min(expiry) FROM activity WHERE expiry>0") || !query.next()) return false;
    nextExpiry = query.value(0).toLongLong();
    return true;
}

bool ActivityStore::flush() {
    if (account.isEmpty()) return false;
    const auto now = QDateTime::currentSecsSinceEpoch();
    if (pending.isEmpty() && touched.isEmpty() && (!nextExpiry || nextExpiry > now)) return true;
    if (!db.transaction()) return false;
    if (!writeBatch(now) || !db.commit()) {
        db.rollback();
        // Keep retrying small batches, but a full disk mustn't grow the queue forever.
        if (bytes >= maxBatch || pending.size() >= 256 || touched.size() > 800) {
            pending.clear();
            touched.clear();
            bytes = 0;
            readSources();
        }
        return false;
    }
    for (const auto &e : std::as_const(pending))
        verified.insert(e.id, new Nostr::Event(e), e.bytes + 1024);
    pending.clear();
    touched.clear();
    bytes = 0;
    return readSources();
}

bool ActivityStore::writeBatch(qint64 now) {
    QSqlQuery query(db);
    if (!query.prepare("DELETE FROM activity WHERE expiry>0 AND expiry<=?")) return false;
    query.addBindValue(now);
    if (!query.exec()) return false;

    QSqlQuery mark(db), put(db);
    if (!mark.prepare("INSERT INTO targets VALUES (?,?) ON CONFLICT(target) DO UPDATE SET seen=max(seen,excluded.seen)")
        || !put.prepare("INSERT INTO activity VALUES (?,?,?,?,?,?,?,?) ON CONFLICT(id) DO UPDATE SET "
                        "alert=excluded.alert,source=excluded.source,target=excluded.target")) return false;
    const auto stamp = QDateTime::currentMSecsSinceEpoch();
    for (const auto &key : std::as_const(touched)) {
        mark.bindValue(0, key);
        mark.bindValue(1, stamp);
        if (!mark.exec()) return false;
    }
    QSet<QString> changed;
    for (const auto &e : std::as_const(pending)) {
        if (e.expires && e.expires <= now) continue;
        const bool alert = notification(e, account);
        const auto target = subject(e);
        const auto source = alert ? original(e) : QString();
        if (!target.isEmpty()) {
            // Unseen targets rank below displayed ones, even on a busy relay.
            mark.bindValue(0, target);
            mark.bindValue(1, e.time);
            if (!mark.exec()) return false;
            changed.insert(target);
        }
        const auto raw = signedData(e);
        put.bindValue(0, e.id);
        put.bindValue(1, e.time);
        put.bindValue(2, e.expires);
        put.bindValue(3, int(alert));
        put.bindValue(4, Nostr::isId(source) ? QVariant(source) : QVariant());
        put.bindValue(5, target.isEmpty() ? QVariant() : QVariant(target));
        put.bindValue(6, raw.size());
        put.bindValue(7, raw);
        if (!put.exec()) return false;
    }

    // One row can simultaneously be an alert, a preview and count evidence.
    // Drop each role independently before collecting unreferenced payloads.
    if (!query.prepare("UPDATE activity SET target=NULL WHERE id IN (SELECT id FROM activity "
                       "WHERE target=? ORDER BY created DESC,id LIMIT -1 OFFSET 4000)")) return false;
    for (const auto &key : std::as_const(changed)) {
        query.bindValue(0, key);
        if (!query.exec()) return false;
    }
    for (const auto *sql : {
        "UPDATE activity SET alert=0,source=NULL WHERE id IN (SELECT id FROM activity "
        "WHERE alert=1 ORDER BY created DESC,id LIMIT -1 OFFSET 1000)",
        "UPDATE activity SET target=NULL WHERE target IN (SELECT target FROM targets "
        "ORDER BY seen DESC,target LIMIT -1 OFFSET 800)",
        "DELETE FROM targets WHERE target IN (SELECT target FROM targets ORDER BY seen DESC,target LIMIT -1 OFFSET 800)"
    }) if (!query.exec(sql)) return false;
    if (!query.exec("SELECT count(*) FROM activity WHERE target IS NOT NULL") || !query.next()) return false;
    const int excess = query.value(0).toInt() - 16000;
    if (excess > 0) {
        if (!query.prepare("UPDATE activity SET target=NULL WHERE id IN (SELECT id FROM activity "
                           "JOIN targets USING(target) ORDER BY seen,created,id DESC LIMIT ?)")) return false;
        query.addBindValue(excess);
        if (!query.exec()) return false;
    }
    if (!query.exec("DELETE FROM activity WHERE alert=0 AND target IS NULL AND NOT EXISTS "
                    "(SELECT 1 FROM activity a WHERE a.source=activity.id)")) return false;
    if (!query.exec("SELECT sum(size) FROM activity") || !query.next()) return false;
    if (query.value(0).toLongLong() <= 64 * 1024 * 1024) return true;
    // Additional payload bound for unusually large signed posts.
    return query.exec("DELETE FROM activity WHERE id IN (SELECT id FROM (SELECT id, sum(size) OVER "
                      "(ORDER BY alert DESC, target IS NULL DESC, created DESC,id) AS total FROM activity) "
                      "WHERE total>67108864)");
}

ActivityStore::Events ActivityStore::lookup(const QStringList &ids, const Events &cache,
                                            const Deletions &deletions, QSet<QString> *hidden) {
    Events result;
    if (!flush()) return result;
    QSqlQuery get(db);
    if (!get.prepare("SELECT raw FROM activity WHERE id=?")) return result;
    const auto now = QDateTime::currentSecsSinceEpoch();
    for (const auto &id : ids) {
        if (result.contains(id) || !Nostr::isId(id)) continue;
        const auto cached = cache.constFind(id);
        if (cached != cache.cend()) {
            if (hidden && deletions.hides(*cached)) hidden->insert(id);
            continue;
        }
        auto *e = verified.object(id);
        if (!e) {
            get.bindValue(0, id);
            if (!get.exec() || !get.next()) continue;
            const auto data = get.value(0).toByteArray();
            if (data.size() > maxEvent) continue;
            auto event = Nostr::verify(QJsonDocument::fromJson(data).object());
            if (event.id != id) continue;
            verified.insert(id, new Nostr::Event(event), data.size() + 1024);
            e = verified.object(id);
        }
        if (!e || (e->expires && e->expires <= now)) continue;
        if (deletions.hides(*e)) {
            if (hidden) hidden->insert(id);
        } else result.insert(id, *e);
    }
    return result;
}

ActivityStore::Events ActivityStore::notifications(const Events &cache, const Deletions &deletions,
                                                   QSet<QString> *hidden) {
    if (!flush()) return {};
    QStringList alerts;
    QSqlQuery query(db);
    if (!query.exec("SELECT id FROM activity WHERE alert=1 ORDER BY created DESC,id LIMIT 1000")) return {};
    while (query.next()) alerts.append(query.value(0).toString());
    auto result = lookup(alerts, cache, deletions, hidden);
    QStringList refs;
    for (const auto &id : std::as_const(alerts)) {
        const auto e = cache.contains(id) ? cache.value(id) : result.value(id);
        if (!notification(e, account) || deletions.hides(e)) {
            result.remove(id);
            continue;
        }
        const auto ref = original(e);
        if (!Nostr::isId(ref)) continue;
        refs.append(ref);
        if (sources.contains(ref) && cache.contains(ref)) observe(cache.value(ref));
    }
    result.insert(lookup(refs, cache, deletions, hidden));
    return result;
}

ActivityStore::Events ActivityStore::evidence(const QList<Nostr::Event> &targets, const Events &cache,
                                             const Deletions &deletions) {
    // A cold target may have lost its evidence slot while its events were
    // still in Reader's window. Promote them when its counts come on screen.
    if (!touched.isEmpty()) {
        const auto promote = touched;
        for (const auto &e : cache) {
            if (promote.contains(subject(e))) queue(e);
            if (pending.size() >= 256 || bytes >= maxBatch) flush();
        }
    }
    if (!flush()) return {};
    const auto keys = subjects(targets);
    QSqlQuery query(db);
    if (!query.prepare("SELECT id FROM activity WHERE target=? ORDER BY created DESC,id LIMIT 4000")) return {};
    QStringList ids;
    for (const auto &key : keys) {
        query.bindValue(0, key);
        if (!query.exec()) continue;
        while (query.next()) ids.append(query.value(0).toString());
    }
    auto result = lookup(ids, cache, deletions);
    result.removeIf([&](auto it) { return !keys.contains(subject(it.value())); });
    return result;
}
