// Portal request lifecycle adapted from Omacut (MIT, copyright David Heinemeier Hansson).
#pragma once
#include "filepicker.h"
#include <QThread>
#include <QUrl>

class QDBusPendingCallWatcher;

class AttachmentPicker final : public FilePicker {
    Q_OBJECT
public:
    explicit AttachmentPicker(QObject *parent = nullptr);
    ~AttachmentPicker() override;

    Q_INVOKABLE void open(bool imagesOnly, bool upload) override;
    Q_INVOKABLE void cancel() override;
    Q_INVOKABLE uint load(const QString &account, const QString &target, const QString &selection,
                          const QVariantMap &person, const QString &reference);
    Q_INVOKABLE void save(const QString &account, const QString &target, const QVariantMap &draft);
    Q_INVOKABLE QVariantList links(const QString &text) const;
    Q_INVOKABLE QVariantList files(const QList<QUrl> &urls) const;
signals:
    void restored(uint request, const QVariantMap &draft);
    void storageError(const QString &message);
private slots:
    void handleResponse(uint response, const QVariantMap &results);
private:
    bool connectToRequestPath(const QString &path);
    void clearPending();
    void closePendingRequest();
    bool uploadSelection = false;
    QString m_pendingPath;
    int m_pendingGeneration = 0;
    QDBusPendingCallWatcher *m_pendingWatcher = nullptr;
    uint draftRequest = 0;
    QObject *storage = nullptr;
    QThread thread;
};
