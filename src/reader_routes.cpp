#include "reader.h"
#include "blossom.h"
#include <QDateTime>

namespace {
bool timeline(const QString &name) {
    return name == "feed" || name == "older" || name.startsWith("podcast-") || name.startsWith("older-podcast-");
}
}

void Reader::route(Column &pane, RelayPool::Routes &combined,
                   const RelayFilters::Filters &filters, const QHash<QUrl, QSet<QString>> &special,
                   const QStringList &authors, const QString &profile, const QString &threadAuthor,
                   const RelayPlan::List &personal) {
    if (!active || relays.isEmpty() || qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT"))
        return;
    const auto &target = pane.target;
    const auto &mode = pane.mode;
    auto lists = relayBook.lists();
    lists.insert(account, personal);
    const auto unavailable = pool->unavailable();
    RelayPool::Routes routes;
    for (auto it = special.cbegin(); it != special.cend(); ++it) {
        if (unavailable.contains(it.key())) continue;
        for (const auto &name : it.value())
            if (filters.contains(name)) routes[it.key()].insert(name, filters.value(name));
    }

    // A pointer grants its hinted relays only the public lookup requested
    // by the reader. Never add a hint to the general discovery pool.
    const auto pointer = pointers.value(target);
    if (!pointer.relays.isEmpty() && (mode == "thread" || !profile.isEmpty())) {
        QJsonArray tags;
        for (const auto &hint : pointer.relays) tags.append(QJsonArray{"r", hint});
        for (const auto &url : RelayPlan::parse(tags).read.mid(0, 2)) {
            if (unavailable.contains(url)) continue;
            if (!profile.isEmpty()) {
                const auto scoped = RelayFilters::scoped(filters, {profile}, false);
                if (!scoped.isEmpty()) routes[url].insert(scoped);
            } else {
                const auto name = pointer.address.isEmpty() ? target : QStringLiteral("address");
                if (filters.contains(name)) routes[url].insert(name, filters.value(name));
            }
        }
    }

    // Only the base receives a batch of follows. Other authors' relays see
    // just the public requests for their own writers or the selected thread.
    auto sample = following.values();
    sample.sort();
    if (mode == "thread") sample = authors + sample;
    if (!threadAuthor.isEmpty()) sample.prepend(threadAuthor);
    if (!profile.isEmpty()) sample.prepend(profile);
    sample.removeAll(account);
    sample.removeDuplicates();
    auto shared = filters;
    QJsonArray lookups;
    for (int i = 0; i < sample.size(); i += 500) {
        const auto batch = sample.mid(i, 500);
        lookups.append(QJsonObject{{"kinds", QJsonArray{10002}},
            {"authors", QJsonArray::fromStringList(batch)}, {"limit", batch.size()}});
    }
    if (!lookups.isEmpty()) shared.insert("relay-lists", lookups);

    QStringList writers = authors;
    if (mode == "thread") writers = threadAuthor.isEmpty() ? QStringList{} : QStringList{threadAuthor};
    else if (mode == "notifications" || mode == "search" || mode == "lookup" || mode == "saved") writers.clear();
    auto plan = RelayPlan::choose(relays, seedOffset, unavailable, lists, account, writers,
                                        profile, threadAuthor, 12 - routes.size());
    // A second plan can choose outboxes that no longer fit in the
    // shared socket budget. Fall back to the same base coverage used for
    // authors without outboxes. Never transfer their filters to another
    // column's special relays, even if those slots are already open.
    if (!combined.isEmpty()) {
        QSet<QUrl> reserved(combined.keyBegin(), combined.keyEnd());
        const auto reserve = [&](const QUrl &url) {
            if (reserved.size() < 12) reserved.insert(url);
            return reserved.contains(url);
        };
        for (const auto &url : plan.base) reserve(url);
        auto hints = routes.keys();
        std::sort(hints.begin(), hints.end());
        for (const auto &url : hints)
            if (!reserve(url)) routes.remove(url);
        auto candidates = plan.authors.keys();
        std::sort(candidates.begin(), candidates.end());
        QSet<QString> assigned;
        for (const auto &url : candidates) {
            if (!reserve(url)) {
                plan.authors.remove(url);
                continue;
            }
            for (const auto &key : *plan.authors.constFind(url)) assigned.insert(key);
        }
        for (const auto &key : std::as_const(writers)) {
            if (assigned.contains(key)) continue;
            for (const auto &url : plan.base)
                if (reserved.contains(url)) plan.authors[url].append(key);
        }
    }
    const auto &base = plan.base;
    if (pane.id == focusedColumn) this->base = base;
    QList<QUrl> inbox;
    for (const auto &url : personal.read)
        if (plan.authors.contains(url)) inbox.append(url);
    if (inbox.isEmpty()) inbox = base;

    // Slice only author-constrained timeline requests. Global hashtags,
    // activity, directory and account requests keep their base coverage.
    for (auto it = filters.cbegin(); it != filters.cend(); ++it)
        if (timeline(it.key()) && it.value().at(0).toObject().contains("authors"))
            shared.remove(it.key());
    // Scoped issue requests are already routed to repository-specific relays.
    shared.removeIf([](auto it) {
        return it.key().startsWith("issue-scope-") || it.key() == "issue-discovery" || it.key() == "app-discovery";
    });
    shared.remove("app-activity"); // base relays already receive these IDs via activity and undos
    shared.remove("notifications");
    shared.remove("older-notifications");

    for (auto it = plan.authors.cbegin(); it != plan.authors.cend(); ++it) {
        const auto &url = it.key();
        const bool threadWriter = mode == "thread" && it.value().contains(threadAuthor);
        auto requests = RelayFilters::scoped(filters, it.value(), plan.replies.contains(url) || threadWriter);
        if (threadWriter && filters.contains(target))
            requests.insert(target, filters.value(target));
        if (base.contains(url)) {
            requests.insert(shared);
        } else if (personal.read.contains(url) || personal.write.contains(url)) {
            for (const auto &name : {"contacts", "relays", "my-reactions"})
                requests.insert(name, filters.value(name));
        }
        if (inbox.contains(url)) {
            for (const auto &name : {"notifications", "older-notifications"})
                if (filters.contains(name)) requests.insert(name, filters.value(name));
        }
        if (!requests.isEmpty()) routes[url].insert(requests);
    }
    // Additional writers only see delete requests for their own authors.
    int remaining = 8 - base.size();
    const auto watched = filters.value("deletions").at(0).toObject()["#e"].toArray();
    auto candidates = plan.authors.keys();
    std::sort(candidates.begin(), candidates.end());
    for (const auto &url : std::as_const(candidates)) {
        if (!remaining || watched.isEmpty()) break;
        if (base.contains(url)) continue;
        QJsonArray ids, addresses;
        for (const auto &id : watched) {
            const auto event = cache.value(id.toString());
            if (!plan.authors.value(url).contains(event.author)) continue;
            ids.append(id);
            if (!event.address.isEmpty() && !addresses.contains(event.address)) addresses.append(event.address);
        }
        if (ids.isEmpty()) continue;
        QJsonArray requests{QJsonObject{{"kinds", QJsonArray{5}}, {"#e", ids}, {"limit", 128}}};
        if (!addresses.isEmpty())
            requests.append(QJsonObject{{"kinds", QJsonArray{5}}, {"#a", addresses}, {"limit", 128}});
        routes[url].insert("deletions", requests);
        --remaining;
    }
    if (mode == "thread" && filters.contains("children")) {
        // Use spare slots for the branch authors' inboxes and outboxes.
        // Never send the account or another column's requests to a branch relay.
        QSet<QUrl> occupied(combined.keyBegin(), combined.keyEnd());
        for (auto it = routes.cbegin(); it != routes.cend(); ++it) occupied.insert(it.key());
        int added = 0;
        for (const auto &author : authors) {
            const auto list = lists.value(author);
            const auto candidates = list.read + list.write;
            for (const auto &url : candidates) {
                if (unavailable.contains(url)) continue;
                if (!occupied.contains(url)) {
                    if (added >= 3 || occupied.size() >= 12) continue;
                    if (url != list.read.value(0) && url != list.write.value(0)) continue;
                    occupied.insert(url);
                    ++added;
                }
                routes[url].insert("children", filters.value("children"));
            }
        }
        if (filters.contains("thread-deletions")) {
            for (auto &requests : routes)
                if (requests.contains("children"))
                    requests.insert("thread-deletions", filters.value("thread-deletions"));
        }
    }
    // Distinguish late EOSEs from the previous page when the reader moves on.
    if (pane.until) {
        for (auto &requests : routes) {
            for (const auto &name : requests.keys())
                if (name.startsWith("older")) requests.insert(name + ":" + QString::number(pane.until), requests.take(name));
        }
    }
    // A logical feed can contain many 500-author filters. Keep them on
    // separate requests so a large follow list cannot overflow a relay message.
    // Split after scoping, including dedicated catalog and repository routes.
    for (auto &requests : routes) {
        for (const auto &name : requests.keys()) {
            const auto group = requests.value(name);
            if (group.size() <= 1 || !(timeline(name) || name.startsWith("older:")
                || name == "relay-lists"
                || name == "issue-discovery" || name == "app-discovery")) continue;
            if (!group.first().toObject().contains("authors")) continue;
            // Each profile filter names the same single author. Keep all kinds
            // on one subscription, including when fetching an older page.
            if (!profile.isEmpty() && (name == "feed" || name.startsWith("older:"))) continue;
            requests.insert(name, {group.first()});
            for (int i = 1; i < group.size(); ++i)
                requests.insert(name + "/batch-" + QString::number(i), {group.at(i)});
        }
    }
    // Scope first, merge second. In particular a profile relay must never
    // receive another column's inbox or home filter.
    RelayPool::include(combined, routes, pane.id);
}

void Reader::reconcile(RelayPool::Routes &routes, const RelayPlan::List &personal) {
    if (!active || relays.isEmpty() || qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) return;
    const auto unavailable = pool->unavailable();
    auto lists = relayBook.lists();
    lists.insert(account, personal);
    blossom->routes(routes, lists, base, unavailable);

    // Pack relays receive only the exact public sets they were named for.
    // Allocate spare sockets last, so this cannot displace reading routes.
    int spare = qBound(0, 12 - int(routes.size()), 2);
    QHash<QUrl, QJsonArray> packs;
    for (const auto &pack : std::as_const(emojiCollection.packs)) {
        const auto request = pack.filter();
        auto destinations = base;
        if (!pack.hint.isEmpty()) destinations.append(pack.hint);
        destinations.append(lists.value(pack.author).write.mid(0, 2));
        QSet<QUrl> seen;
        for (const auto &url : std::as_const(destinations)) {
            if (seen.contains(url) || unavailable.contains(url) || url.host() == "purplepag.es") continue;
            seen.insert(url);
            if (!routes.contains(url) && !packs.contains(url)) {
                if (!spare) continue;
                --spare;
            }
            packs[url].append(request);
        }
    }
    for (auto it = packs.cbegin(); it != packs.cend(); ++it) {
        // Keep identifiers paired with their authors, never a cross-product.
        QJsonArray group;
        int number = 0;
        for (const auto &request : it.value()) {
            group.append(request);
            if (group.size() == 4) {
                routes[it.key()].insert("emoji-packs-" + QString::number(number++), group);
                group = {};
            }
        }
        if (!group.isEmpty()) routes[it.key()].insert("emoji-packs-" + QString::number(number), group);
    }
    // Share a fixed window across columns. Retire the optional route on
    // the next planning pass even if the relay never finishes its snapshot.
    const auto tabs = categories.value(QString{});
    const bool needTopics = !tabs.contains("hashtags");
    const bool needRecipes = !tabs.contains("recipes");
    const auto now = QDateTime::currentSecsSinceEpoch();
    if (tabs.contains("home") && (needTopics || needRecipes)
        && (!discoveryUntil || now < discoveryUntil + 30)) {
        if (!discoveryUntil) discoveryUntil = now;
        const QJsonObject topics{{"kinds", QJsonArray{1}}, {"since", discoveryUntil - 86400},
                                 {"until", discoveryUntil}, {"limit", 80}};
        const QJsonObject recipes{{"kinds", QJsonArray{30023}}, {"until", discoveryUntil},
                                  {"#t", QJsonArray{"zapcooking", "nostrcooking"}}, {"limit", 8}};
        const QUrl pantry("wss://pantry.zap.cooking");
        auto destinations = base;
        if (needRecipes && !destinations.contains(pantry) && !unavailable.contains(pantry)
            && (routes.contains(pantry) || routes.size() < 12)) destinations.append(pantry);
        for (const auto &url : std::as_const(destinations)) {
            if (url != pantry && !routes.contains(url)) continue;
            QJsonArray sample;
            if (url != pantry && needTopics) sample.append(topics);
            if (needRecipes && (url == pantry || base.indexOf(url) < 2)) sample.append(recipes);
            if (!sample.isEmpty()) routes[url].insert("discover-public", sample);
        }
    }
    // Each route already contains only the authors allowed on that relay.
    // Share profile lookups across columns, independent of focus order.
    for (auto &requests : routes) {
        QSet<QString> people;
        for (const auto &name : requests.keys()) {
            if (name != "profiles" && !name.startsWith("profiles|")) continue;
            for (const auto &entry : requests.take(name))
                for (const auto &key : entry.toObject()["authors"].toArray())
                    people.insert(key.toString());
        }
        auto keys = people.values();
        keys.sort();
        for (int i = 0; i < keys.size(); i += 500) {
            const auto group = keys.mid(i, 500);
            const auto name = i ? "profiles/batch-" + QString::number(i / 500) : QStringLiteral("profiles");
            requests.insert(name, {QJsonObject{{"kinds", QJsonArray{0}},
                {"authors", QJsonArray::fromStringList(group)}, {"limit", group.size()}}});
        }
    }
    pool->reconcile(routes);
}
