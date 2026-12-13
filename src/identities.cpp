// Adapted from Feather's Nip05Identity.kt (MIT, Gigi).
#include "identities.h"
#include "nostr.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>
#include <limits>

namespace {
QByteArray line(const QJsonObject &request) {
    return QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
}
}

Identities::Identities(QObject *parent) : QObject(parent) {}
Identities::~Identities() { stop(); }

Identities::Claim Identities::parse(const QString &raw, const QString &pubkey) {
    const auto address = raw.left(320).trimmed().toLower();
    const auto at = address.indexOf('@');
    const auto name = at < 0 ? QStringLiteral("_") : address.left(at);
    const auto claimedHost = address.mid(at + 1);
    // Reject delimiters and invisible controls before IDNA conversion can
    // remove them. A malformed claim must never verify as a different host.
    static const QRegularExpression unsafe(R"([\s\p{C}/:@?#\\])");
    const auto domain = unsafe.match(claimedHost).hasMatch()
        ? QString() : QString::fromLatin1(QUrl::toAce(claimedHost));
    static const QRegularExpression user(R"(\A[a-z0-9._-]+\z)");
    static const QRegularExpression host(
        R"(\A(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+(?:[a-z]{2,63}|xn--[a-z0-9-]{1,58}[a-z0-9])\z)");
    if (raw.size() > 320 || !Nostr::isId(pubkey) || !user.match(name).hasMatch()
        || domain.size() > 253 || !host.match(domain).hasMatch()) {
        return {{}, {}, {}, {{"label", raw.left(320)}, {"root", false}, {"endpoint", ""},
            {"status", "invalid"}, {"detail", tr("Malformed NIP-05 address.")}, {"token", 0}, {"expiresInMs", 0}}};
    }

    const bool root = name == "_";
    const auto label = root ? domain : name + '@' + domain;
    const auto endpoint = "https://" + domain + "/.well-known/nostr.json?name=" + name;
    return {name, domain, pubkey, {{"label", label}, {"root", root}, {"endpoint", endpoint},
        {"status", "pending"}, {"detail", tr("Checking the domain record.")}, {"token", 0}, {"expiresInMs", 0}}};
}

QVariantMap Identities::local(const QString &raw, const QString &pubkey) const {
    return parse(raw, pubkey).info;
}

QVariantMap Identities::describe(const Claim &claim, const Record &record) {
    auto info = claim.info;
    const auto reason = record.reply.value("reason").toString();
    const auto status = record.reply.value("status").toString();
    const auto code = record.reply.value("code").toInt();
    QString detail;
    if (status == "valid" && reason == "match") {
        info["status"] = "valid";
        detail = claim.name == "_" ? tr("The root domain matches this profile’s public key.")
                                  : tr("The domain record matches this profile’s public key.");
    } else if (status == "invalid") {
        info["status"] = "invalid";
        if (reason == "mismatch") detail = tr("The domain doesn’t list this public key for that name.");
        else if (reason == "redirect") detail = tr("The server redirected the request. NIP-05 requires a direct response.");
        else if (reason == "missing") detail = tr("The server couldn’t find the identity record (HTTP 404).");
        else if (reason == "http") detail = tr("The identity endpoint returned HTTP %1.").arg(code);
        else if (reason == "html") detail = tr("The server returned a web page. NIP-05 requires a JSON record.");
        else if (reason == "oversized") detail = tr("The identity record exceeds the 256 KiB limit.");
        else detail = tr("The domain returned an invalid NIP-05 record.");
    } else {
        info["status"] = "unavailable";
        detail = reason == "server" ? tr("Verification unavailable. The server returned HTTP %1.").arg(code)
                                    : tr("Couldn’t reach the identity server. Verification is unavailable.");
    }
    info["detail"] = detail;
    info["expiresInMs"] = int(record.expiry.remainingTime());
    return info;
}

