// Adapted from Feather's HighlightContent.kt (MIT, Gigi).
#include "highlights.h"
#include "highlightsource.h"
#include "linklayout.h"
#include <QJsonArray>
#include <QUrl>
#include <QStringTokenizer>
#include <QXmlStreamReader>
#include <md4c-html.h>

namespace {
struct Run {
    qsizetype start;
    QString link;
    bool bold, italic, code, strike;
};
struct Text {
    QString plain;
    QList<Run> runs;
};

// Parse the same Markdown dialect as articles. Keep only text and inline
// formatting. An image contributes its description, never an image request.
Text parse(QString raw) {
    raw.remove(QChar::ObjectReplacementCharacter);
    const auto bytes = raw.toUtf8();
    // A reference-style link may reuse the same long destination many times.
    // Bound the generated representation independently of signed event size.
    constexpr qsizetype maxHtml = 1024 * 1024;
    QByteArray html("<root>");
    md_html(bytes.constData(), bytes.size(), [](const char *s, MD_SIZE n, void *target) {
        auto &out = *static_cast<QByteArray *>(target);
        out.append(s, qMin(qsizetype(n), maxHtml - out.size()));
    }, &html, MD_FLAG_NOHTML | MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_PERMISSIVEURLAUTOLINKS,
        MD_HTML_FLAG_XHTML);
    if (html.size() == maxHtml) return {raw, {{0, {}, false, false, false, false}}};
    html += "</root>";
    QXmlStreamReader xml(html);
    Text text;
    int bold = 0, italic = 0, code = 0, strike = 0;
    QString link;
    while (!xml.atEnd()) {
        xml.readNext();
        QString value;
        if (xml.isCharacters()) value = xml.text().toString();
        else if (xml.isStartElement() || xml.isEndElement()) {
            const auto tag = xml.name();
            const auto delta = xml.isStartElement() ? 1 : -1;
            if (tag == u"strong" || (tag.size() == 2 && tag.startsWith(u'h') && tag.back().isDigit())) bold += delta;
            if (tag == u"em") italic += delta;
            if (tag == u"code") code += delta;
            if (tag == u"del") strike += delta;
            if (tag == u"a") link = delta > 0 ? xml.attributes().value("href").toString() : QString();
            if (delta > 0 && tag == u"img") value = xml.attributes().value("alt").toString();
            if (delta > 0 && tag == u"li") value = QStringLiteral("• ");
        }
        value.remove(QChar::ObjectReplacementCharacter);
        if (value.isEmpty()) continue;
        text.runs.append({text.plain.size(), link, bold > 0, italic > 0, code > 0, strike > 0});
        text.plain += value;
    }
    if (xml.hasError()) return {raw, {{0, {}, false, false, false, false}}};
    while (text.plain.endsWith('\n')) text.plain.chop(1);
    return text;
}

struct Range { qsizetype start, end; };
QList<Range> matches(const QString &context, const QString &content) {
    const auto needle = content.simplified();
    if (needle.isEmpty()) return {};
    QString haystack;
    QList<qsizetype> offsets;
    for (qsizetype i = 0; i < context.size(); ++i) {
        const QChar c = context.at(i).isSpace() ? QChar(' ') : context.at(i);
        if (c == ' ' && haystack.endsWith(' ')) continue;
        offsets.append(i);
        haystack += c;
    }
    QList<Range> ranges;
    qsizetype at = 0;
    while ((at = haystack.indexOf(needle, at)) >= 0) {
        const Range match{offsets.at(at), offsets.at(at + needle.size() - 1) + 1};
        if (!ranges.isEmpty() && ranges.last().end == match.start) ranges.last().end = match.end;
        else ranges.append(match);
        at += needle.size();
    }
    return ranges;
}

QString anchor(const QString &url, const QString &label) {
    return "<a href=\"" + url.toHtmlEscaped() + "\">" + label + "</a>";
}

QString linked(const QString &token, const QString &label, QStringList &profiles) {
    if (token.size() > 8192) return label;
    if (token.startsWith("#[")) return label;
    if (token.startsWith('#')) return anchor(token, label);
    if (token.startsWith("https://", Qt::CaseInsensitive) || token.startsWith("http://", Qt::CaseInsensitive)) {
        const QUrl url(token, QUrl::StrictMode);
        if (url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty()) return anchor(token, label);
        return label;
    }
    const auto ref = Nostr::decode(token);
    if (ref.key.isEmpty() && ref.address.isEmpty()) return label;
    const auto href = token.startsWith("nostr:", Qt::CaseInsensitive) ? token : "nostr:" + token;
    if (label != token) return anchor(href, label);
    if (ref.profile && profiles.size() < 24) {
        profiles.append(ref.key);
        return anchor(href, QString(QChar::ObjectReplacementCharacter));
    }
    return anchor(href, (ref.profile ? "@" : "↗ ") + href.mid(6, 13).toHtmlEscaped() + "…");
}

QString prose(const QString &text, const Run &run, QStringList &profiles) {
    if (run.code) return text.toHtmlEscaped();
    if (!run.link.isEmpty()) return linked(run.link, text.toHtmlEscaped(), profiles);
    QString html;
    qsizetype offset = 0;
    for (auto it = LinkLayout::tokens().globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        auto token = match.captured();
        if (token.startsWith("http", Qt::CaseInsensitive)) token = LinkLayout::tokenText(token);
        html += text.mid(offset, match.capturedStart() - offset).toHtmlEscaped();
        html += linked(token, token.toHtmlEscaped(), profiles);
        offset = match.capturedStart() + token.size();
    }
    return html + text.mid(offset).toHtmlEscaped();
}

QString render(const Text &text, const QList<Range> &marks, qsizetype start, qsizetype end, QStringList &profiles) {
    const auto &plain = text.plain;
    if (start && start < plain.size() && plain.at(start).isLowSurrogate()) --start;
    if (end < plain.size() && plain.at(end).isLowSurrogate()) ++end;
    QString html = start ? QStringLiteral("…") : QString();
    const auto previous = profiles.size();
    qsizetype mark = 0;
    for (qsizetype i = 0; i < text.runs.size(); ++i) {
        const auto &run = text.runs.at(i);
        const auto until = i + 1 < text.runs.size() ? qMin(end, text.runs.at(i + 1).start) : end;
        for (auto at = qMax(start, run.start); at < until;) {
            while (mark < marks.size() && marks.at(mark).end <= at) ++mark;
            const bool gold = mark < marks.size() && marks.at(mark).start <= at;
            const auto next = mark == marks.size() ? until : qMin(until, gold ? marks.at(mark).end : marks.at(mark).start);
            auto piece = prose(plain.mid(at, next - at), run, profiles);
            if (run.bold) piece = "<b>" + piece + "</b>";
            if (run.italic) piece = "<i>" + piece + "</i>";
            if (run.strike) piece = "<s>" + piece + "</s>";
            if (run.code) piece = "<code>" + piece + "</code>";
            if (gold) piece = "<span class='gold'>" + piece + "</span>";
            html += piece;
            if (html.size() > 1024 * 1024) {
                profiles.resize(previous);
                return plain.mid(start, end - start).toHtmlEscaped().replace('\n', "<br>");
            }
            at = next;
        }
    }
    if (end < plain.size()) html += "…";
    return html.replace('\n', "<br>");
}

Highlights::Page build(const Nostr::Event &event, bool detail) {
    Highlights::Page page;
    page.source = HighlightSource::presentation(event);
    const auto comment = parse(event.tags.value("comment"));
    const auto length = comment.plain.size();
    page.comment = render(comment, {}, 0, detail ? length : qMin(length, 600), page.profiles);
    const auto content = parse(event.text.trimmed());
    const auto context = parse(event.tags.value("context"));
    auto ranges = matches(context.plain, content.plain);
    const bool standalone = ranges.isEmpty();
    const auto &text = standalone ? content : context;
    const auto size = text.plain.size();
    if (standalone) ranges.append({0, size});
    const auto start = detail || size <= 1600 ? 0 : qMax<qsizetype>(0, ranges.first().start - 180);
    const auto end = detail ? size : qMin(size, start + (standalone ? 1400 : 1600));
    page.passage = render(text, ranges, start, end, page.profiles);
    return page;
}
}

