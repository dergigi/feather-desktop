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
    if (e.zap.isEmpty()) return e.parent;
    const auto id = e.zap.value("id").toString();
    return id.isEmpty() ? e.zap.value("address").toString() : id;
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
        "CREATE TABLE IF NOT EXISTS alert_quotes (alert TEXT, source TEXT, PRIMARY KEY(alert,source))",
        "CREATE INDEX IF NOT EXISTS quote_sources ON alert_quotes(source)",
        "CREATE TABLE IF NOT EXISTS alert_versions (address TEXT PRIMARY KEY, id TEXT, created INTEGER)",
        "CREATE INDEX IF NOT EXISTS alert_version_ids ON alert_versions(id)",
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
    quoteKeys.clear();
    changedQuotes.clear();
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
    if (note) {
        recentNotes.insert(e.id, new Nostr::Event(e), e.bytes + 1024);
        if (!e.address.isEmpty()) {
            const auto *old = recentNotes.object(e.address);
            if (!old || e.time > old->time || (e.time == old->time && e.id < old->id))
                recentNotes.insert(e.address, new Nostr::Event(e), e.bytes + 1024);
        }
    }
    if (notification(e, account)) {
        const auto id = original(e);
        if (!id.isEmpty()) {
            sources.insert(id);
            if (const auto *ref = recentNotes.object(id)) queue(*ref);
        }
    } else if (subject(e).isEmpty() && !(note && (sources.contains(e.id) || sources.contains(e.address)))) return;
    queue(e);
    if (bytes >= maxBatch || pending.size() >= 256) flush();
}

// Only retain verified posts used by the one-level preview. Never cache a
// rendered excerpt, which could outlive a mute or a change to an article.
void ActivityStore::rememberQuotes(const QString &alert, const QStringList &keys, const Events &view,
                                   const QHash<QString, QString> &versions) {
    if (account.isEmpty() || keys.isEmpty() || keys.size() > 3) return;
    auto sorted = keys;
    sorted.sort();
    if (quoteKeys.value(alert) == sorted) return;
    quoteKeys.insert(alert, sorted);
    changedQuotes.insert(alert);
    for (const auto &key : keys) {
        const auto it = view.constFind(versions.value(key, key));
        if (it == view.cend()) continue;
        sources.insert(key);
        queue(*it);
    }
    if (bytes >= maxBatch || pending.size() >= 256 || changedQuotes.size() >= 256) flush();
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
    if (!query.exec("SELECT alert,source FROM alert_quotes ORDER BY alert,source")) return false;
    quoteKeys.clear();
    while (query.next()) {
        const auto key = query.value(1).toString();
        quoteKeys[query.value(0).toString()].append(key);
        sources.insert(key);
    }
    if (!query.exec("SELECT min(expiry) FROM activity WHERE expiry>0") || !query.next()) return false;
    nextExpiry = query.value(0).toLongLong();
    return true;
}

bool ActivityStore::flush() {
    if (account.isEmpty()) return false;
    const auto now = QDateTime::currentSecsSinceEpoch();
    if (pending.isEmpty() && changedQuotes.isEmpty() && touched.isEmpty() && (!nextExpiry || nextExpiry > now)) return true;
    if (!db.transaction()) return false;
    if (!writeBatch(now) || !db.commit()) {
        db.rollback();
        // Keep retrying small batches, but a full disk mustn't grow the queue forever.
        if (bytes >= maxBatch || pending.size() >= 256 || changedQuotes.size() >= 256 || touched.size() > 800) {
            pending.clear();
            changedQuotes.clear();
            touched.clear();
            bytes = 0;
            readSources();
        }
        return false;
    }
    for (const auto &e : std::as_const(pending))
        verified.insert(e.id, new Nostr::Event(e), e.bytes + 1024);
    pending.clear();
    changedQuotes.clear();
    touched.clear();
    bytes = 0;
    return readSources();
}

