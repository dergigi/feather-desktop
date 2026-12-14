#include "incomingmedia.h"
#include "nostr.h"
#ifdef Q_OS_LINUX
#include <QDBusConnection>
#include <QDBusMessage>
#elif defined(Q_OS_MACOS)
#include <QFileOpenEvent>
#endif
#include <QDir>
#include <QDropEvent>
#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QImage>
#include <algorithm>
#include <QFileInfo>

#ifdef Q_OS_LINUX
namespace {
const auto service = QStringLiteral("org.dergigi.Feather.Desktop");
const auto path = QStringLiteral("/Media");
}
#endif

// Qt Quick's DropArea omits keyboard modifiers. Read them on the receiving
// window before it dispatches the same drag to the reader or composer.
bool IncomingMedia::eventFilter(QObject *, QEvent *event) {
#ifdef Q_OS_MACOS
    if (event->type() == QEvent::FileOpen) {
        const auto url = static_cast<QFileOpenEvent *>(event)->url();
        if (url.scheme() == "nostr") OpenLink(url.toString(QUrl::FullyEncoded));
        else if (url.isLocalFile() && url.host().isEmpty()) OpenMedia({url.toLocalFile()});
        else return false;
        return true;
    }
#endif
    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove || event->type() == QEvent::Drop)
        shift = static_cast<QDropEvent *>(event)->modifiers().testFlag(Qt::ShiftModifier);
    return false;
}

bool IncomingMedia::forward(const QStringList &files, const QString &link) {
    // An isolated screenshot must never activate the live account.
    if (qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) return false;
#ifdef Q_OS_LINUX
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.registerObject(path, this, QDBusConnection::ExportScriptableSlots))
        return false;
    if (bus.registerService(service)) {
        // A closing window may still be delivering signed posts. Let the
        // next launch receive files and links as soon as the UI goes away.
        connect(qApp, &QCoreApplication::aboutToQuit, this, [bus]() mutable {
            bus.unregisterObject(path);
            bus.unregisterService(service);
        });
        return false;
    }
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
#else
    Q_UNUSED(files)
    Q_UNUSED(link)
#ifdef Q_OS_MACOS
    // Finder and Launch Services send these to the app, not the window.
    qApp->installEventFilter(this);
#endif
    return false;
#endif
}

// The reader accepts public pointers. In a text editor, ordinary paste
// must still insert the link at the cursor instead of navigating away.
bool IncomingMedia::pasteShared() {
    if (pasteFiles(true)) return true;
    const auto *data = QGuiApplication::clipboard()->mimeData();
    if (!data) return false;
    const auto urls = data->urls();
    const auto raw = urls.size() == 1 ? urls.first().toString(QUrl::FullyEncoded)
                                      : data->text().trimmed();
    if (!raw.startsWith("nostr:", Qt::CaseInsensitive)) return false;
    OpenLink(raw);
    return true;
}

QString IncomingMedia::imageMime(const QStringList &formats) {
    // Apps can offer both an animation and a still PNG of its first frame.
    for (const auto *mime : {"image/apng", "image/gif", "image/webp", "image/png", "image/avif", "image/heic", "image/heif", "image/jpeg"})
        if (formats.contains(mime)) return mime;
    return {};
}

bool IncomingMedia::pasteFiles(bool allowUpload) {
    const auto *data = QGuiApplication::clipboard()->mimeData();
    if (!data) return false;
    // A clipboard URL is a reference supplied by another application.
    // Only actual image pixels can take the screenshot upload path.
    if (!data->hasUrls() && !data->hasText()) {
        // Snapshot the offer before a focus change opens the composer.
        QVariantMap image;
        const auto mime = imageMime(data->formats());
        if (!mime.isEmpty()) {
            image = {{"format", mime}, {"bytes", data->data(mime)}};
        } else if (data->hasImage()) {
            image.insert("pixels", QGuiApplication::clipboard()->image());
        } else return false;
        emit imagePasted(image, allowUpload);
        return true;
    }
    if (!data->hasUrls()) return false;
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
            if (waiting.size() > IncomingMedia::queueLimit) break;
            waiting.append(file);
        }
        return;
    }
    QList<QUrl> urls;
    for (const auto &file : paths) {
        urls.append(QUrl::fromLocalFile(file));
        if (urls.size() > IncomingMedia::queueLimit) break;
    }
    receive(urls);
}

void IncomingMedia::receive(const QList<QUrl> &urls) {
    if (urls.size() == 1 && urls.first().scheme() == "nostr")
        return OpenLink(urls.first().toString(QUrl::FullyEncoded));
    const auto local = localFiles(urls);
    if (!local.isEmpty()) emit received(local);
}

QList<QUrl> IncomingMedia::localFiles(const QList<QUrl> &urls) {
    if (urls.size() > IncomingMedia::queueLimit) {
        emit rejected(tr("Queue at most %1 files.").arg(queueLimit));
        return {};
    }
    QList<QUrl> local;
    for (const auto &url : urls) {
        const auto file = url.toLocalFile();
        const QFileInfo info(file);
        if (!url.isLocalFile() || !url.host().isEmpty() || url.hasQuery() || url.hasFragment()
            || !QDir::isAbsolutePath(file) || file.size() > 4096 || file.contains(QChar::Null)
            || info.isSymLink() || !info.isFile()
            || !info.isReadable() || !info.size() || info.size() > 250 * 1024 * 1024) {
            emit rejected(tr("Choose local pictures or videos up to 250 MB each."));
            return {};
        }
        if (!local.contains(url)) local.append(url);
    }
    return local;
}
