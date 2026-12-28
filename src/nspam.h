#pragma once
#include "nostr.h"

namespace NSpam {
// At most ten eligible replies by one author, newest first.
float score(const QList<Nostr::Event> &sample);
}
