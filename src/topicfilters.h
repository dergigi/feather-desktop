#pragma once
#include "relayfilters.h"

namespace TopicFilters {
void add(RelayFilters::Filters &filters, const QString &mode, const QString &tag,
         const QString &author, qint64 until, bool discover);
}
