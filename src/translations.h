#pragma once

#include <QObject>
#include <QTimer>

class QProcess;

// Translations are display state. Only the original event goes to the reader,
// storage, signer and clipboard actions that share a note.
class Translations final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool installing READ installing NOTIFY installingChanged)
    Q_PROPERTY(QString targetName READ targetName NOTIFY revisionChanged)
    Q_PROPERTY(QString pending READ pending NOTIFY pendingChanged)
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    Q_PROPERTY(QString unavailableLanguage READ unavailableLanguage NOTIFY revisionChanged)
public:
    explicit Translations(QObject *parent = nullptr);
    ~Translations() override;

    bool installing() const { return installer != nullptr; }
    QString targetName() const;
    Q_INVOKABLE void install();
    Q_INVOKABLE void resume();
    QString pending() const { return eventId; }
    int revision() const { return generation; }
    QString unavailableLanguage() const { return unavailable; }
    Q_INVOKABLE QString text(const QString &id) const;
    Q_INVOKABLE bool has(const QString &id) const;
    Q_INVOKABLE void translate(const QString &id, const QString &source, bool selection = false);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void reset();
    Q_INVOKABLE void setLanguage(const QString &language);

signals:
    void pendingChanged();
    void installingChanged();
    void setupFinished(const QString &message, bool success);
    void revisionChanged();
    void passage(const QString &text);
    void failure(const QString &reason, const QString &language);

private:
    struct Entry {
        QString id, target, text;
        bool showing = true;
    };
    qsizetype index(const QString &id) const;
    void changed();
    void stop();
    void fail(const QString &reason, const QString &code = {});
    void complete(bool selection);

    struct Request {
        QString id, source;
        bool selection = false;
    };
    Request request;
    QList<Entry> cache;
    int generation = 0;
    QString target = "en", eventId, unavailable;
    QTimer timeout;
    QProcess *worker = nullptr;
    QProcess *installer = nullptr;
    bool offerSetup = false;
    QByteArray buffer;
};
