#include "collections.h"
#include "content.h"

#include <QJsonArray>
#include <QSet>

namespace {
// Lists can contain encrypted content. Only inspect the signed public tags,
// including when deciding whether a list should make a tab discoverable.
bool readList(const Nostr::Event &event, QVariantMap *result) {
    const bool people = event.kind == 3 || event.kind == 30000;
    if (!people && event.kind != 10003 && event.kind != 30003) return false;

    const auto tags = event.raw["tags"].toArray();
    QString title;
    for (const auto &entry : tags) {
        const auto tag = entry.toArray();
        if (tag.at(0) == "d" && tag.at(1).toString().trimmed().compare("mute", Qt::CaseInsensitive) == 0)
            return false;
        if (tag.at(0) == "title" && title.isEmpty())
            title = tag.at(1).toString().simplified().left(300);
    }

    QSet<QString> seen;
    QVariantList entries;
    for (const auto &entry : tags) {
        const auto tag = entry.toArray();
        const auto field = tag.at(0).toString(), value = tag.at(1).toString();
        QString key, type, author, label;
        if ((people && field == "p") || (!people && field == "e")) {
            key = value.toLower();
            if (!Nostr::isId(key)) continue;
            type = people ? "profile" : "thread";
            if (people) author = key;
        } else if (!people && field == "a") {
            // Split only twice. The d identifier can contain colons or be empty.
            const auto first = value.indexOf(':');
            const auto second = value.indexOf(':', first + 1);
            if (first < 1 || second != first + 65) continue;
            bool valid = false;
            const auto kind = value.left(first).toInt(&valid);
            if (!valid || QString::number(kind) != value.left(first)) continue;
            author = value.mid(first + 1, 64).toLower();
            if (!Nostr::isId(author)) continue;
            const auto identifier = value.mid(second + 1);
            if (identifier.size() > 2048 || (kind == 30000 && identifier.trimmed().toLower() == "mute")) continue;
            key = QString::number(kind) + ":" + author + ":" + identifier;
            // Keep external references only when the entire address fits a
            // public pointer. Never truncate an identifier to make it fit.
            if ((kind < 30000 || kind > 39999 || !Content::readable(kind))
                && Nostr::bookmarkPointer(key, {}).isEmpty()) continue;
            type = "address";
            label = identifier.simplified().left(200);
        } else {
            continue;
        }
        if (!result) return true;
        if (seen.contains(key)) continue;
        seen.insert(key);
        if (label.isEmpty()) {
            const auto &id = author.isEmpty() ? key : author;
            label = id.left(8) + "…" + id.right(6);
        }
        QVariantMap item{{"key", key}, {"type", type}, {"author", author}, {"label", label}};
        if (!people && tag.at(2).isString()) item["hint"] = tag.at(2).toString();
        if (type == "address" && !key.startsWith("32267:") && key.section(':', 2).toUtf8().size() <= 255)
            item["browser"] = true; // Cleared when the reader has a verified local copy.
        entries << item;
        if (entries.size() == 5000) break;
    }
    if (entries.isEmpty()) return false;
    *result = {{"id", event.id}, {"people", people}, {"title", title}, {"entries", entries}};
    return true;
}
}

bool Collections::matches(const Nostr::Event &event) {
    return readList(event, nullptr);
}

QVariantMap Collections::presentation(const Nostr::Event &event) {
    QVariantMap result;
    readList(event, &result);
    return result;
}
