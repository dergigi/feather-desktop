// Adapted from Feather's PostOutbox (MIT, Gigi).
#include "deliveryjournal.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <algorithm>
#include <utility>

namespace {
constexpr int maxRecords = 128;
constexpr int maxBytes = 16 * 1024 * 1024;
constexpr int maxRetired = 4096;

QByteArray digest(const QByteArray &bytes) {
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
}

QByteArray encode(const QJsonObject &object) {
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

QJsonObject signedFields(const QJsonObject &raw) {
    QJsonObject result;
    for (const auto *key : {"id", "pubkey", "created_at", "kind", "tags", "content", "sig"})
        result.insert(key, raw.value(key));
    return result;
}

bool social(int kind) { return kind == 6 || kind == 7 || kind == 16; }

QSet<QString> targets(const Nostr::Event &event) {
    QSet<QString> ids;
    if (event.kind != 5) return ids;
    bool socialKind = false;
    for (const auto &entry : event.raw["tags"].toArray()) {
        const auto tag = entry.toArray();
        const auto value = tag.at(1).toString();
        if (tag.at(0) == "e") {
            if (!Nostr::isId(value) || value == event.id) return {};
            ids.insert(value);
        } else if (tag.at(0) == "k") {
            if (value != "6" && value != "7" && value != "16") return {};
            socialKind = true;
        } else if (tag.at(0) == "a") {
            return {}; // Address deletions use the separate note deletion flow.
        }
    }
    return socialKind ? ids : QSet<QString>{};
}

bool supported(const Nostr::Event &event, const QString &owner) {
    return !event.id.isEmpty() && event.author == owner &&
        (event.kind == 1 || event.kind == 20 || event.kind == 1111 || social(event.kind)
         || (event.kind == 5 && !targets(event).isEmpty()));
}

QJsonObject verifiedContext(const Nostr::Event &event, const QJsonObject &raw) {
    if (raw.isEmpty()) return {};
    const auto context = Nostr::verify(signedFields(raw));
    if (context.id.isEmpty() || context.id == event.id) return {};
    // An undo references the engagement ID while its context may be the post.
    if (event.kind != 5 && event.parent != context.id && event.root != context.id &&
        (context.address.isEmpty() || event.parentAddress != context.address)) return {};
    return context.raw;
}

bool readFile(const QString &path, QByteArray &bytes) {
    const QFileInfo info(path);
    if (info.isSymLink()) return false;
    if (!info.exists()) return true;
    QFile file(path);
    if (!info.isFile() || info.size() <= 0 || info.size() > maxBytes || !file.open(QIODevice::ReadOnly)) return false;
    bytes = file.read(info.size() + 1);
    return file.error() == QFile::NoError && bytes.size() == info.size();
}
}

bool DeliveryJournal::open(QString directory, QString account, bool worker) {
    close();
    if (directory.isEmpty() || !Nostr::isId(account)) return false;
    const auto folder = QDir(directory).filePath("outbox");
    if (QFileInfo(folder).isSymLink() || !QDir().mkpath(folder) ||
        !QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) return false;
    owner = std::move(account);
    path = QDir(folder).filePath(owner + ".json");
    // A worker never requests ownership from a visible reader. A reader
    // claims the foreground lock first so a worker can yield the journal.
    if (!worker) {
        foreground = std::make_unique<QLockFile>(path + ".foreground");
        foreground->setStaleLockTime(0);
        if (!foreground->tryLock(1500)) {
            close();
            return false;
        }
    }
    lock = std::make_unique<QLockFile>(path + ".lock");
    lock->setStaleLockTime(0); // Keep a live session's lock regardless of its age.
    if (!lock->tryLock(2000)) {
        close();
        return false;
    }
    if (worker && QFileInfo::exists(path + ".foreground")) {
        // After an abrupt shutdown the foreground lock can outlive its PID.
        // Let QLockFile distinguish a stale owner from a live reader.
        QLockFile probe(path + ".foreground");
        probe.setStaleLockTime(0);
        if (!probe.tryLock(0)) {
            close();
            return false;
        }
    }
    if (!foregroundWaiting() && load()) return true;
    close();
    return false;
}

void DeliveryJournal::close() {
    records.clear();
    retired.clear();
    fingerprint.clear();
    path.clear();
    owner.clear();
    lock.reset();
    foreground.reset();
}

void DeliveryJournal::yieldForeground() {
    foreground.reset();
}

bool DeliveryJournal::foregroundWaiting() const {
    return !foreground && !path.isEmpty() && QFileInfo::exists(path + ".foreground");
}

bool DeliveryJournal::load() {
    QByteArray bytes;
    if (!readFile(path, bytes)) return false;
    if (bytes.isEmpty()) return true;
    auto object = QJsonDocument::fromJson(bytes).object();
    const auto checksum = object.take("checksum").toString().toLatin1();
    if (object["version"].toInt() != 1 || object["owner"] != owner || checksum != digest(encode(object))
        || !object["records"].isArray() || !object["retired"].isArray()) return false;
    const auto entries = object["records"].toArray();
    const auto removed = object["retired"].toArray();
    if (entries.size() > maxRecords || removed.size() > maxRetired) return false;
    QSet<QString> blocked, seen;
    for (const auto &value : removed) {
        const auto id = value.toString();
        if (!Nostr::isId(id) || blocked.contains(id)) return false;
        retired.append(id);
        blocked.insert(id);
    }
    for (const auto &entry : entries) {
        const auto row = entry.toObject();
        const auto event = Nostr::verify(signedFields(row["event"].toObject()));
        if (!supported(event, owner) || seen.contains(event.id)) return false;
        seen.insert(event.id);
        blocked.unite(targets(event));
        records.append({event, verifiedContext(event, row["context"].toObject())});
    }
    if (seen.intersects(blocked)) return false;
    fingerprint = digest(bytes);
    return true;
}

bool DeliveryJournal::save(QList<Record> next, QStringList removed) {
    if (!available() || next.size() > maxRecords) return false;
    QJsonArray rows;
    for (const auto &record : std::as_const(next)) {
        QJsonObject row{{"event", record.event.raw}};
        if (!record.context.isEmpty()) row.insert("context", record.context);
        rows.append(row);
    }
    QJsonObject data{{"version", 1}, {"owner", owner}, {"records", rows},
                     {"retired", QJsonArray::fromStringList(removed)}};
    data.insert("checksum", QString::fromLatin1(digest(encode(data))));
    const auto bytes = encode(data);
    if (bytes.size() > maxBytes) return false;

    // Fail closed on out-of-band corruption or replacement, even if the
    // session still holds the lock. Never overwrite an unreadable outbox.
    QByteArray previous;
    if (!readFile(path, previous) || (previous.isEmpty() ? QByteArray{} : digest(previous)) != fingerprint)
        return false;
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
        || file.write(bytes) != bytes.size() || !file.commit()) return false;
    fingerprint = digest(bytes);
    records = std::move(next);
    retired = std::move(removed);
    return true;
}

