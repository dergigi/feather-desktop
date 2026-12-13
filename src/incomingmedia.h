#pragma once

#include <QObject>
#include <QUrl>
#include <QVariantList>

// The receiving window chooses the account and draft. Opening a link
// never sends anything and cannot supply credentials or signer commands.
class IncomingMedia final : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.dergigi.Feather.Media")
public:
    using QObject::QObject;
    static constexpr int queueLimit = 256;
    Q_PROPERTY(int maxFiles READ maxFiles CONSTANT)
    int maxFiles() const { return queueLimit; }
    bool forward(const QStringList &files, const QString &link);
    void start(const QStringList &files, const QString &link);
    Q_INVOKABLE bool shiftDrop() const { return shift; }
    Q_INVOKABLE static QString imageMime(const QStringList &formats);
    Q_INVOKABLE bool pasteFiles(bool allowUpload);
    Q_INVOKABLE bool pasteShared();
    void offerFile(const QString &key, const QString &path);
    Q_INVOKABLE void dismissFile();
    Q_INVOKABLE QString shareQr(const QString &url) const;
    Q_INVOKABLE void chooseApp(const QString &uri);
    Q_INVOKABLE void shareItem(const QString &uri, const QString &action);
    Q_INVOKABLE void openApp(const QString &uri, const QString &id);
    Q_INVOKABLE QList<QUrl> localFiles(const QList<QUrl> &urls);
    Q_INVOKABLE void receive(const QList<QUrl> &urls);

public slots:
    Q_SCRIPTABLE void OpenMedia(const QStringList &paths);
    Q_SCRIPTABLE void OpenLink(const QString &raw);

signals:
    void applicationsFound(QString uri, QVariantList apps);
    void imagePasted(const QVariantMap &image, bool allowUpload);
    void received(const QList<QUrl> &urls);
    void linkReceived(const QString &raw);
    void rejected(const QString &message);
private:
    bool eventFilter(QObject *, QEvent *event) override;
    bool shift = false;
    QString fileKey, filePath;
    quint64 fileGeneration = 0;
    bool ready = false;
    QStringList waiting;
    QString waitingLink;
};
