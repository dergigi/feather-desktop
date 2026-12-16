#include "mediastorage.h"

#include "media.h"
#include "nostr.h"
#include "streamcache.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QQmlEngine>
#include <QSettings>
#include <QUrl>
#include <algorithm>

namespace {
constexpr qint64 MiB = 1024 * 1024;
constexpr int maxFiles = 5 * 1024;
bool supported(int n) { return n == 128 || n == 256 || n == 512 || n == 1024 || n == 2048 || n == 5120 || n == 10240; }
}

MediaDisk::MediaDisk(QObject *owner, QString directory, int defaultMiB)
    : QObject(owner), root(QDir::cleanPath(directory)), limit(defaultMiB * MiB) {}

QString MediaDisk::path(const QString &account, const QUrl &url) const {
    return path(account, QString::fromLatin1(url.toEncoded()));
}

QString MediaDisk::path(const QString &account, const QString &raw) const {
    if (!Nostr::isId(account) || !QDir::isAbsolutePath(root) || QFileInfo(root).isSymLink()) return {};
    const auto folder = root + "/" + account;
    if (QFileInfo(folder).isSymLink()) return {};
    const auto hash = QCryptographicHash::hash(raw.toUtf8(), QCryptographicHash::Sha256).toHex();
    return folder + "/" + QString::fromLatin1(hash);
}

bool MediaDisk::prepare(const QString &file) const {
    if (file.isEmpty()) return false;
    const auto folder = QFileInfo(file).absolutePath();
    return !QFileInfo(root).isSymLink() && !QFileInfo(folder).isSymLink()
        && !QFileInfo(file).isSymLink() && QDir().mkpath(folder);
}

void MediaDisk::touch(QFile &file) {
    const auto now = QDateTime::currentDateTimeUtc();
    file.setFileTime(now, QFileDevice::FileModificationTime);
    auto entry = files.find(file.fileName());
    if (entry != files.end()) entry->modified = now.toMSecsSinceEpoch();
}

void MediaDisk::stored(const QString &file, qint64 bytes) {
    used += bytes - files.value(file).bytes;
    files.insert(file, {bytes, QDateTime::currentMSecsSinceEpoch()});
    const bool ok = trim();
    emit measured(used, ok, 0);
}

bool MediaDisk::remove(const QString &file) {
    if (!files.contains(file)) return true;
    const QFileInfo info(file);
    if (QFileInfo(root).isSymLink() || QFileInfo(info.absolutePath()).isSymLink() || info.isSymLink())
        return false;
    if (info.exists() && !QFile::remove(file)) return false;
    used -= files.take(file).bytes;
    return true;
}

bool MediaDisk::trim() {
    // A clip still open by a decoder may temporarily exceed the new limit.
    // Retry on release even if no further media is downloaded.
    if (used <= limit && files.size() <= maxFiles) return true;
    auto paths = files.keys();
    std::sort(paths.begin(), paths.end(), [this](const QString &a, const QString &b) {
        return files.value(a).modified < files.value(b).modified;
    });
    bool ok = true;
    for (const auto &file : paths) {
        if (used <= limit && files.size() <= maxFiles) break;
        if (!held.contains(file) && !remove(file)) ok = false;
    }
    return ok;
}

void MediaDisk::release(const QString &file) {
    held.remove(file);
    const bool removed = !discard.remove(file) || remove(file);
    const bool ok = trim();
    emit measured(used, ok && removed, 0);
}

void MediaDisk::configure(qint64 bytes, bool clear, int serial) {
    limit = bytes;
    if (clear) {
        ++epoch;
        emit cleared();
        discard.unite(held);
    }
    // Never recurse into arbitrary folders or unlink exports, symlinks,
    // unrelated files, or a QSaveFile that is still being written.
    files.clear();
    used = 0;
    const QFileInfo base(root);
    bool ok = base.isAbsolute() && !base.isSymLink() && (!base.exists() || (base.isDir() && base.isReadable()));
    if (ok) {
        const auto accounts = QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Unsorted);
        for (const auto &account : accounts) {
            if (!Nostr::isId(account.fileName())) continue;
            if (!account.isReadable()) { ok = false; continue; }
            const auto entries = QDir(account.filePath()).entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Unsorted);
            for (const auto &entry : entries) {
                if (!Nostr::isId(entry.fileName())) continue;
                files.insert(entry.filePath(), {entry.size(), entry.lastModified().toMSecsSinceEpoch()});
                used += entry.size();
                if (clear && !held.contains(entry.filePath()) && !remove(entry.filePath())) ok = false;
            }
        }
        if (!clear && !trim()) ok = false;
    }
    emit measured(used, ok, serial);
}

MediaStorage::MediaStorage(QQmlEngine &engine, StreamCache &streams)
    : images(nullptr), clips(streams.disk()) {
    if (auto *provider = qobject_cast<MediaProvider *>(engine.imageProvider("media")))
        images = provider->disk();
    const QSettings settings("dergigi", "feather-desktop");
    // Carry the old maximum forward. A newly selected 2 GiB stays at 2 GiB.
    const int old = settings.value("media/budgetMiB", budget).toInt();
    const int value = settings.value("media/desktopBudgetMiB", old == 2048 ? 10240 : old).toInt();
    if (supported(value)) budget = value;
    streams.setExportBudget(budget);
    connect(this, &MediaStorage::budgetChanged, &streams, [this, &streams] { streams.setExportBudget(budget); });
    for (auto *cache : {images, clips}) {
        if (!cache) continue;
        connect(cache, &MediaDisk::measured, this, [this, cache](qint64 bytes, bool ok, int request) {
            if (request && request != serial) return;
            (cache == images ? imagesUsed : streamsUsed) = bytes;
            if (request) --pending;
            if (!ok) failure = tr("Could not update the media cache.");
            emit changed();
        });
    }
    refresh();
}

void MediaStorage::setBudgetMiB(int value) {
    if (!supported(value) || value == budget) return;
    QSettings settings("dergigi", "feather-desktop");
    settings.setValue("media/desktopBudgetMiB", value);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        failure = tr("Could not save the media cache limit.");
        emit changed();
        return;
    }
    budget = value;
    emit budgetChanged();
    apply(false);
}

void MediaStorage::refresh() { if (!busy()) apply(false); }
void MediaStorage::clear() { apply(true); }

void MediaStorage::apply(bool clear) {
    const int request = ++serial;
    pending = images ? 2 : 1;
    failure = images ? QString() : tr("Image cache unavailable.");
    for (auto *cache : {images, clips}) {
        if (!cache) continue;
        const auto bytes = budget * MiB * (cache == images ? 1 : 3) / 4;
        QMetaObject::invokeMethod(cache, [cache, bytes, clear, request] {
            cache->configure(bytes, clear, request);
        });
    }
    emit changed();
}
