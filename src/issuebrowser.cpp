#include "issuebrowser.h"
#include "issues.h"
#include <QJsonArray>
#include <QDateTime>

void IssueBrowser::open(const QString &address, const Events &cache) {
    if (repository != address) {
        *this = {};
        repository = address;
    }
    for (const auto &event : cache) observe(event);
}

void IssueBrowser::observe(const Nostr::Event &event) {
    if (repository.isEmpty() || event.kind != 1621 || events.contains(event.id)
        || !Issues::repositories(event).contains(repository)) return;
    events.insert(event.id, event);
    order.insert({-event.time, event.id}, event.id);
    bytes += event.bytes;
    while (events.size() > 600 || bytes > 12 * 1024 * 1024) {
        bytes -= events.take(order.last()).bytes;
        order.erase(std::prev(order.end()));
    }
}

Nostr::Event IssueBrowser::lookup(const QString &id) const {
    const auto event = events.value(id);
    return event.expires && event.expires <= QDateTime::currentSecsSinceEpoch() ? Nostr::Event{} : event;
}

void IssueBrowser::merge(Events &view) {
    const auto now = QDateTime::currentSecsSinceEpoch();
    for (auto it = events.begin(); it != events.end();) {
        if (it->expires && it->expires <= now) {
            bytes -= it->bytes;
            order.remove({-it->time, it->id});
            it = events.erase(it);
        } else {
            if (!view.contains(it.key())) view.insert(it.key(), *it);
            ++it;
        }
    }
}

QStringList IssueBrowser::hints() const {
    QStringList result;
    for (const auto &id : order) {
        for (const auto &tag : events.value(id).raw["tags"].toArray()) {
            const auto parts = tag.toArray();
            if (parts.at(0) != "a" || parts.at(1) != repository) continue;
            const auto hint = parts.at(2).toString();
            if (!hint.isEmpty() && hint.size() <= 2048 && !result.contains(hint)) result << hint;
            if (result.size() == 2) return result;
        }
    }
    return result;
}
