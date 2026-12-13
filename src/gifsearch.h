#pragma once

#include <QDeadlineTimer>
#include <QObject>
#include <QTimer>
#include <QVariantList>

class QNetworkAccessManager;
class QNetworkReply;

class GifSearch : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool registered READ registered NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool retryReady READ retryReady NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QVariantList results READ results NOTIFY changed)
public:
    explicit GifSearch(QByteArray apiKey, QObject *parent = nullptr);
    bool registered() const { return !token.isEmpty(); }
    bool busy() const { return reply != nullptr; }
    bool retryReady() const { return canRetry && !retry.isActive(); }
    QString error() const { return failure; }
    QVariantList results() const { return rows; }

    Q_INVOKABLE void search(QString query, bool refresh = false);
    Q_INVOKABLE QVariantList restored(const QVariantList &gifs) const;
    Q_INVOKABLE void clear();
    Q_INVOKABLE void forget();

signals:
    void changed();

private:
    struct Entry {
        QString query;
        QVariantList items;
        QDeadlineTimer expires;
    };

    void reset();
    void finish();

    QByteArray token;
    QNetworkAccessManager *network = nullptr;
    QNetworkReply *reply = nullptr;
    QString current, failure;
    QVariantList rows;
    QList<Entry> cache;
    QTimer retry;
    bool canRetry = false;
    QDeadlineTimer blockedUntil;
};
