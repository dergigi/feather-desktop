#pragma once

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>

class AccountBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool preview READ preview CONSTANT)
    Q_PROPERTY(bool canRemember READ canRemember CONSTANT)
    Q_PROPERTY(bool hasSession READ hasSession CONSTANT)
public:
    bool preview() const { return qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT"); }
    bool canRemember() const {
        return !QStandardPaths::findExecutable("secret-tool").isEmpty();
    }
    bool hasSession() const {
        return !preview()
            && QSettings("dergigi", "feather-desktop").value("paired", false).toBool();
    }
    AccountBridge() {
        connect(&process, &QProcess::readyReadStandardOutput, this, [this] {
            while (process.canReadLine()) {
                const auto message = QJsonDocument::fromJson(process.readLine()).object();
                if (message.contains("walletQr")) {
                    emit walletChecked(message.value("walletQr").toInt(), message.value("valid").toBool());
                    continue;
                }
                if (message.contains("remembered"))
                    QSettings("dergigi", "feather-desktop").setValue("paired", message["remembered"].toBool());
                if (!message.isEmpty()) emit result(message.toVariantMap());
            }
        });
        connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) failed();
        });
        connect(&process, &QProcess::finished, this, [this] { failed(); });
        process.setStandardErrorFile(QProcess::nullDevice());
    }

    ~AccountBridge() override {
        process.disconnect(this);
        process.closeWriteChannel();
        if (process.state() != QProcess::NotRunning && !process.waitForFinished(500)) process.kill();
    }

    Q_INVOKABLE void send(const QVariantMap &message) {
        if (process.state() == QProcess::NotRunning) {
            const QString dir = QCoreApplication::applicationDirPath();
            const auto script = dir + "/../share/feather-desktop/bridge/main.js";
            auto environment = QProcessEnvironment::systemEnvironment();
            environment.insert("FEATHER_EXECUTABLE", QCoreApplication::applicationFilePath());
            process.setProcessEnvironment(environment);
            process.start("node", {QFileInfo::exists(script) ? script : dir + "/bridge/main.js"});
        }
        process.write(QJsonDocument::fromVariant(message).toJson(QJsonDocument::Compact) + '\n');
    }

signals:
    void walletChecked(int ticket, bool valid);
    void result(const QVariantMap &message);

private:
    void failed() {
        emit result({{"pubkey", ""}, {"wallet", false},
                     {"error", QStringLiteral("Signer helper stopped. Check Node.js and the bridge dependencies. Check your wallet for pending payments.")}});
    }
    QProcess process;
};
