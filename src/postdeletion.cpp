#include "postdeletion.h"
#include "accountbridge.h"
#include "publisher.h"
#include "relayplan.h"
#include <QDateTime>
#include <QDir>
#include <QSaveFile>
#include <QUuid>

PostDeletion::PostDeletion(AccountBridge *bridge)
    : bridge(bridge), publisher(new Publisher(this)) {
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, this, [this] {
        finish(tr("Signer timed out. Hold Delete to try again."));
    });
    connect(bridge, &AccountBridge::result, this, [this](const QVariantMap &data) {
        const auto result = data.value("deletion").toMap();
        if (ticket.isEmpty() || result.value("ticket").toString() != ticket) return;
        timeout.stop();
        ticket.clear();
        if (result.contains("error")) return finish(result.value("error").toString());
        deliver(QJsonObject::fromVariantMap(result.value("event").toMap()), true);
    });
    connect(publisher, &Publisher::finished, this, [this](const QString &eventId, bool confirmed) {
        if (!confirmed && !id.isEmpty() && eventId == deletion.id)
            finish(tr("No relay confirmed deletion. Hold Delete to resend the same request."));
    });
    connect(publisher, &Publisher::accepted, this, [this](const QString &eventId, const QUrl &) {
        if (id.isEmpty() || eventId != deletion.id) return;
        QFile::remove(path);
        emit published(deletion.raw.toVariantMap());
        finish(tr("Deletion requested. Copies may remain elsewhere."), false);
    });
}

void PostDeletion::session(const QString &pubkey) {
    if (pubkey == owner) return;
    publisher->reset();
    owner = pubkey;
    if (!id.isEmpty()) finish();
}

void PostDeletion::finish(const QString &message, bool warning) {
    timeout.stop();
    if (!ticket.isEmpty()) {
        bridge->send({{"action", "cancelDeletion"}, {"ticket", ticket}});
        ticket.clear();
    }
    originalPost = {};
    lock.reset();
    deletion = {};
    id.clear();
    emit changed();
    if (!message.isEmpty()) emit notice(message, warning);
}

void PostDeletion::request(const QVariantMap &original, const QStringList &relays) {
    if (!id.isEmpty() || bridge->preview() || !Nostr::isId(owner)) return;
    const auto post = Nostr::verify(QJsonObject::fromVariantMap(original));
    created = QDateTime::currentSecsSinceEpoch();
    if (post.author != owner || !Nostr::isId(post.id) ||
        (post.kind != 1 && post.kind != 20 && post.kind != 1111) ||
        (post.expires && post.expires <= created)) {
        emit notice(tr("Couldn’t verify your post."), true);
        return;
    }
    originalPost = post.raw;
    id = post.id;
    emit changed();
    tags = QJsonArray{QJsonArray{"e", id}, QJsonArray{"k", QString::number(post.kind)}};
    QJsonArray routes;
    for (const auto &url : relays) routes.append(QJsonArray{"r", url, "write"});
    writers = RelayPlan::parse(routes).write;
    if (writers.isEmpty()) writers = RelayPlan::seeds().mid(0, 4);

    const auto root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const auto folder = root + "/post-deletions/" + owner;
    if (root.isEmpty() || QFileInfo(folder).isSymLink() || !QDir().mkpath(folder) ||
        !QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
        return finish(tr("Couldn’t open deletion storage."));
    path = folder + "/" + id + ".json";
    lock = std::make_unique<QLockFile>(path + ".lock");
    lock->setStaleLockTime(0);
    if (!lock->tryLock()) return finish(tr("Couldn’t lock this deletion. Check for another copy of Feather."));
    if (QFileInfo(path).isSymLink()) return finish(tr("Unsafe deletion file."));
    QFile saved(path);
    if (saved.exists()) {
        if (!saved.open(QIODevice::ReadOnly) || saved.size() > 4096)
            return finish(tr("Couldn’t read the saved deletion."));
        const auto raw = QJsonDocument::fromJson(saved.readAll()).object();
        saved.close();
        return deliver(raw, false);
    }
    ticket = QUuid::createUuid().toString();
    timeout.start(180000);
    bridge->send({{"action", "signDeletion"}, {"owner", owner}, {"ticket", ticket},
                  {"created", created}, {"original", post.raw.toVariantMap()}});
    emit notice(tr("Approve deletion in your signer."), false);
}

void PostDeletion::deliver(QJsonObject raw, bool fresh) {
    // Drop unsigned fields, including any metadata supplied by the signer.
    QJsonObject event;
    for (const auto key : {"id", "kind", "created_at", "pubkey", "sig", "tags", "content"})
        event.insert(key, raw.value(key));
    deletion = Nostr::verify(event);
    if (deletion.kind != 5 || deletion.author != owner || !deletion.text.isEmpty() ||
        event["tags"].toArray() != tags || (fresh && deletion.time != created))
        return finish(tr("Couldn’t verify the deletion request."));
    if (fresh) {
        QSaveFile file(path);
        const auto bytes = QJsonDocument(event).toJson(QJsonDocument::Compact);
        if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
            file.write(bytes) != bytes.size() || !file.commit())
            return finish(tr("Couldn’t save the deletion. Nothing was sent."));
    }
    publisher->start(deletion, writers, originalPost);
    emit notice(fresh ? tr("Sending deletion…") : tr("Resending saved deletion…"), false);
}
