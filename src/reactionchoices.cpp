// Adapted from Feather's ReactionChoices.kt (MIT, Gigi).
#include "reactionchoices.h"
#include "relayplan.h"

#include <QDateTime>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <utility>

namespace {
QVariantMap reaction(const QString &content, const QString &image = {}) {
    return {{"content", content}, {"image", image}};
}

bool unicodeEmoji(const QString &content) {
    bool symbol = false;
    for (const auto cp : content.toUcs4()) {
        if ((cp >= 0x1f000 && cp <= 0x1faff) || (cp >= 0x2190 && cp <= 0x21ff)
            || (cp >= 0x2300 && cp <= 0x27bf) || (cp >= 0x2b00 && cp <= 0x2bff)
            || cp == 0xa9 || cp == 0xae || cp == 0x203c || cp == 0x2049 || cp == 0x2122
            || cp == 0x2139 || cp == 0x3030 || cp == 0x303d || cp == 0x3297 || cp == 0x3299 || cp == 0x20e3)
            symbol = true;
        else if (!(cp >= '0' && cp <= '9') && cp != '#' && cp != '*' && cp != 0x200d
                 && cp != 0xfe0e && cp != 0xfe0f && !(cp >= 0xe0020 && cp <= 0xe007f))
            return false;
    }
    return symbol;
}

struct Entry {
    QString key;
    QVariantMap value;
    qint64 time;
};

QList<Entry> history(QList<const Nostr::Event *> events) {
    std::sort(events.begin(), events.end(), [](const auto *a, const auto *b) {
        return a->time == b->time ? a->id < b->id : a->time > b->time;
    });
    QSet<QString> seen;
    QList<Entry> result;
    for (const auto *event : std::as_const(events)) {
        if (seen.contains(event->id)) continue;
        seen.insert(event->id);
        const auto item = ReactionChoices::choice(*event);
        // Legacy likes and dislikes can be displayed and undone, never suggested.
        if (item.isEmpty() || event->text.isEmpty() || event->text == "+" || event->text == "-") continue;
        result.append({event->text + QChar::Null + item.value("image").toString(), item, event->time});
        if (result.size() == 256) break;
    }
    return result;
}

QVariantMap customTag(const QJsonArray &tag) {
    static const QRegularExpression shortcode(R"(\A[a-zA-Z0-9_-]{1,62}\z)");
    const auto code = tag.at(1).toString();
    if (tag.at(0) != "emoji" || !shortcode.match(code).hasMatch()) return {};
    const auto raw = tag.at(2).toString();
    if (raw.size() > 2048) return {};
    const QUrl url(raw, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty()
        || url.authority().contains('@') || url.port(443) != 443) return {};
    // The exact signed URL is part of the reaction identity.
    return reaction(":" + code + ":", raw);
}

QVariantList suggestions(const QList<Entry> &entries) {
    const auto now = QDateTime::currentSecsSinceEpoch();
    QHash<QString, double> scores;
    QHash<QString, QVariantMap> values;
    for (const auto &entry : entries) {
        const auto age = qMax<qint64>(0, now - entry.time);
        scores[entry.key] += 0.1 + std::exp(-double(age) / (30 * 86400));
        values.insert(entry.key, entry.value);
    }
    auto ranked = scores.keys();
    std::sort(ranked.begin(), ranked.end(), [&](const QString &a, const QString &b) {
        return scores.value(a) == scores.value(b) ? a < b : scores.value(a) > scores.value(b);
    });

    QVariantList result;
    if (!entries.isEmpty()) result << entries.first().value;
    for (const auto &key : std::as_const(ranked)) {
        if (key != entries.first().key) result << values.value(key);
        if (result.size() == 6) return result;
    }
    for (const auto *symbol : {"🧡", "😂", "🔥", "🤙", "💜", "🙏"}) {
        const auto item = reaction(QString::fromUtf8(symbol));
        if (!result.contains(item)) result << item;
        if (result.size() == 6) break;
    }
    return result;
}

QString identity(const QVariantMap &choice) {
    return choice.value("content").toString() + QChar::Null + choice.value("image").toString();
}
}

