#pragma once

#include "nostr.h"
#include "highlights.h"
#include "relayfilters.h"
#include <QSet>
#include <QUrl>
#include <functional>

// One projection pass shares lookup limits across ordinary quotes, reposts
// and assertions. Nothing here outlives the reader's verified event view.
struct Embeds {
    const QHash<QString, Nostr::Event> &view;
    const QHash<QString, QString> &versions;
    const QSet<QString> &hidden, &muted;
    RelayFilters::Filters &filters;
    QHash<QUrl, QSet<QString>> &special;
    QStringList &people;
    std::function<QVariantMap(QString)> identity;
    std::function<QVariantMap(const Nostr::Event &)> replyContext;
    std::function<void(QVariantMap &, const Nostr::Event &)> photoActions;
    Highlights::Cache &highlights;
    bool cacheError;
    int pending = 0, assertions = 0;

    QVariantList project(QVariantMap &item, const Nostr::Event &event, QSet<QString> &reactionTargets, bool expanded = false);
    struct ReplyPreview { QString icon, excerpt; };
    static ReplyPreview replyPreview(int kind, const Nostr::Event *post);
    void parentSummary(QVariantMap &item, const Nostr::Event &event, bool thread);
    QString notificationText(const Nostr::Event &event, QStringList *quotes = nullptr);
    bool allowed(const QString &key, const QString &author) const;
    QVariantMap preview(const Nostr::Event &event, const QString &key, bool nested, bool expanded = false);
    QStringList requestBookmark(const QVariantMap &entry);
    QVariantMap bookmark(const QVariantMap &entry, bool nearby);
    QVariantMap missingActivity(const Nostr::Event &event, const QString &key);
    void request(const QString &key, bool assertion, const QStringList &hints);
private:
    QVariantMap missing(const QString &key, const QString &author, int kind, QString token, const QStringList &hints);
    void attach(QVariantMap &item, const Nostr::Event &event, bool nested);
};
