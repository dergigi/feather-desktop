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
    static constexpr int maxWriters = 12;
    static constexpr int maxDestinations = maxWriters + 4; // recipient inboxes and project relays
    static bool isPost(int kind) { return kind == 1 || kind == 20 || kind == 1111; }
    bool broadcasting(const QString &id) const;
    static bool canRebroadcast(int kind);
    void rebroadcast(const QJsonObject &note, const QList<QUrl> &urls);
    void cancel(const QString &id);
    void reset();

signals:
    void accepted(QString id, QUrl url);
    void finished(QString id, bool confirmed);

private:
    struct Job;
    void dispatch(const QString &id, const QJsonObject &raw, const QList<QUrl> &urls,
                  const QJsonObject &original, bool rebroadcasting);
    void open(Job *job, const QUrl &url);
    void failed(Job *job, QWebSocket *socket);
    void complete(Job *job, const QUrl &acceptedUrl = {});
    QHash<QString, Job *> jobs;
};
