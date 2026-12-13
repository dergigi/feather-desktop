#include "embeds.h"
#include "content.h"
#include "linklayout.h"
#include "podcasts.h"
#include "relayplan.h"
#include <QCryptographicHash>
#include <QtEndian>
#include <algorithm>

bool Embeds::allowed(const QString &key, const QString &author) const {
    return !key.isEmpty() && !muted.contains(author) && !hidden.contains(key) && !hidden.contains(versions.value(key))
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
        if (it == view.cend()) {
            const bool exact = Nostr::isId(key);
            const int kind = exact ? -1 : key.section(':', 0, 0).toInt();
            if (exact || Content::readable(kind)) {
                request(key, true, {event.assertionHint});
                const auto hints = event.assertionHint.isEmpty() ? QStringList{} : QStringList{event.assertionHint};
                card["pending"] = missing(key, event.assertionAuthor, kind, {}, hints);
            }
        } else if (Content::readable(it->kind) && !Content::collection(it->kind) && it->id != event.id)
            card["preview"] = preview(*it, key, true);
    }
    item["attestation"] = card;
}

QVariantMap Embeds::preview(const Nostr::Event &event, const QString &key, bool nested, bool expanded) {
    if (people.size() < 160 && !people.contains(event.author)) people.append(event.author);
    const auto person = identity(event.author);
    QVariantMap result{{"id", event.id}, {"key", key}, {"kind", event.kind}, {"author", event.author},
                       {"name", person["name"]}, {"avatar", person["avatar"]},
                       {"text", event.tags.value("title", event.text)}};
    result.insert(replyContext(event));
    result["time"] = event.time;
    if (expanded) result["expandedQuote"] = true;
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
        using Media = Nostr::Event::Attachment;
        if (expanded) {
            result["photos"] = event.photos;
        } else {
            // Compact quotes leave the remaining links in the text.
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
        const bool gallery = !result.value("photos").toStringList().isEmpty();
        const auto info = Content::mediaInfo(event, !expanded && !gallery);
        if (!info.isEmpty()) result["mediaInfo"] = info;
        if (gallery) {
            result["galleryPhotos"] = event.photos;
            photoActions(result, event);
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

static QString eventPointer(const QString &key, const QString &author, int kind, const QStringList &hints) {
    QByteArray pointer("\x00\x20", 2);
    pointer += QByteArray::fromHex(key.toLatin1());
    for (const auto &hint : hints) {
        const auto bytes = RelayPlan::canonical(QUrl(hint)).toEncoded();
        if (!bytes.isEmpty() && bytes.size() <= 255)
            pointer.append(char(1)).append(char(bytes.size())).append(bytes);
    }
    if (Nostr::isId(author)) pointer.append(char(2)).append(char(32)).append(QByteArray::fromHex(author.toLatin1()));
    if (kind >= 0 && kind <= 65535) {
        const auto number = qToBigEndian(quint32(kind));
        pointer.append(char(3)).append(char(4)).append(reinterpret_cast<const char *>(&number), 4);
    }
    return Nostr::encodeBech32("nevent", pointer);
}

// A placeholder carries a navigation key only. Never assign an event ID,
// verified author, original or action target before signature verification.
QVariantMap Embeds::missing(const QString &key, const QString &author, int kind, QString token, const QStringList &hints) {
    const bool article = kind == 30023;
    if (Nostr::isId(key) && (!article || token.isEmpty()))
        token = eventPointer(key, author, kind, hints);
    QString name = key.left(8) + "…" + key.right(4);
    if (article && Nostr::isId(author)) {
        if (people.size() < 160 && !people.contains(author)) people.append(author);
        name = identity(author).value("name").toString();
    }
    return {{"key", key}, {"unresolved", true}, {"articleHint", article}, {"name", name}, {"token", token}};
}

// Only called for visible, allowed public tags. Exact IDs are immutable,
// but a cached address can acquire a newer signed version while on screen.
QStringList Embeds::requestBookmark(const QVariantMap &entry) {
    const auto key = entry.value("key").toString();
    if (Nostr::isId(key)) {
        if (view.contains(key)) return {};
    } else {
        const int kind = key.section(':', 0, 0).toInt();
        if (kind < 30000 || kind >= 40000 || !Content::readable(kind)) return {};
    }
    QStringList hints;
    const auto hint = RelayPlan::canonical(QUrl(entry.value("hint").toString()));
    if (!hint.isEmpty()) hints << hint.toString();
    request(key, false, hints);
    return hints;
}

QVariantMap Embeds::bookmark(const QVariantMap &entry, bool nearby) {
    const auto key = entry.value("key").toString();
    const auto author = entry.value("author").toString();
    if (!allowed(key, author)) return {};
    const auto post = view.constFind(versions.value(key, key));
    if (post != view.cend()) {
        if (muted.contains(post->author) || !Content::displayable(*post)) return {};
        if (nearby) requestBookmark(entry);
        // A bookmark may itself be a public list. Do not expose its encrypted body.
        if (Content::collection(post->kind)) {
            auto title = post->tags.value("title").simplified().left(300);
            if (title.isEmpty()) title = entry.value("label").toString();
            const auto person = identity(post->author);
            return {{"key", key}, {"id", post->id}, {"name", person["name"]}, {"avatar", person["avatar"]},
                    {"author", post->author}, {"time", post->time}, {"text", title},
                    {"parts", QVariantList{QVariantMap{{"text", title}}}}};
        }
        if (nearby) {
            auto card = preview(*post, key, false);
            // The compact card renders one attachment. Keep the rest available
            // to the cache without changing which links appear in the text.
            if (post->attachments.size() > 1) {
                card["bookmarkBlocks"] = LinkLayout::orderedBlocks(*post, {});
                card["bookmarkPhotos"] = post->photos;
            }
            return card;
        }
        // Keep distant rows cheap and reserve profile lookups for the viewport.
        return {{"key", key}, {"id", post->id}, {"author", post->author},
                {"name", identity(post->author).value("name")}, {"time", post->time},
                {"text", post->tags.value("title", post->text).left(200)}};
    }
    const int kind = author.isEmpty() ? -1 : key.section(':', 0, 0).toInt();
    if (!nearby) return {{"key", key}, {"unresolved", true}, {"articleHint", kind == 30023}, {"name", entry.value("label")}};
    auto card = missing(key, author, kind, {}, requestBookmark(entry));
    if (!author.isEmpty() && kind != 30023) card["name"] = entry.value("label");
    return card;
}

QVariantMap Embeds::missingActivity(const Nostr::Event &event, const QString &key) {
    QString author;
    int kind = -1;
    QStringList hints;
    if (!event.zap.isEmpty()) {
        // The payment recipient need not be the post's author.
        if (!Nostr::isId(key)) {
            author = key.section(':', 1, 1);
            kind = key.section(':', 0, 0).toInt();
        }
    } else {
        for (const auto &value : event.raw["tags"].toArray()) {
            const auto tag = value.toArray();
            if (tag.at(0) == "p" && (event.kind == 7 || author.isEmpty()))
                author = tag.at(1).toString().toLower();
            if (tag.at(0) == "k" && kind < 0) {
                bool ok = false;
                const int candidate = tag.at(1).toString().toInt(&ok);
                if (ok && candidate >= 0 && candidate <= 65535) kind = candidate;
            }
        }
        if (event.kind == 6) kind = 1;
        if (!Nostr::isId(author)) author.clear();
        const auto relay = RelayPlan::canonical(QUrl(event.parentHint));
        if (!relay.isEmpty()) {
            hints.append(relay.toString());
            // A hint may receive only the single-ID repost subscription,
            // never a batch of unrelated reaction or payment targets.
            if (filters.contains(key) && (special.size() < 2 || special.contains(relay)))
                special[relay].insert(key);
        }
    }
    auto card = missing(key, author, kind, {}, hints);
    // A reaction's kind hint only helps when we have no verified post.
    // Send the public note ID alone to the web viewer, never the hint.
    if (event.kind == 7 && kind >= 0 && !Content::readable(kind))
        card["external"] = Nostr::encode(key, false);
    return card;
}

QVariantList Embeds::project(QVariantMap &item, const Nostr::Event &event, QSet<QString> &reactionTargets, bool expanded) {
    QVariantList previews;
    attach(item, event, false);
    if (event.kind == 7 || event.kind == 6 || event.kind == 16) {
        const auto it = view.constFind(event.parent);
        if (it == view.cend()) {
            if (allowed(event.parent, {})) {
                if (reactionTargets.size() < 160) reactionTargets.insert(event.parent);
                const auto target = missingActivity(event, event.parent);
                if (item.contains("notification")) item["notificationTarget"] = target;
                else previews.append(target);
            }
        } else if (!hidden.contains(it->id) && Content::readable(it->kind) && !Content::collection(it->kind)) {
            const auto card = preview(*it, it->id, false, expanded);
            item["excerpt"] = card.value("text").toString().simplified().left(320);
            previews.append(card);
        }
    }
    const bool ordinary = event.kind == 1 || event.kind == 20 || event.kind == 1111 || event.kind == 1068;
    struct Reference {
        QString key, token, author;
        QStringList hints;
        int kind = -1;
    };
    QList<Reference> references;
    auto add = [&](const QString &key, const QString &token, const QString &author, const QStringList &hints, int kind = -1) {
        if (key == event.id || key == event.parent || key == event.parentAddress) return;
        auto found = std::find_if(references.begin(), references.end(),
                                  [&](const Reference &ref) { return ref.key == key; });
        if (found == references.end()) {
            if (ordinary && references.size() >= 3) return;
            references.append(Reference{key, token, {}, {}});
            found = references.end() - 1;
        }
        if (found->kind < 0) found->kind = kind;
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
    for (const auto &token : std::as_const(tokens)) {
        const auto pointer = Nostr::tokenReference(token, event);
        add(event.quotes.value(token), token, event.quoteAuthors.value(token), pointer.relays, pointer.kindHint);
    }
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
            if (ref.kind >= 0 && !Content::readable(ref.kind)) continue;
            previews.append(missing(key, ref.author, ref.kind, ref.token, ref.hints));
            continue;
        }
        if (cited->id == event.id || !Content::readable(cited->kind) || Content::collection(cited->kind)) continue;
        auto card = preview(*cited, key, false, expanded);
        card["token"] = ref.token;
        previews.append(card);
    }
    if (!suppressed.isEmpty()) item["hiddenQuotes"] = suppressed;
    return previews;
}

// As in Android's ReplyContextRow, a comment can point to an external
// resource. Never fetch that URL while building the timeline.
void Embeds::parentSummary(QVariantMap &item, const Nostr::Event &event, bool thread) {
    if (event.kind != 1 && event.kind != 1111 && event.kind != 1244) return;
    const auto key = event.parentAddress.isEmpty() ? event.parent : event.parentAddress;
    if (key.isEmpty()) {
        if (event.kind == 1) return;
        for (const auto &value : event.raw["tags"].toArray()) {
            const auto tag = value.toArray();
            if (tag.at(0) != "i" || tag.size() < 2) continue;
            for (int i : {1, 2}) {
                const QUrl url(tag.at(i).toString(), QUrl::StrictMode);
                if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty()
                    || url.authority().contains('@')) continue;
                item["parentUrl"] = url.toString(QUrl::FullyEncoded);
                item["parentSummary"] = url.toString(QUrl::FullyEncoded);
                return;
            }
            break;
        }
        return;
    }
    if (key == event.id) return;
    QString author = key.section(':', 1, 1);
    bool known = false;
    int kind = (author.isEmpty() ? event.parentKind : key.section(':', 0, 0)).toInt(&known);
    const auto parent = view.constFind(versions.value(key, key));
    if (parent != view.cend()) {
        author = parent->author;
        kind = parent->kind;
        known = true;
    } else if (author.isEmpty()) {
        QString fallback;
        for (const auto &value : event.raw["tags"].toArray()) {
            const auto tag = value.toArray();
            if (tag.at(0) == "e" && tag.at(1) == key) {
                const auto hint = tag.at(event.kind == 1 ? 4 : 3).toString();
                if (Nostr::isId(hint)) { author = hint; break; }
            }
            if (event.kind != 1 && tag.at(0) == "p" && fallback.isEmpty() && Nostr::isId(tag.at(1).toString()))
                fallback = tag.at(1).toString();
        }
        if (author.isEmpty()) author = fallback;
    }
    if (!allowed(key, author)) return;
    if (known && !Content::readable(kind)) {
        const auto pointer = Nostr::isId(key) ? Nostr::encode(key, false) : Nostr::encodeAddress(key, true);
        if (pointer.isEmpty()) return;
        item["parentUrl"] = "https://njump.to/" + pointer;
    } else {
        // Opening the parent replaces the feed's preview subscription. Carry
        // its hint into the new thread's scoped lookup, including address tags.
        item["parentKey"] = key;
        if (!event.parentHint.isEmpty() || (parent == view.cend() && (!author.isEmpty() || kind == 32267))) {
            item["parentPointer"] = Nostr::isId(key)
                ? eventPointer(key, author, known ? kind : -1, {event.parentHint})
                : Nostr::bookmarkPointer(key, event.parentHint);
        }
        // The thread graph owns its missing-parent deadline and retry budget.
        if (!thread && parent == view.cend()) request(key, false, {event.parentHint});
    }
    if (!author.isEmpty() && people.size() < 160 && !people.contains(author)) people.append(author);
    QString summary = author.isEmpty() ? key.left(8) + "…" + key.right(4) : identity(author).value("name").toString();
    const auto context = replyPreview(kind, parent == view.cend() ? nullptr : &parent.value());
    if (!context.excerpt.isEmpty()) summary += " · " + context.excerpt;
    item["parentSummary"] = summary;
    item["parentIcon"] = context.icon;
}

// Build from the original event, before compact cards remove media or
// replace the text. The composer and the published reply use the same label.
Embeds::ReplyPreview Embeds::replyPreview(int kind, const Nostr::Event *post) {
    ReplyPreview result;
    bool audio = Content::voice(kind), video = Content::video(kind), photo = kind == 20;
    if (post && Content::readable(kind) && !Content::collection(kind)) {
        auto text = post->tags.value("title").left(4096).trimmed();
        if (text.isEmpty() && !Content::voice(kind)) {
            text = post->text.left(4096);
            for (const auto &media : post->attachments)
                if (media.kind != Nostr::Event::Attachment::Unknown && !media.url.isEmpty()) text.remove(media.url);
        }
        text.remove(QChar::ObjectReplacementCharacter);
        result.excerpt = text.simplified().left(240);
        if (!result.excerpt.isEmpty() && result.excerpt.back().isHighSurrogate()) result.excerpt.chop(1);
        audio |= !post->audio.isEmpty();
        video |= !post->video.isEmpty();
        photo |= !post->photos.isEmpty();
    }
    result.icon = audio ? "voice" : video ? "play" : kind == 30023 ? "article"
        : kind == 9802 ? "highlight" : photo ? "photo" : "reply";
    return result;
}
