#include "reportdelivery.h"
#include "publisher.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

namespace {
constexpr int maxReports = 32;
constexpr int maxBytes = 256 * 1024;
}

ReportDelivery::ReportDelivery(QObject *parent)
    : QObject(parent), publisher(new Publisher(this)), retry(new QTimer(this)) {
    retry->setSingleShot(true);
    connect(retry, &QTimer::timeout, this, &ReportDelivery::attempt);
    connect(publisher, &Publisher::finished, this, [this](const QString &id, bool confirmed) {
        if (report.id != id || !lock) return;
        if (confirmed) {
            // The matching event is always the last row. A local write
            // failure after a relay OK must never be shown as a failed send.
            rows.replace(rows.size() - 1, QJsonObject{{"event", report.raw}, {"confirmed", true}});
            save();
            complete("sent");
        } else if (attempts < 3) {
            retry->start(attempts == 1 ? 1000 : 3000);
        } else {
            complete("error", tr("No relay confirmed the report. Send again to retry the same report."));
        }
    });
}

void ReportDelivery::routes(const QList<QUrl> &writes, const QList<QUrl> &base) {
    destinations = writes.mid(0, 2);
    for (const auto &url : base) {
        if (!destinations.contains(url)) destinations.append(url);
        if (destinations.size() == 4) break;
    }
}

void ReportDelivery::attempt() {
    ++attempts;
    publisher->start(report, destinations, {});
}

void ReportDelivery::clear() {
    retry->stop();
    lock.reset();
    path.clear();
    rows = {};
    target.clear();
    report = {};
    attempts = 0;
    session = 0;
}

void ReportDelivery::close() {
    publisher->reset();
    destinations.clear();
    clear();
}

void ReportDelivery::complete(const QString &status, const QString &message) {
    emit result(session, target, status, report.id, message);
    clear();
}

bool ReportDelivery::load(const QString &directory, const QString &owner) {
    if (directory.isEmpty()) return false;
    const auto folder = QDir(directory).filePath("reports");
    if (QFileInfo(folder).isSymLink() || !QDir().mkpath(folder) ||
        !QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) return false;
    path = QDir(folder).filePath(owner + ".json");
    lock = std::make_unique<QLockFile>(path + ".lock");
    lock->setStaleLockTime(0);
    if (!lock->tryLock(0)) return false;
    const QFileInfo info(path);
    if (info.isSymLink()) return false;
    if (!info.exists()) return true;
    QFile file(path);
    if (!info.isFile() || info.size() > maxBytes || !file.open(QIODevice::ReadOnly)) return false;
    const auto data = file.read(maxBytes + 1);
    if (file.error() != QFile::NoError || data.size() != info.size()) return false;
    const auto document = QJsonDocument::fromJson(data);
    if (!document.isArray() || document.array().size() > maxReports) return false;
    for (const auto &value : document.array()) {
        const auto row = value.toObject();
        const auto event = Nostr::verifyReport(row["event"].toObject());
        if (event.author != owner || !row["confirmed"].isBool()) return false;
        rows.append(QJsonObject{{"event", event.raw}, {"confirmed", row["confirmed"]}});
    }
    return true;
}

bool ReportDelivery::save() const {
    const auto data = QJsonDocument(rows).toJson(QJsonDocument::Compact);
    if (data.size() > maxBytes || QFileInfo(path).isSymLink()) return false;
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    return file.open(QIODevice::WriteOnly) && file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
        && file.write(data) == data.size() && file.commit();
}

void ReportDelivery::send(quint64 serial, const QString &directory, const QString &owner,
                          const QString &actor, const QString &reason, const QString &content,
                          const QJsonObject &signedEvent) {
    if (lock) {
        emit result(serial, actor, "error", {}, tr("Another report is being sent."));
        return;
    }
    session = serial;
    target = actor;
    if (!Nostr::validReport(owner, target, reason, content))
        return complete("error", tr("Check the account, report category and explanation."));
    if (qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT") || !load(directory, owner))
        return complete("error", tr("Couldn’t open saved reports. Check storage and other Feather windows."));

    const QJsonArray tags{QJsonArray{"p", target, reason}};
    // Re-read under lock after signing too, in case another window sent
    // this draft while the signer was waiting for approval.
    for (int i = rows.size() - 1; i >= 0; --i) {
        const auto row = rows.at(i).toObject();
        const auto raw = row["event"].toObject();
        if (raw["tags"].toArray() != tags || raw["content"] != content) continue;
        report = Nostr::verifyReport(raw);
        if (row["confirmed"].toBool()) return complete("sent");
        rows.removeAt(i);
        break;
    }
    if (report.id.isEmpty()) {
        if (signedEvent.isEmpty()) return complete("sign");
        report = Nostr::verifyReport(signedEvent);
        if (report.author != owner || report.text != content || report.raw["tags"].toArray() != tags) {
            report = {};
            return complete("error", tr("The signer returned a different or invalid report."));
        }
    }
    if (rows.size() >= maxReports) rows.removeFirst();
    rows.append(QJsonObject{{"event", report.raw}, {"confirmed", false}});
    if (!save()) return complete("error", tr("Couldn’t save the signed report. Check available disk space."));
    attempt();
}
