#include "threadhistory.h"

void ThreadHistory::load(const QJsonArray &recent) {
    visits.clear();
    for (qsizetype i = qMax<qsizetype>(0, recent.size() - 8); i < recent.size(); ++i) {
        const auto row = recent.at(i).toObject();
        const auto target = row["selected"].toString();
        touch(target);
        QStringList ids;
        for (const auto &value : row["members"].toArray()) {
            if (Nostr::isId(value.toString())) ids.append(value.toString());
            if (ids.size() == 320) break;
        }
        remember(target, ids);
    }
}

QJsonArray ThreadHistory::save() const {
    QJsonArray result;
    for (const auto &visit : visits)
        result.append(QJsonObject{{"selected", visit.selected}, {"members", QJsonArray::fromStringList(visit.ids)}});
    return result;
}

// Only navigation changes recency. A relay update projects every visible
// column, including threads the reader hasn't touched in a long time.
bool ThreadHistory::touch(const QString &selected) {
    if (!visits.isEmpty() && visits.constLast().selected == selected) return false;
    if (!Nostr::isId(selected) && (selected.size() > 1024 || Nostr::encodeAddress(selected, true).isEmpty()))
        return false;
    for (int i = 0; i < visits.size(); ++i) {
        if (visits.at(i).selected != selected) continue;
        visits.move(i, visits.size() - 1);
        return true;
    }
    visits.append({selected, {}});
    if (visits.size() > 8) visits.removeFirst();
    return true;
}

bool ThreadHistory::remember(const QString &selected, QStringList ids) {
    if (ids.isEmpty()) return false;
    for (auto &visit : visits) {
        if (visit.selected != selected) continue;
        ids += visit.ids;
        ids.removeDuplicates();
        ids = ids.mid(0, 320);
        if (ids == visit.ids) return false;
        visit.ids = std::move(ids);
        return true;
    }
    return false;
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
