#include "engagement.h"
#include "reactionchoices.h"
#include "zapsplits.h"
#include <QJsonArray>
#include <QSet>
#include <QCoreApplication>

namespace {
bool newer(const Nostr::Event &a, const Nostr::Event &b) {
    return a.time == b.time ? a.id < b.id : a.time > b.time;
}

// Preserve fractional sats and avoid adding potentially large invoice values
// together in millisatoshis. The retained evidence is bounded per target.
struct Amount {
    quint64 whole = 0, fraction = 0;
    void add(quint64 msats) {
        whole += msats / 1000;
        fraction += msats % 1000;
        whole += fraction / 1000;
        fraction %= 1000;
    }
    QString text() const {
        auto result = QString::number(whole);
        if (fraction) {
            result += "." + QString::number(fraction).rightJustified(3, '0');
            while (result.endsWith('0')) result.chop(1);
        }
        return result;
    }
};
}

void Engagement::populate(QVariantMap &row, const Nostr::Event &post, const Context &ctx,
                          Events events, QList<Nostr::Event> replies, bool verify, bool expanded,
                          QStringList &people) {
    auto requestProfile = [&](const QString &key) {
        if (people.size() < 160 && !key.isEmpty() && !people.contains(key)) people.append(key);
    };
    auto entry = [&](const Nostr::Event &event, const QString &actor, const QString &content) {
        if (expanded) requestProfile(actor);
        const auto person = ctx.identity(actor);
        return QVariantMap{{"author", actor}, {"name", actor.isEmpty()
                    ? QCoreApplication::translate("Reader", "Anonymous") : person.value("name").toString()},
            {"avatar", person.value("avatar")}, {"id", event.id}, {"created", event.time}, {"text", content.left(600)}};
    };

    if (expanded) {
        const auto splits = ZapSplits::describe(post, ctx.identity);
        for (const auto &split : splits) requestProfile(split.toMap().value("author").toString());
        row["splits"] = splits;
    }
    QVariantList responses, reposts, reactions, zaps, ownChoices;
    QHash<QPair<QString, QString>, int> ownIndex;
    // Build actor rows only for the open detail view. A single loaded
    // timeline can reference thousands of signed engagement events.
    if (expanded) {
        std::sort(replies.begin(), replies.end(), newer);
        for (const auto &reply : std::as_const(replies))
            responses << entry(reply, reply.author, reply.text);
    }

    std::sort(events.begin(), events.end(), [](const auto *a, const auto *b) { return newer(*a, *b); });
    QStringList repostIds, reactionIds;
    QString emoji, image;
    int repostKind = 0;
    QSet<QString> repostAuthors, hashes;
    QSet<QPair<QString, QString>> choices;
    Amount total;
    for (const auto *event : std::as_const(events)) {
        const auto &author = event->author;
        const bool own = author == ctx.account;
        if (event->kind == 9735) {
            const auto key = event->zap.value("recipient").toString();
            if (verify && key != post.author) {
                bool split = false;
                for (const auto &tag : post.raw["tags"].toArray()) {
                    const auto parts = tag.toArray();
                    if (parts.at(0) == "zap" && parts.at(1) == key) { split = true; break; }
                }
                if (!split) continue;
            }
            if (verify) requestProfile(key);
            const auto proof = ctx.verifier->amount(*event, post, ctx.profiles.value(key), verify);
            if (!proof.msats || hashes.contains(proof.hash)) continue;
            hashes.insert(proof.hash);
            const auto sender = event->zap.value("sender").toString();
            total.add(proof.msats);
            if (sender == ctx.account) row["zapped"] = true;
            if (expanded) {
                auto activity = entry(*event, sender, event->zap.value("comment").toString());
                Amount amount;
                amount.add(proof.msats);
                activity["amount"] = amount.text();
                zaps << activity;
            }
        } else if (event->kind == 7) {
            const auto choice = ReactionChoices::choice(*event);
            if (choice.isEmpty()) continue;
            const auto text = choice.value("content").toString(), icon = choice.value("image").toString();
            if (own) {
                const auto pair = qMakePair(text, icon);
                if (!ownIndex.contains(pair)) {
                    ownIndex.insert(pair, ownChoices.size());
                    ownChoices << choice;
                }
                auto &record = ownChoices[ownIndex.value(pair)];
                auto value = record.toMap();
                auto ids = value.value("ids").toStringList();
                ids.append(event->id);
                value["ids"] = ids;
                record = value;
                if (reactionIds.isEmpty()) { emoji = text; image = icon; }
                if (emoji == text && image == icon) reactionIds.append(event->id);
            }
            const auto key = qMakePair(author, text + QChar::Null + icon);
            if (choices.contains(key)) continue;
            choices.insert(key);
            if (!expanded) continue;
            auto reaction = entry(*event, author, text);
            reaction["image"] = icon;
            reactions << reaction;
        } else {
            if (own) {
                if (repostIds.isEmpty()) repostKind = event->kind;
                repostIds.append(event->id);
            }
            if (repostAuthors.contains(author)) continue;
            repostAuthors.insert(author);
            if (expanded) reposts << entry(*event, author, {});
        }
    }
    if (expanded) row["details"] = QVariantMap{{"replies", responses}, {"reposts", reposts}, {"reactions", reactions}, {"zaps", zaps}};
    row["replies"] = replies.size();
    row["reactions"] = choices.size();
    row["reposts"] = repostAuthors.size();
    if (!hashes.isEmpty()) row["zapSats"] = total.text();
    row["ownRepost"] = repostIds.value(0);
    row["ownRepostKind"] = repostKind;
    row["ownRepostIds"] = repostIds;
    row["ownReaction"] = reactionIds.value(0);
    row["ownReactionIds"] = reactionIds;
    row["ownChoices"] = ownChoices;
    row["ownEmoji"] = emoji;
    row["ownEmojiImage"] = image;
}
