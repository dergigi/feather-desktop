#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QUrl>

class QWebSocket;

// Finite profile reads share four slots across discovery and older pages.
// Only the reader's normal relay pool keeps subscriptions after EOSE.
class ProfileSweep final : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    // Zap receipts use participant filters and are handled separately.
    static constexpr int authorKinds[] = {
        1, 1111, 17, 1068, 1621, 6, 16, 7, 9802, 20, 10003, 30003, 32267, 30023,
        3, 30000, 30617, 30030, 31871, 21, 22, 34235, 34236, 1222, 1244
    };
    void read(const QString &author, const QString &tab, const QList<QUrl> &writers, qint64 until);
    void reset();
    void pause();
    bool loadingHistory() const { return older.pending(); }
    bool loadingFeed() const { return recent.pending(); }

signals:
    void received(QUrl url, QString sub, QJsonObject raw, QJsonArray request);
    void finished();

private:
    struct Page {
        QList<QUrl> queue;
        QJsonArray filters;
        int running = 0;
        bool pending() const { return running || !queue.isEmpty(); }
    } recent, older;
    QList<QUrl> destinations;
    qint64 boundary = 0;
    struct Job {
        Page *page = nullptr;
        QUrl relay;
    };
    QHash<QWebSocket *, Job> jobs;
    void pump();
    void finish(QWebSocket *socket);
    void cancel(Page &page, bool resume = false);
};
