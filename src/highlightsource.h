#pragma once
#include <QVariantMap>

namespace Nostr { struct Event; }

namespace HighlightSource {
QVariantMap presentation(const Nostr::Event &event);
}
