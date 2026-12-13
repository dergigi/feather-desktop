#pragma once
#include <QRegularExpression>
#include <QVariantMap>

namespace Nostr { struct Event; }

namespace LinkLayout {
// Called on the reader thread, after media and quoted events are identified.
enum class View { Feed, Thread, Quote };
const QRegularExpression &tokens();
QString tokenText(QString raw);
void prepare(QVariantMap &note, const Nostr::Event &event, View view);
}
