#pragma once

#include "nostr.h"
#include <QHash>
#include <QJsonArray>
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
    void more(qint64 oldest);
    void bookmark(QString id);
    void stop();

signals:
    void snapshot(int generation, QVariantList items, QVariantMap profile, bool online, bool cacheError);

private:
    void read();
    void save();
    void route(const QList<QUrl> &urls);
    void open(const QUrl &url);
    void receive(const QString &message);
    void update();
    void reconcile(const QHash<QString, QJsonArray> &filters);
    void send(QWebSocket *socket, const QJsonArray &message);
    QVariantMap identity(QString key) const;
    QVariantMap row(const Nostr::Event &event) const;
    void retain(Nostr::Event event);
    void prune();

    QString directory, fileName, account, mode, target;
    QList<QUrl> relays;
    QList<QWebSocket *> sockets;
    QHash<QString, QJsonArray> subscriptions;
    QHash<QString, Nostr::Event> cache;
    QHash<QString, QJsonObject> profiles;
    QSet<QString> following, saved;
    QList<QString> order;
    QTimer *flush, *batch;
    int generation = 0, limit = 80;
    qint64 until = 0, bytesHeld = 0;
    bool cacheError = false;
};
