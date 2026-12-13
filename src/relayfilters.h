#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

namespace RelayFilters {
using Filters = QHash<QString, QJsonArray>;
Filters scoped(const Filters &all, const QStringList &authors, bool replies);
bool matches(const QJsonArray &filters, const QJsonObject &raw);
}
