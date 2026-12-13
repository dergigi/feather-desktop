#pragma once

#include <QObject>
#include <QUrl>

// Expose just one operation on the desktop session bus. The receiving
// window chooses the account and draft. Send always stays in the editor.
class IncomingMedia final : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.dergigi.Feather.Media")
public:
    using QObject::QObject;
    bool forward(const QStringList &files);
    void start(const QStringList &files);
    Q_INVOKABLE bool pasteFiles();
    Q_INVOKABLE void receive(const QList<QUrl> &urls);

public slots:
    Q_SCRIPTABLE void OpenMedia(const QStringList &paths);

signals:
    void received(const QList<QUrl> &urls);
    void rejected(const QString &message);
private:
    bool ready = false;
    QStringList waiting;
};
