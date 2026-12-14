#include "relaypool.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QHostInfo>
#include <QTimer>
#include <algorithm>
#include <QWebSocket>

namespace {
void send(QWebSocket *socket, const QJsonArray &message) {
    socket->sendTextMessage(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
}

// Names stay local. The relay sees only a short, fresh numeric wire ID.
QString logicalName(const QString &key) { return key.section('|', 0, 0); }

bool belongsTo(const QString &key, int column) {
    const auto marker = key.lastIndexOf('|');
    return marker < 0 || key.mid(marker + 1).toInt() == column;
}

bool isFeed(const QString &name) {
    return name == "feed" || name == "children" || name.startsWith("feed/batch-") || name == "notifications" || name == "topics"
        || name.startsWith("podcast-") || name.startsWith("zaps-");
}
}

RelayPool::RelayPool(QObject *parent) : QObject(parent) { clock.start(); }

void RelayPool::include(Routes &combined, const Routes &routes, int column) {
    const auto suffix = "|" + QString::number(column);
    auto urls = routes.keys();
    std::sort(urls.begin(), urls.end());
    for (const auto &url : urls) {
        if (combined.size() >= 12 && !combined.contains(url)) continue;
        auto &dest = combined[url];
        const auto &requests = *routes.constFind(url);
        for (auto it = requests.cbegin(); it != requests.cend(); ++it) {
            const auto &name = it.key();
            // The column owns its refresh, EOSE and history boundary.
            // Reuse identical account, metadata and exact event lookups.
            if (isFeed(name) || name.startsWith("older") || name == "address" || name == "deletions" || name == "thread-deletions") {
                dest.insert(name + suffix, it.value());
            } else if (!dest.contains(name)) {
                dest.insert(name, it.value());
            } else if (dest.value(name) != it.value()) {
                dest.insert(name + suffix, it.value());
            }
        }
    }
}

void RelayPool::sync(const QUrl &url, const RelayFilters::Filters &previous, const RelayFilters::Filters &next) {
    auto *socket = sockets.value(url);
    if (!socket || socket->state() != QAbstractSocket::ConnectedState) return;
    // Every REQ gets a fresh wire ID. A late EOSE, CLOSED or EVENT for an
    // earlier incarnation of the same logical feed can no longer match it.
    auto &state = subscriptions[url];
    auto &names = state.names;
    for (auto it = names.begin(); it != names.end();) {
        if (next.value(it.value()) == previous.value(it.value())) {
            ++it;
            continue;
        }
        send(socket, {"CLOSE", it.key()});
        it = names.erase(it);
    }
    // Start the selected feed before optional discovery and metadata.
    for (bool primary : {true, false}) {
        for (auto it = next.cbegin(); it != next.cend(); ++it) {
            if (isFeed(logicalName(it.key())) != primary || previous.value(it.key()) == it.value()) continue;
            const auto id = QString::number(++state.nextId);
            names.insert(id, it.key());
            QJsonArray request{"REQ", id};
            for (const auto &filter : it.value()) request.append(filter);
            send(socket, request);
        }
    }
}

void RelayPool::reset() {
    for (const auto &url : sockets.keys()) close(url);
    history.clear();
    initial.clear();
    requests.clear();
    cooldown.clear();
}

QSet<QUrl> RelayPool::unavailable() {
    const auto now = clock.elapsed();
    cooldown.removeIf([now](const auto &pair) { return pair.value() <= now; });
    return QSet<QUrl>(cooldown.keyBegin(), cooldown.keyEnd());
}

int RelayPool::connectedCount() const {
    return std::count_if(sockets.cbegin(), sockets.cend(), [](const QWebSocket *socket) {
        return socket->state() == QAbstractSocket::ConnectedState;
    });
}

bool RelayPool::online(const QList<QUrl> &urls) const {
    for (const auto &url : urls)
        if (auto *socket = sockets.value(url); socket && socket->state() == QAbstractSocket::ConnectedState)
            return true;
    return false;
}

bool RelayPool::loadingFeed(int column) const {
    return std::any_of(initial.cbegin(), initial.cend(), [column](const auto &entry) {
        return belongsTo(entry.second, column);
    });
}

bool RelayPool::loadingHistory(int column) const {
    return std::any_of(history.cbegin(), history.cend(), [column](const auto &entry) {
        return belongsTo(entry.second, column);
    });
}

bool RelayPool::awaiting(int column, const QString &name) const {
    return std::any_of(initial.cbegin(), initial.cend(), [&](const auto &entry) {
        if (!belongsTo(entry.second, column)) return false;
        const auto key = logicalName(entry.second);
        return key == name || (name == "feed" && key.startsWith("feed/batch-"));
    });
}

bool RelayPool::loadingSelection(int column, const QString &thread) const {
    // Background identity and quote lookups can outlive a timeline refresh.
    return std::any_of(initial.cbegin(), initial.cend(), [&](const auto &entry) {
        if (!belongsTo(entry.second, column)) return false;
        const auto key = logicalName(entry.second);
        return isFeed(key) || (!thread.isEmpty() && (key == thread || key == "address"));
    });
}

void RelayPool::reconcile(const Routes &routes) {
    for (const auto &url : sockets.keys()) {
        if (!routes.contains(url)) close(url);
        else sync(url, requests.value(url), routes.value(url));
    }
    QSet<QPair<QUrl, QString>> pending, loading;
    for (auto it = routes.cbegin(); it != routes.cend(); ++it) {
        const auto previous = requests.value(it.key());
        for (auto filter = it->cbegin(); filter != it->cend(); ++filter) {
            const auto name = logicalName(filter.key());
            const auto key = qMakePair(it.key(), filter.key());
            const bool fresh = previous.value(filter.key()) != filter.value();
            if (name.startsWith("older")) {
                if (fresh || history.contains(key)) pending.insert(key);
            } else if (isFeed(name) || name == "contacts" || name == "address" ||
                       name.size() == 64 || name.startsWith("parent-")) {
                if (fresh || initial.contains(key)) loading.insert(key);
            }
        }
    }
    history = pending;
    initial = loading;
    requests = routes;
    for (const auto &url : routes.keys())
        if (!sockets.contains(url) && !cooldown.contains(url)) open(url);
}

void RelayPool::close(const QUrl &url) {
    subscriptions.remove(url);
    if (auto *socket = sockets.take(url)) {
        socket->disconnect();
        socket->abort();
        socket->deleteLater();
    }
}

void RelayPool::fail(const QUrl &url) {
    close(url);
    cooldown.insert(url, clock.elapsed() + 120000);
    emit changed();
}

void RelayPool::open(const QUrl &url) {
    auto *socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    sockets.insert(url, socket);
    socket->setMaxAllowedIncomingMessageSize(512 * 1024);
    socket->setMaxAllowedIncomingFrameSize(512 * 1024);
    auto *deadline = new QTimer(socket);
    deadline->setSingleShot(true);
    deadline->start(12000);
    auto *heartbeat = new QTimer(socket);
    connect(deadline, &QTimer::timeout, socket, [this, socket, url] {
        if (sockets.value(url) == socket) fail(url);
    });
    connect(socket, &QWebSocket::disconnected, this, [this, url] { fail(url); });
    connect(socket, &QWebSocket::connected, this, [this, socket, url, deadline, heartbeat] {
        deadline->stop();
        heartbeat->start(30000);
        sync(url, {}, requests.value(url));
        emit changed();
    });
    connect(heartbeat, &QTimer::timeout, socket, [socket, deadline] {
        socket->ping();
        deadline->start(15000);
    });
    connect(socket, &QWebSocket::pong, socket, [deadline] { deadline->stop(); });
    connect(socket, &QWebSocket::textMessageReceived, this,
            [this, url](const QString &message) { receive(url, message); });
    openPublic(socket, url, [this, socket, url] { return sockets.value(url) == socket; },
               [this, url] { fail(url); });
}

void RelayPool::openPublic(QWebSocket *socket, const QUrl &url, std::function<bool()> current,
                           std::function<void()> reject) {
    QHostInfo::lookupHost(url.host(), socket, [socket, url, current, reject](const QHostInfo &host) {
        if (!current()) return;
        const auto addresses = host.addresses();
        if (addresses.isEmpty() || !std::all_of(addresses.begin(), addresses.end(), [](const auto &ip) {
            return ip.isGlobal() && !ip.isPrivateUse() && !ip.isLoopback();
        })) {
            reject();
            return;
        }
        socket->open(url);
    });
}

void RelayPool::receive(const QUrl &url, const QString &message) {
    const auto wire = QJsonDocument::fromJson(message.toUtf8()).array();
    const auto state = subscriptions.constFind(url);
    if (state == subscriptions.cend()) return;
    const auto key = state->names.value(wire.at(1).toString());
    const auto sub = logicalName(key);
    if (sub.isEmpty()) return;
    const auto filters = requests.value(url).value(key);
    if (filters.isEmpty()) return;
    if (wire.at(0) == "EOSE" || wire.at(0) == "CLOSED") {
        if (sub == "discover-public") {
            // Keep the filters in requests so sync won't reopen this snapshot.
            subscriptions[url].names.remove(wire.at(1).toString());
            if (wire.at(0) == "EOSE")
                if (auto *socket = sockets.value(url)) send(socket, {"CLOSE", wire.at(1)});
            return;
        }
        emit ended(url, sub);
        if (history.remove({url, key}) || initial.remove({url, key})) emit changed();
    }
    if (wire.at(0) == "CLOSED") {
        // A refusal of a required route can be worked around by the planner.
        // A relay imposing a limit on optional discovery queries can still carry the feed.
        if (sub == "feed" || sub.startsWith("feed/batch-") || sub == "relays" || sub == "children" || sub == "notifications"
            || requests.value(url).size() == 1) fail(url);
        return;
    }
    if (wire.at(0) != "EVENT") return;
    const auto raw = wire.at(2).toObject();
    if (RelayFilters::matches(filters, raw)) emit received(url, sub, raw, filters);
}

void RelayPool::pauseDiscovery() {
    // Switching windows on a tiling desktop is frequent. Leave live feed
    // sockets alone, but stop discovery and do not open replacements.
    for (auto it = requests.begin(); it != requests.end(); ++it) {
        const auto previous = it.value();
        it->removeIf([](auto filter) { return filter.key().startsWith("relay-lists"); });
        it->remove("relays");
        sync(it.key(), previous, it.value());
    }
}

void RelayPool::refreshFeed(int column, const QString &thread, const QList<QUrl> &profileWriters) {
    // Retry only the viewed profile's advertised writers. Keep the normal
    // cooldown on unrelated routes and the public-address check on every dial.
    for (const auto &url : profileWriters) cooldown.remove(url);
    // Reconcile will issue fresh wire IDs even if the filters did not change.
    // Refreshing one thread should not restart all account and quote lookups.
    const auto selected = [&](const QString &key) {
        if (!belongsTo(key, column)) return false;
        const auto name = logicalName(key);
        return isFeed(name) || (!thread.isEmpty() &&
            (name == thread || name == "address" || name == "deletions" || name == "thread-deletions"));
    };
    for (auto it = requests.begin(); it != requests.end(); ++it) {
        const auto previous = it.value();
        if (it->removeIf([&](auto filter) { return selected(filter.key()); }))
            sync(it.key(), previous, it.value());
    }
    initial.removeIf([&](const auto &entry) { return selected(entry.second); });
}
