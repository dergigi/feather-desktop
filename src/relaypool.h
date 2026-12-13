#pragma once
#include "relayfilters.h"
#include <QElapsedTimer>
#include <QObject>
#include <QSet>
#include <QUrl>
#include <functional>

class QWebSocket;
class RelayPool final : public QObject {
    Q_OBJECT
public:
    using Routes = QHash<QUrl, RelayFilters::Filters>;
    explicit RelayPool(QObject *parent);
    static void openPublic(QWebSocket *socket, const QUrl &url, std::function<bool()> current,
                           std::function<void()> reject);
    static void include(Routes &combined, const Routes &routes, int column);
    void reconcile(const Routes &routes);
    void reset();
    void pauseDiscovery();
    void refreshFeed(int column, const QString &thread, const QList<QUrl> &profileWriters);
    bool loadingSelection(int column, const QString &thread = {}) const;
    bool awaiting(int column, const QString &name) const;
    bool loadingFeed(int column) const;
    bool loadingHistory(int column) const;
    QSet<QUrl> unavailable();
    int connectedCount() const;
    bool online(const QList<QUrl> &urls) const;

signals:
    void ended(const QUrl &relay, const QString &name);
    void changed();
    void received(QUrl url, QString sub, QJsonObject raw, QJsonArray request);

private:
    void open(const QUrl &url);
    void close(const QUrl &url);
    void fail(const QUrl &url);
    void receive(const QUrl &url, const QString &message);
    void sync(const QUrl &url, const RelayFilters::Filters &previous, const RelayFilters::Filters &next);
    QSet<QPair<QUrl, QString>> history, initial;
    Routes requests;
    struct WireState {
        QHash<QString, QString> names;
        quint64 nextId = 0;
    };
    QHash<QUrl, WireState> subscriptions;
    QHash<QUrl, QWebSocket *> sockets;
    QHash<QUrl, qint64> cooldown;
    QElapsedTimer clock;
};
