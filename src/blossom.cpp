// Adapted from Feather's BlossomUri and BlossomTransport (MIT, Gigi).
#include "blossom.h"
#include "streamformat.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QRegularExpression>
#include <QTimer>
#include <atomic>

namespace {
QUrl origin(QString raw) {
    if (raw.isEmpty() || raw.size() > 2048) return {};
    if (!raw.contains("://")) raw.prepend("https://");
    QUrl url(raw, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty() || url.port(443) != 443
        || url.authority().contains('@')) return {};
    url.setPort(-1);
    url.setPath("/");
    url.setQuery(QString());
    url.setFragment({});
    return url;
}

void add(QList<QUrl> &servers, const QString &raw) {
    if (servers.size() == 8) return;
    const auto url = origin(raw);
    if (!url.isEmpty() && !servers.contains(url)) servers.append(url);
}
}

namespace Blossom {
struct Source::State {
    QUrl upload;
    QList<QUrl> servers;
    QStringList authors;
    QSet<QUrl> tried;
    QElapsedTimer clock;
    bool fallback = false;
};

Source Source::forMedia(const QString &raw) {
    if (!raw.startsWith("draft-upload:")) return Source(raw);
    if (raw.size() > 2200) return {};
    const auto digest = raw.section(':', 1, 1);
    const auto bytes = raw.section(':', 2, 2).toLongLong();
    const QUrl url(raw.section(':', 3), QUrl::StrictMode);
    if (!Nostr::isId(digest) || bytes <= 0 || bytes > 250 * 1024 * 1024 ||
        !StreamFormat::mediaUrl(url) || !url.fileName().startsWith(digest)) return {};
    Source source;
    source.hash = QByteArray::fromHex(digest.toLatin1());
    source.size = bytes;
    source.state = std::make_shared<State>();
    source.state->upload = url;
    return source;
}

bool Source::isUpload() const {
    return state && !state->upload.isEmpty();
}

Source::Source(const QString &raw) {
    if (!raw.startsWith("blossom:") || raw.size() > 8192) return;
    static const QRegularExpression pattern(
        R"(\Ablossom:([0-9a-f]{64})\.([a-zA-Z0-9]{1,16})(?:\?([^#\s]*))?\z)");
    const auto match = pattern.match(raw);
    if (!match.hasMatch()) return;
    auto parsed = std::make_shared<State>();
    const auto fields = match.captured(3).split('&').mid(0, 64);
    for (const auto &field : fields) {
        const auto key = field.section('=', 0, 0);
        auto encoded = field.section('=', 1).toUtf8().replace('+', ' ');
        static const QRegularExpression malformed("%(?![a-fA-F0-9]{2})");
        if (malformed.match(QString::fromUtf8(encoded)).hasMatch()) return;
        const auto value = QUrl::fromPercentEncoding(encoded);
        if (key == "sz") {
            bool ok = false;
            const auto bytes = value.toLongLong(&ok);
            if (!ok || value != value.trimmed() || bytes <= 0 || (size && bytes != size)) return;
            size = bytes;
        } else if (key == "xs") add(parsed->servers, value);
        else if (key == "as" && Nostr::isId(value) && parsed->authors.size() < 4
                 && !parsed->authors.contains(value)) parsed->authors.append(value);
    }
    extension = match.captured(2).toLower();
    hash = QByteArray::fromHex(match.captured(1).toLatin1());
    state = std::move(parsed);
}

bool Source::matches(QByteArrayView bytes) const {
    return valid() && (!size || bytes.size() == size)
        && QCryptographicHash::hash(bytes, QCryptographicHash::Sha256) == hash;
}

void Source::next(Directory *directory, QObject *context, const QString &account,
                  std::function<void(QUrl)> callback) const {
    if (!valid() || !directory || !Nostr::isId(account) || qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) {
        QTimer::singleShot(0, context, [callback] { callback({}); });
        return;
    }
    auto &s = *state;
    if (!s.clock.isValid()) s.clock.start();
    while (!s.servers.isEmpty() && s.tried.contains(s.servers.first())) s.servers.removeFirst();
    if (s.tried.size() >= 12 || s.clock.hasExpired(30000)) {
        QTimer::singleShot(0, context, [callback] { callback({}); });
        return;
    }
    // Ask only for a public author's server list, never the hash. An empty
    // author is just an account check before starting a new HTTPS attempt.
    const auto author = s.servers.isEmpty() && !s.authors.isEmpty() ? s.authors.takeFirst() : QString();
    static std::atomic<quint64> serial{0};
    const auto id = ++serial;
    auto connection = std::make_shared<QMetaObject::Connection>();
    *connection = QObject::connect(directory, &Directory::result, context,
        [source = *this, id, connection, directory, context, account, author, callback]
        (quint64 token, bool active, const QList<QUrl> &found) {
            if (id != token) return;
            QObject::disconnect(*connection);
            auto &state = *source.state;
            if (!active || state.clock.hasExpired(30000)) return callback({});
            // Check the account as usual, then fetch only the exact URL
            // confirmed by the uploader. Never share draft hashes with mirrors.
            if (source.isUpload()) {
                if (state.tried.contains(state.upload)) return callback({});
                state.tried.insert(state.upload);
                return callback(state.upload);
            }
            if (!author.isEmpty()) {
                state.servers = found;
                return source.next(directory, context, account, callback);
            }
            if (state.servers.isEmpty() && !state.fallback) {
                state.fallback = true;
                add(state.servers, "https://blossom.primal.net/");
                add(state.servers, "https://cdn.satellite.earth/");
            }
            while (!state.servers.isEmpty()) {
                auto url = state.servers.takeFirst();
                if (state.tried.contains(url)) continue;
                state.tried.insert(url);
                url.setPath("/" + QString::fromLatin1(source.hash.toHex()) + "." + source.extension);
                return callback(url);
            }
            callback({});
        }, Qt::QueuedConnection);
    QMetaObject::invokeMethod(directory, [directory, id, account, author] {
        directory->lookup(id, account, author);
    }, Qt::QueuedConnection);
}

void Directory::session(const QString &owner) {
    for (const auto &query : std::as_const(pending))
        for (auto token : query.tokens) emit result(token, false, {});
    pending.clear();
    recent.clear();
    cache.clear();
    account = owner;
}

void Directory::lookup(quint64 token, const QString &owner, const QString &author) {
    if (account.isEmpty() || owner != account) return emit result(token, false, {});
    if (author.isEmpty() || !Nostr::isId(author)) return emit result(token, true, {});
    const auto cached = cache.constFind(author);
    if (cached != cache.cend() && cached->expires > QDateTime::currentSecsSinceEpoch()) {
        recent.removeOne(author);
        recent.append(author);
        return emit result(token, true, cached->servers);
    }
    // Scrolling can retire the requesting delegate before the relay responds.
    if (pending.size() >= 8 && !pending.contains(author)) return emit result(token, true, {});
    auto &query = pending[author];
    query.tokens.append(token);
    if (query.tokens.size() > 1) return;
    QTimer::singleShot(6000, this, [this, author, token] {
        if (pending.value(author).tokens.value(0) == token) finish(author);
    });
    emit changed();
}

void Directory::routes(RelayPool::Routes &routes, const QHash<QString, RelayPlan::List> &lists,
                       const QList<QUrl> &base, const QSet<QUrl> &unavailable) {
    for (auto it = pending.begin(); it != pending.end(); ++it) {
        if (!it->sent) {
            for (const auto &url : lists.value(it.key()).write + base) {
                if (unavailable.contains(url) || (!routes.contains(url) && routes.size() >= 12)) continue;
                it->waiting.insert(url);
                if (it->waiting.size() == 4) break;
            }
            it->sent = true;
        }
        for (const auto &url : std::as_const(it->waiting)) {
            if (unavailable.contains(url) || (!routes.contains(url) && routes.size() >= 12)) continue;
            routes[url].insert("blossom-" + it.key(), {QJsonObject{{"kinds", QJsonArray{10063}},
                {"authors", QJsonArray{it.key()}}, {"limit", 1}}});
        }
    }
}

void Directory::observe(const Nostr::Event &event) {
    if (event.kind != 10063) return;
    const auto query = pending.find(event.author);
    if (query == pending.end()) return;
    auto &best = query->newest;
    if (best.id.isEmpty() || event.time > best.time || (event.time == best.time && event.id < best.id))
        best = event;
}

void Directory::ended(const QUrl &relay, const QString &name) {
    if (!name.startsWith("blossom-")) return;
    const auto author = name.mid(8);
    const auto query = pending.find(author);
    if (query != pending.end() && query->waiting.remove(relay) && query->waiting.isEmpty()) finish(author);
}

void Directory::finish(const QString &author) {
    const auto query = pending.take(author);
    const auto &event = query.newest;
    const auto now = QDateTime::currentSecsSinceEpoch();
    Entry entry;
    if (!event.expires || event.expires > now) {
        for (const auto &raw : event.raw["tags"].toArray()) {
            const auto tag = raw.toArray();
            if (tag.at(0) == "server") add(entry.servers, tag.at(1).toString());
            if (entry.servers.size() == 8) break;
        }
    }
    entry.expires = now + (entry.servers.isEmpty() ? 60 : 600);
    if (event.expires) entry.expires = qMin(entry.expires, event.expires);
    recent.removeOne(author);
    recent.append(author);
    if (recent.size() > 64) cache.remove(recent.takeFirst());
    cache.insert(author, entry);
    for (auto token : query.tokens) emit result(token, true, entry.servers);
    emit changed();
}
}
