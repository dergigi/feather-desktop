// Adapted from Feather's initialFeedOnly snapshot (MIT, Gigi).
#include "reader.h"
#include "content.h"
#include "delivery.h"
#include "hashtags.h"
#include "linklayout.h"

#include <QDateTime>
#include <QJsonDocument>
#include <algorithm>

namespace {
bool newer(const Nostr::Event &a, const Nostr::Event &b) {
    return a.time != b.time ? a.time > b.time : a.id < b.id;
}
}

static Nostr::Event verifyOriginal(const Nostr::Event &share, Nostr::Event original) {
    if (original.id != share.parent && !share.text.isEmpty())
        original = Nostr::verify(QJsonDocument::fromJson(share.text.toUtf8()).object());
    if (original.id != share.parent || !Content::displayable(original) || Content::collection(original.kind)
        || (share.kind == 6 && original.kind != 1)) return {};
    return original;
}

// The JSON cache is an unordered source of candidates, never a trusted index.
// Remember verification by array offset so a duplicate ID cannot substitute
// different bytes when the rest of the cache is restored in eviction order.
QHash<qsizetype, Nostr::Event> Reader::initialHome(Column &pane, const QJsonArray &events, const QJsonArray &bookmarks) {
    QHash<qsizetype, Nostr::Event> checked;
    const auto verify = [&](qsizetype i) {
        auto it = checked.constFind(i);
        if (it != checked.cend()) return it.value();
        const auto event = Nostr::verify(events.at(i).toObject());
        checked.insert(i, event);
        return event;
    };
    QHash<int, Nostr::Event> latest;
    QHash<QString, qsizetype> originals;
    QList<qsizetype> metadata;
    QList<QPair<qint64, qsizetype>> timeline;
    for (qsizetype i = 0; i < events.size(); ++i) {
        const auto raw = events.at(i).toObject();
        const int kind = raw["kind"].toInt(-1);
        if (kind == 5) {
            const auto request = verify(i);
            if (!request.id.isEmpty()) deletions.put(request);
        } else if (Content::accountList(kind) && raw["pubkey"] == account) {
            const auto event = verify(i);
            if (event.id.isEmpty() || !Content::accountList(event)) continue;
            if (!latest.contains(kind) || newer(event, latest.value(kind))) latest.insert(kind, event);
        } else if (kind == 0) {
            metadata.append(i);
        } else if (kind == 6 || kind == 16 || Content::readable(kind)) {
            if (kind == 1 || kind == 6 || kind == 16)
                timeline.append({raw["created_at"].toInteger(), i});
            if (Content::readable(kind)) originals.insert(raw["id"].toString(), i);
        }
    }

    ActivityStore::Events lists, view;
    for (const auto &event : std::as_const(latest)) lists.insert(event.id, event);
    auto hidden = deletions.resolve(lists);
    const auto scope = audience(lists, hidden);
    auto authors = scope.contacts;
    authors.insert(account);
    authors.subtract(scope.muted);
    std::sort(timeline.begin(), timeline.end(), std::greater<>());
    QList<QString> candidates;
    QSet<QString> people{account};
    int inspected = 0;
    for (const auto &[time, i] : std::as_const(timeline)) {
        if (candidates.size() >= HomeFeed::window || inspected >= 2 * HomeFeed::window) break;
        const auto raw = events.at(i).toObject();
        if (!authors.contains(raw["pubkey"].toString())) {
            if (raw["kind"] != 1 || scope.hashtags.isEmpty()) continue;
            Nostr::Event hint;
            hint.raw = raw;
            if (Hashtags::followed(hint, scope.hashtags).isEmpty()) continue;
        }
        ++inspected;
        const auto event = verify(i);
        if (event.id.isEmpty() || candidates.contains(event.id)) continue;
        if (event.kind == 1) {
            if (!Content::matches(event, "home")) continue;
        } else {
            auto original = verifyOriginal(event, originals.contains(event.parent)
                ? verify(originals.value(event.parent)) : Nostr::Event{});
            if (original.id.isEmpty()) continue;
            if (candidates.size() < 24) people.insert(original.author);
            view.insert(original.id, original);
        }
        if (candidates.size() < 24) people.insert(event.author);
        view.insert(event.id, event);
        candidates.append(event.id);
    }
    if (candidates.isEmpty()) return checked;

    QHash<QString, Nostr::Event> identities;
    for (const auto i : std::as_const(metadata)) {
        if (!people.contains(events.at(i).toObject()["pubkey"].toString())) continue;
        const auto event = verify(i);
        if (event.id.isEmpty()) continue;
        if (!identities.contains(event.author) || newer(event, identities.value(event.author)))
            identities.insert(event.author, event);
    }
    for (const auto &event : std::as_const(identities)) view.insert(event.id, event);
    hidden.unite(deletions.resolve(view));
    const auto now = QDateTime::currentSecsSinceEpoch();
    for (const auto &event : std::as_const(view))
        if (event.expires && event.expires <= now) hidden.insert(event.id);
    applyVisibility(view, scope, hidden);
    for (const auto &profile : std::as_const(identities))
        if (!hidden.contains(profile.id))
            profiles.insert(profile.author, QJsonDocument::fromJson(profile.text.toUtf8()).object());

    QList<Nostr::Event> posts;
    QList<const Nostr::Event *> shares;
    for (const auto &id : std::as_const(candidates)) {
        if (hidden.contains(id)) continue;
        const auto &event = *view.constFind(id);
        if (event.kind == 1) posts.append(event);
        else if (!hidden.contains(event.parent)) shares.append(&event);
    }
    const auto groups = pane.homeFeed.compose(posts, shares, view, {}, false, false);
    if (groups.isEmpty()) return checked;
    pane.homeFeed.remember(groups, view);
    QVariantList items;
    for (const auto &group : groups) {
        const auto &event = *view.constFind(group.id);
        auto item = row(pane, event);
        item["historyTime"] = group.activityTime;
        item["saved"] = bookmarks.contains(event.id);
        item["matchedTags"] = Hashtags::followed(event, scope.hashtags);
        if (!group.reposters.isEmpty()) {
            QVariantList names;
            for (const auto &author : group.reposters) names.append(identity(author));
            item["reposters"] = names;
            item["reposterKey"] = group.reposters.first();
            item["reposter"] = names.first().toMap().value("name");
        }
        LinkLayout::prepare(item, event, LinkLayout::View::Feed);
        items.append(item);
    }
    auto header = identity(account);
    header["self"] = identity(account);
    header["restoring"] = true;
    header["loadingFeed"] = false;
    header["lists"] = scope.lists;
    header["locked"] = scope.locked;
    header["following"] = scope.contacts.values();
    header["muted"] = scope.muted.values();
    header["words"] = scope.words.values();
    header["hashtags"] = scope.hashtags.values();
    header["deliveryUnavailable"] = !delivery->available() && !qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT");
    emit snapshot(pane.id, pane.generation, items, header, false, false, hidden, profiles);
    return checked;
}
