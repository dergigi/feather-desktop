#include "relayfilters.h"

#include <QRegularExpression>
#include <QSet>

namespace {
bool publicSubscription(const QString &name) {
    // Match Reader's public subscription names explicitly. Several private
    // account queries also contain authors and must stay on the base relays.
    static const QSet<QString> names{
        "timeline", "feed", "older", "profiles", "directory", "split-profiles", "address",
        "topics", "older-topics", "podcasts", "older-podcasts"
    };
    static const QRegularExpression grouped(
        R"(\A(?:discover-[0-9]+|(?:older-)?(?:podcast-(?:1|1111|17)#[kK]|zaps-[0-9]+))\z)");
    return names.contains(name) || grouped.match(name).hasMatch();
}

bool matchesTag(const QJsonArray &tags, const QString &name, const QJsonArray &values) {
    // Avoid a nested linear scan of every watched event ID for each tag.
    QSet<QString> allowed;
    for (const auto &value : values)
        if (value.isString()) allowed.insert(value.toString());
    if (allowed.isEmpty()) return false;
    for (const auto &entry : tags) {
        const auto tag = entry.toArray();
        if (tag.at(0) != name) continue;
        if (tag.at(1).isString() && allowed.contains(tag.at(1).toString())) return true;
        // An address is identified by its first d tag. A decoy second tag
        // must not satisfy a scoped pack or other address lookup.
        if (name == "d") return false;
    }
    return false;
}

bool matchesFilter(const QJsonObject &filter, const QJsonObject &raw) {
    if (filter.contains("kinds") && !filter["kinds"].toArray().contains(raw["kind"])) return false;
    if (filter.contains("ids") && !filter["ids"].toArray().contains(raw["id"])) return false;
    if (filter.contains("authors") && !filter["authors"].toArray().contains(raw["pubkey"])) return false;
    const auto created = raw["created_at"].toInteger(-1);
    if (filter.contains("since") && (filter["since"].toInteger(-1) < 0 || created < filter["since"].toInteger()))
        return false;
    if (filter.contains("until") && (created < 0 || created > filter["until"].toInteger(-1)))
        return false;
    for (auto it = filter.cbegin(); it != filter.cend(); ++it) {
        const auto key = it.key();
        // Limit only caps the stored history request. Live events still match.
        if (key == "kinds" || key == "ids" || key == "authors" ||
            key == "since" || key == "until" || key == "limit") continue;
        if (key.size() != 2 || !key.startsWith('#') ||
            !matchesTag(raw["tags"].toArray(), key.mid(1), it.value().toArray())) return false;
    }
    return true;
}
}

RelayFilters::Filters RelayFilters::scoped(const Filters &all, const QStringList &authors, bool replies) {
    const QSet<QString> allowed(authors.cbegin(), authors.cend());
    Filters result;
    for (auto it = all.cbegin(); it != all.cend(); ++it) {
        const bool children = replies && it.key() == "children";
        if (!children && !publicSubscription(it.key())) continue;
        QJsonArray requests;
        for (const auto &entry : it.value()) {
            auto filter = entry.toObject();
            if (children) {
                // A thread's replies may come from any author.
                if (!filter["#e"].toArray().isEmpty() || !filter["#a"].toArray().isEmpty()
                    || !filter["#E"].toArray().isEmpty() || !filter["#A"].toArray().isEmpty())
                    requests.append(entry);
                continue;
            }
            // Never turn a global or participant-only request into an author
            // lookup. In particular #p and #P are distinct from authors.
            QJsonArray subset;
            for (const auto &author : filter["authors"].toArray())
                if (author.isString() && allowed.contains(author.toString())) subset.append(author);
            if (subset.isEmpty()) continue;
            filter["authors"] = subset;
            requests.append(filter);
        }
        if (!requests.isEmpty()) result.insert(it.key(), requests);
    }
    return result;
}

bool RelayFilters::matches(const QJsonArray &filters, const QJsonObject &raw) {
    for (const auto &entry : filters)
        if (entry.isObject() && matchesFilter(entry.toObject(), raw)) return true;
    return false;
}
