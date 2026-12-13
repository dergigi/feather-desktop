#include "previewcache.h"
#include "nostr.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUrl>

namespace {
constexpr int week = 7 * 86400;
constexpr int maxEntry = 16384;
QByteArray line(QJsonObject data) { return QJsonDocument(data).toJson(QJsonDocument::Compact) + '\n'; }
}

PreviewCache::PreviewCache(QObject *parent, MediaDisk &storage)
    : QObject(parent), disk(storage), process(new QProcess(this)) {
    process->setStandardErrorFile(QProcess::nullDevice());
    connect(process, &QProcess::readyReadStandardOutput, this, [this] {
        while (process->canReadLine()) {
            const auto response = QJsonDocument::fromJson(process->readLine()).object();
            complete(response["key"].toString(), response["metadata"].toObject().toVariantMap());
        }
        pump();
    });
    connect(process, &QProcess::finished, this, &PreviewCache::failed);
    connect(process, &QProcess::errorOccurred, this, &PreviewCache::failed);
}

void PreviewCache::session(QString key) {
    requests.clear();
    active.clear();
    queue.clear();
    memory.clear();
    account = key;
    generation = disk.generation();
    if (process->state() != QProcess::NotRunning) {
        process->kill();
        process->waitForFinished(1000);
    }
}

void PreviewCache::watch(int token, QVariantMap reference) {
    if (account.isEmpty() || reference.isEmpty()) return;
    if (generation != disk.generation()) {
        memory.clear();
        generation = disk.generation();
    }
    const auto request = QJsonObject::fromVariantMap(reference);
    const auto key = QString::fromLatin1(QCryptographicHash::hash(line(request), QCryptographicHash::Sha256).toHex());
    const auto now = QDateTime::currentSecsSinceEpoch();
    if (auto *cached = memory.object(key); cached && cached->expires > now) {
        emit ready(token, cached->metadata);
        return;
    }
    if (auto it = requests.find(key); it != requests.end()) {
        it->tokens.insert(token);
        return;
    }

    const auto path = disk.path(account, QUrl("preview:v1/" + key));
    QFile file(path);
    if (!path.isEmpty() && !QFileInfo(file).isSymLink() && file.open(QIODevice::ReadOnly) && file.size() <= maxEntry) {
        const auto data = QJsonDocument::fromJson(file.read(maxEntry)).object();
        const auto expires = data["expires"].toInteger();
        const auto metadata = data["metadata"].toObject().toVariantMap();
        if (expires > now && expires <= now + week && !metadata.isEmpty()) {
            disk.touch(file);
            memory.insert(key, new Entry{metadata, expires});
            emit ready(token, metadata);
            return;
        }
    }
    if (queue.size() >= 64 || qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) {
        emit ready(token, {});
        return;
    }
    requests.insert(key, {request, {token}, path, generation});
    queue.enqueue(key);
    pump();
}

void PreviewCache::cancel(int token) {
    for (auto it = requests.begin(); it != requests.end(); ++it) {
        if (!it->tokens.remove(token) || !it->tokens.isEmpty()) continue;
        if (active.contains(it.key())) {
            it->cancelled = true;
            process->write(line({{"key", it.key()}}));
        } else {
            queue.removeAll(it.key());
            requests.erase(it);
        }
        return;
    }
}

void PreviewCache::pump() {
    while (active.size() < 2 && !queue.isEmpty()) {
        if (process->state() == QProcess::NotRunning) {
            const auto dir = QCoreApplication::applicationDirPath();
            const auto installed = dir + "/../share/feather-desktop/bridge/previews.js";
            process->start("node", {QFileInfo::exists(installed) ? installed : dir + "/bridge/previews.js"});
        }
        const auto key = queue.dequeue();
        active.insert(key);
        process->write(line({{"key", key}, {"reference", requests.value(key).reference}}));
    }
}

void PreviewCache::complete(const QString &key, const QVariantMap &metadata) {
    if (!active.remove(key)) return;
    auto request = requests.take(key);
    if (request.cancelled) {
        if (!request.tokens.isEmpty()) {
            request.cancelled = false;
            requests.insert(key, request);
            queue.enqueue(key);
        }
        return;
    }
    const auto expires = QDateTime::currentSecsSinceEpoch() + (metadata.isEmpty() ? 300 : week);
    if (request.epoch == disk.generation()) {
        memory.insert(key, new Entry{metadata, expires});
        if (!metadata.isEmpty() && disk.prepare(request.file)) {
            const auto bytes = line({{"expires", expires}, {"metadata", QJsonObject::fromVariantMap(metadata)}});
            QSaveFile file(request.file);
            if (bytes.size() <= maxEntry && file.open(QIODevice::WriteOnly)
                && file.write(bytes) == bytes.size() && file.commit())
                disk.stored(request.file, bytes.size());
        }
    }
    for (int token : std::as_const(request.tokens)) emit ready(token, metadata);
}

void PreviewCache::failed() {
    for (const auto &request : std::as_const(requests))
        for (int token : request.tokens) emit ready(token, {});
    active.clear();
    queue.clear();
    requests.clear();
}