bool DeliveryJournal::enqueue(const Nostr::Event &event, const QJsonObject &context) {
    if (!available()) return false;
    const auto verified = Nostr::verify(signedFields(event.raw));
    if (!supported(verified, owner) || verified.id != event.id || retired.contains(verified.id)) return false;
    if (contains(verified.id)) return true;
    const auto undo = targets(verified);
    QList<Record> next;
    for (const auto &record : std::as_const(records)) {
        if (targets(record.event).contains(verified.id)) return false;
        if (undo.contains(record.event.id)) {
            if (!social(record.event.kind)) return false;
            continue;
        }
        next.append(record);
    }
    next.append({verified, verifiedContext(verified, context)});
    return save(std::move(next), retired);
}

bool DeliveryJournal::confirm(const QString &id) {
    for (int i = 0; i < records.size(); ++i) {
        const auto &record = records.at(i);
        if (record.event.id != id) continue;
        auto next = records;
        auto removed = retired;
        if (record.event.kind == 5) {
            // Keep a bounded record of undone IDs after acknowledgement.
            // Re-adding a reaction signs a different event with a new ID.
            removed.append(targets(record.event).values());
            removed.removeDuplicates();
            if (removed.size() > maxRetired) removed = removed.last(maxRetired);
        }
        next.removeAt(i);
        return save(std::move(next), std::move(removed));
    }
    return false;
}

bool DeliveryJournal::contains(const QString &id) const {
    return std::any_of(records.cbegin(), records.cend(), [&](const Record &r) { return r.event.id == id; });
}

QList<Nostr::Event> DeliveryJournal::events() const {
    QList<Nostr::Event> result;
    for (const auto &record : records) result.append(record.event);
    std::sort(result.begin(), result.end(), [](const auto &a, const auto &b) {
        return a.time == b.time ? a.id < b.id : a.time < b.time;
    });
    return result;
}

QJsonObject DeliveryJournal::context(const QString &id) const {
    for (const auto &record : records)
        if (record.event.id == id) return record.context;
    return {};
}
