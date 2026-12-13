#include "embeds.h"
#include "content.h"
#include "linklayout.h"
#include "podcasts.h"
#include "relayplan.h"
#include <QCryptographicHash>
#include <algorithm>

bool Embeds::allowed(const QString &key, const QString &author) const {
    return !key.isEmpty() && !muted.contains(author) && !hidden.contains(versions.value(key, key))
        && !muted.contains(key.section(':', 1, 1));
}

void Embeds::request(const QString &key, bool assertion, const QString &hint) {
    if (cacheError || pending >= 24 || (assertion && assertions >= 8)) return;
    const bool exact = Nostr::isId(key);
    // Use the thread parent's subscription name to share outstanding lookups.
    const auto name = exact ? key : "parent-" + QString::fromLatin1(
        QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256).toHex().left(48));
    if (filters.contains(name)) return;
    if (exact) {
        filters.insert(name, {QJsonObject{{"ids", QJsonArray{key}}}});
    } else {
        const int kind = key.section(':', 0, 0).toInt();
        if (!Content::readable(kind)) return;
        QJsonArray query{QJsonObject{{"kinds", QJsonArray{kind}}, {"authors", QJsonArray{key.section(':', 1, 1)}},
                                     {"#d", QJsonArray{key.section(':', 2)}}, {"limit", 1}}};
        if (filters.value("address") == query) return;
        filters.insert(name, query);
        if (kind == 32267) special[QUrl("wss://relay.zapstore.dev")].insert(name);
    }
    ++pending;
    if (assertion) ++assertions;
    if (!hint.isEmpty() && special.size() < 2) {
        const auto urls = RelayPlan::parse({QJsonArray{"r", hint}}).read;
        if (!urls.isEmpty()) special[urls.first()].insert(name);
    }
}

void Embeds::attach(QVariantMap &item, const Nostr::Event &event, bool nested) {
    if (event.kind == 9802) {
        Highlights::present(item, event, item.take("fullHighlight").toBool(), highlights,
            [this](const QString &key) -> QString {
                if (muted.contains(key)) return {};
                if (people.size() < 160 && !people.contains(key)) people.append(key);
                return identity(key).value("name").toString();
            });
        return;
    }
    if (event.kind != 31871) return;
    auto card = item.value("attestation").toMap();
    const auto &key = event.assertion;
    if (!allowed(key, event.assertionAuthor)) return;
    card["subject"] = key;
    if (!nested) {
        const auto it = view.constFind(versions.value(key, key));
        if (it == view.cend()) request(key, true, event.assertionHint);
        else if (Content::readable(it->kind) && !Content::collection(it->kind) && it->id != event.id)
            card["preview"] = preview(*it, key, true);
    }
    item["attestation"] = card;
}

QVariantMap Embeds::preview(const Nostr::Event &event, const QString &key, bool nested) {
    if (people.size() < 160 && !people.contains(event.author)) people.append(event.author);
    const auto person = identity(event.author);
    QVariantMap result{{"id", event.id}, {"key", key}, {"kind", event.kind}, {"author", event.author},
                       {"name", person["name"]}, {"avatar", person["avatar"]},
                       {"text", event.tags.value("title", event.text)}};
    result.insert(replyContext(event));
    result["time"] = event.time;
    if (event.kind == 31871) {
        result.insert(Content::presentation(event, false));
        attach(result, event, nested);
    } else if (!nested && (event.kind == 30023 || event.kind == 32267 || event.kind == 30030)) {
        result.insert(Content::presentation(event, false));
        result["photo"] = event.photo;
        return result;
    } else if (event.kind == 9802 && !nested) {
        attach(result, event, nested);
    } else if (Content::voice(event.kind) && !nested && !event.audio.isEmpty()) {
        result.insert(Content::presentation(event, false));
        result["text"] = result.value("title");
    } else if (!nested) {
        if (event.kind == 1) result["podcast"] = Podcasts::presentation(event);
        // One attachment per compact quote. Leave other URLs accessible in the text.
        const auto info = Content::mediaInfo(event, true);
        if (!info.isEmpty()) result.insert("mediaInfo", info);
        using Media = Nostr::Event::Attachment;
        for (const auto &item : event.attachments) {
            if (item.kind == Media::Unknown) continue;
            if (item.kind == Media::Photo) result["photos"] = QStringList{item.url};
            else if (item.kind == Media::Video) {
                result["clip"] = item.url;
                result["poster"] = event.poster;
                result["videoRatio"] = item.ratio;
                result["hls"] = item.hls;
            } else result["audio"] = item.url;
            break;
        }
    }
    QVariantMap mentions;
    for (auto it = event.mentions.cbegin(); it != event.mentions.cend(); ++it) {
        if (muted.contains(it.value())) continue;
        if (people.size() < 160 && !people.contains(it.value())) people.append(it.value());
        mentions.insert(it.key(), identity(it.value()).value("name"));
    }
    result["mentions"] = mentions;
    LinkLayout::prepare(result, event, LinkLayout::View::Quote);
    return result;
}

QVariantList Embeds::project(QVariantMap &item, const Nostr::Event &event, QJsonArray &reactionTargets) {
    QVariantList previews;
    attach(item, event, false);
    if (event.kind == 7 || event.kind == 6 || event.kind == 16) {
        const auto it = view.constFind(event.parent);
        if (it == view.cend()) {
            if (reactionTargets.size() < 160 && !hidden.contains(event.parent)) reactionTargets.append(event.parent);
        } else if (!hidden.contains(it->id) && Content::readable(it->kind) && !Content::collection(it->kind)) {
            const auto card = preview(*it, it->id, false);
            item["excerpt"] = card.value("text").toString().simplified().left(320);
            previews.append(card);
        }
    }
    QSet<QString> shown;
    QStringList suppressed;
    auto tokens = event.quotes.keys();
    // Ordinary notes have at most three tokens. Markdown already has exact
    // rendered spans and orders its cards after resolving references.
    if (tokens.size() > 1 && !item.value("markdown").toBool())
        std::stable_sort(tokens.begin(), tokens.end(), [&](const QString &a, const QString &b) {
            return event.text.indexOf(a) < event.text.indexOf(b);
        });
    for (const auto &token : std::as_const(tokens)) {
        const auto key = event.quotes.value(token);
        if (!allowed(key, event.quoteAuthors.value(token))) {
            suppressed.append(key);
            continue;
        }
        if (shown.contains(key)) continue;
        shown.insert(key);
        const auto cited = view.constFind(versions.value(key, key));
        if (cited == view.cend()) {
            request(key, false, Nostr::tokenReference(token, event).relays.value(0));
            continue;
        }
        if (cited->id == event.id || !Content::readable(cited->kind) || Content::collection(cited->kind)) continue;
        auto card = preview(*cited, key, false);
        card["token"] = token;
        previews.append(card);
    }
    if (!suppressed.isEmpty()) item["hiddenQuotes"] = suppressed;
    return previews;
}
