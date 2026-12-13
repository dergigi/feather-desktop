#pragma once

#include <QJsonObject>
#include <QString>
#include <QMap>
#include <QVariantMap>

namespace Nostr {
struct Event {
    QJsonObject raw;
    QVariantMap zap;
    QMap<QString, QString> mentions, quotes, quoteAuthors, tags;
    QStringList photos;
    struct Attachment {
        enum Kind { Unknown, Photo, Video, Audio } kind;
        QString url, lookup, poster, alt;
        double ratio = 0;
        bool hls = false;
    };
    QList<Attachment> attachments;
    QMap<QString, QString> resolvedLinks;
    QString video, audio, poster, address, parentAddress, rootAddress;
    double videoRatio = 0;
    QString assertion, assertionAuthor, assertionHint;
    bool recipe = false, sensitive = false, hls = false;
    int minutes = 0;
    QString id, author, text, parent, root, photo, rootAuthor, rootKind, parentKind, parentHint;
    qint64 time = 0, expires = 0, bytes = 0;
    int kind = -1;
    bool appDiscussion() const { return kind == 32267 || (kind == 1111 && rootKind == "32267"); }
};

void scanReferences(Event &event);
bool isId(const QString &value);
QByteArray digest(const QJsonObject &object);
Event verify(const QJsonObject &object);
// Reports are outbound only. Never enable kind 1984 in the reader.
bool validReport(const QString &owner, const QString &target, const QString &reason, const QString &content);
Event verifyReport(const QJsonObject &object);

struct Reference {
    QString key;
    bool profile = false;
    QString author;
    QString address;
    QStringList relays;
    QString external = {};
    int kindHint = -1;
};
QString encodeBech32(QByteArray hrp, const QByteArray &data);
QString publicPointer(const Event &event, const QString &relayHint);
QString bookmarkPointer(const QString &key, const QString &hint);
QString encodeAddress(const QString &address, bool allowUnsupported = false);
QString encode(const QString &hex, bool profile);
Reference decode(QString text);
Reference tokenReference(const QString &token, const Event &source);
// A desktop activation must contain exactly one public nostr: pointer.
Reference incoming(QString raw);
}
