#pragma once
#include "nostr.h"
#include <QJsonArray>
#include <QVariantMap>

namespace Content {
QVariantMap markdown(const QString &text, const QVariantList *allowed = nullptr);
bool supported(int kind);
bool accountList(int kind);
bool accountList(const Nostr::Event &event);
bool collection(int kind);
bool displayable(const Nostr::Event &event);
bool readable(int kind);
bool video(int kind);
bool voice(int kind);
bool hlsMime(const QString &normalizedMime);
void indexMedia(Nostr::Event &event);
void parse(Nostr::Event &event);
QJsonArray kinds(const QString &feed);
bool matches(const Nostr::Event &event, const QString &feed);
QVariantMap mediaInfo(const Nostr::Event &event, bool compact = false);
QVariantMap presentation(const Nostr::Event &event, bool detail);
}
