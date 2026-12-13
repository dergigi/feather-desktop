// Adapted from Feather's Outbox, RelayDefaults and FeatherRepository (MIT, Gigi).
#include "relayplan.h"

#include <QHostAddress>
#include <QMap>
#include <QRegularExpression>
#include <algorithm>
#include <utility>

namespace RelayPlan {
QUrl canonical(QUrl url) {
    // Relay hints come from signed but untrusted events. Only accept ordinary
    // public host names, TLS on the standard port, and simple path segments.
    static const QRegularExpression domain(
        R"(\A(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+[a-z]{2,63}\z)");
    static const QRegularExpression privateName(
        R"((?:^|\.)(?:damus\.io|local|localhost|localdomain|internal|intranet|lan|home|arpa|onion|i2p|alt|invalid|test|example)\z)");
    static const QRegularExpression path(
        R"(\A(?:/(?!\.{1,2}(?:/|$))[a-zA-Z0-9._~-]{1,128})*/?\z)");
    const auto host = url.host();
    if (!url.isValid() || url.scheme() != "wss" || url.port(443) != 443 ||
        url.authority().contains('@') || url.hasQuery() || url.hasFragment() ||
        host.size() > 253 || !domain.match(host).hasMatch() || privateName.match(host).hasMatch() ||
        !QHostAddress(host).isNull() || !path.match(url.path(QUrl::FullyEncoded)).hasMatch() ||
        url.toEncoded().size() > 512) return {};
    url.setPort(-1);
    if (url.path() == "/") url.setPath({});
    return url;
}
}

QList<QUrl> RelayPlan::seeds() {
    return {QUrl("wss://relay.snort.social"), QUrl("wss://nos.lol"),
            QUrl("wss://relay.primal.net"), QUrl("wss://offchain.pub"),
            QUrl("wss://relay.nostr.band"), QUrl("wss://nostr.oxtr.dev"),
            QUrl("wss://relay.minibits.cash"), QUrl("wss://nostr.mom"),
            QUrl("wss://nostr.bitcoiner.social"), QUrl("wss://relay.nostr.bg"),
            QUrl("wss://relay.nostr.com.au"), QUrl("wss://nostr.plebchain.org")};
}

RelayPlan::List RelayPlan::parse(const QJsonArray &tags) {
    List result;
    QSet<QUrl> writers;
    for (const auto &value : tags) {
        const auto tag = value.toArray();
        if (tag.at(0) != "r" || !tag.at(1).isString()) continue;
        const bool read = tag.size() == 2 || tag.at(2) == "read";
        const bool write = tag.size() == 2 || tag.at(2) == "write";
        if (!read && !write) continue;
        const auto raw = tag.at(1).toString().trimmed();
        if (raw.size() > 512) continue;
        const auto url = canonical(QUrl(raw, QUrl::StrictMode));
        if (url.isEmpty()) continue;
        if (read && result.read.size() < 4 && !result.read.contains(url)) result.read.append(url);
        if (write && !writers.contains(url)) {
            writers.insert(url);
            result.write.append(url);
        }
    }
    return result;
}

RelayPlan::Plan RelayPlan::choose(const QList<QUrl> &seeds, int offset, const QSet<QUrl> &unavailable,
                                  const QHash<QString, List> &lists, const QString &account,
                                  const QStringList &authors, const QString &profile,
                                  const QString &threadAuthor, int capacity) {
    Plan plan;
    if (seeds.isEmpty() || capacity <= 0) return plan;
    capacity = qMin(12, capacity);
    QSet<QUrl> cooling;
    for (const auto &url : unavailable) cooling.insert(canonical(url));
    QHash<QUrl, QUrl> checked;
    const auto usable = [&](const QList<QUrl> &urls) {
        QList<QUrl> result;
        QSet<QUrl> seen;
        for (const auto &raw : urls) {
            auto it = checked.constFind(raw);
            if (it == checked.cend()) it = checked.insert(raw, canonical(raw));
            const auto &url = it.value();
            if (url.isEmpty() || cooling.contains(url) || seen.contains(url)) continue;
            seen.insert(url);
            result.append(url);
        }
        return result;
    };
    const auto start = (offset % seeds.size() + seeds.size()) % seeds.size();
    const auto rotated = usable(seeds.mid(start) + seeds.first(start));
    const auto own = lists.value(account);
    const auto personal = usable(own.read + own.write);
    const int baseLimit = qMin(capacity, 4);
    // Keep at least one discovery seed. Overlap between a seed and an
    // account relay should not reduce the number of usable base routes.
    const int personalLimit = rotated.isEmpty() ? baseLimit : baseLimit - 1;
    plan.base = personal.mid(0, personalLimit);
    for (const auto &urls : {rotated, personal}) {
        for (const auto &url : urls) {
            if (plan.base.size() >= baseLimit) break;
            if (!plan.base.contains(url)) plan.base.append(url);
        }
    }

    const int limit = qMin(capacity, int(plan.base.size()) + 8);
    QSet<QUrl> selected(plan.base.cbegin(), plan.base.cend());
    auto prioritize = [&](const QList<QUrl> &urls, int count) {
        for (const auto &url : urls) {
            if (count-- == 0 || selected.size() >= limit) break;
            selected.insert(url);
        }
    };
    const auto thread = lists.value(threadAuthor);
    const auto inbox = usable(thread.read);
    prioritize(usable(own.write), 2);
    prioritize(usable(lists.value(profile).write), 2);
    prioritize(inbox, 2);
    prioritize(usable(thread.write), 2);
    prioritize(personal, 4);

    // Score each candidate by the number of authors still below two routes.
    // QMap order provides deterministic ties independent of the hash seed.
    QStringList keys = authors;
    keys.removeAll(QString());
    keys.removeDuplicates();
    QMap<QUrl, QList<int>> candidates;
    QList<QList<QUrl>> outboxes;
    QList<int> coverage(keys.size(), 0);
    for (int i = 0; i < keys.size(); ++i) {
        const auto routes = usable(lists.value(keys.at(i)).write);
        outboxes.append(routes);
        if (selected.size() >= limit) continue;
        for (const auto &url : routes) {
            if (selected.contains(url)) ++coverage[i];
            else candidates[url].append(i);
        }
    }
    while (selected.size() < limit) {
        auto best = candidates.end();
        qsizetype score = 0;
        for (auto it = candidates.begin(); it != candidates.end(); ++it) {
            const auto count = std::count_if(it->cbegin(), it->cend(), [&](int i) { return coverage.at(i) < 2; });
            if (count > score) {
                best = it;
                score = count;
            }
        }
        if (best == candidates.end()) break;
        selected.insert(best.key());
        for (int i : best.value()) ++coverage[i];
        candidates.erase(best);
    }

    for (const auto &url : std::as_const(selected)) plan.authors.insert(url, {});
    for (int i = 0; i < keys.size(); ++i) {
        int assigned = 0;
        for (const auto &url : outboxes.at(i)) {
            if (!selected.contains(url)) continue;
            plan.authors[url].append(keys.at(i));
            if (++assigned == 2) break;
        }
        if (!assigned)
            for (const auto &url : std::as_const(plan.base)) plan.authors[url].append(keys.at(i));
    }
    plan.replies = plan.base;
    for (const auto &url : inbox)
        if (selected.contains(url) && !plan.replies.contains(url)) plan.replies.append(url);
    return plan;
}
