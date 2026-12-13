#include "incomingmedia.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFileInfo>
#include <QSet>

namespace {
const auto service = QStringLiteral("org.dergigi.Feather.Desktop");
const auto path = QStringLiteral("/Media");
}

bool IncomingMedia::forward(const QStringList &files) {
    // An isolated screenshot must never send files to the live account.
    if (qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) return false;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.registerObject(path, this, QDBusConnection::ExportScriptableSlots))
        return false;
    if (bus.registerService(service)) return false;
    bus.unregisterObject(path);
    if (files.isEmpty()) return false;
    auto message = QDBusMessage::createMethodCall(service, path, "org.dergigi.Feather.Media", "OpenMedia");
    message << files;
    const auto reply = bus.call(message, QDBus::Block, 5000);
    // Don't replay an ambiguous handoff in another window.
    if (reply.type() != QDBusMessage::ReplyMessage) {
        qWarning("Feather could not confirm the media handoff. Check the open window.");
    }
    return true;
}

void IncomingMedia::OpenMedia(const QStringList &paths) {
    QList<QUrl> urls;
    for (const auto &file : paths) {
        urls.append(QUrl::fromLocalFile(file));
        if (urls.size() > 32) break;
    }
    receive(urls);
}

void IncomingMedia::receive(const QList<QUrl> &urls) {
    if (urls.size() > 32) return emit rejected(tr("Attach at most 32 files."));
    static const QSet<QString> formats = {
        "jpeg", "jpg", "png", "gif", "webp", "heic", "heif", "avif",
        "mp4", "m4v", "mov", "webm", "mkv"
    };
    QList<QUrl> local;
    for (const auto &url : urls) {
        const auto file = url.toLocalFile();
        const QFileInfo info(file);
        if (!url.isLocalFile() || !url.host().isEmpty() || url.hasQuery() || url.hasFragment()
            || !QDir::isAbsolutePath(file) || file.size() > 4096 || file.contains(QChar::Null)
            || !formats.contains(info.suffix().toLower()) || info.isSymLink() || !info.isFile()
            || !info.isReadable() || !info.size() || info.size() > 250 * 1024 * 1024)
            return emit rejected(tr("Choose local pictures or videos up to 250 MB each."));
        if (!local.contains(url)) local.append(url);
    }
    if (!local.isEmpty()) emit received(local);
}
