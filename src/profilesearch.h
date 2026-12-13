#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QVariantList>

class QWebSocket;

class ProfileSearch : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList results READ results NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit ProfileSearch(QObject *parent = nullptr);
    void session(QString key);
    Q_INVOKABLE void search(QString query);
    Q_INVOKABLE void choose(QString key);
    QVariantList results() const { return matches.rows; }
    bool busy() const { return socket != nullptr; }
    QString error() const { return failure; }

signals:
    void changed();
    void selected(QJsonObject event);
    void observed(QString owner, QString id, QUrl relay);

private:
    struct Matches {
        QVariantList rows;
        QHash<QString, QJsonObject> events;
        QElapsedTimer age;
        qint64 expires = 0;
    };

    void receive(const QString &message);
    void finish(QString error = {});
    void cancel();

    QString account, current, failure;
    QWebSocket *socket = nullptr;
    int frames = 0;
    QList<QJsonObject> pending;
    Matches matches;
    QHash<QString, Matches> cache;
    QStringList recent;
};