bool ActivityStore::writeBatch(qint64 now) {
    QSqlQuery query(db);
    if (!query.prepare("DELETE FROM activity WHERE expiry>0 AND expiry<=?")) return false;
    query.addBindValue(now);
    if (!query.exec()) return false;

    // An expired or evicted revision must not outrank a newly received copy.
    if (!query.exec("DELETE FROM alert_versions WHERE NOT EXISTS "
                    "(SELECT 1 FROM activity a WHERE a.id=alert_versions.id)")) return false;
    QSqlQuery mark(db), put(db), version(db);
    // Keep at most one replaceable preview per address. Equal timestamps
    // use the same event-ID tie break as the live reader.
    if (!version.prepare("INSERT INTO alert_versions VALUES (?,?,?) ON CONFLICT(address) DO UPDATE SET "
                         "id=excluded.id,created=excluded.created WHERE excluded.created>created "
                         "OR (excluded.created=created AND excluded.id<id)")) return false;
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
        if (!e.address.isEmpty() && sources.contains(e.address) && !Content::collection(e.kind)) {
            version.bindValue(0, e.address);
            version.bindValue(1, e.id);
            version.bindValue(2, e.time);
            if (!version.exec()) return false;
        }
        const auto raw = signedData(e);
        put.bindValue(0, e.id);
        put.bindValue(1, e.time);
        put.bindValue(2, e.expires);
        put.bindValue(3, int(alert));
        put.bindValue(4, source.isEmpty() ? QVariant() : QVariant(source));
        put.bindValue(5, target.isEmpty() ? QVariant() : QVariant(target));
        put.bindValue(6, raw.size());
        put.bindValue(7, raw);
        if (!put.exec()) return false;
    }

    if (!changedQuotes.isEmpty()) {
        QSqlQuery clear(db), link(db);
        if (!clear.prepare("DELETE FROM alert_quotes WHERE alert=?")
            || !link.prepare("INSERT INTO alert_quotes VALUES (?,?)")) return false;
        for (const auto &alert : std::as_const(changedQuotes)) {
            clear.bindValue(0, alert);
            if (!clear.exec()) return false;
            const auto keys = quoteKeys.value(alert);
            for (const auto &key : keys) {
                link.bindValue(0, alert);
                link.bindValue(1, key);
                if (!link.exec()) return false;
            }
        }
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
        "DELETE FROM alert_quotes WHERE NOT EXISTS (SELECT 1 FROM activity a WHERE a.id=alert_quotes.alert AND a.alert=1)",
        "DELETE FROM alert_versions WHERE NOT EXISTS (SELECT 1 FROM activity a WHERE a.source=alert_versions.address) "
        "AND NOT EXISTS (SELECT 1 FROM alert_quotes q WHERE q.source=alert_versions.address)",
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
                    "(SELECT 1 FROM activity a WHERE a.source=activity.id) AND NOT EXISTS "
                    "(SELECT 1 FROM alert_quotes q WHERE q.source=activity.id) AND NOT EXISTS "
                    "(SELECT 1 FROM alert_versions v WHERE v.id=activity.id)")) return false;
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
    QSqlQuery get(db), version(db);
    if (!get.prepare("SELECT raw FROM activity WHERE id=?")
        || !version.prepare("SELECT id FROM alert_versions WHERE address=?")) return result;
    const auto now = QDateTime::currentSecsSinceEpoch();
    QSet<QString> seen;
    for (const auto &key : ids) {
        if (seen.contains(key)) continue;
        seen.insert(key);
        auto id = key;
        const bool address = key.contains(':');
        if (address) {
            version.bindValue(0, key);
            if (!version.exec() || !version.next()) continue;
            id = version.value(0).toString();
        }
        if (!Nostr::isId(id)) continue;
        const auto cached = cache.constFind(id);
        if (cached != cache.cend()) {
            if (hidden && (!address || cached->address == key) && deletions.hides(*cached)) hidden->insert(key);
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
        // The SQLite index is a hint. Only the verified event can establish
        // that this ID really belongs to the requested address.
        if (!e || (address && (e->address != key || Content::collection(e->kind)))
            || (e->expires && e->expires <= now)) continue;
        if (deletions.hides(*e)) {
            if (hidden) hidden->insert(key);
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
        refs.append(quoteKeys.value(id));
        const auto ref = original(e);
        if (ref.isEmpty()) continue;
        refs.append(ref);
        // Older databases stored only exact IDs. Re-observe the signed
        // notification to recover its coordinate without trusting SQL tags.
        if (ref.contains(':') && !sources.contains(ref)) observe(e);
        else if (sources.contains(ref) && cache.contains(ref)) observe(cache.value(ref));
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