QVariantMap ReactionChoices::choice(const Nostr::Event &event) {
    const auto &text = event.text;
    if (event.kind != 7 || text.size() > 64) return {};
    if (text.isEmpty() || text == "+") return reaction("+");
    if (text == "-" || unicodeEmoji(text)) return reaction(text);
    if (!text.startsWith(':') || !text.endsWith(':')) return {};
    const auto code = text.mid(1, text.size() - 2);
    for (const auto &entry : event.raw["tags"].toArray()) {
        const auto tag = entry.toArray();
        if (tag.at(1) != code) continue;
        const auto item = customTag(tag);
        if (!item.isEmpty()) return item;
    }
    return {};
}

QJsonObject ReactionChoices::Pack::filter() const {
    return {{"kinds", QJsonArray{30030}}, {"authors", QJsonArray{author}},
            {"#d", QJsonArray{identifier}}, {"limit", 1}};
}

void ReactionChoices::Collection::refresh(const Nostr::Event *list,
        const QHash<QString, Nostr::Event> &view, const QHash<QString, QString> &versions,
        const QSet<QString> &muted) {
    if (!list) {
        *this = {};
        return;
    }
    if (sources.value(0) != list->id) {
        references.clear();
        QSet<QPair<QString, QString>> seen;
        for (const auto &entry : list->raw["tags"].toArray()) {
            const auto tag = entry.toArray();
            if (tag.at(0) != "a") continue;
            const auto address = tag.at(1).toString();
            if (!address.startsWith("30030:") || address.count(':') < 2) continue;
            const auto author = address.section(':', 1, 1).toLower();
            const auto identifier = address.section(':', 2);
            if (identifier.size() > 2048) continue;
            if (!Nostr::isId(author) || seen.contains({author, identifier})) continue;
            seen.insert({author, identifier});
            const auto hint = tag.at(2).toString();
            const auto relay = hint.size() <= 512 ? RelayPlan::canonical(QUrl(hint, QUrl::StrictMode)) : QUrl();
            references.append({author, identifier, relay});
            if (references.size() == 16) break;
        }
    }

    QStringList current{list->id};
    packs.clear();
    for (const auto &pack : std::as_const(references)) {
        if (muted.contains(pack.author)) continue;
        packs.append(pack);
        const auto id = versions.value("30030:" + pack.author + ":" + pack.identifier);
        if (!id.isEmpty()) current.append(id);
    }
    if (current == sources) return;
    sources = current;
    choices.clear();
    QSet<QString> combined;
    for (const auto &id : std::as_const(sources)) {
        const auto event = view.constFind(id);
        if (event == view.cend()) continue;
        QSet<QString> local;
        for (const auto &entry : event->raw["tags"].toArray()) {
            const auto item = customTag(entry.toArray());
            if (item.isEmpty()) continue;
            const auto key = identity(item);
            local.insert(key);
            if (!combined.contains(key)) {
                combined.insert(key);
                choices.append(item);
                if (choices.size() == 1024) return;
            }
            if (local.size() == 256) break;
        }
    }
}

ReactionChoices::Options ReactionChoices::options(const QList<const Nostr::Event *> &events,
                                                 const QVariantList &collection) {
    const auto entries = history(events);
    Options result;
    result.suggestions = suggestions(entries);
    QSet<QString> seen;
    for (const auto &entry : entries) {
        if (seen.contains(entry.key)) continue;
        seen.insert(entry.key);
        if (!entry.value.value("image").toString().isEmpty()) result.custom << entry.value;
        else if (result.recent.size() < 60) result.recent << entry.value;
    }
    for (const auto &choice : collection) {
        const auto key = identity(choice.toMap());
        if (seen.contains(key)) continue;
        seen.insert(key);
        result.custom << choice;
        if (result.custom.size() == 1024) break;
    }
    return result;
}
