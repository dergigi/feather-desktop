// File picker adapted from Omacut (MIT, copyright David Heinemeier Hansson).
#include "attachmentpicker.h"
#include "nostr.h"
#include <QJsonDocument>
#include <QSaveFile>
#include <QUrl>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QStandardPaths>

namespace {
struct PortalFilterRule {
    uint type;
    QString pattern;
};

using PortalFilterRules = QList<PortalFilterRule>;

struct PortalFileFilter {
    QString name;
    PortalFilterRules rules;
};

using PortalFileFilters = QList<PortalFileFilter>;

QDBusArgument &operator<<(QDBusArgument &argument, const PortalFilterRule &rule) {
    argument.beginStructure();
    argument << rule.type << rule.pattern;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PortalFilterRule &rule) {
    argument.beginStructure();
    argument >> rule.type >> rule.pattern;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const PortalFileFilter &filter) {
    argument.beginStructure();
    argument << filter.name << filter.rules;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PortalFileFilter &filter) {
    argument.beginStructure();
    argument >> filter.name >> filter.rules;
    argument.endStructure();
    return argument;
}


QString draftPath(const QString &account, const QString &target) {
    if (!Nostr::isId(account) || (target != "compose" && target != "picture" && !Nostr::isId(target)))
        return {};
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
        + "/drafts/" + account + "/" + target + ".json";
}
}

AttachmentPicker::AttachmentPicker(QObject *parent) : FilePicker(parent), storage(new QObject) {
    qDBusRegisterMetaType<PortalFilterRule>();
    qDBusRegisterMetaType<PortalFilterRules>();
    qDBusRegisterMetaType<PortalFileFilter>();
    qDBusRegisterMetaType<PortalFileFilters>();
    storage->moveToThread(&thread);
    connect(&thread, &QThread::finished, storage, &QObject::deleteLater);
    thread.start();
}

AttachmentPicker::~AttachmentPicker() {
    cancel();
    // Drain queued draft writes before releasing the storage thread.
    QMetaObject::invokeMethod(storage, [] {}, Qt::BlockingQueuedConnection);
    thread.quit();
    thread.wait();
}

void AttachmentPicker::cancel() {
    ++m_pendingGeneration;
    closePendingRequest();
    clearPending();
}

void AttachmentPicker::open(bool imagesOnly) {
    cancel();
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        emit failed(tr("File picker unavailable. Drop files here instead."));
        return;
    }
    const QString title = imagesOnly ? tr("Add pictures") : tr("Add pictures or videos");
    PortalFilterRules rules{{1, "image/*"}};
    if (!imagesOnly) rules.append({1, "video/*"});
    const QString token = QStringLiteral("feather_%1").arg(QRandomGenerator::global()->generate());
    QVariantMap options{{"handle_token", token}, {"multiple", true}, {"modal", true},
                        {"filters", QVariant::fromValue(PortalFileFilters{{title, rules}})}};
    // Listen before the portal can answer, including portals that answer immediately.
    QString sender = bus.baseService().mid(1);
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    const QString predictedPath =
        QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);

    if (!connectToRequestPath(predictedPath)) {
        clearPending();
        emit failed(tr("Could not listen for the portal file picker response."));
        return;
    }

    const int generation = ++m_pendingGeneration;
    auto call = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop",
        "/org/freedesktop/portal/desktop", "org.freedesktop.portal.FileChooser", "OpenFile");
    call << QString() << title << options;
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call, 15000), this);
    m_pendingWatcher = watcher;

    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, generation]() {
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        watcher->deleteLater();
        if (m_pendingWatcher == watcher)
            m_pendingWatcher = nullptr;

        // Superseded by a newer request, or a response may already have
        // been handled while the reply was in flight.
        if (generation != m_pendingGeneration || m_pendingPath.isEmpty())
            return;

        if (reply.isError()) {
            clearPending();
            emit failed(tr("The portal file picker failed: %1")
                            .arg(reply.error().message()));
            return;
        }

        // Old portal versions can hand back a different request path than the
        // handle_token predicts; move our subscription over if so.
        const QString actualPath = reply.value().path();
        if (actualPath != m_pendingPath) {
            QDBusConnection::sessionBus().disconnect(
                QStringLiteral("org.freedesktop.portal.Desktop"), m_pendingPath,
                QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
                this, SLOT(handleResponse(uint,QVariantMap)));
            if (!connectToRequestPath(actualPath)) {
                clearPending();
                emit failed(tr("Could not listen for the portal file picker response."));
            }
        }
    });
}

