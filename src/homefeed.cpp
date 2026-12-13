#include "homefeed.h"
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
    orders.clear();
    opening.invalidate();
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
