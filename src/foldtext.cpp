#include "backend.h"
#include <QTextBlock>
#include <QAbstractTextDocumentLayout>
#include <QTextBoundaryFinder>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextImageFormat>
#include <QTextLayout>

// The input is Backend::format output only. Measure the same rich text that
// TextEdit renders, including the actual dimensions of custom emoji.
QString Backend::foldText(const QString &html, const QFont &font, qreal width, int lines,
                          bool expanded, bool interactive, bool hasCards) const {
    if (html.isEmpty() || width < 1 || lines < 1) return {};
    QTextDocument doc;
    doc.setUndoRedoEnabled(false);
    doc.setDocumentMargin(0);
    doc.setDefaultFont(font);
    doc.setUseDesignMetrics(true);
    auto options = doc.defaultTextOption();
    options.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    doc.setDefaultTextOption(options);
    doc.setTextWidth(width);
    doc.setHtml(html);
    // QTextDocument::lineCount counts blocks with the rich-text layout.
    // Count the wrapped lines in each block, including explicit breaks.
    auto overflow = [&](int *end = nullptr) {
        doc.documentLayout()->documentSize();
        int remaining = lines;
        for (auto block = doc.begin(); block.isValid(); block = block.next()) {
            const auto *layout = block.layout();
            if (end && remaining > 0 && remaining <= layout->lineCount()) {
                const auto line = layout->lineAt(remaining - 1);
                *end = block.position() + line.textStart() + line.textLength();
            }
            remaining -= layout->lineCount();
            if (remaining < 0) return true;
        }
        return false;
    };
    int end = 0;
    const bool clipped = overflow(&end);
    if (!clipped && !hasCards) return {};
    if (expanded || !clipped) {
        auto result = html;
        result.insert(result.lastIndexOf("</div>"), QStringLiteral(
            " <img src='qrc:/icons/inline-box.svg' width='24' height='24' style='vertical-align:middle'>"));
        return result;
    }
    const auto text = doc.toPlainText();
    QTextCursor prefix(&doc);
    prefix.setPosition(qMin<int>(end, text.size()), QTextCursor::KeepAnchor);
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
        cursor.insertText(QStringLiteral("…"), QTextCharFormat());
        if (interactive) {
            QTextImageFormat spacer;
            spacer.setName("qrc:/icons/inline-box.svg");
            spacer.setWidth(24);
            spacer.setHeight(24);
            spacer.setVerticalAlignment(QTextCharFormat::AlignMiddle);
            cursor.insertImage(spacer);
        }
        return !overflow();
    };
    if (!layout(end)) {
        // Leave enough room for both the ellipsis and its inline button.
        int low = 0, high = end - 1;
        while (low < high) {
            const int mid = (low + high + 1) / 2;
            if (layout(mid)) low = mid;
            else high = mid - 1;
        }
        layout(low);
    }
    // Qt drops the no-underline style on anchors when exporting HTML.
    return doc.toHtml().replace("<a href=", "<a style='text-decoration:none' href=");
}
