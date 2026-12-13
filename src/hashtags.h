#pragma once

#include "nostr.h"
#include <QHash>
#include <QSet>
#include <QStringList>

namespace Hashtags {
QString normalize(QString value);
// An empty tag matches any valid hashtag, regardless of event kind.
bool matches(const Nostr::Event &event, const QString &tag = {}, bool requireRelated = false);
QStringList followed(const Nostr::Event &event, const QSet<QString> &tags);
QStringList ranked(const QHash<QString, Nostr::Event> &cache, const QSet<QString> &hidden,
                   const QString &tag = {}, const QString &author = {});
}
