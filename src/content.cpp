#include "content.h"
#include "blossom.h"
#include "catalog.h"
#include "collections.h"
#include "issues.h"
#include "projects.h"
#include "podcasts.h"
#include "relayplan.h"

#include <QRegularExpression>
#include <QStringTokenizer>
#include <QUrl>
#include <QXmlStreamReader>
#include <cmath>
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

// Use the original reference for metadata matching, caching and sharing.
// Web destinations and emoji definitions continue to require plain HTTPS.
QString mediaSource(const QString &source) {
    if (source.startsWith("blossom:")) return Blossom::Source(source).valid() ? source : QString();
    return https(source);
}

// A voice note names exactly one recording. Match the complete signed URL,
// including its query string, before using any metadata about that recording.
void parseVoice(Nostr::Event &e) {
    e.audio = mediaSource(e.text.trimmed());
    const auto url = "url " + e.audio;
    bool matched = false;
    QString image, thumb;
    for (const auto &value : e.raw["tags"].toArray()) {
        const auto tag = value.toArray();
        const auto key = tag.at(0).toString();
        if (key == "imeta" && !matched && !e.audio.isEmpty() && tag.contains(url)) {
            matched = true;
            for (const auto &part : tag) {
                const auto field = part.toString();
                if (field.startsWith("duration ")) e.tags["duration"] = field.mid(9, 64);
                if (field.startsWith("waveform ")) e.tags["waveform"] = field.mid(9, 4096);
                if (field.startsWith("image ")) image = mediaSource(field.mid(6));
                if (field.startsWith("thumb ")) thumb = mediaSource(field.mid(6));
            }
        } else if (key == "title" && !e.tags.contains(key)) {
            e.tags.insert(key, tag.at(1).toString().left(300));
        } else if (key == "duration" && !e.tags.contains(key)) {
            e.tags.insert(key, tag.at(1).toString().left(64));
        } else if (key == "image" && !e.tags.contains(key)) {
            e.tags.insert(key, mediaSource(tag.at(1).toString()));
        }
    }
    e.poster = e.tags.value("image");
    if (e.poster.isEmpty()) e.poster = image.isEmpty() ? thumb : image;
}

QVariantList voiceWaveform(const QString &waveform) {
    QVariantList samples;
    int count = 0;
    for (const auto token : QStringView(waveform).tokenize(u' ')) {
        if (++count > 100) break;
        bool ok = false;
        const float amplitude = token.toFloat(&ok);
        if (ok && std::isfinite(amplitude) && amplitude >= 0) samples.append(amplitude);
    }
    return samples;
}

double videoRatio(const QString &dim) {
    static const QRegularExpression dimensions(R"(^([0-9]{1,5})[xX]([0-9]{1,5})$)");
    const auto match = dimensions.match(dim);
    if (!match.hasMatch()) return 0;
    const auto width = match.capturedView(1).toInt(), height = match.capturedView(2).toInt();
    if (!width || !height || width > 65535 || height > 65535) return 0;
    // Reject pathological layout sizes while retaining portrait aspect ratios.
    const double ratio = double(width) / height;
    return ratio >= 1. / 16 && ratio <= 16 ? ratio : 0;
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

// MD4C emits the visible label of a link as character data, and puts
// image descriptions and destinations in attributes. Reading just the
// characters keeps the preview plain and never requests external resources.
QString articleExcerpt(QString text) {
    const auto bytes = text.left(2000).remove(QChar::ObjectReplacementCharacter).toUtf8();
    QByteArray html("<article>");
    md_html(bytes.constData(), bytes.size(), [](const char *s, MD_SIZE n, void *target) {
        auto &out = *static_cast<QByteArray *>(target);
        out.append(s, qMin(32768 - out.size(), qsizetype(n)));
    }, &html, MD_FLAG_NOHTML | MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_PERMISSIVEURLAUTOLINKS,
        MD_HTML_FLAG_XHTML);
    html += "</article>";
    QXmlStreamReader xml(html);
    QString plain;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isCharacters()) plain += xml.text();
        else if (xml.isEndElement() && (xml.name() == u"br" || xml.name() == u"img"
                                       || xml.name() == u"td" || xml.name() == u"th")) plain += ' ';
    }
    return plain.simplified();
}

QString articleHeading(const QString &body) {
    static const QRegularExpression first(R"((?m)^[^\S\n]*\S[^\n]*)");
    const auto line = first.match(body).capturedView().trimmed();
    return articleExcerpt(line.left(2000).toString()).left(160);
}

}

