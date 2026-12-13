// Adapted from Feather's FollowedHashtags.kt (MIT, Gigi).
#include "hashtags.h"
#include <QDateTime>
#include <QJsonArray>
#include <algorithm>
#include <utility>

namespace {
constexpr int sampleLimit = 600;
constexpr int tagsPerPost = 64;
constexpr int distinctLimit = 8192;
constexpr int displayLimit = 300;

QString topic(const QJsonValue &value) {
    const auto tag = value.toArray();
    return tag.at(0) == "t" ? Hashtags::normalize(tag.at(1).toString()) : QString{};
}

bool newer(const Nostr::Event *a, const Nostr::Event *b) {
    return a->time != b->time ? a->time > b->time : a->id < b->id;
}

struct Frequency {
    int posts = 0;
    qint64 newest = 0;
};
}

QString Hashtags::normalize(QString value) {
    if (value.startsWith('#')) value.remove(0, 1);
    if (value.isEmpty() || value.size() > 128 ||
        std::any_of(value.cbegin(), value.cend(), [](QChar c) { return c.isSpace(); })) return {};
    return value.toLower();
}

bool Hashtags::matches(const Nostr::Event &event, const QString &tag, bool requireRelated) {
    const auto selected = normalize(tag);
    if (!tag.isEmpty() && selected.isEmpty()) return false;
    bool found = false, related = false;
    for (const auto &entry : event.raw["tags"].toArray()) {
        const auto name = topic(entry);
        if (name.isEmpty()) continue;
        if (selected.isEmpty()) return true;
        if (name == selected) found = true;
        else related = true;
        if (found && (!requireRelated || related)) return true;
    }
    return false;
}

QStringList Hashtags::followed(const Nostr::Event &event, const QSet<QString> &tags) {
    if (tags.isEmpty()) return {};
    QSet<QString> matched;
    for (const auto &entry : event.raw["tags"].toArray()) {
        const auto name = topic(entry);
        if (!name.isEmpty() && tags.contains(name)) matched.insert(name);
    }
    auto result = matched.values();
    result.sort();
    return result;
}

QStringList Hashtags::ranked(const QHash<QString, Nostr::Event> &cache, const QSet<QString> &hidden,
                             const QString &tag, const QString &author) {
    const auto selected = normalize(tag);
    if (!tag.isEmpty() && selected.isEmpty()) return {};
    const auto now = QDateTime::currentSecsSinceEpoch();
    const auto since = author.isEmpty() && selected.isEmpty() ? now - 86400 : 0;

    // The verified cache is keyed by event ID. Keep only the newest 600
    // eligible posts, with the oldest at the head until sampling is done.
    QList<const Nostr::Event *> posts;
    posts.reserve(sampleLimit);
    for (const auto &event : cache) {
        if (event.kind != 1 || hidden.contains(event.id) || event.time < since
            || (event.expires && event.expires <= now) || (!author.isEmpty() && event.author != author))
            continue;
        if (posts.size() == sampleLimit && !newer(&event, posts.first())) continue;
        if (!selected.isEmpty() && !matches(event, tag)) continue;
        if (posts.size() == sampleLimit) {
            std::pop_heap(posts.begin(), posts.end(), newer);
            posts.removeLast();
        }
        posts.append(&event);
        std::push_heap(posts.begin(), posts.end(), newer);
    }
    std::sort_heap(posts.begin(), posts.end(), newer);

    QHash<QString, Frequency> counts;
    for (const auto *event : std::as_const(posts)) {
        QSet<QString> seen;
        for (const auto &entry : event->raw["tags"].toArray()) {
            const auto name = topic(entry);
            if (name.isEmpty() || seen.contains(name)) continue;
            seen.insert(name);
            if (name != selected && (counts.size() < distinctLimit || counts.contains(name))) {
                auto &frequency = counts[name];
                if (!frequency.posts) frequency.newest = event->time;
                ++frequency.posts;
            }
            if (seen.size() == tagsPerPost) break;
        }
    }
    auto result = counts.keys();
    const auto limit = std::min(int(result.size()), displayLimit);
    std::partial_sort(result.begin(), result.begin() + limit, result.end(), [&](const QString &a, const QString &b) {
        const auto left = counts.value(a), right = counts.value(b);
        if (left.posts != right.posts) return left.posts > right.posts;
        if (left.newest != right.newest) return left.newest > right.newest;
        return a < b;
    });
    result.resize(limit);
    return result;
}
