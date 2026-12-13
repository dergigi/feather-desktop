#pragma once

#include "nostr.h"
#include "detectedmedia.h"
#include "documentlinks.h"
#include "highlights.h"
#include "zapverifier.h"
#include <QHash>
#include <QJsonArray>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantMap>
#include "relaypool.h"
#include "relaybook.h"
#include "eventrelays.h"
#include "deletions.h"
#include "threadhistory.h"
#include "homefeed.h"
#include "issuebrowser.h"
#include "activitystore.h"
#include "reactionchoices.h"

namespace Blossom { class Directory; }
class Delivery;
class ProfileSweep;
class ReportDelivery;

class Reader : public QObject {
    Q_OBJECT
public:
    Reader(QString directory, QList<QUrl> relays);
    Blossom::Directory *blossomDirectory() const { return blossom; }
    void visit(int generation, QString key, QString mode, QString target, Nostr::Reference ref, bool allowSensitive);
    void unlock(QString eventId, QJsonArray privateTags);
    void previewWords(QString owner, QHash<QString, bool> changes);
    void previewMute(QString owner, QString key, int state);
    void searchNotifications(QString query);
    void requestContacts(QStringList keys);
    void focusVoters(int serial, QString poll, int first, int count);
    void focusBookmarks(QString list, int first);
    void requestSplitProfiles(const QString &owner, QStringList keys);
    void detected(QString owner, QString url, QString source, QString mime);
    void forgetMedia();
    void showSensitive(bool enabled);
    void cacheProfile(const QJsonObject &raw);
    void profileObserved(const QString &owner, const QString &id, const QUrl &relay);
    void reachable(bool enabled);
    void enqueue(QJsonObject raw, QJsonObject context);
    void sendReport(quint64 session, QString owner, QString actor, QString reason, QString content, QJsonObject event);
    void published(const QJsonObject &raw, const QUrl &accepted);
    void more(qint64 oldest);
    void focusIndex(int index);
    void bookmark(QString id);
    void stop();
    void shutdown(const QString &owner);
    void watchAudio(const QString &owner, const QString &id);
    void inspectNote(QString id);
    void expandThread(QString id);
    void foreground(bool active);

signals:
    void queued(QString id, bool saved);
    void reportResult(quint64 session, QString actor, QString status, QString id, QString diagnostic);
    void snapshot(int generation, QVariantList items, QVariantMap profile, bool online, bool cacheError,
                  QSet<QString> hidden, QHash<QString, QJsonObject> profiles);

private:
    struct Audience {
        QHash<int, const Nostr::Event *> own;
        QSet<QString> contacts, muted, words, hashtags;
        QVariantMap lists;
        QVariantList locked;
    };
    Audience audience(const ActivityStore::Events &view, QSet<QString> &hidden);
    void applyVisibility(const ActivityStore::Events &view, const Audience &scope, QSet<QString> &hidden);
    QHash<qsizetype, Nostr::Event> initialHome(const QJsonArray &events, const QJsonArray &bookmarks);
    void stopReading();
    void read(bool home);
    void save();
    void receive(QUrl url, QString sub, QJsonObject raw, QJsonArray request);
    void update();
    void refreshRoutes();
    bool route(const RelayFilters::Filters &filters, const QHash<QUrl, QSet<QString>> &special,
               const QStringList &authors, const QString &profile, const QString &threadAuthor,
               const RelayPlan::List &personal);
    QVariantMap identity(QString key) const;
    QVariantMap replyContext(const Nostr::Event &event) const;
    QVariantMap row(const Nostr::Event &event);
    DetectedMedia detectedMedia;
    Highlights::Cache highlights{2 * 1024 * 1024};
    // Keep only the focused, immutable document. Profiles, visibility and
    // resolved quotes must still follow the latest relay snapshot.
    struct {
        Nostr::Event source;
        QVariantMap presentation;
        DocumentLinks links;
    } document;
    void retain(Nostr::Event event);
    bool rememberRelay(const QString &id, const QUrl &url);
    EventRelays sources;
    QJsonObject legacySources;
    QTimer *sourceFlush;
    void prune();

    QString directory, fileName, account, mode, target;
    QList<QUrl> relays;
    QHash<QString, Nostr::Reference> pointers;
    QStringList pointerOrder;
    RelayBook relayBook;
    Deletions deletions;
    ThreadHistory threads;
    HomeFeed homeFeed;
    IssueBrowser issueBrowser;
    ActivityStore activityStore;
    ReactionChoices::Collection emojiCollection;
    void restoreNote(const QString &id);
    void resolveReposts(const QList<Nostr::Event> &visible, int first, int count,
                        QHash<QString, QVariantMap> &attributes, RelayFilters::Filters &filters);
    struct ThreadVisit {
        int depth = 31;
        QStringList branches;
    };
    QHash<QString, ThreadVisit> visits;
    QStringList visitOrder;
    QHash<QString, QString> gapActions;
    QString requestedGap;
    QHash<QString, qint64> missingSince;
    QSet<QString> exhausted;
    QElapsedTimer lookupClock;
    QTimer *lookupDeadline;
    static QString muteTitle(const Nostr::Event &event);
    bool matchesWord(const Nostr::Event &event, const QSet<QString> &words);
    QString projectThread(const ActivityStore::Events &view, const QHash<QString, QString> &versions, const QHash<QString, QString> &parents,
                          const QSet<QString> &hidden, const QSet<QString> &deleted, const QSet<QString> &muted, const QSet<QString> &words,
                          QList<Nostr::Event> &visible, QHash<QString, QVariantMap> &attributes,
                          RelayFilters::Filters &filters, QHash<QUrl, QSet<QString>> &special);
    RelayPool *pool;
    ProfileSweep *profileSweep;
    Blossom::Directory *blossom;
    Delivery *delivery;
    ReportDelivery *reports;
    QTimer *discovery, *topicDiscovery, *historyDeadline, *opening, *suspend;
    qint64 lastBoundary = 0, visibleBoundary = 0;
    bool cachedPage = false, refreshing = false;
    QList<QUrl> base;
    int seedOffset = 0;
    bool foundPersonal = false;
    struct Ballots {
        QHash<QString, Nostr::Event> events;
        QMap<QPair<qint64, QString>, QString> ordered;
        qint64 bytes = 0;
        bool partial = false;
    };
    QHash<QString, Ballots> ballots;
    QStringList pollOrder;
    ZapVerifier *verifier;
    QString expanded, audioId;
    bool active = false;
    int focus = 0;
    bool trackingPolls = false;
    QHash<QString, Nostr::Event> cache;
    QHash<QString, QJsonObject> profiles;
    QSet<QString> following, saved;
    QHash<QString, QJsonArray> decrypted;
    bool sensitive = false;
    QString activeMuteList, notificationQuery;
    QHash<QString, bool> mutedText, pendingMutes, pendingWords;
    QTimer *feedDiscovery;
    bool feedDirty = false;
    QString activeHashtagList;
    QHash<QString, QStringList> categories;
    QString bookmarkList;
    int bookmarkStart = 0;
    QStringList recentProfiles, visibleContacts, splitKeys;
    QString voterPoll;
    int voterStart = 0, voterCount = 0;
    qint64 tagSince = 0;
    QHash<QString, int> pageLimits;
    QStringList recentPages;
    int discoveryPage = 0;
    QList<QString> order;
    QTimer *flush, *batch;
    int generation = 0, limit = 80;
    qint64 until = 0, bytesHeld = 0;
    QString cacheProblem;
    bool cacheError() const { return !cacheProblem.isEmpty(); }
};
