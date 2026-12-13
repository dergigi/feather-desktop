#pragma once

#include "nostr.h"
#include "zapverifier.h"
#include <QHash>
#include <QJsonArray>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantMap>
#include <QWebSocket>

class Reader : public QObject {
    Q_OBJECT
public:
    Reader(QString directory, QList<QUrl> relays);
    void visit(int generation, QString key, QString mode, QString target);
    void unlock(QString eventId, QJsonArray privateTags);
    void searchNotifications(QString query);
    void requestContacts(QStringList keys);
    void showSensitive(bool enabled);
    void cacheProfile(const QJsonObject &raw);
    void published(const QJsonObject &raw);
    void more(qint64 oldest);
    void focusIndex(int index);
    void bookmark(QString id);
    void stop();
    void inspectNote(QString id);
    void foreground(bool active);

signals:
    void snapshot(int generation, QVariantList items, QVariantMap profile, bool online, bool cacheError);

private:
    void read();
    void save();
    using PollRoutes = QHash<QUrl, QSet<QString>>;
    void route(const QList<QUrl> &urls, const PollRoutes &restricted);
    void open(const QUrl &url);
    void receive(const QString &message);
    void update();
    void reconcile(const QHash<QString, QJsonArray> &filters);
    void send(QWebSocket *socket, const QJsonArray &message);
    QVariantMap identity(QString key) const;
    QVariantMap row(const Nostr::Event &event) const;
    void retain(Nostr::Event event);
    bool rememberRelay(const QString &id, const QUrl &url);
    QHash<QString, QStringList> sources;
    void prune();

    QString directory, fileName, account, mode, target;
    QList<QUrl> relays;
    QList<QWebSocket *> sockets;
    QHash<QString, QJsonArray> subscriptions;
    struct Ballots {
        QHash<QString, Nostr::Event> events;
        QMap<QPair<qint64, QString>, QString> ordered;
        qint64 bytes = 0;
        bool partial = false;
    };
    PollRoutes pollRoutes;
    QHash<QString, Ballots> ballots;
    QStringList pollOrder;
    ZapVerifier *verifier;
    QString expanded;
    bool active = false;
    int focus = 0;
    bool trackingPolls = false;
    QHash<QString, Nostr::Event> cache;
    QHash<QString, QJsonObject> profiles;
    QSet<QString> following, saved;
    QHash<QString, QJsonArray> decrypted;
    bool sensitive = false;
    QString activeMuteList, notificationQuery;
    QHash<QString, bool> mutedText;
    QHash<QString, QStringList> categories;
    QStringList recentProfiles, visibleContacts;
    int discoveryPage = 0;
    QList<QString> order;
    QTimer *flush, *batch;
    int generation = 0, limit = 80;
    qint64 until = 0, bytesHeld = 0;
    bool cacheError = false;
};
