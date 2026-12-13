#include "polls.h"
#include "detectedmedia.h"

#include <QDateTime>
#include <QHostAddress>
#include <QJsonArray>
#include <algorithm>
#include <optional>

namespace {
struct Poll {
    QVariantList options;
    QSet<QString> ids;
    bool multiple = false;
    std::optional<qint64> end;
};

QString tagValue(const QJsonArray &tags, const QString &key) {
    for (const auto &value : tags) {
        const auto fields = value.toArray();
        if (fields.at(0) == key && fields.at(1).isString())
            return fields.at(1).toString();
    }
    return {};
}

QString imageUrl(const QString &source) {
    if (source.size() > 2048) return {};
    const QUrl url(source.trimmed(), QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty()
        || !url.userInfo().isEmpty() || url.port(443) != 443)
        return {};
    return url.toString(QUrl::FullyEncoded);
}

std::optional<Poll> parse(const Nostr::Event &event, const DetectedMedia *media = nullptr) {
    if (event.kind != 1068) return {};
    const auto tags = event.raw["tags"].toArray();
    Poll poll;
    const auto type = tagValue(tags, "polltype");
    if (!type.isNull() && type != "singlechoice" && type != "multiplechoice") return {};
    poll.multiple = type == "multiplechoice";
    const auto end = tagValue(tags, "endsAt");
    if (!end.isNull()) {
        bool valid;
        poll.end = end.toLongLong(&valid);
        if (!valid) return {};
    }

    QHash<QString, QString> descriptions;
    QSet<QString> typed, images;
    int seen = 0;
    for (const auto &value : tags) {
        const auto fields = value.toArray();
        if (fields.at(0) != "imeta") continue;
        if (++seen > 32) break;
        QString url, mime, alt;
        for (const auto &entry : fields) {
            const auto part = entry.toString();
            if (part.startsWith("url ")) url = imageUrl(part.mid(4));
            if (part.startsWith("m ")) mime = part.mid(2).toLower();
            if (part.startsWith("alt ")) alt = part.mid(4, 500);
        }
        if (url.isEmpty()) continue;
        if (!mime.isEmpty()) typed.insert(url);
        if (!alt.isEmpty()) descriptions.insert(url, alt);
        if (mime.startsWith("image/")) images.insert(url);
    }

    static const QSet<QString> formats{"png", "apng", "jpg", "jpeg", "webp", "gif", "avif", "heic", "heif"};
    for (const auto &value : tags) {
        const auto fields = value.toArray();
        if (fields.at(0) != "option") continue;
        // The response must echo exactly the option ID, including any hyphens or whitespace.
        const auto id = fields.at(1).toString(), label = fields.at(2).toString();
        if (id.isEmpty() || id.size() > 256 || id.trimmed().isEmpty() || poll.ids.contains(id)
            || label.trimmed().isEmpty() || std::any_of(id.cbegin(), id.cend(), [](QChar ch) {
                return ch.category() == QChar::Other_Control;
            })) continue;
        poll.ids.insert(id);
        if (poll.ids.size() > 64) return {};
        const auto url = imageUrl(label);
        const auto extension = QUrl(url).path().section('.', -1).toLower();
        const bool image = !url.isEmpty() && (images.contains(url) || formats.contains(extension));
        const auto detected = !image && media && !url.isEmpty() && !typed.contains(url)
            ? media->image(url) : QString();
        poll.options << QVariantMap{{"token", id}, {"label", label}, {"image", image ? url : detected},
                                    {"alt", descriptions.value(url)}};
    }
    if (poll.ids.size() < 2) return {};
    return poll;
}

QStringList choices(const Nostr::Event &vote, const Poll &poll) {
    QStringList ids;
    for (const auto &value : vote.raw["tags"].toArray()) {
        const auto fields = value.toArray();
        if (fields.at(0) != "response") continue;
        const auto id = fields.at(1).toString();
        if (poll.ids.contains(id) && !ids.contains(id)) ids << id;
        // An invalid first answer must not turn a later answer into the vote.
        if (!poll.multiple) break;
    }
    ids.sort();
    return ids;
}
}

