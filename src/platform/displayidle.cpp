#include "displayidle.h"

#include <QWindow>

#ifdef Q_OS_LINUX
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QPointer>

#ifdef FEATHER_IDLE_WAYLAND
#include <qpa/qplatformwindow_p.h>
#include "idle-inhibit-client.h"
#endif

namespace {
void releaseCookie(const QString &owner, uint cookie) {
    auto message = QDBusMessage::createMethodCall(owner, "/org/freedesktop/ScreenSaver",
                                                 "org.freedesktop.ScreenSaver", "UnInhibit");
    message << cookie;
    QDBusConnection::sessionBus().send(message);
}
}

struct DisplayIdle::State final : QObject {
    QPointer<QWindow> window;
    QMetaObject::Connection closed;
    QString owner;
    uint cookie = 0;
    quint64 generation = 0;

    ~State() override {
        stop();
#ifdef FEATHER_IDLE_WAYLAND
        if (sync) wl_callback_destroy(sync);
        if (manager) zwp_idle_inhibit_manager_v1_destroy(manager);
        if (registry) wl_registry_destroy(registry);
#endif
    }

    void stop() {
        ++generation;
        disconnect(closed);
        window.clear();
#ifdef FEATHER_IDLE_WAYLAND
        if (inhibitor) zwp_idle_inhibitor_v1_destroy(inhibitor);
        inhibitor = nullptr;
#endif
        if (!owner.isEmpty()) releaseCookie(owner, cookie);
        owner.clear();
    }

    void start(QWindow *target) {
        window = target;
        closed = connect(target, &QObject::destroyed, this, &State::stop);
#ifdef FEATHER_IDLE_WAYLAND
        // QWaylandWindow is a private Qt interface. After a Qt upgrade,
        // fall back to the session bus until Feather is rebuilt.
        if (!registry && QByteArrayView(qVersion()) == QT_VERSION_STR) {
            if (auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>()) {
                // Discover once per display. Let Qt dispatch the registry
                // events without a blocking roundtrip on the first frame.
                auto *display = app->display();
                registry = wl_display_get_registry(display);
                static const wl_registry_listener globals{global, removed};
                wl_registry_add_listener(registry, &globals, this);
                sync = wl_display_sync(display);
                static const wl_callback_listener ready{done};
                wl_callback_add_listener(sync, &ready, this);
            }
        }
        if (sync) return;
#endif
        acquire();
    }

    void acquire() {
        if (!window) return;
#ifdef FEATHER_IDLE_WAYLAND
        if (manager) {
            auto *native = window->nativeInterface<QNativeInterface::Private::QWaylandWindow>();
            if (native && native->surface()) {
                inhibitor = zwp_idle_inhibit_manager_v1_create_inhibitor(manager, native->surface());
                return;
            }
        }
#endif
        auto call = QDBusMessage::createMethodCall("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
                                                  "org.freedesktop.ScreenSaver", "Inhibit");
        call << QStringLiteral("Feather") << QStringLiteral("Fullscreen video");
        auto *pending = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), qGuiApp);
        // A pause or even a new playback session can precede the reply.
        // Return stale cookies to the process that granted them.
        connect(pending, &QDBusPendingCallWatcher::finished, qGuiApp,
                [weak = QPointer<State>(this), serial = generation](auto *result) {
            result->deleteLater();
            const QDBusPendingReply<uint> reply = *result;
            if (reply.isError()) return;
            const auto service = result->reply().service();
            if (!weak || weak->generation != serial) return releaseCookie(service, reply.value());
            weak->owner = service;
            weak->cookie = reply.value();
        });
    }

#ifdef FEATHER_IDLE_WAYLAND
    wl_registry *registry = nullptr;
    wl_callback *sync = nullptr;
    zwp_idle_inhibit_manager_v1 *manager = nullptr;
    zwp_idle_inhibitor_v1 *inhibitor = nullptr;
    uint32_t managerId = 0;

    static void global(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t) {
        auto *self = static_cast<State *>(data);
        if (self->manager || QByteArrayView(interface) != zwp_idle_inhibit_manager_v1_interface.name) return;
        self->managerId = name;
        self->manager = static_cast<zwp_idle_inhibit_manager_v1 *>(
            wl_registry_bind(registry, name, &zwp_idle_inhibit_manager_v1_interface, 1));
    }
    static void removed(void *data, wl_registry *, uint32_t name) {
        auto *self = static_cast<State *>(data);
        if (!self->manager || self->managerId != name) return;
        zwp_idle_inhibit_manager_v1_destroy(self->manager);
        self->manager = nullptr;
        if (self->inhibitor) {
            zwp_idle_inhibitor_v1_destroy(self->inhibitor);
            self->inhibitor = nullptr;
            self->acquire();
        }
    }
    static void done(void *data, wl_callback *, uint32_t) {
        auto *self = static_cast<State *>(data);
        wl_callback_destroy(self->sync);
        self->sync = nullptr;
        self->acquire();
    }
#endif
};

DisplayIdle::DisplayIdle() : state(std::make_unique<State>()) {}
DisplayIdle::~DisplayIdle() = default;

void DisplayIdle::setPlaying(QWindow *window, bool playing) {
    if (playing && window && state->window == window) return;
    state->stop();
    if (playing && window) state->start(window);
}

#else
#ifdef Q_OS_WIN
#include <windows.h>
#endif

struct DisplayIdle::State {
#ifdef Q_OS_WIN
    EXECUTION_STATE previous = 0;
    ~State() { if (previous) SetThreadExecutionState(previous); }
#endif
};

DisplayIdle::DisplayIdle() = default;
DisplayIdle::~DisplayIdle() = default;
void DisplayIdle::setPlaying(QWindow *window, bool playing) {
#ifdef Q_OS_WIN
    if (!playing || !window) {
        state.reset();
    } else if (!state) {
        state = std::make_unique<State>();
        state->previous = SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED);
    }
#else
    Q_UNUSED(window)
    Q_UNUSED(playing)
#endif
}
#endif
