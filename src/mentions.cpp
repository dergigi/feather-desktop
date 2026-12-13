#include "mentions.h"
#include "nostr.h"
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <algorithm>

namespace {
constexpr int referenceKey = QTextFormat::UserProperty;
constexpr int labelKey = referenceKey + 1;
constexpr int authorKey = labelKey + 1;
constexpr int chosenKey = authorKey + 1;

QString label(QString name) {
    static const QRegularExpression controls(R"([\p{Cc}\p{Cf}])");
    name = name.remove(controls).simplified().left(64);
    return name.isEmpty() ? QString{} : "@" + name;
}

void write(QTextCursor &cursor, const QString &reference, const QString &name, const QString &author, QColor color, bool chosen = false) {
    QTextCharFormat format;
    format.setProperty(referenceKey, reference);
    format.setProperty(labelKey, name);
    format.setProperty(authorKey, author);
    format.setProperty(chosenKey, chosen);
    format.setForeground(color);
    cursor.insertText(name, format);
}

// Qt extends the preceding character format when typing at a label's
// right edge. Keep punctuation and whitespace outside the pointer. Editing
// the name itself turns it back into plain text.
int labelLength(const QTextFragment &part) {
    const auto name = part.charFormat().stringProperty(labelKey);
    const auto text = part.text();
    if (name.isEmpty() || !text.startsWith(name)) return 0;
    if (text.size() > name.size()) {
        const auto next = text.at(name.size());
        if (next.isLetterOrNumber() || next == '_') return 0;
    }
    return name.size();
}

// Only a selection containing an entire label gets the original pointer.
// Partial selections are ordinary text, just as they appear in the editor.
QVariantMap serialize(QTextDocument *document, int start, int end) {
    auto text = document->toPlainText().mid(start, end - start);
    QVariantList spans;
    int offset = -start;
    for (auto block = document->findBlock(start); block.isValid() && block.position() < end; block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto part = it.fragment();
            if (part.position() < start || part.position() >= end) continue;
            const auto format = part.charFormat();
            if (!format.hasProperty(referenceKey)) continue;
            const auto name = format.stringProperty(labelKey);
            const auto reference = format.stringProperty(referenceKey);
            if (!labelLength(part) || part.position() + name.size() > end) continue;
            const int position = part.position() + offset;
            text.replace(position, name.size(), reference);
            spans.append(QVariantMap{{"position", position}, {"name", name.mid(1)}, {"reference", reference}});
            offset += reference.size() - name.size();
        }
    }
    return {{"text", text}, {"mentions", spans}};
}
}

QVariantMap Mentions::snapshot(QQuickTextDocument *field) const {
    if (!field || !field->textDocument()) return {};
    auto *document = field->textDocument();
    return serialize(document, 0, document->characterCount() - 1);
}

bool Mentions::atLabel(QQuickTextDocument *field, int position) const {
    auto *document = field ? field->textDocument() : nullptr;
    if (!document || position <= 0 || position >= document->characterCount()) return false;
    QTextCursor cursor(document);
    cursor.setPosition(position);
    return cursor.charFormat().hasProperty(referenceKey);
}

QString Mentions::selection(QQuickTextDocument *field, int start, int end) const {
    auto *document = field ? field->textDocument() : nullptr;
    if (!document || start < 0 || start >= end || end >= document->characterCount()) return {};
    return serialize(document, start, end).value("text").toString();
}

