#include "incomingmedia.h"
#include "nostr.h"
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <algorithm>
#include <QFileInfo>
#include <QSet>

namespace {
const auto service = QStringLiteral("org.dergigi.Feather.Desktop");
const auto path = QStringLiteral("/Media");
}

bool IncomingMedia::forward(const QStringList &files, const QString &link) {
    // An isolated screenshot must never activate the live account.
    if (qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) return false;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.registerObject(path, this, QDBusConnection::ExportScriptableSlots))
        return false;
    if (bus.registerService(service)) return false;
    bus.unregisterObject(path);
    if (files.isEmpty() && link.isEmpty()) return false;
    auto message = QDBusMessage::createMethodCall(service, path, "org.dergigi.Feather.Media",
                                                   link.isEmpty() ? "OpenMedia" : "OpenLink");
    if (link.isEmpty()) message << files;
    else message << link;
    const auto reply = bus.call(message, QDBus::Block, 5000);
    // Don't replay an ambiguous handoff in another window.
    if (reply.type() != QDBusMessage::ReplyMessage) {
        qWarning("Feather could not confirm the handoff. Check the open window.");
    }
    return true;
}

// A normal scheme launch can route straight back to Feather. Ask the
// desktop for an application chooser when leaving a profile explicitly.
void IncomingMedia::chooseProfileApp(const QString &key) {
    if (!Nostr::isId(key)) return;
    auto call = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop",
        "/org/freedesktop/portal/desktop", "org.freedesktop.portal.OpenURI", "OpenURI");
    call << QString() << "nostr:" + Nostr::encode(key, true) << QVariantMap{{"ask", true}};
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 5000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        watcher->deleteLater();
        if (reply.isError()) emit rejected(tr("Could not open the app chooser. Copy the profile link instead."));
    });
}

// The reader accepts public pointers. In a text editor, ordinary paste
// must still insert the link at the cursor instead of navigating away.
bool IncomingMedia::pasteShared() {
    if (pasteFiles()) return true;
    const auto *data = QGuiApplication::clipboard()->mimeData();
    if (!data) return false;
    const auto urls = data->urls();
    const auto raw = urls.size() == 1 ? urls.first().toString(QUrl::FullyEncoded)
                                      : data->text().trimmed();
    if (!raw.startsWith("nostr:", Qt::CaseInsensitive)) return false;
    OpenLink(raw);
    return true;
}

bool IncomingMedia::pasteFiles() {
    const auto *data = QGuiApplication::clipboard()->mimeData();
    if (!data || !data->hasUrls()) return false;
    const auto urls = data->urls();
    if (std::none_of(urls.cbegin(), urls.cend(), [](const auto &url) { return url.isLocalFile(); }))
        return false;
    receive(urls);
    return true;
}

void IncomingMedia::start(const QStringList &files, const QString &link) {
    // Desktop activation may reach the bus while Qt is still loading QML.
    ready = true;
    if (!files.isEmpty() || !waiting.isEmpty()) OpenMedia(files + waiting);
    waiting.clear();
    // Match Android's latest intent when activations overlap during startup.
    const auto pending = waitingLink.isEmpty() ? link : waitingLink;
    waitingLink.clear();
    if (!pending.isEmpty()) OpenLink(pending);
}

void IncomingMedia::OpenLink(const QString &raw) {
    if (raw.size() > 8192 || !raw.startsWith("nostr:", Qt::CaseInsensitive)) {
        if (ready) emit rejected(tr("Invalid or unsupported Nostr link."));
        return;
    }
    if (!ready) waitingLink = raw;
    else emit linkReceived(raw);
}

void IncomingMedia::OpenMedia(const QStringList &paths) {
    if (!ready) {
        for (const auto &file : paths) {
            if (waiting.size() > 32) break;
            waiting.append(file);
        }
        return;
    }
    QList<QUrl> urls;
    for (const auto &file : paths) {
        urls.append(QUrl::fromLocalFile(file));
        if (urls.size() > 32) break;
    }
    receive(urls);
}

void IncomingMedia::receive(const QList<QUrl> &urls) {
    if (urls.size() == 1 && urls.first().scheme() == "nostr")
        return OpenLink(urls.first().toString(QUrl::FullyEncoded));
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
