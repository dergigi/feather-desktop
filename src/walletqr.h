#pragma once

#include <QObject>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>

class AccountBridge;
class QVideoFrame;

class WalletQr final : public QObject {
    Q_OBJECT
public:
    explicit WalletQr(AccountBridge *bridge);
    ~WalletQr() override;
    Q_INVOKABLE void image(const QUrl &file);
    Q_INVOKABLE void sample(QObject *sink);
    Q_INVOKABLE void cancel();

signals:
    void scanned(const QString &link);
    void failed(const QString &message);

private:
    void decode(const QString &file, const QVideoFrame &frame);
    void reject(const QString &reason);
    AccountBridge *helper;
    QThreadPool worker;
    QTimer deadline;
    QString pending;
    int generation = 0;
    bool busy = false;
};
