#pragma once

#include "nostr.h"
#include <QHash>
#include <QSet>
#include <QUrl>
#include <QVariantMap>

class DetectedMedia;
namespace Polls {
constexpr int maxResponses = 2000;
QList<QUrl> relays(const Nostr::Event &poll);
QJsonObject filter(const Nostr::Event &poll);
QVariantMap tally(const Nostr::Event &poll, const QHash<QString, Nostr::Event> &cache,
                  const QSet<QString> &hidden, const QString &account,
                  const QHash<QString, QJsonObject> &profiles, const DetectedMedia &media);
}
