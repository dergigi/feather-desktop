#pragma once

#include "nostr.h"
#include <QJsonArray>
#include <QSet>
#include <QUrl>

namespace ReactionChoices {
QVariantMap choice(const Nostr::Event &event);

struct Pack {
    QString author, identifier;
    QUrl hint;
    QJsonObject filter() const;
};

// Reader-thread cache. Keep only the public choices and pack coordinates.
// Signed list content never enters a picker or account-editing model.
struct Collection {
    void refresh(const Nostr::Event *list, const QHash<QString, Nostr::Event> &view,
                 const QHash<QString, QString> &versions, const QSet<QString> &muted);
    QList<Pack> packs;
    QVariantList choices;
    QStringList sources;
private:
    QList<Pack> references;
};

struct Options {
    QVariantList suggestions, recent, custom;
};
Options options(const QList<const Nostr::Event *> &events, const QVariantList &collection);
}
