#include "mentions.h"
#include "nostr.h"
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

namespace {
constexpr int referenceKey = QTextFormat::UserProperty;
constexpr int labelKey = referenceKey + 1;

QString label(QString name) {
    static const QRegularExpression controls(R"([\p{Cc}\p{Cf}])");
    name = name.remove(controls).simplified().left(64);
    return name.isEmpty() ? QString{} : "@" + name;
}

void write(QTextCursor &cursor, const QString &reference, const QString &name, QColor color) {
    QTextCharFormat format;
    format.setProperty(referenceKey, reference);
    format.setProperty(labelKey, name);
    format.setForeground(color);
    cursor.insertText(name, format);
}
}

// Keep identity on the exact text run, not in a name-to-key map. Two accounts
// can have the same display name, and a user can edit either one independently.
QVariantMap Mentions::snapshot(QQuickTextDocument *field) const {
    if (!field || !field->textDocument()) return {};
    auto *document = field->textDocument();
    auto text = document->toPlainText();
    QVariantList spans;
    int offset = 0;
    for (auto block = document->begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto part = it.fragment();
            const auto format = part.charFormat();
            if (!format.hasProperty(referenceKey)) continue;
            const auto name = format.stringProperty(labelKey);
            const auto reference = format.stringProperty(referenceKey);
            if (part.text() != name || name.isEmpty()) continue;
            const int position = part.position() + offset;
            text.replace(position, name.size(), reference);
            spans.append(QVariantMap{{"position", position}, {"name", name.mid(1)}, {"reference", reference}});
            offset += reference.size() - name.size();
        }
    }
    return {{"text", text}, {"mentions", spans}};
}

void Mentions::restore(QQuickTextDocument *field, QVariantMap draft, QColor color) const {
    if (!field || !field->textDocument()) return;
    auto *document = field->textDocument();
    const auto text = document->toPlainText();
    const auto spans = draft.value("mentions").toList();
    QTextCursor cursor(document);
    int end = text.size();
    for (auto it = spans.crbegin(); it != spans.crend(); ++it) {
        const auto span = it->toMap();
        const int position = span.value("position", -1).toInt();
        const auto reference = span.value("reference").toString();
        const auto name = label(span.value("name").toString());
        if (position < 0 || name.isEmpty() || position > end - reference.size()
            || !reference.startsWith("nostr:npub1") || text.mid(position, reference.size()) != reference
            || !Nostr::decode(reference).profile) continue;
        cursor.setPosition(position);
        cursor.setPosition(position + reference.size(), QTextCursor::KeepAnchor);
        write(cursor, reference, name, color);
        end = position;
    }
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
    write(cursor, reference, name, color);
    cursor.insertText(" ", QTextCharFormat{});
    cursor.endEditBlock();
    return cursor.position();
}
