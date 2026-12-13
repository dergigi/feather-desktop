#ifdef __linux__
#include <gio/gio.h>
#endif
#include "incomingmedia.h"
#include "nostr.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QMimeDatabase>
#include <QtConcurrentRun>

namespace {
bool publicLink(const QString &uri) {
    const auto ref = Nostr::incoming(uri);
    return !ref.key.isEmpty() || !ref.address.isEmpty();
}

#ifdef Q_OS_LINUX
// Resolve the association again after selection. Never execute a command
// string supplied by the UI or let the default handler route back to us.
template<typename Visit>
void handlers(const QString &mime, Visit visit) {
    const auto type = mime.isEmpty() ? QByteArray("x-scheme-handler/nostr") : mime.toUtf8();
    GList *apps = g_app_info_get_all_for_type(type.constData());
    for (auto *it = apps; it; it = it->next) {
        auto *app = G_APP_INFO(it->data);
        const auto id = QString::fromUtf8(g_app_info_get_id(app));
        const auto binary = QFileInfo(QString::fromUtf8(g_app_info_get_executable(app))).fileName();
        if (id.isEmpty() || id == "feather-desktop.desktop" || binary == "feather-desktop"
            || (!mime.isEmpty() && !g_app_info_should_show(app))
            || (!g_app_info_supports_uris(app) && (mime.isEmpty() || !g_app_info_supports_files(app)))) continue;
        if (visit(app, id)) break;
    }
    g_list_free_full(apps, g_object_unref);
}

QString mediaType(const QString &path) {
    const QFileInfo file(path);
    if (!file.isFile() || file.isSymLink() || !file.isReadable()) return {};
    if (file.suffix() == "ts") return "video/mp2t";
    if (file.suffix() == "ogg") return "video/ogg";
    const auto mime = QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name();
    return mime.startsWith("image/") || mime.startsWith("video/") ? mime : QString{};
}

QVariantList applications(const QString &mime = {}) {
    QVariantList choices;
    handlers(mime, [&](GAppInfo *app, const QString &id) {
        const auto name = QString::fromUtf8(g_app_info_get_display_name(app));
        choices.append(QVariantMap{{"id", id}, {"name", name.isEmpty() ? id : name}});
        return false;
    });
    return choices;
}
#endif
}

void IncomingMedia::dismissFile() {
    ++fileGeneration;
    fileKey.clear();
    filePath.clear();
}

// Only export workers supply paths. The picker sees an image URL or a
// playback token and can select an application for that one export.
void IncomingMedia::offerFile(const QString &key, const QString &path) {
#ifdef Q_OS_LINUX
    dismissFile();
    const auto generation = fileGeneration;
    if (path.isEmpty()) return emit applicationsFound(key, {});
    auto *watcher = new QFutureWatcher<QVariantList>(this);
    connect(watcher, &QFutureWatcher<QVariantList>::finished, this, [this, watcher, generation, key, path] {
        watcher->deleteLater();
        if (generation != fileGeneration) return;
        fileKey = key;
        filePath = path;
        emit applicationsFound(key, watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([path] {
        const auto mime = mediaType(path);
        return mime.isEmpty() ? QVariantList{} : applications(mime);
    }));
#else
    Q_UNUSED(key)
    Q_UNUSED(path)
#endif
}

void IncomingMedia::chooseApp(const QString &uri) {
    if (!publicLink(uri)) return;
#ifdef Q_OS_LINUX
    auto *watcher = new QFutureWatcher<QVariantList>(this);
    connect(watcher, &QFutureWatcher<QVariantList>::finished, this, [this, watcher, uri] {
        watcher->deleteLater();
        emit applicationsFound(uri, watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([] { return applications(); }));
#else
    auto call = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop",
        "/org/freedesktop/portal/desktop", "org.freedesktop.portal.OpenURI", "OpenURI");
    call << QString() << uri << QVariantMap{{"ask", true}};
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 5000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        watcher->deleteLater();
        if (reply.isError()) emit rejected(tr("Could not open the app chooser. Copy the link instead."));
    });
#endif
}

void IncomingMedia::openApp(const QString &uri, const QString &id) {
#ifdef Q_OS_LINUX
    if (id.isEmpty() || qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) return;
    const auto path = uri == fileKey ? filePath : QString{};
    if (path.isEmpty() && !publicLink(uri)) return;
    dismissFile();
    auto *watcher = new QFutureWatcher<bool>(this);
    connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher, path] {
        watcher->deleteLater();
        if (!watcher->result()) emit rejected(path.isEmpty() ? tr("Could not open the selected Nostr app.")
                                                             : tr("Could not open the file in that app."));
    });
    watcher->setFuture(QtConcurrent::run([uri, id, path] {
        const auto mime = path.isEmpty() ? QString{} : mediaType(path);
        if (!path.isEmpty() && mime.isEmpty()) return false;
        bool launched = false;
        handlers(mime, [&](GAppInfo *app, const QString &candidate) {
            if (candidate != id) return false;
            if (!path.isEmpty()) {
                auto *file = g_file_new_for_path(QFile::encodeName(path).constData());
                GList files{file, nullptr, nullptr};
                launched = g_app_info_launch(app, &files, nullptr, nullptr);
                g_object_unref(file);
            } else {
                auto encoded = uri.toUtf8();
                GList links{encoded.data(), nullptr, nullptr};
                launched = g_app_info_launch_uris(app, &links, nullptr, nullptr);
            }
            return true;
        });
        return launched;
    }));
#else
    Q_UNUSED(uri)
    Q_UNUSED(id)
#endif
}
