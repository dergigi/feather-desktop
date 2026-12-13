#include "homefeed.h"
#include "reader.h"
#include "content.h"
#include <QSet>
#include <algorithm>
#include <utility>

void HomeFeed::begin(const QString &scope, bool refresh) {
    if (refresh) orders.remove(scope);
    if (!orders.contains(scope)) opening.start();
    else opening.invalidate();
    initial = true;
}

void HomeFeed::clear() {
    homeIds.clear();
    homeAuthors.clear();
    orders.clear();
    opening.invalidate();
}

void HomeFeed::remember(const QList<Group> &groups, const QList<const Nostr::Event *> &shares,
                        const QHash<QString, Nostr::Event> &view) {
    homeIds.clear();
    homeAuthors.clear();
    for (const auto &group : groups) {
        if (homeIds.size() >= window) break;
        homeIds.insert(group.id);
        const auto original = view.constFind(group.id);
        if (original != view.cend()) homeAuthors.insert(original->author);
    }
    // A heavily reposted note should not monopolize the retention budget.
    // Keep its newest qualifying share alongside the original.
    QHash<QString, const Nostr::Event *> newest;
    for (const auto *share : shares) {
        if (!homeIds.contains(share->parent)) continue;
        const auto *old = newest.value(share->parent);
        if (!old || old->time < share->time || (old->time == share->time && share->id < old->id))
            newest.insert(share->parent, share);
    }
    for (const auto *share : std::as_const(newest)) {
        homeIds.insert(share->id);
        homeAuthors.insert(share->author);
    }
}

bool HomeFeed::protects(const Nostr::Event &event) const {
    return event.kind == 0 ? homeAuthors.contains(event.author) : homeIds.contains(event.id);
}

QList<HomeFeed::Group> HomeFeed::compose(const QList<Nostr::Event> &posts,
                                         const QList<const Nostr::Event *> &shares,
                                         const QHash<QString, Nostr::Event> &cache, const QString &scope,
                                         bool postsPage, bool loading) {
    auto activity = shares;
    for (const auto &post : posts) activity.append(&post);
    std::sort(activity.begin(), activity.end(), [](const auto *a, const auto *b) {
        return a->time != b->time ? a->time > b->time : a->id < b->id;
    });

    QHash<QString, Group> groups;
    QStringList chronological;
    for (const auto *event : std::as_const(activity)) {
        const bool share = event->kind == 6 || event->kind == 16;
        const auto &id = share ? event->parent : event->id;
        if (share) {
            const auto original = cache.constFind(id);
            if (original != cache.cend() && (!Content::displayable(*original) || Content::collection(original->kind)
                || (event->kind == 6 && original->kind != 1))) continue;
        }
        auto group = groups.find(id);
        if (group == groups.end()) {
            chronological.append(id);
            group = groups.insert(id, Group{id, event->time, {}});
        }
        if (share && !group->reposters.contains(event->author)) group->reposters.append(event->author);
    }

    auto order = chronological;
    if (postsPage) {
        // On a fresh visit, the first snapshot precedes the relay subscriptions.
        // Settle the initial ordering once that batch finishes, even if a relay stalls.
        const bool ranking = opening.isValid() && !opening.hasExpired(12000);
        const auto *previous = orders.object(scope);
        if (previous && !ranking) {
            // Insert each new run before the next known ID in chronological order.
            // Another repost must never move a card the reader already saw.
            const QSet<QString> known(previous->cbegin(), previous->cend());
            QHash<QString, QStringList> before;
            QStringList run;
            for (const auto &id : std::as_const(chronological)) {
                if (!known.contains(id)) run.append(id);
                else if (!run.isEmpty()) before.insert(id, std::exchange(run, {}));
            }
            order.clear();
            for (const auto &id : *previous) {
                if (!groups.contains(id)) continue;
                order.append(before.value(id));
                order.append(id);
            }
            order.append(run);
        }
        if (!initial && !loading) opening.invalidate();
        initial = false;
        orders.insert(scope, new QStringList(order.mid(0, 1800)));
    }
    QList<Group> result;
    result.reserve(order.size());
    for (const auto &id : std::as_const(order)) result.append(groups.value(id));
    return result;
}

// A repost can arrive with no embedded original. Reserve its row while the
// existing exact-ID path looks it up, sharing requests with inline quotes.
void Reader::resolveReposts(const QList<Nostr::Event> &visible, int first, int count,
                            QHash<QString, QVariantMap> &attributes, RelayFilters::Filters &filters) {
    constexpr int timeout = 12000;
    lookupDeadline->stop();
    const auto now = lookupClock.elapsed();
    const bool online = active && !cacheError() && !relays.isEmpty()
        && !qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT");
    QSet<QString> wanted;
    for (int i = first; online && i < visible.size() && i < first + count && wanted.size() < 12; ++i) {
        const auto &id = visible.at(i).id;
        if (attributes.value(id).value("gap") != "repost" || exhausted.contains(id)) continue;
        if (missingSince.contains(id) && (!pool->awaiting(id) || now - missingSince.value(id) >= timeout)) {
            exhausted.insert(id);
            continue;
        }
        wanted.insert(id);
        if (!missingSince.contains(id)) missingSince.insert(id, now);
        const int wait = timeout - int(now - missingSince.value(id));
        if (!lookupDeadline->isActive() || wait < lookupDeadline->remainingTime())
            lookupDeadline->start(wait);
        attributes[id]["loading"] = true;
        filters.insert(id, {QJsonObject{{"ids", QJsonArray{id}}}});
    }
    missingSince.removeIf([&](auto it) { return !wanted.contains(it.key()); });
}
