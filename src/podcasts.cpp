#include "podcasts.h"

#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <algorithm>

namespace {
const QString episodeType = QStringLiteral("podcast:item:guid");
const QString showType = QStringLiteral("podcast:guid");

struct Reference {
    QString id, url;
    bool episode;
};

QString fountain(const QUrl &url) {
    if (!url.isValid() || (url.scheme() != "https" && url.scheme() != "http")
        || !url.userInfo().isEmpty() || (url.port(443) != 443 && url.port() != 80)) return {};
    const auto host = url.host();
    if (host != "fountain.fm" && host != "www.fountain.fm" && host != "play.fountain.fm") return {};
    const auto parts = url.path(QUrl::FullyEncoded).split('/', Qt::SkipEmptyParts);
    if (parts.size() != 2) return {};
    const auto page = QUrl::fromPercentEncoding(parts.front().toUtf8());
    const auto id = QUrl::fromPercentEncoding(parts.back().toUtf8());
    static const QRegularExpression validId(R"(\A[A-Za-z0-9_-]{1,128}\z)");
    if ((page != "episode" && page != "show") || !validId.match(id).hasMatch()) return {};
    return "https://fountain.fm/" + page + "/" + id;
}

QString hint(const QString &raw) {
    if (raw.size() > 4096) return {};
    const QUrl url(raw, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty()
        || !url.userInfo().isEmpty() || url.port(443) != 443) return {};
    const auto canonical = fountain(url);
    return canonical.isEmpty() ? url.toString(QUrl::FullyEncoded) : canonical;
}

QList<Reference> tagged(const Nostr::Event &event) {
    const auto tags = event.raw["tags"].toArray();
    // External reactions need a matching lower-case scope, in either tag order.
    QSet<QString> scopes;
    if (event.kind == 17) {
        for (const auto &value : tags) {
            const auto tag = value.toArray();
            if (tag.at(0) != "k") continue;
            const auto key = tag.at(1).toString();
            if (key == showType || key == episodeType) scopes.insert(key);
        }
    }
    QList<Reference> result;
    QSet<QString> seen;
    for (const auto &value : tags) {
        const auto tag = value.toArray();
        if (tag.at(0) != "i" && tag.at(0) != "I") continue;
        const auto id = tag.at(1).toString();
        if (id.size() > 4096 || seen.contains(id)) continue;
        const bool episode = id.startsWith(episodeType + ':');
        const auto &type = episode ? episodeType : showType;
        const auto offset = type.size() + 1;
        if ((!episode && !id.startsWith(showType + ':')) || id.size() <= offset
            || (event.kind == 17 && !scopes.contains(type))) continue;
        auto url = hint(tag.at(2).toString());
        if (url.isEmpty()) url = hint(id.mid(offset));
        result.append({id, url, episode});
        seen.insert(id);
        if (result.size() == 8) break;
    }
    return result;
}

QStringList links(const QString &text) {
    if (!text.contains("fountain.fm", Qt::CaseInsensitive)) return {};
    static const QRegularExpression link(R"((?:https?://|blossom:)[^\s<>]+)", QRegularExpression::CaseInsensitiveOption);
    QStringList urls;
    for (auto it = link.globalMatch(text); it.hasNext() && urls.size() < 2;) {
        auto raw = it.next().captured();
        while (!raw.isEmpty() && QStringLiteral(".,)]!?").contains(raw.back())) raw.chop(1);
        const auto url = fountain(QUrl(raw, QUrl::StrictMode));
        if (!url.isEmpty() && !urls.contains(url)) urls << url;
    }
    return urls;
}

bool eligible(const Nostr::Event &e) {
    return e.kind == 1 || e.kind == 1111 || (e.kind == 17 && e.text.trimmed() != "-");
}
}

QString Podcasts::canonical(const QUrl &url) { return fountain(url); }

QJsonArray Podcasts::kinds() { return {1, 1111, 17}; }

bool Podcasts::matches(const Nostr::Event &event) {
    return eligible(event) && (!tagged(event).isEmpty() || !links(event.text).isEmpty());
}

QVariantMap Podcasts::presentation(const Nostr::Event &event) {
    if (!eligible(event)) return {};
    const auto references = tagged(event);
    const auto shows = std::count_if(references.cbegin(), references.cend(),
                                     [](const Reference &ref) { return !ref.episode; });
    const bool haveEpisodes = shows < references.size();
    // Only a single, unambiguous show can be used as an episode's parent.
    Reference parent{};
    if (haveEpisodes && shows == 1) {
        for (const auto &ref : references) if (!ref.episode) parent = ref;
    }
    QVariantList items;
    QSet<QString> seen;
    QString audio;
    auto append = [&](const Reference &ref, const Reference &feed) {
        const auto key = ref.url.isEmpty() ? ref.id : ref.url;
        if (items.size() >= 2 || seen.contains(key)) return;
        seen.insert(key);
        items << QVariantMap{{"id", ref.id}, {"episode", ref.episode}, {"url", ref.url},
                             {"parentId", feed.id}, {"feedUrl", feed.url}};
        static const QRegularExpression audioFile(R"(\.(mp3|m4a|ogg|opus|aac|wav|flac)\z)",
                                                  QRegularExpression::CaseInsensitiveOption);
        if (audio.isEmpty() && ref.episode && ref.url.size() <= 2048
            && audioFile.match(QUrl(ref.url).path()).hasMatch()) audio = ref.url;
    };
    for (const auto &ref : references) {
        if (!haveEpisodes || ref.episode) append(ref, parent);
    }
    if (items.size() < 2) {
        for (const auto &url : links(event.text)) append({url, url, url.contains("/episode/")}, {});
    }
    if (items.isEmpty()) return {};
    return {{"items", items}, {"audio", audio}, {"author", event.author}, {"id", event.id},
            {"reaction", event.kind == 17}, {"emoji", event.kind == 17 ? event.text.trimmed().left(80) : QString()}};
}
