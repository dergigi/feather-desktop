#pragma once

#include <QVariantMap>

namespace Invoice {
// Mainnet BOLT 11, without a URI scheme. Expired invoices remain readable.
QVariantMap parse(const QString &encoded);
}
