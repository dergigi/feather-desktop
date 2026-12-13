// Adapted from Feather's NoteDeletions (MIT, Gigi).
#include "deletions.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>
#include <limits>
#include <utility>

namespace {
constexpr int maxRequests = 512;
constexpr int maxBytes = 1024 * 1024;
constexpr int maxResolved = 4096;
constexpr qint64 neverExpires = std::numeric_limits<qint64>::max();

QByteArray digest(const QByteArray &bytes) {
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
}

QString address(const Nostr::Event &event) {
    if (event.kind < 30000 || event.kind > 39999) return {};
    // Presentation tags can be truncated. Compare the signed identifier,
    // preserving empty identifiers and any colons within the d tag.
    for (const auto &value : event.raw["tags"].toArray()) {
        const auto parts = value.toArray();
        if (parts.at(0) == "d" && parts.at(1).isString())
            return QString::number(event.kind) + ":" + event.author + ":" + parts.at(1).toString();
    }
    return {};
}
}

void Deletions::open(QString directory, QString account) {
    close();
    if (directory.isEmpty() || !Nostr::isId(account)) return;
    path = QDir(directory).filePath("deletions/" + account + ".json");
    load();
}

void Deletions::close() {
    save();
    *this = {};
}

bool Deletions::load() {
    const QFileInfo info(path);
    if (info.isSymLink() || QFileInfo(info.absolutePath()).isSymLink()) return false;
    if (!info.exists()) return true;
    QFile file(path);
    if (!info.isFile() || info.size() > maxBytes || !file.open(QIODevice::ReadOnly)) return false;
    const auto data = file.read(info.size() + 1);
    if (data.size() != info.size() || file.error() != QFile::NoError) return false;
    const auto hash = digest(data);
    if (hash == fingerprint) return true;
    const auto document = QJsonDocument::fromJson(data);
    if (!document.isArray() || document.array().size() > maxRequests) return false;
    const bool pending = dirty;
    bool dropped = false;
    for (const auto &row : document.array()) {
        const auto raw = row.toObject();
        const auto event = raw["kind"].toInt() == 5 ? Nostr::verify(raw) : Nostr::Event{};
        if (event.id.isEmpty()) dropped = true;
        else put(event);
    }
    dirty = pending || dropped;
    fingerprint = hash;
    return true;
}

bool Deletions::put(const Nostr::Event &event) {
    if (path.isEmpty() || event.kind != 5 || event.id.isEmpty() ||
        event.raw["kind"] != 5 || event.raw["pubkey"] != event.author || event.raw["id"] != event.id ||
        (event.expires && event.expires <= QDateTime::currentSecsSinceEpoch())) return false;
    // Negative time sorts newest requests first with stable ID tie-breaking.
    const auto key = qMakePair(-event.time, event.id);
    if (requests.contains(key)) return false;
    QJsonObject raw;
    for (const auto *name : {"id", "pubkey", "created_at", "kind", "tags", "content", "sig"})
        raw.insert(name, event.raw.value(name));
    const auto size = QJsonDocument(raw).toJson(QJsonDocument::Compact).size() + 1;
    if (size + 2 > maxBytes || (requests.size() >= maxRequests && key > requests.lastKey())) return false;
    if (bytes + size > maxBytes) {
        // An older oversized candidate must not evict records and then
        // itself be dropped. Check its place in the newest-first budget.
        auto needed = size + 2;
        for (auto it = requests.cbegin(); it != requests.cend() && it.key() < key; ++it) {
            needed += it->bytes;
            if (needed > maxBytes) return false;
        }
    }
    requests.insert(key, {raw, size, event.expires ? event.expires : neverExpires});
    bytes += size;
    while (requests.size() > maxRequests || bytes > maxBytes) {
        bytes -= requests.last().bytes;
        requests.erase(std::prev(requests.end()));
    }
    indexed = false;
    dirty = true;
    return true;
}

void Deletions::expire(qint64 now) {
    for (auto it = requests.begin(); it != requests.end();) {
        if (it->expires > now) { ++it; continue; }
        bytes -= it->bytes;
        it = requests.erase(it);
        indexed = false;
        dirty = true;
    }
    order.removeIf([&](const QString &id) {
        if (resolved.value(id).expires > now) return false;
        resolved.remove(id);
        return true;
    });
}

void Deletions::index() const {
    if (indexed) return;
    ids.clear();
    addresses.clear();
    for (const auto &request : requests) {
        const auto author = request.raw["pubkey"].toString();
        const auto time = request.raw["created_at"].toInteger();
        for (const auto &value : request.raw["tags"].toArray()) {
            const auto tag = value.toArray();
            const auto target = tag.at(1).toString();
            if (tag.at(0) == "e" && Nostr::isId(target)) {
                auto &expiry = ids[{author, target}];
                expiry = qMax(expiry, request.expires);
            } else if (tag.at(0) == "a" && target.section(':', 1, 1) == author) {
                addresses[{author, target}].append({time, request.expires});
            }
        }
    }
    indexed = true;
}

qint64 Deletions::deletedUntil(const Nostr::Event &event, qint64 now) const {
    if (event.kind == 5 || event.id.isEmpty() || (event.expires && event.expires <= now)) return 0;
    index();
    // Exact IDs already identify one immutable version. A deletion by address
    // must not suppress a later version published under the same d tag.
    auto until = ids.value({event.author, event.id});
    const auto known = resolved.constFind(event.id);
    if (known != resolved.cend() && known->author == event.author) until = qMax(until, known->expires);
    if (!addresses.isEmpty() && until != neverExpires) {
        const auto key = address(event);
        if (!key.isEmpty()) {
            for (const auto &scope : addresses.value({event.author, key}))
                if (event.time <= scope.through) until = qMax(until, scope.expires);
        }
    }
    return event.expires ? qMin(until, event.expires) : until;
}

bool Deletions::hides(const Nostr::Event &event) const {
    const auto now = QDateTime::currentSecsSinceEpoch();
    return deletedUntil(event, now) > now;
}

QSet<QString> Deletions::resolve(const QHash<QString, Nostr::Event> &cache) {
    const auto now = QDateTime::currentSecsSinceEpoch();
    expire(now);
    // A request alone cannot establish authorship of a missing note. Only
    // retain IDs that matched verified originals, never the originals or text.
    for (const auto &event : cache) {
        const auto until = deletedUntil(event, now);
        if (until <= now) continue;
        if (!resolved.contains(event.id)) order.append(event.id);
        resolved.insert(event.id, {event.author, until});
    }
    while (order.size() > maxResolved) resolved.remove(order.takeFirst());
    return QSet<QString>(order.cbegin(), order.cend());
}

bool Deletions::save() {
    if (path.isEmpty()) return true;
    expire(QDateTime::currentSecsSinceEpoch());
    if (!dirty) return true;
    const auto folder = QFileInfo(path).absolutePath();
    if (QFileInfo(folder).isSymLink() || !QDir().mkpath(folder)) return false;
    // Merge verified requests from another window before atomic replacement.
    QLockFile lock(path + ".lock");
    if (!lock.tryLock(0) || !load()) return false;
    QJsonArray rows;
    for (const auto &request : std::as_const(requests)) rows.append(request.raw);
    const auto data = QJsonDocument(rows).toJson(QJsonDocument::Compact);
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (data.size() > maxBytes || !file.open(QIODevice::WriteOnly) ||
        !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) || file.write(data) != data.size() ||
        !file.commit()) return false;
    fingerprint = digest(data);
    dirty = false;
    return true;
}
