#pragma once

#include "nostr.h"
#include <QJsonArray>
#include <QLockFile>
#include <QSqlDatabase>
#include <QTimer>
#include <QUrl>
#include <memory>

class AccountBridge;
class Publisher;

class IssuePublisher final : public QObject {
    Q_OBJECT
public:
    IssuePublisher(AccountBridge *bridge, const QString &crashId);
    ~IssuePublisher() override;
    Q_INVOKABLE void session(QString key);
    Q_INVOKABLE QVariantMap load(QString repository, QString type);
    Q_INVOKABLE bool save(QString repository, QString type, QString title, QString body);
    Q_INVOKABLE void send(QString repository, QString type, QString title, QString body, QStringList relays);
    Q_INVOKABLE void cancel();

signals:
    void sessionEnding();
    void progress(QString stage);
    void failed(QString message);
    void published(QVariantMap event, QUrl relay);
    void sent(QString gitWorkshopUrl);

private:
    const QString crashId;
    QString keyFor(const QString &repository, const QString &type) const;
    bool open();
    void close();
    void fail(const QString &message);
    void signedIssue(const QVariantMap &data);
    void publish();
    QString owner, path, ticket, draftKey, text, subject, content;
    QJsonArray tags;
    qint64 created = 0;
    QSqlDatabase db;
    std::unique_ptr<QLockFile> sending;
    Nostr::Event issue;
    QList<QUrl> writers;
    AccountBridge *bridge;
    Publisher *publisher;
    QTimer timeout;
};
