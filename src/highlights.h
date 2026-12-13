#pragma once

#include "nostr.h"
#include <QCache>
#include <functional>

namespace Highlights {
struct Page {
    QString comment, passage;
    QStringList profiles;
    QVariantMap source;
};
using Cache = QCache<QString, Page>;
void present(QVariantMap &row, const Nostr::Event &event, bool detail, Cache &cache,
             const std::function<QString(QString)> &name);
}
