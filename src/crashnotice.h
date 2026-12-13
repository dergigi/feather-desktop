#pragma once
#include <QObject>

class CrashNotice : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString details READ details NOTIFY changed)
public:
    CrashNotice();
    QString details() const { return previous; }
    QString draftId() const { return identity; }
    Q_INVOKABLE void dismiss();
signals:
    void changed();
private:
    QString previous, path, identity;
};
