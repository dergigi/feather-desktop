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
#include <map>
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
class Publisher;

class ReplySpam;
class Reader : public QObject {
    Q_OBJECT
public:
    static constexpr int MaxColumns = 2 * 24; // Each feed can open one adjacent thread.
    static QVariantMap profileIdentity(const QString &key, const QJsonObject &profile);
    Reader(QString directory, QList<QUrl> relays);
    Blossom::Directory *blossomDirectory() const { return blossom; }
    void visit(int generation, QString key, QString mode, QString target, Nostr::Reference ref, bool allowSensitive, int column = 0, int depth = 0, QString pageStart = {}, QVariantMap expansion = {});
    void setColumns(QList<int> visible, int focused);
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
    void rebroadcast(quint64 session, const QString &owner, const QJsonObject &note);
    void sendReport(quint64 session, QString owner, QString actor, QString reason, QString content, QJsonObject event);
    void published(const QJsonObject &raw, const QUrl &accepted);
    void more(qint64 oldest);
    void focusIndex(int column, int serial, int index, int capacity);
    void bookmark(QString id);
    void stop();
    void setDeliveryRecovery(const QString &owner, bool enabled);
    void shutdown(const QString &owner, bool retry);
    void watchAudio(const QString &owner, const QString &id);
    void inspectNote(QString id);
    void expandThread(QString id);
    void foreground(bool active);

signals:
    void queued(QString id, bool saved);
    void rebroadcastResult(quint64 session, QString id, QString error);
    void reportResult(quint64 session, QString actor, QString status, QString id, QString diagnostic);
    void snapshot(int column, int generation, QVariantList items, QVariantMap profile, bool online, bool cacheError,
                  QSet<QString> hidden, QHash<QString, QJsonObject> profiles);

private:
    // A column owns its navigation and pagination. All columns read the
    // same verified account cache and share the same bounded relay pool.
    struct Column {
        Column(int id, Reader *reader);
        const int id;
        QString mode, target, notificationQuery, expanded;
        int generation = 0, focus = 0;
        qint64 until = 0, lastBoundary = 0, visibleBoundary = 0, tagSince = 0;
        qint64 rawBoundary = 0;
        int emptyPages = 0;
        void requestHistory(qint64 boundary);
        bool cachedPage = false, refreshing = false, trackingPolls = false;
        static constexpr int pageSize = 80, timelineLimit = 600;
        int maximum() const { return mode == "notifications" ? 1000 : timelineLimit; }
        struct Page {
            int depth;
            QString first;
            qint64 ceiling = 0;
        };
        Page page{pageSize, {}};
        QHash<QString, Page> pages;
        qint64 advanceBefore = 0;
        QHash<QString, int> photoOrder;
        int gridCapacity = 0;
        QStringList recentPages;
        QString bookmarkList, voterPoll;
        int bookmarkStart = 0, voterStart = 0, voterCount = 0;
        HomeFeed homeFeed;
        QSet<QString> pageIds, pageAuthors;
        IssueBrowser issueBrowser;
        struct ThreadVisit {
            int depth = 31;
            QStringList branches;
        };
        ThreadVisit threadVisit;
        QHash<QString, QString> gapActions;
        QString requestedGap;
        QHash<QString, qint64> missingSince;
        QSet<QString> exhausted;
        QTimer lookupDeadline, topicDiscovery, historyDeadline, opening;
        struct {
            Nostr::Event source;
            QVariantMap presentation;
            DocumentLinks links;
        } document;
    };
    std::map<int, Column> columns;
    QList<int> visibleColumns{0};
    int focusedColumn = 0;
    Column &column(int id) { return columns.try_emplace(id, id, this).first->second; }
    struct Projection {
        int id;
        QVariantList items;
        QVariantMap header;
        QSet<QString> hidden;
        QHash<QString, QJsonObject> profiles;
        RelayPlan::List personal;
    };
    Projection project(Column &pane, RelayPool::Routes &routes, QHash<QString, QStringList> &threadMembers);
    void present(Projection &result);
    struct Audience {
        QHash<int, const Nostr::Event *> own;
        QSet<QString> contacts, muted, words, hashtags;
        QVariantMap lists;
        QVariantList locked;
    };
    Audience audience(const ActivityStore::Events &view, QSet<QString> &hidden);
    void applyVisibility(const ActivityStore::Events &view, const Audience &scope, QSet<QString> &hidden);
    QHash<qsizetype, Nostr::Event> initialHome(Column &pane, const QJsonArray &events, const QJsonArray &bookmarks);
    void stopReading();
    void read(Column &pane, bool home);
    void save();
    void receive(QUrl url, QString sub, QJsonObject raw, QJsonArray request);
    void update();
    void refreshRoutes();
    void route(Column &pane, RelayPool::Routes &routes,
               const RelayFilters::Filters &filters, const QHash<QUrl, QSet<QString>> &special,
               const QStringList &authors, const QString &profile, const QString &threadAuthor,
               const RelayPlan::List &personal);
    void reconcile(RelayPool::Routes &routes, const RelayPlan::List &personal);
    QVariantMap identity(QString key) const;
    QVariantMap replyContext(const Nostr::Event &event) const;
    QVariantMap row(Column &pane, const Nostr::Event &event);
    DetectedMedia detectedMedia;
    Highlights::Cache highlights{2 * 1024 * 1024};
    void retain(Nostr::Event event);
    bool rememberRelay(const QString &id, const QUrl &url);
    EventRelays sources;
    QJsonObject legacySources;
    QTimer *sourceFlush;
    void prune();

