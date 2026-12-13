#pragma once

#include <QHash>
#include <QPointer>
#include <QSet>
#include <memory>
#include <QObject>
#include <QThread>
#include <QUrl>

class MediaDisk;
class ProgressiveFile;
class ProgressiveDevice;
class StreamWorker;
namespace Blossom { class Directory; }

// QML owns short-lived leases. The worker shares a download between all
// visible instances of the same URL and cancels it when the last one goes.
class StreamCache : public QObject {
    Q_OBJECT
public:
    explicit StreamCache(Blossom::Directory *directory, QObject *parent = nullptr);
    ~StreamCache() override;
    Q_INVOKABLE void prefetch(QString account, QStringList sources);
    Q_INVOKABLE bool attach(int token, QObject *player);
    Q_INVOKABLE void seekRecording(int token, int position, bool nextBoundary = false);
    Q_INVOKABLE int decoderStart(int token, int position) const;
    Q_INVOKABLE void waitForFile(int token);
    Q_INVOKABLE int acquire(QString account, QString source);
    Q_INVOKABLE int selectCaption(int token, int index, int position);
    Q_INVOKABLE void captionPosition(int token, int position);
    Q_INVOKABLE int switchAudio(int token, int index);
    Q_INVOKABLE void release(int token);
    Q_INVOKABLE void save(int token, bool audio);
    Q_INVOKABLE void share(int token);
    Q_INVOKABLE void openVideo(int token);
    Q_INVOKABLE void cancelExport(int token);
    void setExportBudget(int mib) { budgetMiB = mib; }
    Q_INVOKABLE void copy(QString source);
    MediaDisk *disk() const;
signals:
    void subtitleOptions(int token, QStringList names);
    void captionChanged(int request, QString text, bool failed);
    void soundtracks(int token, QStringList names, int selected);
    void segmented(int token, bool live, int duration);
    void independentPlayback(int token);
    void withdrawn(int token);
    void recordingStart(int token, int offset);
    void available(int token, QUrl local, QString error);
    void progress(int token, qreal fraction);
    // A negative percentage means the player is still downloading the file.
    void exportProgress(int token, int percent);
    void exportEnded(int token, QString message);
    void videoAborted(QString key);
    void videoPrepared(QString key, QString path);
private:
    void startExport(int id, bool audio, bool sharing, bool open = false);
    struct PendingExport { quint64 serial = 0; bool open = false; };
    QHash<int, PendingExport> exports;
    quint64 exportSerial = 0;
    int budgetMiB = 512;
    QSet<int> active;
    QHash<int, int> seeks;
    QHash<int, QList<int>> segmentStarts;
    QHash<int, std::shared_ptr<ProgressiveFile>> streams;
    QHash<int, QPointer<ProgressiveDevice>> devices;
    StreamWorker *worker;
    QThread thread;
    int serial = 0;
};
