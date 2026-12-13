#include "threadhistory.h"

void ThreadHistory::load(const QJsonArray &recent) {
    visits.clear();
    for (const auto &entry : recent) {
        const auto row = entry.toObject();
        QStringList ids;
        for (const auto &value : row["members"].toArray()) {
            if (Nostr::isId(value.toString())) ids.append(value.toString());
            if (ids.size() == 320) break;
        }
        remember(row["selected"].toString(), ids);
        if (visits.size() == 8) break;
    }
}

QJsonArray ThreadHistory::save() const {
    QJsonArray result;
    for (const auto &visit : visits)
        result.append(QJsonObject{{"selected", visit.selected}, {"members", QJsonArray::fromStringList(visit.ids)}});
    return result;
}

bool ThreadHistory::remember(const QString &selected, QStringList ids) {
    if (!Nostr::isId(selected) || ids.isEmpty()) return false;
    for (int i = 0; i < visits.size(); ++i) {
        if (visits.at(i).selected != selected) continue;
        ids += visits.at(i).ids;
        ids.removeDuplicates();
        ids = ids.mid(0, 320);
        if (i == visits.size() - 1 && visits.at(i).ids == ids) return false;
        visits.removeAt(i);
        break;
    }
    visits.append({selected, ids.mid(0, 320)});
    if (visits.size() > 8) visits.removeFirst();
    return true;
}

void ThreadHistory::forget(const QSet<QString> &deleted) {
    if (deleted.isEmpty()) return;
    for (auto &visit : visits)
        visit.ids.removeIf([&](const QString &id) { return deleted.contains(id); });
}

QSet<QString> ThreadHistory::protectedIds(const QHash<QString, Nostr::Event> &cache) const {
    QSet<QString> result;
    qint64 budget = 4 * 1024 * 1024;
    for (auto it = visits.crbegin(); it != visits.crend(); ++it) {
        for (const auto &id : it->ids) {
            if (result.contains(id)) continue;
            const auto event = cache.constFind(id);
            if (event == cache.cend() || event->bytes > budget) continue;
            budget -= event->bytes;
            result.insert(id);
            if (result.size() == 512) return result;
        }
    }
    return result;
}
