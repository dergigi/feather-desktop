#pragma once
#include "nostr.h"

// Work on Markdown detail rows only. Never subscribe to every reference in a feed of articles.
class DocumentLinks {
public:
    void scan(const QVariantMap &document, Nostr::Event &event);
    void render(QVariantMap &document, const QVariantMap &mentions, QVariantList &cards, bool translation = false) const;

private:
    struct Span {
        qsizetype start, end;
        QString token, key, label;
        bool profile, embed;
    };
    QList<Span> spans;
};
