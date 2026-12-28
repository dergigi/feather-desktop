#include "linklayout.h"
#include "content.h"
#include "invoice.h"
#include "nostr.h"
#include "podcasts.h"
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>

const QRegularExpression &LinkLayout::tokens() {
    // Keep hashtag boundaries in sync with bridge/composer.js and Android NostrContent.
    static const QRegularExpression link(
        R"((?:https?://|blossom:)[^\s<>"']+|(?<![\w/])(?:nostr:)?(?:npub|note|nevent|nprofile|naddr)1[0-9a-z]+|#\[[0-9]{1,4}\]|)"
        R"((?<![\p{L}\p{N}\p{M}\p{So}\p{Sk}_/])#[\p{L}\p{N}\p{So}_][\p{L}\p{N}\p{M}\p{So}\p{Sk}_\x{200D}\x{E0020}-\x{E007F}]*)",
        QRegularExpression::CaseInsensitiveOption);
    return link;
}

// Keep valid public pointers for unsupported kinds clickable. Only the
// strict activation parser can supply an external destination.
Nostr::Reference LinkLayout::reference(const QString &token) {
    auto pointer = QStringView(token);
    if (pointer.startsWith(u"nostr:", Qt::CaseInsensitive)) pointer = pointer.sliced(6);
    if (pointer.startsWith(u"naddr1", Qt::CaseInsensitive) || pointer.startsWith(u"nevent1", Qt::CaseInsensitive))
        return Nostr::incoming("nostr:" + pointer.toString());
    return Nostr::decode(token);
}

QString LinkLayout::tokenText(QString raw) {
    if (raw.startsWith("http", Qt::CaseInsensitive) || raw.startsWith("blossom:", Qt::CaseInsensitive))
        while (QStringLiteral(".,)]!?…").contains(raw.back())) raw.chop(1);
    return raw;
}

// Keep quote payloads on the row for keyboard actions. Only the layout
// needs their position relative to the media in the original prose.
QVariantList LinkLayout::orderedBlocks(const Nostr::Event &event, const QVariantMap &note) {
    using Media = Nostr::Event::Attachment;
    if (event.photos.isEmpty() && event.video.isEmpty() && event.audio.isEmpty()) return {};
    QHash<QString, qsizetype> offsets;
    for (auto it = LinkLayout::tokens().globalMatch(event.text); it.hasNext();) {
        const auto match = it.next();
        const auto token = LinkLayout::tokenText(match.captured());
        const auto key = event.quotes.value(token, event.resolvedLinks.value(token, token));
        if (!offsets.contains(key)) offsets.insert(key, match.capturedStart());
    }
    QVariantList blocks;
    const auto quotes = note.value("quotes").toList();
    for (int i = 0; i < quotes.size(); ++i)
        blocks << QVariantMap{{"type", "quote"}, {"index", i}, {"key", quotes.at(i).toMap().value("key")}};
    int photo = 0;
    for (const auto &item : event.attachments) {
        if (item.kind == Media::Unknown) continue;
        QVariantMap block{{"key", item.url}};
        if (item.kind == Media::Photo) {
            block.insert("type", "photo");
            block.insert("photoIndex", photo++);
        } else {
            block.insert("type", item.kind == Media::Video ? "video" : "audio");
            block.insert("ratio", item.ratio);
            block.insert("hls", item.hls);
            block.insert("poster", item.poster.isEmpty() && item.url == (event.video.isEmpty() ? event.audio : event.video)
                ? event.poster : item.poster);
        }
        blocks << block;
    }
    // A podcast can supply audio through a tag alone. Keep it playable
    // even if the body uses up both link preview slots.
    const auto audio = note.value("audio").toString();
    if (event.audio.isEmpty() && !audio.isEmpty())
        blocks << QVariantMap{{"type", "audio"}, {"key", audio}};
    // Tag-only references follow the body, quotes first, in signed tag order.
    auto position = [&](const QVariant &block) {
        return offsets.value(block.toMap().value("key").toString(), event.text.size());
    };
    std::stable_sort(blocks.begin(), blocks.end(), [&](const QVariant &a, const QVariant &b) {
        return position(a) < position(b);
    });
    return blocks;
}

