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

void Embeds::request(const QString &key, bool assertion, const QStringList &hints) {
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
    for (const auto &hint : hints) {
        if (hint.isEmpty()) continue;
        const auto urls = RelayPlan::parse({QJsonArray{"r", hint}}).read;
        if (!urls.isEmpty() && (special.size() < 2 || special.contains(urls.first()))) special[urls.first()].insert(name);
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
        if (it == view.cend()) request(key, true, {event.assertionHint});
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
    const bool ordinary = event.kind == 1 || event.kind == 20 || event.kind == 1111 || event.kind == 1068;
    struct Reference {
        QString key, token, author;
        QStringList hints;
    };
    QList<Reference> references;
    auto add = [&](const QString &key, const QString &token, const QString &author, const QStringList &hints) {
        if (key == event.id || key == event.parent || key == event.parentAddress) return;
        auto found = std::find_if(references.begin(), references.end(),
                                  [&](const Reference &ref) { return ref.key == key; });
        if (found == references.end()) {
            if (ordinary && references.size() >= 3) return;
            references.append(Reference{key, token, {}, {}});
            found = references.end() - 1;
        }
        if (found->author.isEmpty() && Nostr::isId(author)) found->author = author;
        for (const auto &hint : hints) {
            if (found->hints.size() >= 2) break;
            const auto url = RelayPlan::canonical(QUrl(hint)).toString();
            if (!url.isEmpty() && !found->hints.contains(url)) found->hints.append(url);
        }
    };
    auto tokens = event.quotes.keys();
    if (tokens.size() > 1 && !item.value("markdown").toBool())
        std::stable_sort(tokens.begin(), tokens.end(), [&](const QString &a, const QString &b) {
            return event.text.indexOf(a) < event.text.indexOf(b);
        });
    for (const auto &token : std::as_const(tokens))
        add(event.quotes.value(token), token, event.quoteAuthors.value(token),
            Nostr::tokenReference(token, event).relays);
    // Signed q tags can supply missing hints or quote a post without a body link.
    if (ordinary) {
        int count = 0;
        for (const auto &value : event.raw["tags"].toArray()) {
            const auto tag = value.toArray();
            if (tag.at(0) != "q" || !Nostr::isId(tag.at(1).toString())) continue;
            add(tag.at(1).toString(), {}, tag.at(3).toString(), {tag.at(2).toString()});
            if (++count == 3) break;
        }
    }
    QStringList suppressed;
    for (const auto &ref : std::as_const(references)) {
        const auto &key = ref.key;
        if (!allowed(key, ref.author)) {
            suppressed.append(key);
            continue;
        }
        const auto cited = view.constFind(versions.value(key, key));
        if (cited == view.cend()) {
            request(key, false, ref.hints);
            if (ordinary && Nostr::isId(key)) {
                QByteArray pointer("\x00\x20", 2);
                pointer += QByteArray::fromHex(key.toLatin1());
                for (const auto &hint : ref.hints) {
                    const auto bytes = hint.toUtf8();
                    if (bytes.size() <= 255) pointer.append(char(1)).append(char(bytes.size())).append(bytes);
                }
                if (!ref.author.isEmpty()) pointer.append(char(2)).append(char(32)).append(QByteArray::fromHex(ref.author.toLatin1()));
                previews.append(QVariantMap{{"key", key}, {"unresolved", true},
                    {"name", key.left(8) + "…" + key.right(4)}, {"token", Nostr::encodeBech32("nevent", pointer)}});
            }
            continue;
        }
        if (cited->id == event.id || !Content::readable(cited->kind) || Content::collection(cited->kind)) continue;
        auto card = preview(*cited, key, false);
        card["token"] = ref.token;
        previews.append(card);
    }
    if (!suppressed.isEmpty()) item["hiddenQuotes"] = suppressed;
    return previews;
}
