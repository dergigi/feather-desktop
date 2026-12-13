#pragma once

#include <QSet>
#include <QVariantList>

struct ImageCandidate {
    QString url;
    bool avatar, small;
    QString key() const { return avatar ? "avatar:" + url : url; }
};

struct ImageWindow {
    QList<ImageCandidate> upcoming;
    QSet<QString> visible;
    ImageWindow(const QVariantList &rows, int first, int last, bool previews);
};
