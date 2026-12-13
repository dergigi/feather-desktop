#pragma once

#include <QCache>
#include <QDeadlineTimer>
#include <QJsonObject>
#include <QProcess>
#include <QQueue>
#include <QSet>
#include <QVariantMap>

// Only visible identities call watch(). Releasing the last observer cancels
// the request. The public domain record never contributes any relay routes.
class Identities final : public QObject {
    Q_OBJECT
public:
    explicit Identities(QObject *parent = nullptr);
    ~Identities() override;
    Q_INVOKABLE QVariantMap local(const QString &raw, const QString &pubkey) const;
    Q_INVOKABLE QVariantMap watch(const QString &raw, const QString &pubkey);
    Q_INVOKABLE void release(int token);
    Q_INVOKABLE void reset();

signals:
    void result(int token, const QVariantMap &info);

private:
    struct Claim {
        QString name, domain, pubkey;
        QVariantMap info;
    };
    struct Request {
        Claim claim;
        QSet<int> tokens;
        QString ticket;
    };
    struct Record {
        QJsonObject reply;
        QDeadlineTimer expiry;
    };
    static Claim parse(const QString &raw, const QString &pubkey);
    static QVariantMap describe(const Claim &claim, const Record &record);
    void pump();
    void complete(const QString &key, const QJsonObject &reply);
    void stop();
    void failed();

    QProcess *worker = nullptr;
    QCache<QString, Record> cache{256};
    QHash<QString, Request> requests;
    QQueue<QString> queue;
    QHash<QString, QString> active;
    QHash<int, QString> observers;
    int serial = 0;
    quint64 nextTicket = 0;
};
