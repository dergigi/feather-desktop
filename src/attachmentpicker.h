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
    Q_INVOKABLE void inspectFiles(uint request, const QVariantList &files, bool upload);
    Q_INVOKABLE void pasteImage(uint request, const QString &account, const QString &target, bool upload, const QVariantMap &drop);
    Q_INVOKABLE void cleanImages(const QString &account, const QString &target);
    Q_INVOKABLE QVariantList links(const QString &text) const;
    Q_INVOKABLE QVariantList files(const QList<QUrl> &urls) const;
signals:
    void nativeRequested(bool imagesOnly, bool upload);
    void nativeCancelled();
    void filesReady(uint request, int count, const QVariantList &files, bool upload);
    void imageReady(uint request, QUrl url, bool upload);
    void restored(uint request, const QVariantMap &draft);
    void storageError(const QString &message);
#ifdef Q_OS_LINUX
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
#endif
private:
    uint draftRequest = 0;
    QObject *storage = nullptr;
    QThread thread;
};
