#pragma once

#include <QCache>
#include <QProcess>
#include "nostr.h"

// Lives on the reader thread. Only two requests can be in flight, so stale
// jobs can't build up while someone is paging through a long feed.
class ZapVerifier : public QObject {
    Q_OBJECT
public:
    struct Result { QString hash; quint64 msats = 0; };
    explicit ZapVerifier(QObject *parent);
    Result amount(const Nostr::Event &receipt, const Nostr::Event &target,
                  const QJsonObject &profile, bool nearby);
    void pause();
    void reset();
signals:
    void changed();
private:
    QProcess *process;
    QCache<QString, Result> confirmed{4096};
    QCache<QString, qint64> unavailable{4096};
    QSet<QString> pending;
    qint64 retryAfter = 0;
};
