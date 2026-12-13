#include "publisher.h"
#include "content.h"
#include "relayplan.h"
#include <QHostInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QWebSocket>
#include <algorithm>

namespace {
bool publicAddress(const QHostAddress &ip) {
    if (!ip.isGlobal() || ip.isPrivateUse() || ip.isLoopback() || ip.isMulticast()) return false;
    bool ipv4 = false;
    const auto address = ip.toIPv4Address(&ipv4);
    if (!ipv4) return (ip.toIPv6Address()[0] & 0xe0) == 0x20;
    // Exclude shared carrier space (100.64.0.0/10) and reserved blocks.
    return (address >> 24) != 0 && (address >> 24) < 224 &&
        (address & 0xffc00000U) != 0x64400000U;
}

bool publishable(int kind) {
    return kind == 1621 || kind == 1 || kind == 20 || kind == 1111 || kind == 7 || kind == 5 || kind == 6 || kind == 16;
}

QString frame(const QJsonObject &event) {
    return QString::fromUtf8(QJsonDocument(QJsonArray{"EVENT", event}).toJson(QJsonDocument::Compact));
}

QString repostOriginal(const Nostr::Event &post, const QJsonObject &raw) {
    if ((post.kind != 6 && post.kind != 16) || raw.isEmpty()) return {};
    // Nostr::verify rejects protected ("-") events. Never rely on the
    // repost's signature to establish the authenticity of its original.
    const auto target = Nostr::verify(raw);
    if (target.id.isEmpty() || target.id != post.parent || !Content::readable(target.kind)
        || (post.kind == 6 && target.kind != 1)) return {};
    for (const auto &entry : post.raw["tags"].toArray()) {
        const auto tag = entry.toArray();
        if (tag.at(0) == "p" && tag.at(1) != target.author) return {};
        if (tag.at(0) == "k" && tag.at(1) != QString::number(target.kind)) return {};
    }
    return frame(raw);
}
}

struct Publisher::Job : QObject {
    Job(QObject *parent, QString key) : QObject(parent), id(key) {}
    QString id, message;
    Nostr::Event repost;
    QJsonObject original;
    QHash<QWebSocket *, int> lookups;
    QSet<QWebSocket *> sent;
    bool done = false, broadcast = false, confirmed = false;

    void close(QWebSocket *socket) {
        const int lookup = lookups.take(socket);
        if (lookup >= 0) QHostInfo::abortHostLookup(lookup);
        sent.remove(socket);
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
    }
};

Publisher::Publisher(QObject *parent) : QObject(parent) {}
Publisher::~Publisher() { reset(); }

void Publisher::start(const Nostr::Event &event, const QList<QUrl> &urls, const QJsonObject &original) {
    dispatch(event.id, event.raw, urls, original, false);
}

bool Publisher::broadcasting(const QString &id) const {
    const auto *job = jobs.value(id);
    return job && job->broadcast && !job->done;
}

bool Publisher::canRebroadcast(int kind) {
    // Match Android's readableKinds. Desktop also displays lists and project
    // announcements, which should never be forwarded by this action.
    return Content::readable(kind) && !Content::collection(kind) && kind != 30617;
}

void Publisher::rebroadcast(const QJsonObject &note, const QList<QUrl> &urls) {
    dispatch(note["id"].toString(), note, urls, {}, true);
}

void Publisher::dispatch(const QString &id, const QJsonObject &raw, const QList<QUrl> &urls,
                         const QJsonObject &original, bool rebroadcasting) {
    if (auto *previous = jobs.value(id)) {
        if (!previous->done) return;
        cancel(id);
    }
    auto *job = new Job(this, id);
    job->broadcast = rebroadcasting || isPost(raw["kind"].toInt());
    jobs.insert(id, job);
    // Even an invalid or unroutable attempt completes outside the scheduler's
    // dispatch loop. Cancellation can win before the first DNS request.
    QTimer::singleShot(0, job, [this, job, raw, urls, original, rebroadcasting] {
        if (job->done) return;
        const bool report = raw["kind"].toInt() == 1984;
        const auto post = report ? Nostr::verifyReport(raw) : Nostr::verify(raw);
        const bool allowed = rebroadcasting ? canRebroadcast(post.kind) : report || publishable(post.kind);
        if (!allowed || post.id.isEmpty() || post.id != job->id) {
            complete(job);
            return;
        }
        QJsonArray routes;
        for (const auto &url : urls)
            routes.append(QJsonArray{"r", url.toString(QUrl::FullyEncoded), "write"});
        const int limit = rebroadcasting ? maxWriters : job->broadcast ? maxDestinations : post.kind == 1621 ? 2 : 4;
        auto writers = RelayPlan::parse(routes).write.mid(0, limit);
        // Zapstore supplements the four normal routes. Comments carry their
        // own signed scope even when a draft outlives its parent in cache.
        // Reactions, reposts and their undos instead need the journal target.
        const auto kind = original["kind"].toInt();
        const bool social = post.kind == 7 || post.kind == 6 || post.kind == 16 || post.kind == 5;
        if (!rebroadcasting && (post.appDiscussion() || (social && (kind == 32267 || kind == 1111)
                                                         && Nostr::verify(original).appDiscussion()))) {
            const QUrl zapstore("wss://relay.zapstore.dev");
            if (!writers.contains(zapstore)) writers.append(zapstore);
        }
        if (writers.isEmpty()) {
            complete(job);
            return;
        }
        job->message = frame(post.raw);
        if (post.kind == 6 || post.kind == 16) {
            job->repost = post;
            job->original = original;
        }
        QTimer::singleShot(15000, job, [this, job] { complete(job); });
        for (const auto &url : writers) open(job, url);
    });
}

