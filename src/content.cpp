#include "content.h"
#include "catalog.h"
#include "collections.h"
#include "issues.h"
#include "podcasts.h"
#include "relayplan.h"

#include <QRegularExpression>
#include <QUrl>
#include <md4c-html.h>

namespace {
const QMap<QString, QJsonArray> feeds{
    {"home", {1, 6, 16}}, {"hashtags", {1}}, {"photos", {1, 20}}, {"videos", {1, 21, 22, 34235, 34236}},
    {"polls", {1068}}, {"voice", {1222, 1244}}, {"replies", {1, 1111, 1244}}, {"reposts", {6, 16}},
    {"articles", {30023}}, {"recipes", {30023}}, {"highlights", {9802}},
    {"people", {3, 30000}}, {"bookmarks", {10003, 30003}}, {"reactions", {7}},
    {"apps", {32267}}, {"emoji", {30030}}, {"podcasts", Podcasts::kinds()},
    {"issues", {1621}}, {"projects", {30617}}, {"attestations", {31871}},
    {"zaps", {9735, 9321}}, {"notifications", {1, 1111, 1244, 6, 16, 7, 9735, 9321}}, {"profile", {1, 6, 16, 20, 1111}},
    {"search", {1, 20, 21, 22, 30023, 1111}}
};

QString https(const QString &source) {
    if (source.size() > 2048) return {};
    const QUrl url(source, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty() ||
        !url.userInfo().isEmpty() || url.port(443) != 443) return {};
    return source;
}

QString assertionAuthor(QString key) {
    key = key.trimmed().toLower();
    if (key.startsWith("nostr:")) key.remove(0, 6);
    if (Nostr::isId(key)) return key;
    if (!key.startsWith("npub1") && !key.startsWith("nprofile1")) return {};
    const auto ref = Nostr::decode(key);
    return ref.profile ? ref.key : QString{};
}

// An assertion names a subject, never a reply parent. Prefer the first valid
// address even when an exact event reference appears earlier in the tags.
void parseAssertion(Nostr::Event &e) {
    QJsonArray hintTag;
    for (const auto &value : e.raw["tags"].toArray()) {
        const auto tag = value.toArray();
        const auto target = tag.at(1).toString();
        if (tag.at(0) == "a") {
            const auto kind = target.section(':', 0, 0).toInt();
            if (kind < 30000 || kind > 39999 || target.count(':') < 2) continue;
            const auto author = assertionAuthor(target.section(':', 1, 1));
            if (author.isEmpty()) continue;
            e.assertion = QString::number(kind) + ":" + author + ":" + target.section(':', 2);
            e.assertionAuthor = author;
            hintTag = tag;
            break;
        }
        if (tag.at(0) == "e" && e.assertion.isEmpty() && Nostr::isId(target.toLower())) {
            e.assertion = target.toLower();
            e.assertionAuthor = assertionAuthor(tag.at(3).toString());
            hintTag = tag;
        }
    }
    if (e.assertion == e.id || e.assertion == e.address) {
        e.assertion.clear();
        e.assertionAuthor.clear();
        return;
    }
    const auto hint = hintTag.at(2).toString();
    if (!hint.isEmpty()) {
        const auto routes = RelayPlan::parse(QJsonArray{QJsonArray{"r", hint}});
        if (!routes.read.isEmpty()) e.assertionHint = routes.read.first().toString(QUrl::FullyEncoded);
    }
}

QVariantMap attestation(const QMap<QString, QString> &tags) {
    const auto status = tags.value("s");
    const bool known = status == "valid" || status == "invalid" || status == "revoked" || status == "verifying";
    QVariantMap card{{"status", known ? status : QStringLiteral("unknown")}};
    const auto date = [&](const QString &key, const QString &field) {
        const auto raw = tags.value(key);
        bool ok = false;
        const auto seconds = raw.toLongLong(&ok);
        if (ok && raw == raw.trimmed() && seconds >= 0 && seconds <= 253402300799LL) card[field] = seconds;
    };
    date("valid_from", "from");
    date("valid_to", "until");
    return card;
}

QString markdown(const QString &text) {
    QByteArray bytes = text.toUtf8(), out;
    md_html(bytes.constData(), bytes.size(), [](const char *s, MD_SIZE n, void *target) {
        static_cast<QByteArray *>(target)->append(s, n);
    }, &out, MD_FLAG_NOHTML | MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_PERMISSIVEURLAUTOLINKS, 0);
    // Qt rich text must never load a resource named by an untrusted author.
    static const QRegularExpression image("<img [^>]*>");
    return QString::fromUtf8(out).remove(image);
}

QString passage(const Nostr::Event &e) {
    auto context = e.tags.value("context").simplified();
    const auto quote = e.text.simplified();
    int start = context.indexOf(quote);
    if (start < 0) { context = quote; start = 0; }
    return context.left(start).toHtmlEscaped()
        + "<span style='background-color:#f6de74;color:#293945'>" + quote.toHtmlEscaped()
        + "</span>" + context.mid(start + quote.size()).toHtmlEscaped();
}
}

