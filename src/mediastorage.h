#pragma once

#include <QHash>
#include <QObject>
#include <QSet>

class QFile;
class QQmlEngine;
class StreamCache;

// Each cache index lives on its owner's worker thread. Account directories
// isolate reads while sharing a single device-wide LRU for this media type.
class MediaDisk : public QObject {
    Q_OBJECT
public:
    MediaDisk(QObject *owner, QString root, int defaultMiB);
    QString path(const QString &account, const QUrl &url) const;
    QString path(const QString &account, const QString &raw) const;
    bool prepare(const QString &file) const;
    void touch(QFile &file);
    void stored(const QString &file, qint64 bytes);
    void configure(qint64 limit, bool clear, int serial);
    int generation() const { return epoch; }
    void hold(const QString &file) { held.insert(file); }
    void release(const QString &file);

signals:
    void cleared();
    void measured(qint64 bytes, bool ok, int serial);

private:
    struct Entry { qint64 bytes = 0, modified = 0; };
    const QString root;
    QHash<QString, Entry> files;
    QSet<QString> held, discard;
    qint64 limit, used = 0;
    int epoch = 0;
    bool remove(const QString &file);
    bool trim();
};

class MediaStorage : public QObject {
    Q_OBJECT
    Q_PROPERTY(int budgetMiB READ budgetMiB WRITE setBudgetMiB NOTIFY budgetChanged)
    Q_PROPERTY(qint64 usedBytes READ usedBytes NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    MediaStorage(QQmlEngine &engine, StreamCache &streams);
    int budgetMiB() const { return budget; }
    void setBudgetMiB(int value);
    qint64 usedBytes() const { return imagesUsed + streamsUsed; }
    bool busy() const { return pending > 0; }
    QString error() const { return failure; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void clear();

signals:
    void budgetChanged();
    void changed();

private:
    MediaDisk *images, *clips;
    int budget = 1024, pending = 0, serial = 0;
    qint64 imagesUsed = 0, streamsUsed = 0;
    QString failure;
    void apply(bool clear);
};
