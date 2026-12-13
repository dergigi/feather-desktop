#pragma once

#include "deliveryjournal.h"
#include "relayplan.h"
#include <QElapsedTimer>
#include <QSet>
#include <QTimer>
#include <QVariantMap>

class Publisher;

// Lives on the reader thread. A retry can only reuse a previously signed,
// journaled event. No credentials or signer connection enter this worker.
class Delivery final : public QObject {
    Q_OBJECT
public:
    explicit Delivery(QObject *parent);
    void open(const QString &directory, const QString &account);
    void close();
    void finishAfterClose();
    bool handOff();
    void setRecovery(bool enabled);
    static int runWorker(const QString &ticket, const QString &nonce);
    bool enqueue(const Nostr::Event &event, const QJsonObject &context);
    void reconcile(const QList<QUrl> &base, const QHash<QString, RelayPlan::List> &lists,
                   const QSet<QString> &deleted, bool online);
    void reachable(bool enabled);
    void foreground(bool active);
    void acknowledge(const QString &id);
    void annotate(QVariantMap &row, const QString &id) const;
    bool available() const { return journal.available(); }
    bool pinned(const QString &id) const { return protectedIds.contains(id); }
    bool pending(const QString &id) const { return journal.contains(id); }
    QList<Nostr::Event> records() const { return journal.events(); }
    QJsonObject context(const QString &id) const { return journal.context(id); }

signals:
    void changed();
    void accepted(QString id, QUrl url);

private:
    bool saveTicket();
    void updateRecovery();
    void drain();
    void remove(const QString &id);
    void refresh();
    void wake();
    void finish(const QString &id, bool confirmed);
    QList<QUrl> destinations(int kind, const QJsonObject &target) const;
    DeliveryJournal journal;
    Publisher *publisher;
    QTimer *retry, *background, *resume;
    int rest = 30000;
    QElapsedTimer clock;
    QString owner, directory, nonce;
    bool recovery = false;
    QList<QUrl> fallback;
    QHash<QString, RelayPlan::List> relays;
    QHash<QString, QList<QUrl>> workerRoutes;
    QSet<QString> running, settled, protectedIds;
    QHash<QString, QStringList> reactions, reposts;
    QHash<QString, int> failures;
    QHash<QString, qint64> due;
    bool connected = false, network = true, active = false;
};
