#pragma once

#include "nostr.h"
#include <QHash>
#include <QObject>
#include <QUrl>

class QWebSocket;

class Publisher final : public QObject {
    Q_OBJECT
public:
    explicit Publisher(QObject *parent);
    ~Publisher() override;
    void start(const Nostr::Event &event, const QList<QUrl> &urls, const QJsonObject &original);
    void cancel(const QString &id);
    void reset();

signals:
    void accepted(QString id, QUrl url);
    void finished(QString id, bool confirmed);

private:
    struct Job;
    void open(Job *job, const QUrl &url);
    void failed(Job *job, QWebSocket *socket);
    void complete(Job *job, const QUrl &acceptedUrl = {});
    QHash<QString, Job *> jobs;
};
