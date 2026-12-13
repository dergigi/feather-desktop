#include "zapverifier.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QJsonDocument>

ZapVerifier::ZapVerifier(QObject *parent) : QObject(parent), process(new QProcess(this)) {
    process->setStandardErrorFile(QProcess::nullDevice());
    connect(process, &QProcess::readyReadStandardOutput, this, [this] {
        while (process->canReadLine()) {
            const auto response = QJsonDocument::fromJson(process->readLine()).object();
            const auto id = response["id"].toString();
            if (!pending.remove(id)) continue;
            const auto hash = response["hash"].toString();
            const auto msats = response["msats"].toString().toULongLong();
            if (Nostr::isId(hash) && msats && msats <= 2100000000000000000ULL)
                confirmed.insert(id, new Result{hash, msats});
            else
                unavailable.insert(id, new qint64(QDateTime::currentSecsSinceEpoch() + 60));
            emit changed();
        }
    });
    const auto stopped = [this] {
        if (!pending.isEmpty()) retryAfter = QDateTime::currentSecsSinceEpoch() + 60;
        pending.clear();
    };
    connect(process, &QProcess::finished, this, stopped);
    connect(process, &QProcess::errorOccurred, this, stopped);
}

ZapVerifier::Result ZapVerifier::amount(const Nostr::Event &receipt, const Nostr::Event &target,
                                       const QJsonObject &profile, bool nearby) {
    if (auto *result = confirmed.object(receipt.id)) return *result;
    if (!nearby || pending.size() >= 2 || pending.contains(receipt.id)) return {};
    const auto now = QDateTime::currentSecsSinceEpoch();
    if (retryAfter > now || qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) return {};
    if (auto *next = unavailable.object(receipt.id); next && *next > now) return {};
    QJsonObject address;
    for (const auto *name : {"lud16", "lud06"}) {
        const auto value = profile[name].toString().trimmed();
        if (!value.isEmpty() && value.size() <= 8192) address.insert(name, value);
    }
    if (address.isEmpty()) return {};
    if (process->state() == QProcess::NotRunning) {
        const auto dir = QCoreApplication::applicationDirPath();
        const auto installed = dir + "/../share/feather-desktop/bridge/verify.js";
        process->start("node", {QFileInfo::exists(installed) ? installed : dir + "/bridge/verify.js"});
    }
    pending.insert(receipt.id);
    const QJsonObject request{{"receipt", receipt.raw}, {"target", target.raw}, {"profile", address}};
    process->write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    return {};
}

void ZapVerifier::pause() {
    pending.clear();
    if (process->state() != QProcess::NotRunning) {
        process->kill();
        process->waitForFinished(1000);
    }
}

void ZapVerifier::reset() {
    pause();
    retryAfter = 0;
    confirmed.clear();
    unavailable.clear();
}