void Publisher::open(Job *job, const QUrl &url) {
    auto *socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, job);
    socket->setMaxAllowedIncomingFrameSize(16384);
    socket->setMaxAllowedIncomingMessageSize(16384);
    const auto fail = [this, job, socket] { failed(job, socket); };
    connect(socket, &QWebSocket::errorOccurred, job, fail);
    connect(socket, &QWebSocket::disconnected, job, fail);
    connect(socket, &QWebSocket::connected, job, [job, socket, fail] {
        // Qt resolves the name again when opening the socket. Check the
        // actual peer as well before sending any signed data.
        if (job->done) return;
        if (!publicAddress(socket->peerAddress())) {
            fail();
            return;
        }
        job->sent.insert(socket);
        if (socket->sendTextMessage(job->message) <= 0) fail();
    });
    connect(socket, &QWebSocket::textMessageReceived, job, [this, job, socket, url, fail](const QString &text) {
        if (!job->sent.contains(socket)) return;
        const auto reply = QJsonDocument::fromJson(text.toUtf8()).array();
        if (reply.at(0) != "OK" || reply.at(1) != job->id || !reply.at(2).isBool()) return;
        if (!reply.at(2).toBool()) return fail();
        if (!job->broadcast) return complete(job, url);
        // A fast OK settles the journal, but slower writers can still be in DNS
        // or TLS. Close only this socket and keep the original deadline.
        job->confirmed = true;
        job->close(socket);
        const QPointer<Job> guard(job);
        emit accepted(job->id, url);
        if (guard && !job->done && job->lookups.isEmpty()) complete(job);
    });
    const int lookup = QHostInfo::lookupHost(url.host(), socket, [job, socket, url, fail](const QHostInfo &host) {
        if (job->done || !job->lookups.contains(socket)) return;
        job->lookups[socket] = -1;
        const auto addresses = host.addresses();
        if (addresses.isEmpty() || !std::all_of(addresses.cbegin(), addresses.cend(), publicAddress)) {
            fail();
            return;
        }
        socket->open(url);
    });
    job->lookups.insert(socket, lookup);
}

void Publisher::failed(Job *job, QWebSocket *socket) {
    if (job->done || !job->lookups.contains(socket)) return;
    job->close(socket);
    if (job->lookups.isEmpty()) complete(job);
}

void Publisher::complete(Job *job, const QUrl &acceptedUrl) {
    if (job->done) return;
    job->done = true;
    const bool confirmed = job->confirmed || !acceptedUrl.isEmpty();
    const auto id = job->id;
    // Let the journal commit before spending time on the original. Either
    // callback may cancel this job, reset the publisher or start a new one.
    const QPointer<Job> guard(job);
    if (!acceptedUrl.isEmpty()) {
        emit accepted(id, acceptedUrl);
        if (!guard || jobs.value(id) != job) return;
    }
    emit finished(id, confirmed);
    if (!guard || jobs.value(id) != job) return;

    const auto original = confirmed ? repostOriginal(job->repost, job->original) : QString();
    if (!original.isEmpty()) {
        for (auto *socket : job->lookups.keys()) {
            if (!job->sent.contains(socket)) {
                job->close(socket);
                continue;
            }
            socket->disconnect(job);
            socket->sendTextMessage(original);
            socket->close();
        }
        QTimer::singleShot(2000, job, [this, job] {
            if (jobs.value(job->id) == job) cancel(job->id);
        });
    } else {
        cancel(id);
    }
}

void Publisher::cancel(const QString &id) {
    auto *job = jobs.take(id);
    if (!job) return;
    job->done = true;
    for (auto *socket : job->lookups.keys()) job->close(socket);
    job->deleteLater();
}

void Publisher::reset() {
    for (const auto &id : jobs.keys()) cancel(id);
}
