#pragma once
#include "relayfilters.h"
#include <QElapsedTimer>
#include <QObject>
#include <QSet>
#include <QUrl>

class QWebSocket;
class RelayPool final : public QObject {
    Q_OBJECT
public:
    using Routes = QHash<QUrl, RelayFilters::Filters>;
    explicit RelayPool(QObject *parent);
    void reconcile(const Routes &routes);
    void reset();
    void pauseDiscovery();
    void clearRequests();
    bool awaiting(const QString &name) const;
    bool loadingFeed() const { return !initial.isEmpty(); }
    bool loadingHistory() const { return !history.isEmpty(); }
    QSet<QUrl> unavailable();
    bool online(const QList<QUrl> &urls) const;

signals:
    void changed();
    void received(QUrl url, QString sub, QJsonObject raw, QJsonArray request);

private:
    void open(const QUrl &url);
    void close(const QUrl &url);
    void fail(const QUrl &url);
    void receive(const QUrl &url, const QString &message);
    QSet<QPair<QUrl, QString>> history, initial;
    Routes requests;
    QHash<QUrl, QWebSocket *> sockets;
    QHash<QUrl, qint64> cooldown;
    QElapsedTimer clock;
};
