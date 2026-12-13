#pragma once

#include <QObject>
#include <QTimer>

class QProcess;

// Translations are display state. Only the original event goes to the reader,
// storage, signer and clipboard actions that share a note.
class Translations final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString pending READ pending NOTIFY pendingChanged)
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    Q_PROPERTY(QString unavailableLanguage READ unavailableLanguage NOTIFY revisionChanged)
public:
    explicit Translations(QObject *parent = nullptr);
    ~Translations() override;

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

    QList<Entry> cache;
    int generation = 0;
    QString target = "en", eventId, unavailable;
    QTimer timeout;
    QProcess *worker = nullptr;
    QByteArray buffer;
};
