#pragma once
#include <QVariantMap>

namespace LinkLayout {
// Called on the reader thread, after media and quoted events are identified.
void prepare(QVariantMap &note, bool full, int budget = 2);
}