    QString directory, fileName, account;
    QList<QUrl> relays;
    QHash<QString, Nostr::Reference> pointers;
    QStringList pointerOrder;
    RelayBook relayBook;
    Deletions deletions;
    ThreadHistory threads;
    ActivityStore activityStore;
    ReactionChoices::Collection emojiCollection;
    void restoreNote(Column &pane, const QString &id);
    void resolveReposts(Column &pane, const QList<Nostr::Event> &visible, int first, int count,
                        QHash<QString, QVariantMap> &attributes, RelayFilters::Filters &filters);
    QElapsedTimer lookupClock;
    static QString muteTitle(const Nostr::Event &event);
    bool matchesWord(const Nostr::Event &event, const QSet<QString> &words);
    QString projectThread(Column &pane, QStringList &members, QStringList &branchAuthors, const ActivityStore::Events &view, const QHash<QString, QString> &versions, const QHash<QString, QString> &parents,
                          const QSet<QString> &hidden, const QSet<QString> &deleted, const QSet<QString> &muted, const QSet<QString> &words,
                          QList<Nostr::Event> &visible, QHash<QString, QVariantMap> &attributes,
                          RelayFilters::Filters &filters, QHash<QUrl, QSet<QString>> &special);
    RelayPool *pool;
    ProfileSweep *profileSweep;
    Blossom::Directory *blossom;
    Delivery *delivery;
    ReportDelivery *reports;
    Publisher *rebroadcastJob = nullptr;
    QTimer *discovery, *suspend;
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
    ReplySpam *replySpam;
    QString audioId;
    bool active = false;
    QHash<QString, Nostr::Event> cache;
    QHash<QString, QJsonObject> profiles;
    QSet<QString> following, saved;
    QHash<QString, QJsonArray> decrypted;
    bool sensitive = false;
    QString activeMuteList;
    QHash<QString, bool> mutedText, pendingMutes, pendingWords;
    QTimer *feedDiscovery;
    bool feedDirty = false;
    qint64 discoveryUntil = 0;
    QString activeHashtagList;
    QHash<QString, QStringList> categories;
    QStringList recentProfiles, visibleContacts, splitKeys;
    int discoveryPage = 0;
    QList<QString> order;
    QTimer *flush, *batch;
    qint64 bytesHeld = 0;
    QString cacheProblem;
    bool cacheError() const { return !cacheProblem.isEmpty(); }
};
