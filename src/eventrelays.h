#pragma once
#include <QCache>
#include <QSqlDatabase>
#include <QStringList>
#include <QUrl>

// Owned and accessed only by the reader thread. Unlike the timeline, this
// index survives eviction of the event body. Missing evidence stays unknown.
class EventRelays {
public:
    ~EventRelays();
    void open(const QString &directory, const QString &owner);
    void close();
    bool record(const QString &id, const QUrl &relay);
    QStringList value(const QString &id) const;
    bool flush();

private:
    QSqlDatabase db;
    mutable QCache<QString, QStringList> recent{2048};
    QList<QPair<QString, QString>> pending;
    int additions = 0;
};