namespace Content {
QVariantMap markdown(const QString &text, const QVariantList *allowed) {
    QByteArray bytes = text.toUtf8(), out;
    md_html(bytes.constData(), bytes.size(), [](const char *s, MD_SIZE n, void *target) {
        static_cast<QByteArray *>(target)->append(s, n);
    }, &out, MD_FLAG_NOHTML | MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_PERMISSIVEURLAUTOLINKS, MD_HTML_FLAG_XHTML);
    // Qt only gets local spacers. All remote images go through the same provider as photos.
    const auto html = QString::fromUtf8(out).remove(QChar::ObjectReplacementCharacter);
    static const QRegularExpression image("<img [^>]*>");
    QString rich;
    QVariantList figures;
    QSet<QString> permitted;
    if (allowed)
        for (const auto &entry : *allowed) permitted.insert(entry.toMap().value("url").toString());
    qsizetype start = 0;
    for (auto it = image.globalMatch(html); it.hasNext();) {
        const auto match = it.next();
        rich += QStringView(html).mid(start, match.capturedStart() - start);
        start = match.capturedEnd();
        QXmlStreamReader reader(match.captured());
        if (!reader.readNextStartElement()) continue;
        const auto attrs = reader.attributes();
        const auto url = mediaSource(attrs.value("src").toString());
        const auto alt = attrs.value("alt").toString().left(500);
        if (url.isEmpty() || figures.size() >= 32 || (allowed && !permitted.contains(url))) {
            rich += alt.toHtmlEscaped();
            continue;
        }
        figures.append(QVariantMap{{"url", url}, {"alt", alt}});
        rich += "<img src='qrc:/icons/inline-box.svg'>";
    }
    rich += QStringView(html).mid(start);
    return {{"rich", rich}, {"markdown", true}, {"figures", figures}};
}

bool video(int kind) { return kind == 21 || kind == 22 || kind == 34235 || kind == 34236; }

bool voice(int kind) { return kind == 1222 || kind == 1244; }

bool hlsMime(const QString &mime) {
    return mime == "application/x-mpegurl" || mime == "application/vnd.apple.mpegurl";
}

bool readable(int kind) {
    switch (kind) {
    case 1: case 20: case 1068: case 1111: case 1222: case 1244: case 9802: case 30023:
    case 17: case 32267: case 30030: case 30003: case 30000: case 3: case 10003:
    case 1621: case 30617: case 31871: return true;
    default: return video(kind);
    }
}

bool accountList(int kind) {
    return kind == 3 || kind == 10002 || kind == 10000 || kind == 10015 || kind == 10030 || kind == 30000;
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
        || kind == 7 || kind == 16 || kind == 10063 || kind == 1018 || kind == 9734 || kind == 9735 || kind == 9321;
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
    if (feed == "replies") return e.kind == 1111 || e.kind == 1244 || !e.parent.isEmpty();
    if (feed == "articles" || feed == "recipes") return e.recipe == (feed == "recipes");
    return true;
}

void parse(Nostr::Event &e) {
    // The signed envelope stays intact in the reader cache. This list has
    // no displayable body and only its public tags are used by the picker.
    if (e.kind == 10030) e.text.clear();
    if (!readable(e.kind)) return;
    if (voice(e.kind)) return parseVoice(e);
    QStringList urls;
    QHash<QString, QString> types, posters, descriptions;
    QHash<QString, double> ratios;
    const bool native = e.kind == 20 || video(e.kind);
    for (const auto &value : e.raw["tags"].toArray()) {
        const auto tag = value.toArray();
        const auto key = tag.at(0).toString(), data = tag.at(1).toString();
        if (e.kind == 31871 && (key == "d" || key == "valid_from" || key == "valid_to")) {
            // An empty string is a valid identifier. A missing value is not.
            if (tag.size() >= 2 && !e.tags.contains(key)) e.tags.insert(key, data);
            continue;
        }
        if (key == "imeta" && types.size() < 32) {
            QString url, mime, image, thumb, dim, alt;
            for (const auto &part : tag) {
                const auto field = part.toString();
                if (field.startsWith("url ")) url = mediaSource(field.mid(4));
                if (field.startsWith("m ")) mime = field.mid(2).section(';', 0, 0).trimmed().toLower();
                if (field.startsWith("thumb ")) thumb = mediaSource(field.mid(6));
                if (field.startsWith("image ")) image = mediaSource(field.mid(6));
                if (field.startsWith("alt ")) alt = field.mid(4, 500).trimmed();
                if (field.startsWith("dim ") && field.size() <= 20) dim = field.mid(4).trimmed();
            }
            if (!url.isEmpty()) {
                types.insert(url, mime);
                posters.insert(url, image.isEmpty() ? thumb : image);
                descriptions.insert(url, alt);
                ratios.insert(url, videoRatio(dim));
                if (native) urls << url;
            }
        }
        if (key == "t" && (data == "nostrcooking" || data == "zapcooking")) e.recipe = true;
        if (!e.tags.contains(key) && (key == "title" || key == "d" || key == "summary" || key == "image"
            || key == "r" || key == "context" || key == "comment" || key == "name" || key == "s"
            || key == "subject" || key == "description" || key == "url" || key == "web"
            || key == "prep_time" || key == "cook_time" || key == "servings")) {
            if (key == "url" || key == "image") {
                if (data.size() <= 8192) e.tags.insert(key, data);
            } else if (e.kind == 9802 && (key == "context" || key == "comment")) {
                e.tags.insert(key, data);
            } else e.tags.insert(key, data.left(key == "context" ? 8192 : 2048));
        }
    }
    if (e.kind >= 30000) e.address = QString::number(e.kind) + ":" + e.author + ":" + e.tags.value("d");
    if (e.kind == 31871) parseAssertion(e);
    e.recipe = e.kind == 30023 && !e.tags.value("d").isEmpty() && e.recipe;
    if (e.kind == 30023) {
        e.photo = mediaSource(e.tags.value("image"));
        if (!e.photo.isEmpty()) e.photos << e.photo;
        // Prepare the display copy once on the worker. The original signed
        // tags and complete Markdown body remain available in e.raw and e.text.
        const auto summary = e.tags.value("summary").trimmed();
        e.tags["summary"] = articleExcerpt(summary.isEmpty() ? e.text : summary);
        if (e.recipe) return;
        auto raw = e.text;
        static const QRegularExpression images(
            R"md(!\[[^\[\]\n]*\]\((?:https?://|blossom:)[^\s)]+(?:\s+"[^"]*")?\))md");
        static const QRegularExpression links(R"((?:https?://|blossom:)[^\s)<>]+)");
        static const QRegularExpression words(R"([\p{L}\p{N}]+(?:['’][\p{L}\p{N}]+)*)");
        raw.remove(images).remove(links);
        int count = 0;
        for (auto it = words.globalMatch(raw); it.hasNext();) { it.next(); ++count; }
        e.minutes = qMax(1, (count + 199) / 200);
        return;
    }
    if (e.kind != 1 && e.kind != 1068 && e.kind != 1111 && !native) return;
    const auto legacyVideo = video(e.kind) && urls.isEmpty() ? e.tags.value("url") : QString();
    if (!legacyVideo.isEmpty()) urls << legacyVideo;
    // Consume every reference as a whole, including an unescaped https://
    // inside an xs parameter. A server hint alone is never an attachment.
    static const QRegularExpression link(R"((?:https?://|blossom:)[^\s<>"']+)", QRegularExpression::CaseInsensitiveOption);
    for (auto it = link.globalMatch(e.text); it.hasNext() && urls.size() < 64;) {
        auto url = it.next().captured();
        while (!url.isEmpty() && QStringLiteral(".,)]!?…").contains(url.back())) url.chop(1);
        urls << url;
    }
    urls.removeDuplicates();
    for (const auto &url : std::as_const(urls)) {
        QString ext;
        if (url.startsWith("blossom:")) {
            const Blossom::Source blob(url);
            if (!blob.valid()) continue;
            ext = blob.extension;
        } else {
            if (https(url).isEmpty()) continue;
            ext = QUrl(url).path().section('.', -1).toLower();
        }
        const auto mime = types.value(url);
        // Prefer signed imeta types over extensions. On ordinary notes, only
        // metadata matching the URL in the body can supply a poster.
        const bool image = mime.startsWith("image/");
        const bool playlist = hlsMime(mime);
        const bool movie = mime.startsWith("video/") || playlist;
        const bool audio = mime.startsWith("audio/");
        const bool inferred = !image && !movie && !audio;
        using Media = Nostr::Event::Attachment;
        Media item{Media::Unknown, url, {}, posters.value(url), descriptions.value(url), ratios.value(url)};
        if (audio || (inferred && QStringList{"mp3","ogg","oga","m4a","aac","flac","opus","wav","aiff","aif","amr"}.contains(ext))) {
            item.kind = Media::Audio;
        } else if (image || (inferred && QStringList{"png","webp","gif","jpg","jpeg","avif"}.contains(ext))) {
            item.kind = Media::Photo;
        } else if (movie || QStringList{"mp4","m4v","mov","webm","m3u8"}.contains(ext)
                   || (video(e.kind) && (types.contains(url) || url == legacyVideo))) {
            item.kind = Media::Video;
            item.hls = playlist || ext == "m3u8";
        } else if (e.kind == 20 && types.contains(url)) {
            item.kind = Media::Photo;
        } else if (mime.isEmpty() && !url.startsWith("blossom:")) {
            item.lookup = QUrl(url).toString(QUrl::FullyEncoded | QUrl::RemoveFragment);
        } else continue;
        e.attachments.append(item);
    }
    indexMedia(e);
}

// The feed filters and gallery need a summary even before previews resolve.
// Keep unknown slots in place so completion order never changes playback order.
void indexMedia(Nostr::Event &e) {
    using Media = Nostr::Event::Attachment;
    e.photos.clear();
    e.video.clear();
    e.audio.clear();
    e.poster.clear();
    e.videoRatio = 0;
    e.hls = false;
    QSet<QString> seen;
    const int limit = video(e.kind) ? 1 : 32;
    e.attachments.removeIf([&](const Media &item) {
        if (seen.size() >= limit) return true;
        if (item.kind == Media::Unknown) return false;
        if (seen.contains(item.url)) return true;
        seen.insert(item.url);
        if (item.kind == Media::Photo) e.photos << item.url;
        if (item.kind == Media::Video && e.video.isEmpty()) {
            e.video = item.url;
            e.videoRatio = item.ratio;
            e.hls = item.hls;
            e.poster = item.poster;
        }
        if (item.kind == Media::Audio && e.audio.isEmpty()) {
            e.audio = item.url;
            if (e.video.isEmpty()) e.poster = item.poster;
        }
        return false;
    });
    e.resolvedLinks.removeIf([&](auto it) { return !seen.contains(it.value()); });
    if (e.poster.isEmpty()) e.poster = mediaSource(e.tags.value("image"));
    e.photo = e.photos.value(0);
}

// Keep descriptions scoped to the signed post, even when two people
// describe the same file differently or a preview follows a redirect.
QVariantMap mediaInfo(const Nostr::Event &event, bool compact) {
    QVariantMap info;
    for (const auto &item : event.attachments) {
        if (item.kind == Nostr::Event::Attachment::Unknown) continue;
        if (!item.alt.isEmpty() || item.ratio > 0)
            info.insert(item.url, QVariantMap{{"alt", item.alt}, {"ratio", item.ratio}});
        if (compact) break;
    }
    return info;
}

QVariantMap presentation(const Nostr::Event &e, bool detail) {
    QVariantMap data{{"photos", e.photos}, {"clip", e.video}, {"audio", e.audio}, {"poster", e.poster},
        {"address", e.address}, {"recipe", e.recipe}, {"minutes", e.minutes}};
    const auto info = mediaInfo(e);
    if (!info.isEmpty()) data.insert("mediaInfo", info);
    if (e.videoRatio > 0) data.insert("videoRatio", e.videoRatio);
    if (e.hls) data.insert("hls", true);
    const auto &tags = e.tags;
    auto title = tags.value("title", tags.value("name", tags.value("subject")));
    if (voice(e.kind)) {
        const auto seconds = tags.value("duration").toDouble();
        data["durationMs"] = seconds > 0 && seconds <= 604800 ? int(seconds * 1000) : 0;
        data["waveform"] = voiceWaveform(tags.value("waveform"));
        data["title"] = title;
        return data;
    }
    if (e.kind == 31871) {
        data["attestation"] = attestation(tags);
        data["text"] = e.text;
        return data;
    }
    if (e.kind == 1621) {
        data["issue"] = Issues::presentation(e);
        data["title"] = tags.value("subject").trimmed().left(500);
        if (detail) data.insert(markdown(e.text));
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
        if (detail && e.kind == 32267) data.insert(markdown(e.text));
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
        title = tags.value("title").remove(QChar::ObjectReplacementCharacter).trimmed();
        if (detail) data.insert(markdown(e.text));
        else {
            if (title.isEmpty()) title = articleHeading(e.text);
            const auto excerpt = tags.value("summary");
            data["text"] = excerpt == title ? QString() : excerpt;
        }
        if (e.recipe) {
            data["prep"] = tags.value("prep_time");
            data["cook"] = tags.value("cook_time");
            data["servings"] = tags.value("servings");
        }
    } else if (e.kind == 9802) {
        data["fullHighlight"] = detail;
        return data;
    } else if (e.kind == 30617) {
        data["project"] = Projects::presentation(e);
        if (title.isEmpty()) title = tags.value("d");
        data["text"] = tags.value("description", e.text);
    }
    data["title"] = title.left(300);
    return data;
}
}
