#pragma once

#include "nostr.h"
#include <QJsonArray>
#include <QLockFile>
#include <QTimer>
#include <QUrl>
#include <memory>

class Publisher;

// Reports get a bounded attempt on explicit Send only. Keep the signed event
// for a later Send, but never schedule one from the normal post outbox.
class ReportDelivery final : public QObject {
    Q_OBJECT
public:
    explicit ReportDelivery(QObject *parent);
    void routes(const QList<QUrl> &writes, const QList<QUrl> &base);
    void send(quint64 session, const QString &directory, const QString &owner,
              const QString &target, const QString &reason, const QString &content,
              const QJsonObject &signedEvent);
    void close();

signals:
    void result(quint64 session, QString target, QString status, QString id, QString diagnostic);

private:
    bool load(const QString &directory, const QString &owner);
    bool save() const;
    void attempt();
    void complete(const QString &status, const QString &message = {});
    void clear();
    Publisher *publisher;
    QTimer *retry;
    QList<QUrl> destinations;
    std::unique_ptr<QLockFile> lock;
    QString path, target;
    QJsonArray rows;
    Nostr::Event report;
    int attempts = 0;
    quint64 session = 0;
};