QVariantMap Identities::watch(const QString &raw, const QString &pubkey) {
    auto claim = parse(raw, pubkey);
    if (claim.domain.isEmpty()) return claim.info;
    const auto key = claim.name + '@' + claim.domain + ':' + pubkey;
    if (auto *record = cache.object(key); record && !record->expiry.hasExpired())
        return describe(claim, *record);
    if (qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT"))
        return describe(claim, {{}, QDeadlineTimer(0)});
    if (observers.size() >= 256)
        return describe(claim, {{}, QDeadlineTimer(60000)});

    do {
        serial = serial == std::numeric_limits<int>::max() ? 1 : serial + 1;
    } while (observers.contains(serial));
    observers.insert(serial, key);
    if (!requests.contains(key)) {
        requests.insert(key, {claim, {}, {}});
        queue.enqueue(key);
        // Return the observer token to QML before any startup failure can fire.
        QTimer::singleShot(0, this, &Identities::pump);
    }
    requests[key].tokens.insert(serial);
    claim.info["token"] = serial;
    return claim.info;
}

void Identities::release(int token) {
    const auto key = observers.take(token);
    auto it = requests.find(key);
    if (it == requests.end() || !it->tokens.remove(token) || !it->tokens.isEmpty()) return;
    const auto ticket = it->ticket;
    requests.erase(it);
    if (ticket.isEmpty()) queue.removeAll(key);
    else {
        active.remove(ticket);
        if (worker) worker->write(line({{"ticket", ticket}}));
        pump();
    }
}

void Identities::pump() {
    if (queue.isEmpty() || active.size() >= 2) return;
    if (!worker) {
        const auto dir = QCoreApplication::applicationDirPath();
        const auto installed = dir + "/../share/feather-desktop/bridge/identities.js";
        worker = new QProcess(this);
        worker->setStandardErrorFile(QProcess::nullDevice());
        connect(worker, &QProcess::errorOccurred, this, &Identities::failed);
        connect(worker, &QProcess::finished, this, &Identities::failed);
        connect(worker, &QProcess::readyReadStandardOutput, this, [this] {
            while (worker && worker->canReadLine()) {
                const auto reply = QJsonDocument::fromJson(worker->readLine()).object();
                const auto key = active.take(reply.value("ticket").toString());
                if (!key.isEmpty()) complete(key, reply);
            }
            pump();
        });
        worker->start("node", {QFileInfo::exists(installed) ? installed : dir + "/bridge/identities.js"});
    }
    while (worker && active.size() < 2 && !queue.isEmpty()) {
        const auto key = queue.dequeue();
        auto &request = requests[key];
        const auto ticket = request.ticket = QString::number(++nextTicket);
        active.insert(ticket, key);
        const auto &claim = request.claim;
        // The helper enforces eight seconds on the wire. Recover a stuck
        // process too, without letting a cancelled ticket affect its successor.
        QTimer::singleShot(10000, worker, [this, ticket] {
            if (active.contains(ticket)) failed();
        });
        worker->write(line({{"ticket", ticket}, {"name", claim.name},
                            {"domain", claim.domain}, {"pubkey", claim.pubkey}}));
    }
}

void Identities::complete(const QString &key, const QJsonObject &reply) {
    if (!requests.contains(key)) return;
    const auto request = requests.take(key);
    const auto status = reply.value("status").toString();
    const int minutes = status == "valid" ? 360 : status == "invalid" ? 15 : 1;
    auto *record = new Record{reply, QDeadlineTimer(minutes * 60000, Qt::PreciseTimer)};
    cache.insert(key, record);
    auto info = describe(request.claim, *record);
    for (int token : request.tokens) {
        if (!observers.remove(token)) continue;
        info["token"] = token;
        emit result(token, info);
    }
}

void Identities::stop() {
    if (!worker) return;
    worker->disconnect(this);
    if (worker->state() != QProcess::NotRunning) {
        connect(worker, &QProcess::finished, worker, &QObject::deleteLater);
        worker->kill();
    } else worker->deleteLater();
    worker = nullptr;
}

void Identities::failed() {
    stop();
    active.clear();
    queue.clear();
    const auto keys = requests.keys();
    for (const auto &key : keys) complete(key, {});
}

void Identities::reset() {
    stop();
    queue.clear();
    active.clear();
    observers.clear();
    requests.clear();
    cache.clear();
}
