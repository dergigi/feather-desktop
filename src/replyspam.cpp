#include "replyspam.h"
#include "nspam.h"
#include <QJsonArray>
#include <QtConcurrentRun>
#include <algorithm>

void ReplySpam::reset() {
    pending.clear();
    spam.clear();
    active.clear();
    requested.clear();
    scores = std::make_shared<Scores>(1536);
}

void ReplySpam::begin() {
    pending.clear();
}

void ReplySpam::include(const Nostr::Event &reply) {
    if (reply.kind != 1 || (reply.parent.isEmpty() && reply.parentAddress.isEmpty())) return;
    const auto text = reply.raw["content"].toString();
    if (text.isEmpty() || text.size() > 4096 || reply.raw["tags"].toArray().size() > 128) return;
    pending.insert(reply.id, reply);
}

void ReplySpam::submit() {
    requested = QSet<QString>(pending.keyBegin(), pending.keyEnd());
    if (running || active == requested) return;
    if (requested.isEmpty()) {
        spam.clear();
        active.clear();
        return;
    }
    running = true;
    const auto ids = requested;
    auto *watcher = new QFutureWatcher<QSet<QString>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, ids, session = scores] {
        watcher->deleteLater();
        running = false;
        if (session == scores) {
            active = ids;
            if (watcher->result() != spam) {
                spam = watcher->result();
                emit changed();
            }
        }
        // Coalesce changes while scoring. Never queue another worker per frame.
        if (requested != active) submit();
    });
    watcher->setFuture(QtConcurrent::run([events = pending, cache = scores] {
        QHash<QString, QList<Nostr::Event>> authors;
        for (const auto &event : events) authors[event.author].append(event);
        QSet<QString> result;
        for (auto it = authors.begin(); it != authors.end(); ++it) {
            auto &replies = it.value();
            std::sort(replies.begin(), replies.end(), [](const auto &a, const auto &b) {
                return a.time != b.time ? a.time > b.time : a.id < b.id;
            });
            const auto sample = replies.mid(0, 10);
            QStringList ids;
            for (const auto &event : sample) ids.append(event.id);
            auto *prior = cache->object(it.key());
            if (!prior || prior->ids != ids) {
                prior = new Score{ids, NSpam::score(sample) >= 0.7f};
                cache->insert(it.key(), prior);
            }
            if (prior->spam)
                for (const auto &event : replies) result.insert(event.id);
        }
        return result;
    }));
}
