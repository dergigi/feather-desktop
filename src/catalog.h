#pragma once

#include "nostr.h"
#include <QVariantMap>

namespace Catalog {
bool matches(const Nostr::Event &event);
QVariantMap presentation(const Nostr::Event &event);
}
