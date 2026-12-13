#pragma once

#include "nostr.h"
#include <QVariantList>
#include <functional>

namespace ZapSplits {
QVariantList describe(const Nostr::Event &post, const std::function<QVariantMap(QString)> &identity);
}
