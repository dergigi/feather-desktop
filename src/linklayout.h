#pragma once
#include <QRegularExpression>
#include <QVariantMap>

namespace Nostr { struct Event; struct Reference; }

namespace LinkLayout {
// Translations reuse the media and quotes already identified on the reader thread.
enum class View { Feed, Thread, Quote, Translation };
const QRegularExpression &tokens();
QString tokenText(QString raw);
Nostr::Reference reference(const QString &token);
QVariantList orderedBlocks(const Nostr::Event &event, const QVariantMap &note);
void prepare(QVariantMap &note, const Nostr::Event &event, View view);
}
