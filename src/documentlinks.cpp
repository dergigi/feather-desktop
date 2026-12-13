#include "documentlinks.h"
#include "linklayout.h"
#include <QRegularExpression>
#include <QSet>
#include <QXmlStreamReader>

void DocumentLinks::scan(const QVariantMap &document, Nostr::Event &event) {
    // Only inspect md4c's generated tags. Raw HTML is disabled by Content::markdown.
    const auto html = document.value("rich").toString();
    static const QRegularExpression tags(R"(<(/?)([a-z0-9]+)\b[^>]*>)");
    const int limit = event.kind == 30023 ? 16 : 3;
    int code = 0, compact = 0, budget = 128;
    qsizetype cursor = 0, anchor = -1, labelStart = 0;
    QString destination;
    auto record = [&](qsizetype start, qsizetype end, const QString &token, const QString &label) {
        if (budget <= 0 || token.startsWith('#')) return;
        --budget;
        const auto ref = LinkLayout::reference(token);
        const auto key = ref.address.isEmpty() ? ref.key : ref.address;
        if (key.isEmpty()) return;
        const bool embed = !ref.profile && ref.external.isEmpty() && !compact && key != event.id && key != event.address
            && event.quotes.size() < limit;
        if (ref.profile) {
            if (event.mentions.size() < 24) event.mentions.insert(token, key);
        } else if (embed) {
            event.quotes.insert(token, key);
            if (!ref.author.isEmpty()) event.quoteAuthors.insert(token, ref.author);
        }
        spans.append({start, end, token, key, label, ref.profile, embed});
    };
    auto prose = [&](qsizetype end) {
        if (code || anchor >= 0 || cursor >= end) return;
        const auto text = QStringView(html).sliced(cursor, end - cursor);
        for (auto it = LinkLayout::tokens().globalMatchView(text); budget && it.hasNext();) {
            const auto match = it.next();
            const auto token = LinkLayout::tokenText(match.captured());
            const auto start = cursor + match.capturedStart();
            record(start, start + token.size(), token, {});
        }
    };
    for (auto it = tags.globalMatch(html); budget && it.hasNext();) {
        const auto tag = it.next();
        prose(tag.capturedStart());
        cursor = tag.capturedEnd();
        const auto name = tag.capturedView(2);
        const bool closing = !tag.capturedView(1).isEmpty();
        if (name == u"code" || name == u"pre") code += closing ? -1 : 1;
        if (name == u"table" || (name.size() == 2 && name.startsWith(u'h') && name.back().isDigit()))
            compact += closing ? -1 : 1;
        if (name != u"a" || code) continue;
        if (!closing) {
            anchor = tag.capturedStart();
            labelStart = cursor;
            QXmlStreamReader xml(tag.captured());
            destination = xml.readNextStartElement() ? xml.attributes().value("href").toString() : QString();
        } else if (anchor >= 0) {
            const auto label = html.mid(labelStart, tag.capturedStart() - labelStart);
            // Preserve linked artwork and literal examples, including their original figure slots.
            if (!label.contains("<img ") && !label.contains("<code>"))
                record(anchor, cursor, destination, label);
            anchor = -1;
        }
    }
    prose(html.size());
}

void DocumentLinks::render(QVariantMap &document, const QVariantMap &mentions, QVariantList &cards, bool translation) const {
    if (spans.isEmpty()) return;
    const auto html = document.value("rich").toString();
    const auto pictures = document.value("figures").toList();
    const auto hidden = document.value("hiddenQuotes").toStringList();
    const QString box = "<img src='qrc:/icons/inline-box.svg'>";
    QVariantList figures, ordered;
    QHash<QString, QVariantMap> available;
    for (const auto &card : std::as_const(cards)) {
        const auto value = card.toMap();
        available.insert(value.value("key").toString(), value);
    }
    QString result;
    qsizetype cursor = 0, picture = 0;
    auto append = [&](qsizetype end) {
        const auto section = QStringView(html).sliced(cursor, end - cursor);
        result += section;
        for (int i = section.count(box); i > 0; --i) figures.append(pictures.value(picture++));
    };
    for (const auto &span : spans) {
        append(span.start);
        cursor = span.end;
        if (span.embed && hidden.contains(span.key)) continue;
        auto href = span.token;
        if (!href.startsWith("https://", Qt::CaseInsensitive)) {
            if (href.startsWith("nostr:", Qt::CaseInsensitive)) href.remove(0, 6);
            href.prepend("nostr:");
        }
        if (span.embed && available.contains(span.key)) {
            // Keep the list in reading order for the keyboard and deletion subscriptions.
            auto card = available.take(span.key);
            const auto index = translation ? cards.indexOf(card) : ordered.size();
            card["token"] = span.token;
            ordered.append(card);
            figures.append(QVariantMap{{"quote", index}, {"alt", href}});
            result += box;
            continue;
        }
        const auto shortKey = span.key.left(8) + "…" + span.key.right(4);
        QString caption = span.label;
        if (caption.isEmpty() || caption == span.token || caption == href)
            caption = (span.profile ? "@" + mentions.value(span.token, shortKey).toString()
                                    : "↗ " + shortKey).toHtmlEscaped();
        result += "<a href=\"" + href.toHtmlEscaped() + "\">" + caption + "</a>";
    }
    append(html.size());
    if (!translation) cards = ordered;
    document["rich"] = result;
    document["figures"] = figures;
}