void Mentions::formatPointers(QTextDocument *document, QColor color, const QVariantList &saved, bool restore) const {
    const auto text = document->toPlainText();
    if (text.size() > 8000) return;
    QTextCursor cursor(document);
    bool editing = false;
    auto begin = [&] {
        if (editing) return;
        if (restore) cursor.beginEditBlock();
        else cursor.joinPreviousEditBlock();
        editing = true;
    };
    // A single author can have several encodings and relay hints. Resolve
    // the display name once, keeping each original reference for signing.
    struct Mention {
        int position, length;
        QString reference, author, shown;
        bool chosen;
    };
    QList<Mention> mentions;
    QHash<QString, QString> choices, previous;
    int remaining = 32;
    if (!restore) {
        QList<QPair<int, int>> plain;
        for (auto block = document->begin(); block.isValid(); block = block.next()) {
            for (auto it = block.begin(); !it.atEnd(); ++it) {
                const auto part = it.fragment();
                if (!part.charFormat().hasProperty(referenceKey)) continue;
                const int kept = labelLength(part);
                if (kept) {
                    --remaining;
                    const auto format = part.charFormat();
                    const auto author = format.stringProperty(authorKey);
                    const auto name = format.stringProperty(labelKey);
                    const bool chosen = format.boolProperty(chosenKey);
                    if (chosen) choices.insert(author, name);
                    mentions.append({part.position(), kept, format.stringProperty(referenceKey), author, name, chosen});
                }
                if (kept < part.length()) plain.append({part.position() + kept, part.position() + part.length()});
            }
        }
        for (const auto &[start, end] : std::as_const(plain)) {
            begin();
            cursor.setPosition(start);
            cursor.setPosition(end, QTextCursor::KeepAnchor);
            cursor.setCharFormat(QTextCharFormat{});
        }
    }
    // Keep web addresses intact, including profile pointers in query strings.
    static const QRegularExpression tokens(
        R"((?:https?://|blossom:)[^\s<>"']+|\b(?:nostr:)?(?:npub|nprofile)1[a-z0-9]{6,2048}\b)",
        QRegularExpression::CaseInsensitiveOption);
    QHash<int, QVariantMap> labels;
    for (const auto &item : saved) {
        const auto span = item.toMap();
        labels.insert(span.value("position", -1).toInt(), span);
    }
    for (auto it = tokens.globalMatch(text); it.hasNext() && remaining > 0;) {
        const auto match = it.next();
        const auto reference = match.captured();
        if (!reference.startsWith('n', Qt::CaseInsensitive)) continue;
        const auto ref = Nostr::decode(reference);
        if (!ref.profile || !Nostr::isId(ref.key)) continue;
        const int position = match.capturedStart();
        cursor.setPosition(position + 1);
        if (cursor.charFormat().hasProperty(referenceKey)) continue;
        const auto span = labels.value(position);
        const auto savedName = span.value("reference") == reference ? label(span.value("name").toString()) : QString{};
        mentions.append({position, int(reference.size()), reference, ref.key, savedName, false});
        --remaining;
    }
    for (const auto &mention : mentions) {
        const auto &key = mention.author;
        if (mention.shown.isEmpty() || mention.shown == label(key.left(8) + "…" + key.right(4))) continue;
        previous.insert(key, mention.shown);
    }
    std::sort(mentions.begin(), mentions.end(), [](const Mention &a, const Mention &b) { return a.position > b.position; });
    QHash<QString, QString> resolved;
    for (const auto &mention : std::as_const(mentions)) {
        const auto &key = mention.author;
        auto &name = resolved[key];
        if (name.isEmpty()) {
            name = choices.value(key);
            const auto profile = profiles.value(key);
            if (name.isEmpty()) name = label(profile.value("display_name").toString());
            if (name.isEmpty()) name = label(profile.value("name").toString());
            if (name.isEmpty()) name = previous.value(key);
            if (name.isEmpty()) name = label(key.left(8) + "…" + key.right(4));
        }
        if (!restore && mention.shown == name) continue;
        begin();
        cursor.setPosition(mention.position);
        cursor.setPosition(mention.position + mention.length, QTextCursor::KeepAnchor);
        write(cursor, mention.reference, name, key, color, mention.chosen);
    }
    if (editing) cursor.endEditBlock();
}

void Mentions::compact(QQuickTextDocument *field, QColor color) const {
    if (!field || !field->textDocument() || field->textDocument()->isRedoAvailable()) return;
    formatPointers(field->textDocument(), color, {}, false);
}

void Mentions::restore(QQuickTextDocument *field, QVariantMap draft, QColor color) const {
    if (!field || !field->textDocument()) return;
    auto *document = field->textDocument();
    formatPointers(document, color, draft.value("mentions").toList(), true);
    document->clearUndoRedoStacks();
}

int Mentions::insert(QQuickTextDocument *field, int start, int end, QVariantMap person, QColor color) const {
    if (!field || !field->textDocument()) return -1;
    auto *document = field->textDocument();
    const auto key = person.value("author").toString();
    const auto name = label(person.value("name").toString());
    if (!Nostr::isId(key) || name.isEmpty() || start < 0 || end <= start || end >= document->characterCount()
        || document->characterAt(start) != '@') return -1;
    const auto reference = "nostr:" + Nostr::encode(key, true);
    if (snapshot(field).value("text").toString().size() - (end - start) + reference.size() + 1 > 8000) return -1;
    QTextCursor cursor(document);
    cursor.beginEditBlock();
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    write(cursor, reference, name, key, color, true);
    cursor.insertText(" ", QTextCharFormat{});
    cursor.endEditBlock();
    return cursor.position();
}