bool AttachmentPicker::connectToRequestPath(const QString &path) {
    m_pendingPath = path;
    return QDBusConnection::sessionBus().connect(
        QStringLiteral("org.freedesktop.portal.Desktop"), m_pendingPath,
        QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
        this, SLOT(handleResponse(uint,QVariantMap)));
}

void AttachmentPicker::closePendingRequest() {
    if (m_pendingPath.isEmpty())
        return;
    // Send directly rather than through QDBusInterface, whose constructor
    // blocks on synchronous Introspect and could stall shutdown if the portal hung.
    QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"), m_pendingPath,
        QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Close")));
}

void AttachmentPicker::clearPending() {
    // A caller that never gets its reply must not outlive the request it
    // belonged to (repeated stuck requests would otherwise pile them up).
    if (m_pendingWatcher) {
        m_pendingWatcher->deleteLater();
        m_pendingWatcher = nullptr;
    }
    if (!m_pendingPath.isEmpty()) {
        QDBusConnection::sessionBus().disconnect(
            QStringLiteral("org.freedesktop.portal.Desktop"), m_pendingPath,
            QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
            this, SLOT(handleResponse(uint,QVariantMap)));
    }

    m_pendingPath.clear();
}

QVariantList AttachmentPicker::files(const QList<QUrl> &urls) const {
    QVariantList result;
    for (const auto &url : urls) {
        if (!url.isLocalFile() || !url.host().isEmpty() || url.hasQuery() || url.hasFragment()) continue;
        const QString path = url.toLocalFile();
        if (!QDir::isAbsolutePath(path) || path.size() > 4096) continue;
        const QFileInfo info(path);
        const bool video = QStringList{"mov", "mp4", "webm", "m4v", "mkv"}.contains(info.suffix().toLower());
        result.append(QVariantMap{{"source", url.toString(QUrl::FullyEncoded)}, {"name", info.fileName()},
                                  {"video", video}});
        if (result.size() >= 33) break;
    }
    return result;
}

void AttachmentPicker::handleResponse(uint response, const QVariantMap &results) {
    clearPending();
    if (response != 0) return;
    QList<QUrl> urls;
    for (const auto &uri : results.value("uris").toStringList()) urls.append(QUrl(uri));
    const auto list = files(urls);
    if (list.isEmpty()) emit failed(tr("Choose local pictures or videos."));
    else emit selected(list);
}

void AttachmentPicker::load(const QString &account, const QString &target) {
    QMetaObject::invokeMethod(storage, [this, account, target] {
        QVariantMap draft;
        QFile file(draftPath(account, target));
        if (!file.fileName().isEmpty() && file.exists()) {
            if (file.open(QIODevice::ReadOnly) && file.size() <= 512 * 1024) {
                const auto document = QJsonDocument::fromJson(file.readAll());
                if (document.isObject()) draft = document.toVariant().toMap();
                else emit storageError(tr("Could not read the saved draft."));
            } else emit storageError(tr("Could not read the saved draft."));
        }
        emit restored(account, target, draft);
    });
}

void AttachmentPicker::save(const QString &account, const QString &target, const QVariantMap &draft) {
    QMetaObject::invokeMethod(storage, [this, account, target, draft] {
        const auto path = draftPath(account, target);
        if (path.isEmpty()) return;
        if (draft.isEmpty()) {
            if (QFile::exists(path) && !QFile::remove(path)) emit storageError(tr("Could not clear the saved draft."));
            return;
        }
        const auto bytes = QJsonDocument::fromVariant(draft).toJson(QJsonDocument::Compact);
        QDir folder(QFileInfo(path).absolutePath());
        QSaveFile file(path);
        file.setDirectWriteFallback(false);
        if (bytes.size() > 512 * 1024 || !folder.mkpath(".") || !file.open(QIODevice::WriteOnly)
            || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
            || file.write(bytes) != bytes.size() || !file.commit()) {
            emit storageError(tr("Could not save your draft."));
            return;
        }
        int count = 0;
        for (const auto &entry : folder.entryInfoList({"*.json"}, QDir::Files | QDir::NoSymLinks, QDir::Time)) {
            if (Nostr::isId(entry.completeBaseName()) && ++count > 16)
                QFile::remove(entry.absoluteFilePath());
        }
    });
}
