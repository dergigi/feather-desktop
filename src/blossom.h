#pragma once

#include "nostr.h"
#include "relaypool.h"
#include "relayplan.h"
#include <QElapsedTimer>
#include <functional>
#include <memory>

namespace Blossom {
// Owned by the reader. Both media workers use the same verified server lists
// and share the reader's existing relay sockets.
class Directory final : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    void session(const QString &owner);
    void lookup(quint64 token, const QString &owner, const QString &author);
    void routes(RelayPool::Routes &routes, const QHash<QString, RelayPlan::List> &lists,
                const QList<QUrl> &base, const QSet<QUrl> &unavailable);
    void observe(const Nostr::Event &event);
    void ended(const QUrl &relay, const QString &name);
signals:
    void changed();
    void result(quint64 token, bool active, QList<QUrl> servers);
private:
    struct Entry {
        QList<QUrl> servers;
        qint64 expires = 0;
    };
    struct Query {
        QList<quint64> tokens;
        QSet<QUrl> waiting;
        Nostr::Event newest;
        bool sent = false;
    };
    void finish(const QString &author);
    QString account;
    QHash<QString, Query> pending;
    QHash<QString, Entry> cache;
    QStringList recent;
};

// A single download advances through explicit hints, author lists and
// fallback servers. Keep the original text as the media's external identity.
class Source {
public:
    Source() = default;
    explicit Source(const QString &raw);
    // Media workers also accept private composer receipts. Public event
    // parsing only accepts standard Blossom references via the constructor.
    static Source forMedia(const QString &raw);
    bool isUpload() const;
    bool valid() const { return hash.size() == 32; }
    bool matches(QByteArrayView bytes) const;
    void next(Directory *directory, QObject *context, const QString &account,
              std::function<void(QUrl)> callback) const;
    QByteArray hash;
    QString extension;
    qint64 size = 0;
private:
    struct State;
    std::shared_ptr<State> state;
};
}
