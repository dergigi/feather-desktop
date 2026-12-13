#pragma once

#include "nostr.h"
#include <QJsonArray>
#include <QVariantMap>

namespace Podcasts {
QJsonArray kinds();
bool matches(const Nostr::Event &event);
QVariantMap presentation(const Nostr::Event &event);
}
