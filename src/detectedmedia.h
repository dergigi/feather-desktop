#pragma once

#include <QCache>
#include <QString>

namespace Nostr { struct Event; }

// Only actual preview responses populate this account-local index. Looking up
// an inline link or a poll label never initiates a request for its headers.
class DetectedMedia {
public:
    bool remember(const QString &url, const QString &source, const QString &mime);
    bool clear();
    QString image(const QString &url) const;
    void project(QHash<QString, Nostr::Event> &view) const;
private:
    struct Entry { QString source, mime; };
    QCache<QString, Entry> entries{256};
};