namespace {
// A server hint can itself be a media URL. Remove only entire references
// backed by an attachment, a card or an explicit visibility decision.
// Unresolved references remain clickable while the reader looks them up.
QString withoutEmbeds(const QString &text, const Nostr::Event &event, const QVariantMap &note) {
    const auto photos = note.value("photos").toStringList();
    QSet<QString> media(photos.cbegin(), photos.cend());
    media.insert(note.value("clip").toString());
    media.insert(note.value("audio").toString());
    for (const auto &value : note.value("blocks").toList()) {
        const auto block = value.toMap();
        if (block.value("type") != "quote") media.insert(block.value("key").toString());
    }
    media.remove(QString());
    // A redirect may have supplied a different playback URL. Hide the
    // published token only when this specific card renders the attachment.
    for (auto it = event.resolvedLinks.cbegin(); it != event.resolvedLinks.cend(); ++it)
        if (media.contains(it.value())) media.insert(it.key());
    for (const auto &token : note.value("resolvedTokens").toStringList()) media.insert(token);
    const auto cards = note.value("quotes").toList();
    const auto hidden = note.value("hiddenQuotes").toStringList();
    if (media.isEmpty() && ((cards.isEmpty() && hidden.isEmpty()) || event.quotes.isEmpty())) return text;
    QSet<QString> keys(hidden.cbegin(), hidden.cend());
    for (const auto &card : cards) keys.insert(card.toMap().value("key").toString());
    QString result;
    qsizetype start = 0;
    for (auto it = LinkLayout::tokens().globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        const auto token = LinkLayout::tokenText(match.captured());
        const auto key = event.quotes.value(token);
        if (!media.contains(token) && (key.isEmpty() || !keys.contains(key))) continue;
        result += QStringView(text).sliced(start, match.capturedStart() - start);
        start = match.capturedStart() + token.size();
        if (result.endsWith(' ') && start < text.size() && text.at(start) == ' ') ++start;
    }
    return result + text.mid(start);
}

QString youtubePoster(const QString &link) {
    const QUrl url(link);
    if (url.scheme() != "https" || !url.userInfo().isEmpty() || url.port(443) != 443) return {};
    const auto host = url.host();
    const auto path = url.path().section('/', 1, 1);
    QString id;
    if (host == "youtu.be") id = path;
    else if (host == "youtube.com" || host == "www.youtube.com" || host == "m.youtube.com"
             || host == "music.youtube.com" || host == "www.youtube-nocookie.com") {
        if (path == "watch") id = QUrlQuery(url).queryItemValue("v");
        else if (path == "live" || path == "shorts" || path == "embed") id = url.path().section('/', 2, 2);
    }
    static const QRegularExpression valid("^[A-Za-z0-9_-]{11}\\z");
    return valid.match(id).hasMatch() ? "https://i.ytimg.com/vi/" + id + "/hqdefault.jpg" : QString{};
}

QString page(QString raw) {
    raw = LinkLayout::tokenText(raw);
    if (raw.size() > 4096) return {};
    // Attestr links are Nostr addresses. Even a clipped or malformed one
    // must not fall through to automatic web previews.
    QUrl url(raw, QUrl::StrictMode);
    if (!url.isValid() || (url.scheme() != "https" && url.scheme() != "http") || url.host().isEmpty() || !url.userInfo().isEmpty() ||
        url.port(443) != 443 || url.host() == "attestr.xyz") return {};
    url.setScheme("https");
    url.setFragment({});
    const auto fountain = Podcasts::canonical(url);
    return fountain.isEmpty() ? url.toString(QUrl::FullyEncoded) : fountain;
}

bool media(const QString &url) {
    static const QRegularExpression extensions(
        R"(\.(jpg|jpeg|png|gif|webp|avif|heic|heif|svg|mp4|m4v|mov|webm|m3u8|mp3|wav|ogg|opus|aac|flac|m4a|pdf|zip|apk)$)",
        QRegularExpression::CaseInsensitiveOption);
    return extensions.match(QUrl(url).path()).hasMatch();
}

struct Emoji {
    int start, end;
    QString code, url;
};

// Match against this signed event only, before splitting prose at preview cards.
// Tags and text in a quote never inherit definitions from the enclosing note.
QList<Emoji> inlineEmoji(const QString &text, const Nostr::Event &event) {
    if (!text.contains(':')) return {};
    static const QRegularExpression name(R"(\A[A-Za-z0-9_-]{1,64}\z)");
    QHash<QString, QString> definitions;
    for (const auto &value : event.raw["tags"].toArray()) {
        const auto row = value.toArray();
        if (row.at(0) != "emoji") continue;
        const auto key = row.at(1).toString(), image = row.at(2).toString();
        if (definitions.contains(key) || !name.match(key).hasMatch() || image.size() > 2048) continue;
        const QUrl url(image, QUrl::StrictMode);
        if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty()
            || !url.userInfo().isEmpty() || url.port(443) != 443) continue;
        definitions.insert(key, image);
        if (definitions.size() == 32) break;
    }
    if (definitions.isEmpty()) return {};