QList<QUrl> Polls::relays(const Nostr::Event &event) {
    QList<QUrl> result;
    if (event.kind != 1068) return result;
    for (const auto &value : event.raw["tags"].toArray()) {
        const auto fields = value.toArray();
        if (fields.at(0) != "relay") continue;
        const auto raw = fields.at(1).toString().trimmed();
        if (raw.size() > 2048) continue;
        auto url = QUrl(raw, QUrl::StrictMode);
        const auto host = url.host().toLower();
        QHostAddress ip;
        if (!url.isValid() || url.scheme() != "wss" || !url.userInfo().isEmpty() || url.hasFragment()
            || url.port(443) < 1 || !host.contains('.') || host.endsWith(".local") || host.endsWith(".localhost")
            || host == "damus.io" || host.endsWith(".damus.io") || host == "purplepag.es" || host.endsWith('.')
            || (ip.setAddress(host) && (!ip.isGlobal() || ip.isPrivateUse()))) continue;
        if (url.path() == "/") url.setPath({});
        if (!result.contains(url)) result << url;
        if (result.size() == 8) break;
    }
    return result;
}

QJsonObject Polls::filter(const Nostr::Event &event) {
    const auto poll = parse(event);
    if (!poll) return {};
    QJsonObject filter{{"kinds", QJsonArray{1018}}, {"#e", QJsonArray{event.id}},
                       {"since", event.time}, {"limit", maxResponses}};
    if (poll->end) filter.insert("until", *poll->end);
    return filter;
}

QVariantMap Polls::tally(const Nostr::Event &event, const QHash<QString, Nostr::Event> &cache,
                         const QSet<QString> &hidden, const QString &account,
                         const QHash<QString, QJsonObject> &profiles, const DetectedMedia &media) {
    auto poll = parse(event, &media);
    if (!poll) return {};

    const auto now = QDateTime::currentSecsSinceEpoch();
    QList<const Nostr::Event *> responses;
    for (const auto &item : cache) {
        if (item.kind == 1018 && item.time >= event.time && (!poll->end || item.time <= *poll->end)
            && !hidden.contains(item.id) && (!item.expires || item.expires > now) && item.parent == event.id)
            responses << &item;
    }
    std::sort(responses.begin(), responses.end(), [](const auto *a, const auto *b) {
        return a->time == b->time ? a->id < b->id : a->time > b->time;
    });

    QSet<QString> seen;
    QHash<QString, int> counts;
    QVariantList ballots;
    QStringList selected;
    qint64 previousTime = 0;
    const bool limited = responses.size() >= maxResponses;
    if (limited) responses.resize(maxResponses);
    for (const auto *response : std::as_const(responses)) {
        const auto &author = response->author;
        if (seen.contains(author)) continue;
        seen.insert(author);
        const auto ids = choices(*response, *poll);
        if (author == account) {
            previousTime = response->time;
            selected = ids;
        }
        if (ids.isEmpty()) continue;
        for (const auto &id : ids) ++counts[id];
        const auto profile = profiles.value(author);
        auto name = profile["display_name"].toString().simplified();
        if (name.isEmpty()) name = profile["name"].toString().simplified();
        if (name.isEmpty()) name = Nostr::encode(author, true).left(13) + "…";
        ballots << QVariantMap{{"author", author}, {"name", name.left(100)}, {"choices", ids},
                               {"avatar", imageUrl(profile["picture"].toString())}};
    }
    for (auto &entry : poll->options) {
        auto option = entry.toMap();
        option.insert("count", counts.value(option["token"].toString()));
        entry = option;
    }
    QStringList routes;
    for (const auto &relay : relays(event)) routes << relay.toString(QUrl::FullyEncoded);
    return {{"id", event.id}, {"created", event.time}, {"multiple", poll->multiple}, {"options", poll->options},
            {"endsAt", poll->end ? QVariant(*poll->end) : QVariant()}, {"relays", routes},
            {"ballots", ballots}, {"selected", selected}, {"previousTime", previousTime},
            {"voters", ballots.size()}, {"limited", limited}};
}
