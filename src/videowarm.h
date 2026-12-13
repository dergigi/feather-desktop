#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QUrl>

namespace Blossom { class Directory; }
class MediaDisk;
class QNetworkAccessManager;

// Runs on the stream worker. Its HTTP connections are separate from the
// foreground player's. A warm job never owns a decoder or a playback lease.
class VideoWarm final : public QObject {
public:
    struct Prefix {
        QByteArray data, etag;
        QUrl url;
        qint64 total = 0;
    };

    VideoWarm(QObject *owner, MediaDisk *disk, Blossom::Directory *directory);
    void update(QString account, QStringList sources);
    void takeOver(const QString &account, const QString &source);
    Prefix prefix(const QString &account, const QString &source);

private:
    struct Job;
    MediaDisk *disk;
    Blossom::Directory *directory;
    QNetworkAccessManager *network = nullptr;
    QString account;
    QStringList wanted, recent;
    QHash<QString, Job *> jobs;
    QHash<QString, qint64> deadlines;
    QElapsedTimer clock;
    int epoch;

    void pump();
    void next(Job *job);
    void lookup(Job *job, const QUrl &url);
    void fetch(Job *job, const QUrl &url);
    void read(Job *job);
    enum class End { Discard, Cancel, Interrupted, Ready, Failed };
    void stop(Job *job, End result);
    bool store(Job *job, bool complete);
};
