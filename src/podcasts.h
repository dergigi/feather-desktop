#pragma once

#include "nostr.h"
#include <QJsonArray>
#include <QUrl>
#include <QVariantMap>

namespace Podcasts {
QString canonical(const QUrl &url);
QJsonArray kinds();
bool matches(const Nostr::Event &event);
QVariantMap presentation(const Nostr::Event &event);
}
