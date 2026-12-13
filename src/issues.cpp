// Adapted from Feather's IssueStatus and IssueContent (MIT, Gigi).
#include "issues.h"
#include "relayplan.h"
#include <QtEndian>
#include <utility>

namespace {
template<typename T>
bool newer(const T &candidate, const T &previous) {
    return candidate.time == previous.time ? candidate.id < previous.id : candidate.time > previous.time;
}

QString publicKey(QString value) {
    value = value.trimmed();
    if (value.startsWith("nostr:")) value.remove(0, 6);
    if (Nostr::isId(value.toLower())) return value.toLower();
    if (!value.startsWith("npub1") && !value.startsWith("nprofile1")) return {};
    const auto ref = Nostr::decode(value);
    return ref.profile ? ref.key : QString();
}

QUrl relay(const QString &hint) {
    if (hint.isEmpty() || hint.size() > 512) return {};
    const auto url = RelayPlan::parse({QJsonArray{"r", hint}}).read.value(0);
    return url.host() == "purplepag.es" ? QUrl{} : url;
}
}

namespace Issues {
QString feather() {
    return QStringLiteral("30617:6e468422dfb74a5738702a8823b9b28168abab8655faacb6853cd0ee15deee93:feather");
}

QList<QUrl> grasp() {
    return {QUrl("wss://relay.ngit.dev"), QUrl("wss://gitnostr.com")};
}

bool valid(const QString &address) {
    // Match canonical repository coordinates exactly. Never let a truncated
    // d tag delegate authority to a different repository with the same prefix.
    return address.startsWith("30617:") && address.size() > 71 && address.size() <= 71 + 2048
        && address.at(70) == ':' && Nostr::isId(address.mid(6, 64)) && !address.mid(71).trimmed().isEmpty();
}

bool isStatus(int kind) { return kind >= 1630 && kind <= 1633; }

QStringList repositories(const Nostr::Event &issue) {
    QStringList result;
    if (issue.kind != 1621) return result;
    for (const auto &value : issue.raw["tags"].toArray()) {
        const auto tag = value.toArray();
        if (tag.at(0) != "a") continue;
        const auto address = tag.at(1).toString();
        if (valid(address) && !result.contains(address)) result.append(address);
        if (result.size() == 4) break;
    }
    return result;
}

QStringList hints(const Nostr::Event &issue) {
    const auto allowed = repositories(issue);
    QStringList result;
    for (const auto &value : issue.raw["tags"].toArray()) {
        const auto tag = value.toArray();
        if (tag.at(0) != "a" || !allowed.contains(tag.at(1).toString())) continue;
        const auto url = relay(tag.at(2).toString()).toString();
        if (!url.isEmpty() && !result.contains(url)) result.append(url);
        if (result.size() == 4) break;
    }
    return result;
}

QString link(const Nostr::Event &issue, const QUrl &url) {
    if (issue.kind != 1621 || !Nostr::isId(issue.id) || !Nostr::isId(issue.author)) return {};
    QByteArray data;
    data.append(char(0)).append(char(32)).append(QByteArray::fromHex(issue.id.toLatin1()));
    const auto hint = relay(url.toString()).toEncoded();
    if (!hint.isEmpty() && hint.size() <= 255)
        data.append(char(1)).append(char(hint.size())).append(hint);
    data.append(char(2)).append(char(32)).append(QByteArray::fromHex(issue.author.toLatin1()));
    const auto kind = qToBigEndian(quint32(1621));
    data.append(char(3)).append(char(4)).append(reinterpret_cast<const char *>(&kind), 4);
    return "https://gitworkshop.dev/" + Nostr::encodeBech32("nevent", data);
}

QVariantMap presentation(const Nostr::Event &issue) {
    const auto address = repositories(issue).value(0);
    QString hint;
    bool feature = false;
    for (const auto &value : issue.raw["tags"].toArray()) {
        const auto tag = value.toArray();
        if (tag.at(0) == "a" && !address.isEmpty() && tag.at(1) == address && hint.isEmpty())
            hint = relay(tag.at(2).toString()).toString();
        if (tag.at(0) == "t" && (tag.at(1) == "enhancement" || tag.at(1) == "feature")) feature = true;
    }
    return {{"repository", address}, {"name", address.mid(71, 120)}, {"hint", hint},
            {"feature", feature}, {"link", link(issue, QUrl(hint))}};
}

QJsonObject repositoryFilter(const QString &address) {
    if (!valid(address)) return {};
    return {{"kinds", QJsonArray{30617}}, {"authors", QJsonArray{address.mid(6, 64)}},
            {"#d", QJsonArray{address.mid(71)}}, {"limit", 1}};
}

QJsonObject issueFilter(const QString &address, int limit) {
    if (!valid(address)) return {};
    return {{"kinds", QJsonArray{1621}}, {"#a", QJsonArray{address}}, {"limit", qBound(100, limit, 600)}};
}

Index::Index(const QHash<QString, Nostr::Event> &events, const QSet<QString> &hidden) {
    for (const auto &event : events) {
        if (hidden.contains(event.id)) continue;
        if (event.kind == 30617 && valid(event.address)) {
            const auto previous = announcements.constFind(event.address);
            if (previous == announcements.cend() || newer(event, *previous))
                announcements.insert(event.address, event);
        } else if (isStatus(event.kind)) {
            // A plain mention, reply marker or repository tag cannot change
            // an issue. Only index explicit root references to cached issues.
            QSet<QString> seen;
            for (const auto &value : event.raw["tags"].toArray()) {
                const auto tag = value.toArray();
                if (tag.at(0) != "e" || tag.at(3) != "root") continue;
                const auto id = tag.at(1).toString();
                const auto issue = events.constFind(id);
                if (issue == events.cend() || issue->kind != 1621 || event.time < issue->time || seen.contains(id)) continue;
                seen.insert(id);
                updates[id].append(Status{event.id, event.author, event.time, event.kind});
            }
        }
    }

    for (const auto &repo : std::as_const(announcements)) {
        auto &keys = maintainers[repo.address];
        for (const auto &value : repo.raw["tags"].toArray()) {
            const auto tag = value.toArray();
            if (tag.at(0) != "maintainers") continue;
            for (int i = 1; i < tag.size() && keys.size() < 64; ++i) {
                const auto key = publicKey(tag.at(i).toString());
                if (!key.isEmpty() && !keys.contains(key)) keys.append(key);
            }
            if (keys.size() == 64) break;
        }
    }
}

QStringList Index::authors(const Nostr::Event &issue) const {
    QStringList keys{issue.author};
    const auto addresses = repositories(issue);
    for (const auto &address : addresses) keys.append(address.mid(6, 64));
    for (const auto &address : addresses) keys.append(maintainers.value(address));
    keys.removeDuplicates();
    return keys.mid(0, 64);
}

int Index::status(const Nostr::Event &issue) const {
    const auto found = updates.constFind(issue.id);
    if (found == updates.cend()) return 1630;
    const auto permitted = authors(issue);
    const Status *latest = nullptr;
    // Relay requests may batch unrelated repositories. Check authority
    // independently for each issue, including after a maintainer change.
    for (const auto &event : *found)
        if (permitted.contains(event.author) && (!latest || newer(event, *latest))) latest = &event;
    return latest ? latest->kind : 1630;
}

QList<QUrl> Index::writeRelays(const QString &address) const {
    if (!valid(address)) return {};
    QList<QUrl> routes;
    const auto add = [&](const QUrl &url) {
        if (!url.isEmpty() && !routes.contains(url) && routes.size() < 6) routes.append(url);
    };
    for (const auto &value : announcements.value(address).raw["tags"].toArray()) {
        const auto tag = value.toArray();
        if (tag.at(0) != "relays") continue;
        for (int i = 1; i < tag.size() && routes.size() < 6; ++i) add(relay(tag.at(i).toString()));
    }
    if (address == feather()) {
        for (const auto &url : grasp()) add(url);
    }
    return routes;
}

QList<QUrl> Index::relays(const QString &address, const QStringList &hints) const {
    if (!valid(address)) return {};
    auto routes = writeRelays(address);
    for (const auto &hint : hints) {
        const auto url = relay(hint);
        if (!url.isEmpty() && !routes.contains(url)) routes.append(url);
        if (routes.size() >= 6) break;
    }
    for (const auto &url : grasp())
        if (!routes.contains(url)) routes.append(url);
    return routes.mid(0, 6);
}

QJsonArray Index::statusFilters(const QList<Nostr::Event> &issues) const {
    QJsonArray result;
    QStringList ids;
    QSet<QString> keys;
    const auto flush = [&] {
        if (ids.isEmpty()) return;
        auto ordered = keys.values();
        ordered.sort();
        result.append(QJsonObject{{"kinds", QJsonArray{1630, 1631, 1632, 1633}},
            {"authors", QJsonArray::fromStringList(ordered)}, {"#e", QJsonArray::fromStringList(ids)},
            {"limit", ids.size() == 1 ? 64 : 400}});
        ids.clear();
        keys.clear();
    };
    for (const auto &issue : issues) {
        if (issue.kind != 1621 || ids.contains(issue.id)) continue;
        const auto permitted = authors(issue);
        if (ids.size() >= 40 || keys.size() + permitted.size() > 500) flush();
        ids.append(issue.id);
        for (const auto &key : permitted) keys.insert(key);
    }
    flush();
    return result;
}
}