void Highlights::present(QVariantMap &row, const Nostr::Event &event, bool detail, Cache &cache,
                         const std::function<QString(QString)> &name) {
    const auto id = event.id + (detail ? "/full" : "/card");
    auto *page = cache.object(id);
    Page fresh;
    if (!page) {
        fresh = build(event, detail);
        const auto cost = 512 + 2 * (fresh.comment.size() + fresh.passage.size()) + 256 * fresh.profiles.size();
        if (cost <= cache.maxCost()) {
            cache.insert(id, new Page(fresh), cost);
            page = cache.object(id);
        } else page = &fresh;
    }
    auto source = page->source;
    const auto author = source.value("author").toString();
    if (!author.isEmpty()) {
        const auto label = name(author);
        if (label.isEmpty()) source.remove("author");
        else {
            source["name"] = label.toHtmlEscaped();
            source["profile"] = "nostr:" + Nostr::encode(author, true);
        }
    }
    const auto key = source.value("key").toString();
    if (!key.isEmpty()) {
        const auto pointer = Nostr::isId(key) ? Nostr::encode(key, false) : Nostr::encodeAddress(key);
        source["url"] = pointer.isEmpty() ? "https://njump.me/" + Nostr::encodeAddress(key, true) : "nostr:" + pointer;
    }
    row["highlight"] = source;
    QVariantList parts;
    int index = 0;
    const auto append = [&](const QString &html, QString type) {
        if (html.isEmpty()) return;
        QString rich;
        bool first = true;
        for (auto piece : QStringTokenizer(html, QChar(QChar::ObjectReplacementCharacter))) {
            if (!first && index < page->profiles.size()) {
                const auto key = page->profiles.at(index++);
                const auto label = name(key);
                rich += "@" + (label.isEmpty() ? Nostr::encode(key, true).left(13) + "…" : label.toHtmlEscaped());
            }
            first = false;
            rich += piece;
        }
        parts.append(QVariantMap{{"rich", rich}, {"highlight", type}});
    };
    append(page->comment, "comment");
    append(page->passage, "passage");
    if (source.contains("url")) parts.append(QVariantMap{{"highlight", "credit"}, {"source", source}});
    row["parts"] = parts;
}
