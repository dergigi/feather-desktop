#pragma once

#include <QCache>
#include <QJsonObject>
#include <QProcess>
#include <QQueue>
#include <QSet>
#include <QVariantMap>
#include "mediastorage.h"

// All disk access and helper I/O happen on the image worker thread.
class PreviewCache : public QObject {
    Q_OBJECT
public:
    PreviewCache(QObject *parent, MediaDisk &disk);
    void session(QString key);
    void watch(int token, QVariantMap reference);
    void cancel(int token);
signals:
    void ready(int token, QVariantMap metadata);
private:
    struct Request {
        QJsonObject reference;
        QSet<int> tokens;
        QString file;
        int epoch;
        bool cancelled = false;
    };
    struct Entry { QVariantMap metadata; qint64 expires; };
    MediaDisk &disk;
    QProcess *process;
    QString account;
    QHash<QString, Request> requests;
    QQueue<QString> queue;
    QSet<QString> active;
    QCache<QString, Entry> memory{128};
    int generation = 0;
    void pump();
    void complete(const QString &key, const QVariantMap &metadata);
    void failed();
};
