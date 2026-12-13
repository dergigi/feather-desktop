// Adapted from Feather's PostDeliveryWorker (MIT, Gigi).
#include "delivery.h"
#include "publisher.h"
#include "eventrelays.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileSystemWatcher>
#include <QJsonDocument>
#include <QNetworkInformation>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>

namespace {
QString ticketId(const QString &account) {
    return QString::fromLatin1(QCryptographicHash::hash(account.toLatin1(), QCryptographicHash::Sha256).toHex());
}

QString pathFor(const QString &directory, const QString &ticket) {
    return QDir(directory).filePath("outbox/" + ticket + ".wake");
}

bool savePrivate(const QString &path, const QByteArray &bytes) {
    if (QFileInfo(path).isSymLink()) return false;
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
        && file.write(bytes) == bytes.size() && file.commit();
}

// Register only the current signed queue. Do not overwrite another app's
// launcher, or leave a permanent startup entry for an empty outbox.
bool loginEntry(const QString &ticket, const QString &nonce = {}) {
#ifdef Q_OS_LINUX
    const auto root = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    if (root.isEmpty()) return false;
    const auto folder = QDir(root).filePath("autostart");
    const auto path = QDir(folder).filePath("feather-delivery-" + ticket + ".desktop");
    const auto marker = QByteArray("[Desktop Entry]\nType=Application\nX-Feather-Delivery=") + ticket.toLatin1() + "\n";
    const QFileInfo info(path);
    if (info.isSymLink()) return false;
    QByteArray previous;
    if (info.exists()) {
        QFile file(path);
        if (!info.isFile() || !file.open(QIODevice::ReadOnly)) return false;
        previous = file.read(8192);
        if (!previous.startsWith(marker)) return false;
    }
    if (nonce.isEmpty()) return !info.exists() || QFile::remove(path);
    const auto binary = QCoreApplication::applicationFilePath();
    // Desktop Entry Exec expands field codes and uses its own quoting rules.
    if (!QDir::isAbsolutePath(binary) || !QDir().mkpath(folder)) return false;
    for (const auto ch : binary)
        if (!ch.isPrint() || QStringLiteral("\\\"$`%").contains(ch)) return false;
    const auto entry = marker + "Name=Feather delivery\nNoDisplay=true\nTerminal=false\nExec=\""
        + binary.toUtf8() + "\" --deliver " + ticket.toLatin1() + " " + nonce.toLatin1() + "\n";
    return previous == entry || savePrivate(path, entry);
#else
    Q_UNUSED(ticket)
    return nonce.isEmpty();
#endif
}

void cancelWake(const QString &directory, const QString &account) {
    const auto ticket = ticketId(account);
    QFile::remove(pathFor(directory, ticket));
    loginEntry(ticket);
}
}

void Delivery::setRecovery(bool enabled) {
    if (owner.isEmpty() || directory.isEmpty() || !available()) return;
    recovery = enabled;
    nonce.clear();
    if (enabled) updateRecovery();
    else cancelWake(directory, owner);
}

bool Delivery::saveTicket() {
    if (nonce.isEmpty()) nonce = QUuid::createUuid().toString(QUuid::Id128);
    QJsonObject routes;
    for (const auto &event : journal.events()) {
        QJsonArray urls;
        for (const auto &url : destinations(event.kind, context(event.id))) urls.append(url.toString());
        routes.insert(event.id, urls);
    }
    const auto bytes = QJsonDocument(QJsonObject{{"account", owner}, {"nonce", nonce}, {"routes", routes},
        {"resume", recovery}, {"settled", QJsonArray::fromStringList(settled.values())}}).toJson(QJsonDocument::Compact);
    const auto ticket = ticketId(owner);
    if (bytes.size() > 2 * 1024 * 1024 || !savePrivate(pathFor(directory, ticket), bytes)) return false;
    if (recovery && !loginEntry(ticket, nonce)) qWarning("Could not register Feather delivery at login");
    return true;
}

void Delivery::updateRecovery() {
    if (!recovery) return;
    if (protectedIds.isEmpty()) cancelWake(directory, owner);
    else if (!saveTicket()) qWarning("Could not save Feather delivery wake-up");
}