namespace Content {
bool video(int kind) { return kind == 21 || kind == 22 || kind == 34235 || kind == 34236; }

bool readable(int kind) {
    switch (kind) {
    case 1: case 20: case 1068: case 1111: case 1222: case 1244: case 9802: case 30023:
    case 17: case 32267: case 30030: case 30003: case 30000: case 3: case 10003:
    case 1621: case 30617: case 31871: return true;
    default: return video(kind);
    }
}

bool accountList(int kind) {
    return kind == 3 || kind == 10002 || kind == 10000 || kind == 10015 || kind == 30000;
}

bool accountList(const Nostr::Event &e) {
    return accountList(e.kind) && (e.kind != 30000 || e.tags.value("d") == "mute");
}

bool collection(int kind) {
    return kind == 3 || kind == 30000 || kind == 10003 || kind == 30003;
}

bool displayable(const Nostr::Event &e) {
    if (collection(e.kind)) return Collections::matches(e);
    if (e.kind == 32267 || e.kind == 30030) return Catalog::matches(e);
    if (e.kind == 17) return Podcasts::matches(e);
    return readable(e.kind);
}

bool supported(int kind) {
    return readable(kind) || Issues::isStatus(kind) || accountList(kind) || kind == 0 || kind == 5 || kind == 6
        || kind == 7 || kind == 16 || kind == 1018 || kind == 9734 || kind == 9735 || kind == 9321;
}

QJsonArray kinds(const QString &feed) { return feeds.value(feed, QJsonArray{1, 20}); }

bool matches(const Nostr::Event &e, const QString &feed) {
    if (!feeds.value(feed).contains(e.kind)) return false;
    if (feed == "podcasts") return Podcasts::matches(e);
    if (feed == "apps" || feed == "emoji") return Catalog::matches(e);
    if (feed == "people" || feed == "bookmarks") return Collections::matches(e);
    if (feed == "hashtags") {
        for (const auto &value : e.raw["tags"].toArray()) {
            const auto tag = value.toArray();
            if (tag.at(0) == "t" && !tag.at(1).toString().trimmed().isEmpty()) return true;
        }
        return false;
    }
    if (feed == "home") return e.kind == 1 && e.parent.isEmpty();
    if (feed == "photos") return !e.photos.isEmpty();
    if (feed == "videos") return !e.video.isEmpty();
    if (feed == "replies") return !e.parent.isEmpty() || !e.parentAddress.isEmpty();
    if (feed == "articles" || feed == "recipes") return e.recipe == (feed == "recipes");
    return true;
}

void parse(Nostr::Event &e) {
    if (!readable(e.kind)) return;
    QStringList urls;
    QHash<QString, QString> types;
    const bool native = e.kind == 20 || video(e.kind);
    const bool voice = e.kind == 1222 || e.kind == 1244;
    for (const auto &value : e.raw["tags"].toArray()) {
        const auto tag = value.toArray();
        const auto key = tag.at(0).toString(), data = tag.at(1).toString();
        if (e.kind == 31871 && (key == "d" || key == "valid_from" || key == "valid_to")) {
            // An empty string is a valid identifier. A missing value is not.
            if (tag.size() >= 2 && !e.tags.contains(key)) e.tags.insert(key, data);
            continue;
        }
        if (key == "imeta" && types.size() < 32) {
            QString url, mime;
            for (const auto &part : tag) {
                const auto field = part.toString();
                if (field.startsWith("url ")) url = https(field.mid(4));
                if (field.startsWith("m ")) mime = field.mid(2).toLower();
                if (field.startsWith("thumb ") && e.poster.isEmpty()) e.poster = https(field.mid(6));
                if (field.startsWith("image ") && e.poster.isEmpty()) e.poster = https(field.mid(6));
            }
            if (!url.isEmpty()) {
                types.insert(url, mime);
                if (native) urls << url;
            }
        }
        if (key == "t" && (data == "nostrcooking" || data == "zapcooking")) e.recipe = true;
        if (!e.tags.contains(key) && (key == "title" || key == "d" || key == "summary" || key == "image"
            || key == "r" || key == "context" || key == "comment" || key == "name" || key == "s"
            || key == "subject" || key == "description" || key == "url" || key == "web"
            || key == "prep_time" || key == "cook_time" || key == "servings"))
            e.tags.insert(key, data.left(key == "context" ? 8192 : 2048));
    }
    if (e.kind >= 30000) e.address = QString::number(e.kind) + ":" + e.author + ":" + e.tags.value("d");
    if (e.kind == 31871) parseAssertion(e);
    e.recipe = e.kind == 30023 && !e.tags.value("d").isEmpty() && e.recipe;
    if (e.kind == 30023) {
        e.photo = https(e.tags.value("image"));
        if (!e.photo.isEmpty()) e.photos << e.photo;
        auto raw = e.text;
        static const QRegularExpression links(R"(https?://[^\s)<>]+)");
        static const QRegularExpression words(R"([\p{L}\p{N}]+)");
        raw.remove(links);
        int count = 0;
        for (auto it = words.globalMatch(raw); it.hasNext();) { it.next(); ++count; }
        e.minutes = qMax(1, (count + 199) / 200);
        return;
    }
    if (e.kind != 1 && e.kind != 1068 && e.kind != 1111 && !native && !voice) return;
    if (video(e.kind) && urls.isEmpty()) urls << e.tags.value("url");
    static const QRegularExpression link(R"(https://[^\s<>"']+)");
    for (auto it = link.globalMatch(e.text); it.hasNext() && urls.size() < 64;) {
        auto url = it.next().captured();
        while (!url.isEmpty() && QString(".,)]!?").contains(url.back())) url.chop(1);
        urls << url;
    }
    urls.removeDuplicates();
    for (const auto &url : std::as_const(urls)) {
        if (https(url).isEmpty()) continue;
        const auto ext = QUrl(url).path().section('.', -1).toLower();
        const auto mime = types.value(url);
        if (voice || mime.startsWith("audio/") || QStringList{"mp3","ogg","m4a","aac","flac","opus","wav"}.contains(ext)) {
            if (e.audio.isEmpty()) e.audio = url;
        } else if (video(e.kind) || mime.startsWith("video/") || QStringList{"mp4","m4v","mov","webm"}.contains(ext)) {
            if (e.video.isEmpty()) e.video = url;
        } else if ((e.kind == 20 && types.contains(url)) || mime.startsWith("image/") ||
                   QStringList{"png","webp","gif","jpg","jpeg","avif"}.contains(ext)) {
            if (e.photos.size() < 32) e.photos << url;
        }
    }
    if (e.poster.isEmpty()) e.poster = https(e.tags.value("image"));
    e.photo = e.photos.value(0);
}

QVariantMap presentation(const Nostr::Event &e, bool detail) {
    QVariantMap data{{"photos", e.photos}, {"clip", e.video}, {"audio", e.audio}, {"poster", e.poster},
        {"address", e.address}, {"recipe", e.recipe}, {"minutes", e.minutes}};
    const auto &tags = e.tags;
    auto title = tags.value("title", tags.value("name", tags.value("subject")));
    if (e.kind == 31871) {
        data["attestation"] = attestation(tags);
        data["text"] = e.text;
        return data;
    }
    if (e.kind == 1621) {
        data["issue"] = Issues::presentation(e);
        data["title"] = tags.value("subject").trimmed().left(500);
        if (detail) data["rich"] = markdown(e.text);
        else data["text"] = e.text.left(1200).remove(QChar::ObjectReplacementCharacter);
        return data;
    }
    if (collection(e.kind)) {
        data["collection"] = Collections::presentation(e);
        data["text"] = "";
        return data;
    }
    if (e.kind == 32267 || e.kind == 30030) {
        data["catalog"] = Catalog::presentation(e);
        data["text"] = "";
        if (detail && e.kind == 32267) data["rich"] = markdown(e.text);
        return data;
    }
    if (e.kind == 7) {
        const auto reaction = e.text.trimmed();
        data["reaction"] = reaction.isEmpty() || reaction == "+" ? QString("♥")
                         : reaction == "-" ? QString("−") : reaction.left(80);
        data["text"] = "";
        if (reaction.startsWith(':') && reaction.endsWith(':') && reaction.size() > 2) {
            for (const auto &item : e.raw["tags"].toArray()) {
                const auto tag = item.toArray();
                if (tag.at(0) == "emoji" && tag.at(1).toString() == reaction.mid(1, reaction.size() - 2)) {
                    data["reactionImage"] = https(tag.at(2).toString());
                    break;
                }
            }
        }
        return data;
    }
    if ((e.kind == 1 || e.kind == 1111 || e.kind == 17) && Podcasts::matches(e)) {
        const auto podcast = Podcasts::presentation(e);
        data["podcast"] = podcast;
        if (e.audio.isEmpty()) data["audio"] = podcast.value("audio");
        if (e.kind == 17) data["text"] = "";
    }
    if (e.kind == 30023) {
        if (title.isEmpty()) title = e.text.section('\n', 0, 0).remove(QRegularExpression("^#+ *")).left(160);
        const auto summary = tags.value("summary").trimmed();
        if (detail) data["rich"] = markdown(e.text);
        else data["text"] = (summary.isEmpty() ? e.text : summary).left(420).simplified();
        if (e.recipe) {
            data["prep"] = tags.value("prep_time");
            data["cook"] = tags.value("cook_time");
            data["servings"] = tags.value("servings");
        }
    } else if (e.kind == 9802) {
        data["rich"] = passage(e);
        data["comment"] = tags.value("comment");
        data["source"] = https(tags.value("r"));
    } else if (e.kind == 30617) {
        if (title.isEmpty()) title = tags.value("d");
        data["text"] = tags.value("description", e.text);
        data["source"] = https(tags.value("web", tags.value("r")));
        data["status"] = tags.value("s");
    }
    data["title"] = title.left(300);
    return data;
}
}
