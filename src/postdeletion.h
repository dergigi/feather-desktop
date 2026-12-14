#pragma once

#include "nostr.h"
#include <QJsonArray>
#include <QLockFile>
#include <QTimer>
#include <QUrl>
#include <memory>

class AccountBridge;
class Publisher;

// A signed post deletion survives restart, but only another explicit hold
// may send it again. It never enters the automatic delivery queue.
class PostDeletion final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString target READ target NOTIFY changed)
public:
    explicit PostDeletion(AccountBridge *bridge);
    QString target() const { return id; }
    Q_INVOKABLE void session(const QString &pubkey);
    Q_INVOKABLE void request(const QVariantMap &original, const QStringList &relays);

signals:
    void changed();
    void notice(QString message, bool warning);
    void published(QVariantMap event);

private:
    void finish(const QString &message = {}, bool warning = true);
    void deliver(QJsonObject raw, bool fresh);

    AccountBridge *bridge;
    Publisher *publisher;
    QTimer timeout;
    QString owner, id, ticket, path;
    std::unique_ptr<QLockFile> lock;
    QJsonArray tags;
    qint64 created = 0;
    QList<QUrl> writers;
    Nostr::Event deletion;
    QJsonObject originalPost;
};
