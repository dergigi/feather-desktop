#pragma once

#include "nostr.h"
#include <QVariantMap>

namespace ReactionChoices {
QVariantMap choice(const Nostr::Event &event);
QVariantList suggestions(const QList<const Nostr::Event *> &events);
QVariantList recent(const QList<const Nostr::Event *> &events);
}
