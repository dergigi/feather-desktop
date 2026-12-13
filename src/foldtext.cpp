#include "backend.h"
#include <QTextBlock>
#include <QTextBoundaryFinder>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextImageFormat>
#include <QTextLayout>

// The input is Backend::format output only. Measure the same rich text that
// TextEdit renders, including the actual dimensions of custom emoji.
QString Backend::foldText(const QString &html, const QFont &font, qreal width, int lines,
                          bool expanded, bool interactive) const {
    if (html.isEmpty() || width < 1 || lines < 1) return {};
    QTextDocument doc;
    doc.setDocumentMargin(0);
    doc.setDefaultFont(font);
    doc.setUseDesignMetrics(true);
    auto options = doc.defaultTextOption();
    options.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    doc.setDefaultTextOption(options);
    doc.setTextWidth(width);
    doc.setHtml(html);
    doc.size();
    if (doc.lineCount() <= lines) return {};

    const auto text = doc.toPlainText();
    const auto block = doc.findBlockByLineNumber(lines - 1);
    if (!block.isValid()) return {};
    const auto line = block.layout()->lineAt(lines - 1 - block.firstLineNumber());
    if (!line.isValid()) return {};
    const auto end = block.position() + line.textStart() + line.textLength();
    QTextCursor prefix(&doc);
    prefix.setPosition(expanded ? int(text.size()) : qMin<int>(end, text.size()), QTextCursor::KeepAnchor);
    const auto original = prefix.selection();
    QTextBoundaryFinder boundaries(QTextBoundaryFinder::Grapheme, text);
    auto layout = [&](int limit) {
        boundaries.setPosition(qMin<int>(limit, text.size()));
        if (!boundaries.isAtBoundary()) boundaries.toPreviousBoundary();
        while (boundaries.position() > 0 && text.at(boundaries.position() - 1).isSpace())
            boundaries.toPreviousBoundary();
        const int cut = qMax(0, boundaries.position());
        QTextCursor cursor(&doc);
        cursor.select(QTextCursor::Document);
        cursor.insertFragment(original);
        cursor.setPosition(cut);
        cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
        cursor.insertText(expanded ? QStringLiteral(" ") : QStringLiteral("…"), QTextCharFormat());
        if (interactive) {
            QTextImageFormat spacer;
            spacer.setName("qrc:/icons/inline-box.svg");
            spacer.setWidth(24);
            spacer.setHeight(24);
            spacer.setVerticalAlignment(QTextCharFormat::AlignMiddle);
            cursor.insertImage(spacer);
        }
        doc.size();
        return doc.lineCount() <= lines;
    };
    if (expanded) layout(text.size());
    else if (!layout(end)) {
        // Leave enough room for both the ellipsis and its inline button.
        int low = 0, high = end - 1;
        while (low < high) {
            const int mid = (low + high + 1) / 2;
            if (layout(mid)) low = mid;
            else high = mid - 1;
        }
        layout(low);
    }
    return doc.toHtml();
}
