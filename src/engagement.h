#pragma once
#include "zapverifier.h"
#include <functional>

namespace Engagement {
using Events = QList<const Nostr::Event *>;
struct Context {
    QString account;
    ZapVerifier *verifier;
    const QHash<QString, QJsonObject> &profiles;
    std::function<QVariantMap(QString)> identity;
};
void populate(QVariantMap &row, const Nostr::Event &post, const Context &context,
              Events events, QList<Nostr::Event> replies, bool verify, bool expanded,
              QStringList &people);
}
