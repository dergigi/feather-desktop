#pragma once

#include "nostr.h"
#include <QVariantMap>

namespace ZapActivity {
// The caller has verified the outer event. Amounts are display previews only.
QVariantMap parse(Nostr::Event &event);
void refreshImages(Nostr::Event &event);
}
