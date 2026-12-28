#pragma once
#include "nostr.h"
#include <QCache>
#include <QFutureWatcher>
#include <QSet>
#include <memory>

// Reader gathers only the active conversation/inbox windows in each update.
// A single worker owns the bounded per-author inference cache.
class ReplySpam final : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    void reset();
    void begin();
    void include(const Nostr::Event &reply);
    void submit();
    const QSet<QString> &flagged() const { return spam; }
signals:
    void changed();
private:
    struct Score { QStringList ids; bool spam; };
    using Scores = QCache<QString, Score>;
    using Window = QHash<QString, Nostr::Event>;
    Window pending;
    QSet<QString> spam, active, requested;
    std::shared_ptr<Scores> scores = std::make_shared<Scores>(1536);
    bool running = false;
};
