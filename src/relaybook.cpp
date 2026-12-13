#include "relaybook.h"
#include <QDateTime>

void RelayBook::read(const QJsonArray &records) {
    for (const auto &item : records) {
        const auto raw = item.toObject();
        if (raw["kind"].toInt() == 10002) remember(Nostr::verify(raw));
    }
}

QJsonArray RelayBook::save() const {
    QJsonArray records;
    for (const auto &key : order) records.append(signedLists.value(key).raw);
    return records;
}

bool RelayBook::knows(const QJsonObject &raw) const {
    const auto it = signedLists.constFind(raw["pubkey"].toString());
    return it != signedLists.cend() && it->raw["id"] == raw["id"];
}

void RelayBook::remove(const QString &author) {
    bytes -= signedLists.take(author).size;
    parsed.remove(author);
    order.removeOne(author);
}

bool RelayBook::remember(const Nostr::Event &event) {
    if (event.kind != 10002 || event.id.isEmpty()) return false;
    const auto it = signedLists.constFind(event.author);
    if (it != signedLists.cend()) {
        if (event.time < it->time ||
            (event.time == it->time && event.id >= it->raw["id"].toString())) return false;
        remove(event.author);
    }
    while (!order.isEmpty() && (bytes + event.bytes > maxBytes || order.size() >= 4096)) {
        const auto key = order.first();
        remove(key);
    }
    if (event.bytes > maxBytes) return false;
    signedLists.insert(event.author, {event.raw, event.time, event.expires, event.bytes});
    parsed.insert(event.author, RelayPlan::parse(event.raw["tags"].toArray()));
    order.append(event.author);
    bytes += event.bytes;
    return true;
}

void RelayBook::expire() {
    const auto now = QDateTime::currentSecsSinceEpoch();
    for (const auto &key : QStringList(order)) {
        const auto expiry = signedLists.value(key).expires;
        if (expiry && expiry <= now) remove(key);
    }
}
