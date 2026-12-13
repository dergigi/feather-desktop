#include "profilesweep.h"
#include "content.h"
#include "relaypool.h"
#include <QJsonDocument>
#include <QTimer>
#include <QWebSocket>

namespace {
// Build these from the viewed public key alone. Never forward a home,
// notification, account or local search filter to a profile's outbox.
QJsonArray requests(const QString &author, const QString &tab, qint64 until) {
    const auto selected = Content::kinds(tab == "profile" ? "home" : tab);
    QJsonArray result;
    const auto add = [&](int kind, int limit, QJsonObject extra = {}, const QString &field = "authors") {
        extra[field] = QJsonArray{author};
        extra["kinds"] = QJsonArray{kind};
        extra["limit"] = limit;
        if (until) extra["until"] = until;
        result.append(extra);
    };
    // Each kind gets its own limit. A prolific writer's notes must not
    // displace the one video, poll or app that makes its tab visible.
    for (int kind : {1, 1111, 1068, 1621, 6, 16, 7, 9802, 20, 10003, 30003, 32267, 30023,
                     3, 30000, 30617, 30030, 31871, 21, 22, 34235, 34236, 1222, 1244}) {
        if (until && (!selected.contains(kind) || tab == "recipes")) continue;
        add(kind, selected.contains(kind) && tab != "recipes" ? 80 : 1);
    }
    if (!until || tab == "zaps") {
        const int limit = tab == "zaps" ? 80 : 1;
        add(9321, limit);
        add(9321, limit, {}, "#p");
        add(9735, limit, {}, "#p");
        add(9735, limit, {}, "#P");
    }
    if (!until || tab == "podcasts") {
        const QJsonArray types{"podcast:item:guid", "podcast:guid"};
        const int limit = tab == "podcasts" ? 80 : 1;
        for (int kind : {1, 1111, 17}) add(kind, limit, {{"#k", types}});
        add(1111, limit, {{"#K", types}});
    }
    if (!until || tab == "recipes")
        add(30023, tab == "recipes" ? 80 : 1, {{"#t", QJsonArray{"zapcooking", "nostrcooking"}}});
    return result;
}
}

void ProfileSweep::cancel(Page &page, bool resume) {
    for (auto *socket : jobs.keys()) {
        if (jobs.value(socket).page != &page) continue;
        const auto job = jobs.take(socket);
        if (resume) page.queue.prepend(job.relay);
        socket->disconnect();
        socket->abort();
        socket->deleteLater();
    }
    if (resume) page.running = 0;
    else page = {};
}

void ProfileSweep::pause() {
    // Switching windows should not re-query the relays that finished.
    cancel(recent, true);
    cancel(older, true);
}

void ProfileSweep::reset() {
    cancel(recent);
    cancel(older);
    destinations.clear();
    boundary = 0;
}

void ProfileSweep::read(const QString &author, const QString &tab, const QList<QUrl> &writers, qint64 until) {
    // Reader resets us on navigation, explicit refresh and account changes.
    // Repeated snapshots for the same signed list must not restart a sweep.
    if (writers != destinations) {
        reset();
        destinations = writers;
        recent.queue = writers;
        recent.filters = requests(author, tab, 0);
    }
    if (boundary != until) {
        cancel(older);
        boundary = until;
        if (until) {
            older.queue = writers;
            older.filters = requests(author, tab, until);
        }
    }
    pump();
}

void ProfileSweep::finish(QWebSocket *socket) {
    auto *page = jobs.take(socket).page;
    if (!page) return;
    socket->disconnect();
    socket->abort();
    socket->deleteLater();
    --page->running;
    if (!page->pending()) emit finished();
    pump();
}

void ProfileSweep::pump() {
    while (jobs.size() < 4) {
        auto *page = older.queue.isEmpty() ? &recent : &older;
        if (page->queue.isEmpty()) return;
        const auto url = page->queue.takeFirst();
        auto *socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
        jobs.insert(socket, Job{page, url});
        ++page->running;
        socket->setMaxAllowedIncomingMessageSize(512 * 1024);
        socket->setMaxAllowedIncomingFrameSize(512 * 1024);
        const auto done = [this, socket] { finish(socket); };
        QTimer::singleShot(10000, socket, done);
        connect(socket, &QWebSocket::disconnected, this, done);
        connect(socket, &QWebSocket::errorOccurred, this, done);
        connect(socket, &QWebSocket::connected, this, [this, socket, page, url, done] {
            // Small batches also work on relays that cap filters per REQ.
            QHash<QString, QJsonArray> pending;
            for (int i = 0; i < page->filters.size(); ++i)
                pending[QString::number(i / 6)].append(page->filters.at(i));
            connect(socket, &QWebSocket::textMessageReceived, this,
                    [this, socket, url, pending, done, count = 0](const QString &text) mutable {
                if (++count > 1024) return done();
                const auto frame = QJsonDocument::fromJson(text.toUtf8()).array();
                const auto id = frame.at(1).toString();
                if (!pending.contains(id)) return;
                if (frame.at(0) == "EOSE" || frame.at(0) == "CLOSED") {
                    pending.remove(id);
                    if (pending.isEmpty()) done();
                    return;
                }
                if (frame.at(0) != "EVENT") return;
                const auto raw = frame.at(2).toObject();
                const auto filters = pending.value(id);
                if (RelayFilters::matches(filters, raw))
                    emit received(url, jobs.value(socket).page == &older ? "older" : "feed", raw, filters);
            });
            for (auto it = pending.cbegin(); it != pending.cend(); ++it) {
                QJsonArray message{"REQ", it.key()};
                for (const auto &filter : it.value()) message.append(filter);
                socket->sendTextMessage(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
            }
        });
        RelayPool::openPublic(socket, url, [this, socket] { return jobs.contains(socket); }, done);
    }
}