    // Consume links and literal code as whole spans, even across a card boundary.
    static const QRegularExpression tokens(
        R"((?i:(?:https?://|blossom:)[^\s<>"']+)|```[\s\S]*?(?:```|\z)|`[^`\n]*`|:([A-Za-z0-9_-]{1,64}):)");
    QList<Emoji> found;
    for (auto it = tokens.globalMatch(text); it.hasNext() && found.size() < 64;) {
        const auto match = it.next();
        if (!match.hasCaptured(1)) continue;
        const auto url = definitions.value(match.captured(1));
        if (!url.isEmpty())
            found.append({int(match.capturedStart()), int(match.capturedEnd()), match.captured(), url});
    }
    return found;
}
}

void LinkLayout::prepare(QVariantMap &note, const Nostr::Event &event, View view) {
    if (view != View::Translation && note.contains("highlight")) return;
    // A voice note is a single URL, even when it ends in punctuation. Never
    // trim it as prose or start a web preview for an unplayable recording.
    if (Content::voice(event.kind)) {
        QVariantList parts;
        if (note.value("audio").toString().isEmpty() && !note.value("text").toString().isEmpty())
            parts.append(QVariantMap{{"text", note.value("text")}});
        note["parts"] = parts;
        return;
    }
    const int budget = view == View::Quote ? 1 : 2;
    if (note.contains("rich")) {
        QVariantMap part{{"rich", note.value("rich")}};
        if (note.value("markdown").toBool()) {
            part.insert("markdown", true);
            part.insert("figures", note.value("figures"));
            if (event.kind == 30023) {
                auto photos = note.value("photos").toStringList();
                for (const auto &entry : note.value("figures").toList()) {
                    const auto url = entry.toMap().value("url").toString();
                    if (!url.isEmpty() && !photos.contains(url)) photos.append(url);
                }
                note["photos"] = photos;
            }
        }
        note["parts"] = QVariantList{part};
        return;
    }
    if (!event.resolvedLinks.isEmpty() && view != View::Quote)
        note.insert("resolvedTokens", event.resolvedLinks.keys());
    auto text = note.value("text").toString();
    if (!event.quotes.isEmpty() && view != View::Translation && view != View::Quote) {
        QVariantMap tokens;
        for (auto it = event.quotes.cbegin(); it != event.quotes.cend(); ++it)
            tokens.insert(it.key(), it.value());
        note.insert("quoteTokens", tokens);
    }
    const auto podcasts = note.value("podcast").toMap().value("items").toList();
    const auto direct = note.value("podcast").toMap().value("audio").toString();
    QVariantList blocks;
    if ((view == View::Feed || view == View::Thread || note.value("expandedQuote").toBool())
        && !event.attachments.isEmpty()) {
        blocks = orderedBlocks(event, note);
        if (!blocks.isEmpty()) note.insert("blocks", blocks);
    }
    text = withoutEmbeds(text, event, note).trimmed();

    const auto emoji = inlineEmoji(text, event);
    // The delegate measures the rendered text, including links and emoji.
    // Keep the entire note available for inline expansion.
    if (view == View::Quote) note["text"] = text;
    QVariantList parts;
    auto appendPlain = [&](int start, int end) {
        const auto trimmed = QStringView(text).sliced(start, end - start).trimmed();
        if (trimmed.isEmpty()) return;
        const int first = trimmed.data() - text.constData();
        QVariantMap part{{"text", trimmed.toString()}};
        if (trimmed.contains(u"#[")) {
            QVariantMap indexed;
            for (auto it = tokens().globalMatchView(trimmed); it.hasNext() && indexed.size() < 64;) {
                const auto token = it.next().captured();
                if (!token.startsWith("#[") || indexed.contains(token)) continue;
                const auto ref = Nostr::tokenReference(token, event);
                if (!ref.key.isEmpty()) indexed.insert(token, Nostr::encode(ref.key, ref.profile));
            }
            if (!indexed.isEmpty()) part["indexed"] = indexed;
        }
        QVariantList matches;
        for (const auto &item : emoji) {
            if (item.start < first || item.end > first + trimmed.size()) continue;
            matches << QVariantMap{{"start", item.start - first}, {"code", item.code}, {"url", item.url}};
        }
        if (!matches.isEmpty()) part.insert("emoji", matches);
        parts << part;
    };
    // Split only prose. Invoice cards have their own budget so they don't
    // displace adjacent previews. Skip literal code and complete web URLs.
    static const QRegularExpression invoiceTokens(
        R"((?:https?://|blossom:)[^\s<>"']+|```[\s\S]*?(?:```|\z)|`[^`\n]*`|)"
        R"((?<![^\s(\[<"“‘])(?:(?:lightning|nostr):)?(lnbc(?:[1-9][0-9]{0,19}[munp]?)?1[02-9ac-hj-np-z]{117,4096})(?![\p{L}\p{N}_]))",
        QRegularExpression::CaseInsensitiveOption);
    int remaining = view == View::Translation ? 0 : budget;
    auto appendText = [&](int start, int end) {
        const auto prose = QStringView(text).sliced(start, end - start);
        if (remaining && prose.contains(u"lnbc", Qt::CaseInsensitive)) {
            const auto original = event.raw.value("content").toString();
            int candidates = 0;
            for (auto it = invoiceTokens.globalMatchView(prose); remaining && candidates < 4 && it.hasNext();) {
                const auto match = it.next();
                if (!match.hasCaptured(1)) continue;
                ++candidates;
                if (!original.contains(match.capturedView(1))) continue;
                const auto invoice = Invoice::parse(match.captured(1));
                if (invoice.isEmpty()) continue;
                const auto offset = prose.data() - text.constData();
                appendPlain(start, offset + match.capturedStart());
                parts << QVariantMap{{"text", match.captured()}, {"invoice", invoice}};
                start = offset + match.capturedEnd();
                --remaining;
            }
        }
        appendPlain(start, end);
    };
    // A translated URL is never a source of metadata. Only display the
    // original cards, in their original order, around the translated prose.
    if (view == View::Translation) {
        int start = 0;
        QVariantList trailing;
        for (const auto &part : note.value("parts").toList()) {
            const auto card = part.toMap();
            if (!card.contains("reference") && !card.contains("invoice")) continue;
            const auto token = card.value("text").toString();
            const auto at = token.isEmpty() ? -1 : text.indexOf(token, start);
            if (at < 0) { trailing << part; continue; }
            appendText(start, at);
            parts << part;
            start = at + token.size();
        }
        appendText(start, text.size());
        note["parts"] = parts + trailing;
        return;
    }

    QHash<QString, QVariantMap> references;
    for (const auto &podcast : podcasts) {
        const auto ref = podcast.toMap();
        const auto key = page(ref.value("url").toString());
        if (!key.isEmpty()) references.insert(key, ref);
    }

    // Work backwards through the gaps between links. A paragraph suffix may
    // contain several URLs, but a single word of prose keeps them inline.
    static const QRegularExpression links(R"((?:https?://|blossom:)[^\s<>"']+)", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression paragraph(R"(\r?\n[ \t\r]*\n)");
    struct Link { int start, end; QString url; bool eligible = false; };
    QList<Link> matches;
    QSet<QString> inText;
    for (auto it = links.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        auto url = page(match.captured());
        if (url.isEmpty()) continue;
        inText.insert(url);
        matches.append({int(match.capturedStart()), int(match.capturedEnd()), url});
    }
    int next = text.size();
    bool trailing = true;
    for (auto it = matches.rbegin(); it != matches.rend(); ++it) {
        const auto gap = QStringView(text).sliced(it->end, next - it->end);
        const auto end = paragraph.matchView(gap);
        trailing = end.hasMatch() ? gap.first(end.capturedStart()).trimmed().isEmpty()
                                  : trailing && gap.trimmed().isEmpty();
        bool standalone = true;
        for (int i = it->start - 1; i >= 0 && text.at(i) != '\n'; --i)
            if (!text.at(i).isSpace()) { standalone = false; break; }
        it->eligible = trailing || (standalone && gap.toString().section('\n', 0, 0).trimmed().isEmpty()
            && (gap.contains('\n') || next == text.size()));
        next = it->start;
    }

    QSet<QString> shown;
    int offset = 0;
    for (const auto &link : std::as_const(matches)) {
        if (shown.size() >= budget) break;
        if (!link.eligible || shown.contains(link.url)) continue;
        auto ref = references.value(link.url);
        if (ref.isEmpty() && media(link.url)) continue;
        if (ref.isEmpty()) ref.insert("url", link.url);
        appendText(offset, link.start);
        QVariantMap part{{"text", text.mid(link.start, link.end - link.start)}, {"reference", ref}};
        const auto poster = youtubePoster(link.url);
        if (!poster.isEmpty() && !ref.contains("id")) part.insert("youtubePoster", poster);
        parts << part;
        shown.insert(link.url);
        offset = link.end;
    }
    appendText(offset, text.size());
    for (const auto &podcast : podcasts) {
        if (shown.size() >= budget) break;
        const auto ref = podcast.toMap();
        const auto url = ref.value("url").toString();
        if (inText.contains(page(url))) continue;
        QVariantMap part{{"reference", ref}};
        if (!direct.isEmpty() && url == direct) {
            part["direct"] = direct;
            if (blocks.removeIf([&](const QVariant &v) { return v.toMap().value("key") == direct; }))
                note["blocks"] = blocks;
            if (note.value("audio") == direct) note["audio"] = QString();
        }
        parts << part;
        shown.insert(ref.value("id").toString());
    }
    note["parts"] = parts;
}
