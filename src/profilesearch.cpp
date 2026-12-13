#include "profilesearch.h"
#include "nostr.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTimer>
#include <QWebSocket>

namespace {
bool searchable(const QString &query) {
    if (query.size() < 2 || query.size() > 8192) return false;
    // Inspect the entire input before truncation. Pasted credentials and
    // direct destinations must never become remote name searches.
    static const QRegularExpression localOnly(
        R"([#:/\\]|(?:nsec|ncryptsec|npub|note|nevent|nprofile|naddr|nrelay|nostrconnect|lnurl)1|[a-f0-9]{64}|(?:^|\s)(?:www\.|[\w-]+(?:\.[\w-]+)*\.[a-z]{2,}\b|\d+(?:\.\d+){3}\b))",
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    return !localOnly.match(query.normalized(QString::NormalizationForm_KC)).hasMatch();
}

QString avatar(const QString &value) {
    if (value.size() > 2048) return {};
    const QUrl url(value.trimmed(), QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty()
        || !url.userInfo().isEmpty() || url.port(443) != 443) return {};
    return url.toString(QUrl::FullyEncoded);
}
}

ProfileSearch::ProfileSearch(QObject *parent) : QObject(parent) {}

void ProfileSearch::session(QString key) {
    if (!Nostr::isId(key)) key.clear();
    if (account == key) return;
    account = key;
    cache.clear();
    recent.clear();
    search({});
}

void ProfileSearch::cancel() {
    if (socket) {
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
        socket = nullptr;
    }
    frames = 0;
    pending.clear();
    current.clear();
}

void ProfileSearch::search(QString query) {
    cancel();
    matches = {};
    failure.clear();
    query = query.trimmed();
    if (account.isEmpty() || !searchable(query)) {
        emit changed();
        return;
    }

    current = query.left(100);
    const auto hit = cache.constFind(current);
    if (hit != cache.cend() && hit->age.elapsed() < 300000
        && (!hit->expires || hit->expires > QDateTime::currentSecsSinceEpoch())) {
        matches = hit.value();
        recent.removeOne(current);
        recent.append(current);
        emit changed();
        return;
    }

    // One unsigned subscription on an isolated connection. Neither the
    // account key nor its configured relays participate in this request.
    socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    socket->setMaxAllowedIncomingFrameSize(65536);
    socket->setMaxAllowedIncomingMessageSize(65536);
    connect(socket, &QWebSocket::connected, this, [this] {
        const QJsonObject filter{{"kinds", QJsonArray{0}}, {"search", current}, {"limit", 30}};
        const QJsonArray request{"REQ", "profiles", filter};
        socket->sendTextMessage(QString::fromUtf8(QJsonDocument(request).toJson(QJsonDocument::Compact)));
    });
    connect(socket, &QWebSocket::textMessageReceived, this, &ProfileSearch::receive);
    connect(socket, &QWebSocket::binaryMessageReceived, this, [this] {
        finish(tr("Invalid profile search response."));
    });
    connect(socket, &QWebSocket::errorOccurred, this, [this] {
        finish(tr("Could not connect to Vertex."));
    });
    connect(socket, &QWebSocket::disconnected, this, [this] {
        finish(tr("Vertex closed the search."));
    });
    QTimer::singleShot(5000, socket, [this, request = socket] {
        if (socket == request && socket->state() != QAbstractSocket::ConnectedState)
            finish(tr("Could not connect to Vertex."));
    });
    QTimer::singleShot(8000, socket, [this, request = socket] {
        if (socket == request) finish(tr("Vertex profile search timed out."));
    });
    socket->open(QUrl("wss://relay.vertexlab.io"));
    emit changed();
}

void ProfileSearch::receive(const QString &message) {
    if (++frames > 100) {
        finish(tr("Vertex returned too many search responses."));
        return;
    }
    const auto frame = QJsonDocument::fromJson(message.toUtf8()).array();
    if (frame.isEmpty()) {
        finish(tr("Invalid profile search response."));
        return;
    }
    if (frame.at(1) != "profiles") return;
    if (frame.at(0) == "EVENT" && pending.size() < 30)
        pending.append(frame.at(2).toObject());
    else if (frame.at(0) == "CLOSED")
        finish(tr("Vertex declined the search."));
    else if (frame.at(0) == "EOSE")
        finish();
}

void ProfileSearch::finish(QString error) {
    failure = error;
    if (failure.isEmpty()) {
        // Preserve the relay's ranking while selecting the latest signed
        // metadata per author. Equal timestamps favor the lower event ID.
        QHash<QString, int> positions;
        for (const auto &raw : std::as_const(pending)) {
            if (raw["kind"].toInt(-1) != 0 || raw["content"].toString().size() > 32768
                || raw["tags"].toArray().size() > 5000) continue;
            const auto event = Nostr::verify(raw);
            if (event.id.isEmpty()) continue;
            emit observed(account, event.id, socket->requestUrl());
            const auto data = QJsonDocument::fromJson(event.text.toUtf8());
            if (!data.isObject()) continue;
            const auto old = matches.events.value(event.author);
            if (!old.isEmpty()) {
                const auto time = old["created_at"].toInteger();
                if (time > event.time || (time == event.time && old["id"].toString() <= event.id)) continue;
            } else {
                positions.insert(event.author, matches.rows.size());
                matches.rows.append(QVariant{});
            }

            const auto profile = data.object();
            const auto handle = profile["name"].toString().simplified().left(200);
            auto name = profile["display_name"].toString().simplified().left(200);
            if (name.isEmpty()) name = handle;
            if (name.isEmpty()) name = Nostr::encode(event.author, true).left(13) + "…";
            matches.rows[positions.value(event.author)] = QVariantMap{
                {"author", event.author}, {"name", name}, {"handle", handle},
                {"avatar", avatar(profile["picture"].toString())},
                {"nip05", profile["nip05"].toString().trimmed().left(321)}, {"sensitive", event.sensitive}};
            matches.events.insert(event.author, raw);
            if (event.expires && (!matches.expires || event.expires < matches.expires))
                matches.expires = event.expires;
        }
        if (!matches.rows.isEmpty()) {
            matches.age.start();
            recent.removeOne(current);
            recent.append(current);
            if (recent.size() > 12) cache.remove(recent.takeFirst());
            cache.insert(current, matches);
        }
    }
    cancel();
    emit changed();
}

void ProfileSearch::choose(QString key) {
    if (account.isEmpty() || busy() || !matches.events.contains(key)) return;
    const auto event = matches.events.value(key);
    // An expiration tag can become effective while the search page is open.
    if (Nostr::verify(event).author == key) emit selected(event);
}
