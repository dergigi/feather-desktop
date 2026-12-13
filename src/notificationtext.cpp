#include "embeds.h"
#include "content.h"
#include "linklayout.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>

namespace {
QString shortKey(const QString &key) {
    return key.left(8) + "…" + key.right(4);
}

// One level of excerpts, as in Android's notificationText. Only rows that
// reach the page may request missing profiles or references. Search stays local.
struct Preview {
    Embeds &context;
    QStringList *quotes;
    int budget = 64;

    QString name(const QString &author) const {
        if (context.muted.contains(author)) return shortKey(author);
        if (quotes && context.people.size() < 160 && !context.people.contains(author))
            context.people.append(author);
        return context.identity(author).value("name").toString();
    }

    const Nostr::Event *post(const QString &key) const {
        const auto it = context.view.constFind(context.versions.value(key, key));
        if (it == context.view.cend() || context.hidden.contains(it->id)
            || !Content::readable(it->kind) || Content::collection(it->kind)) return nullptr;
        return &it.value();
    }

    QString reference(const Nostr::Reference &ref, bool excerpt) {
        if (ref.profile) return "@" + name(ref.key);
        const auto key = ref.address.isEmpty() ? ref.key : ref.address;
        if (!context.allowed(key, ref.author)) return "↗ …";
        const auto *target = post(key);
        if (!target && quotes && excerpt && !context.view.contains(context.versions.value(key, key)))
            context.request(key, false, ref.relays.mid(0, 2));
        const auto author = target ? target->author : ref.author;
        auto label = "↗ " + (author.isEmpty() ? shortKey(key) : "@" + name(author));
        if (target && excerpt) {
            if (quotes && quotes->size() < 3 && !quotes->contains(key)) quotes->append(key);
            const auto body = compact(*target, false);
            if (!body.isEmpty()) label += ": " + body;
        }
        return label;
    }

    QString compact(const Nostr::Event &source, bool excerpt) {
        const int limit = excerpt ? 400 : 120;
        // An entire article can sit behind a single reaction. Avoid walking
        // or copying the full document for a two-line preview. Leave room
        // for the longest supported pointer after the last visible word.
        auto text = source.tags.value("title", source.text).left(16384);
        text.remove(QChar::ObjectReplacementCharacter);
        text = text.simplified();
        QString result;
        qsizetype start = 0;
        for (auto it = LinkLayout::tokens().globalMatch(text); budget && it.hasNext();) {
            const auto match = it.next();
            result += QStringView(text).sliced(start, match.capturedStart() - start).left(limit);
            start = match.capturedStart();
            if (result.size() >= limit) break;
            --budget;
            const auto token = LinkLayout::tokenText(match.captured());
            start += token.size();
            if (token.startsWith('#') && !token.startsWith("#[")) {
                result += token;
                continue;
            }
            const auto ref = Nostr::tokenReference(token, source);
            if (!ref.key.isEmpty() || !ref.address.isEmpty()) {
                result += reference(ref, excerpt);
                continue;
            }
            const auto url = source.resolvedLinks.value(token, token);
            const bool media = std::any_of(source.attachments.cbegin(), source.attachments.cend(),
                [&](const auto &item) { return item.kind != Nostr::Event::Attachment::Unknown && item.url == url; });
            if (!media) result += token.left(limit);
        }
        if (result.size() < limit) result += text.mid(start, limit);
        result = result.simplified().left(limit);
        if (!result.isEmpty() && result.back().isHighSurrogate()) result.chop(1);
        return result;
    }
};
}

QString Embeds::notificationText(const Nostr::Event &event, QStringList *quotes) {
    Preview preview{*this, quotes};
    if (event.kind == 1 || event.kind == 1111 || event.kind == 1244) return preview.compact(event, true);
    auto key = event.parent;
    if (!event.zap.isEmpty()) {
        key = event.zap.value("id").toString();
        if (key.isEmpty()) key = event.zap.value("address").toString();
        // Notifications have no gallery. Keep the sender's image URLs here
        // so an image-only comment never falls back to the referenced post.
        const auto comment = event.zap.value("comment").toString();
        if (!comment.trimmed().isEmpty()) {
            Nostr::Event message;
            message.text = comment;
            // A receipt's tags belong to the invoice provider. The signed
            // request inside description supplied the verified comment.
            if (comment.contains("#[")) {
                if (event.kind == 9321) message.raw = event.raw;
                else for (const auto &entry : event.raw["tags"].toArray()) {
                    const auto tag = entry.toArray();
                    if (tag.at(0) != "description" || tag.size() < 2) continue;
                    message.raw = QJsonDocument::fromJson(tag.at(1).toString().toUtf8()).object();
                    break;
                }
            }
            return preview.compact(message, true);
        }
    }
    const auto *source = preview.post(key);
    return source ? preview.compact(*source, true) : QString{};
}