bool Delivery::handOff() {
    if (!available()) return true;
    // The journal can be empty while slower writers are still connecting.
    // These already-confirmed events belong to the live publisher only.
    if (protectedIds.isEmpty()) return running.isEmpty();
    if (!saveTicket()) return false;
    QProcess worker;
    worker.setProgram(QCoreApplication::applicationFilePath());
    worker.setArguments({"--deliver", ticketId(owner), nonce});
    worker.setStandardInputFile(QProcess::nullDevice());
    worker.setStandardOutputFile(QProcess::nullDevice());
    worker.setStandardErrorFile(QProcess::nullDevice());
    if (worker.startDetached()) {
        journal.yieldForeground();
        return true;
    }
    if (!recovery) QFile::remove(pathFor(directory, ticketId(owner)));
    return false;
}

int Delivery::runWorker(const QString &ticket, const QString &nonce) {
    if (!Nostr::isId(ticket) || nonce.size() != 32 || qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) return 1;
    const auto directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const auto path = pathFor(directory, ticket);
    QFile file(path);
    if (QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly) || file.size() > 2 * 1024 * 1024) return 1;
    const auto bytes = file.readAll();
    file.close();
    const auto data = QJsonDocument::fromJson(bytes).object();
    const auto account = data["account"].toString();
    if (!Nostr::isId(account) || ticketId(account) != ticket || data["nonce"] != nonce) return 1;

    Delivery worker(nullptr);
    if (!worker.journal.open(directory, account, true)) return 0;
    // Revalidate after taking the lock. A foreground reader may have
    // replaced the queue, revoked permission, or issued a fresh nonce.
    if (!file.open(QIODevice::ReadOnly) || file.read(bytes.size() + 1) != bytes) return 0;
    file.close();
    const bool resume = data["resume"].toBool();
    const int mode = QSettings("dergigi", "feather-desktop").value("deliveryMode/" + account).toInt();
    if (worker.journal.foregroundWaiting()) return 0;
    if (mode != (resume ? 3 : 2)) {
        cancelWake(directory, account);
        return 0;
    }
    if (!resume && !file.remove()) return 0;
    worker.owner = account;
    worker.refresh();
    EventRelays sources;
    sources.open(directory, account);
    const auto routes = data["routes"].toObject();
    const auto settled = data["settled"].toArray();
    for (const auto &event : worker.records()) {
        if (!routes.contains(event.id)) return 1;
        if (settled.contains(event.id) || !sources.value(event.id).isEmpty()) {
            worker.acknowledge(event.id);
            continue;
        }
        auto &urls = worker.workerRoutes[event.id];
        for (const auto &value : routes[event.id].toArray()) {
            const auto url = RelayPlan::canonical(QUrl(value.toString()));
            if (!url.isEmpty() && urls.size() < Publisher::maxDestinations) urls << url;
        }
        if (urls.isEmpty()) return 1;
    }
    if (worker.protectedIds.isEmpty()) {
        if (resume) cancelWake(directory, account);
        return 0;
    }
    if (worker.journal.foregroundWaiting()) return 0;
    connect(&worker, &Delivery::accepted, &worker, [&](const QString &id, const QUrl &url) {
        if (sources.record(id, url)) sources.flush();
    });
    const auto stopIfDone = [&] {
        if ((worker.protectedIds.isEmpty() && worker.running.isEmpty()) || worker.journal.foregroundWaiting()) QCoreApplication::quit();
    };
    connect(&worker, &Delivery::changed, &worker, stopIfDone);
    QFileSystemWatcher watcher;
    watcher.addPath(QFileInfo(path).absolutePath());
    connect(&watcher, &QFileSystemWatcher::directoryChanged, &worker, stopIfDone);
    QTimer fallback;
    connect(&fallback, &QTimer::timeout, &worker, stopIfDone);
    if (watcher.directories().isEmpty()) fallback.start(500);
    if (QNetworkInformation::loadDefaultBackend()) {
        auto *info = QNetworkInformation::instance();
        const auto network = [&](QNetworkInformation::Reachability state) {
            worker.reachable(state != QNetworkInformation::Reachability::Disconnected);
        };
        connect(info, &QNetworkInformation::reachabilityChanged, &worker, network);
        network(info->reachability());
    }
    // Use the ordinary two-minute background windows and increasing rests.
    worker.foreground(false);
    QTimer::singleShot(0, &worker, stopIfDone);
    const auto result = QCoreApplication::exec();
    if (resume && worker.protectedIds.isEmpty()) cancelWake(directory, account);
    worker.close();
    return result;
}
