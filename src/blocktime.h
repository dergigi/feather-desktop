#pragma once

#include <QCache>
#include <QHash>
#include <QObject>
#include <QThread>

class BlockTimeWorker;

class BlockTime : public QObject {
    Q_OBJECT
    Q_PROPERTY(int mode READ mode NOTIFY modeChanged)
public:
    explicit BlockTime(QObject *parent = nullptr);
    ~BlockTime() override;
    int mode() const { return format; }
    Q_INVOKABLE void cycle();
    Q_INVOKABLE void setActive(bool value);
    Q_INVOKABLE void watch(QObject *token, qint64 seconds);
    Q_INVOKABLE int height(qint64 seconds) const;
signals:
    void modeChanged();
    void heightsChanged();
private:
    void forget(QObject *token);
    void updateRequests();
    QThread thread;
    BlockTimeWorker *worker;
    QCache<qint64, int> heights{512};
    QHash<QObject *, qint64> visible;
    int format = 2; // 0 date, 1 block height, 2 relative age
    bool active = false;
    bool changedLocally = false;
    bool queued = false;
};
