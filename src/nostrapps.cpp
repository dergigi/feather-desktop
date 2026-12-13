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
void handlers(Visit visit) {
    GList *apps = g_app_info_get_all_for_type("x-scheme-handler/nostr");
    for (auto *it = apps; it; it = it->next) {
        auto *app = G_APP_INFO(it->data);
        const auto id = QString::fromUtf8(g_app_info_get_id(app));
        const auto binary = QFileInfo(QString::fromUtf8(g_app_info_get_executable(app))).fileName();
        if (id.isEmpty() || id == "feather-desktop.desktop" || binary == "feather-desktop"
            || !g_app_info_supports_uris(app)) continue;
        if (visit(app, id)) break;
    }
    g_list_free_full(apps, g_object_unref);
}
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
    watcher->setFuture(QtConcurrent::run([] {
        QVariantList choices;
        handlers([&](GAppInfo *app, const QString &id) {
            const auto name = QString::fromUtf8(g_app_info_get_display_name(app));
            choices.append(QVariantMap{{"id", id}, {"name", name.isEmpty() ? id : name}});
            return false;
        });
        return choices;
    }));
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
    if (id.isEmpty() || !publicLink(uri) || qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) return;
    auto *watcher = new QFutureWatcher<bool>(this);
    connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher] {
        watcher->deleteLater();
        if (!watcher->result()) emit rejected(tr("Could not open the selected Nostr app."));
    });
    watcher->setFuture(QtConcurrent::run([uri, id] {
        bool launched = false;
        handlers([&](GAppInfo *app, const QString &candidate) {
            if (candidate != id) return false;
            auto encoded = uri.toUtf8();
            GList links{encoded.data(), nullptr, nullptr};
            launched = g_app_info_launch_uris(app, &links, nullptr, nullptr);
            return true;
        });
        return launched;
    }));
#else
    Q_UNUSED(uri)
    Q_UNUSED(id)
#endif
}
