#pragma once
#include "reader.h"
#include "mentions.h"
#include "profilesearch.h"
#include "media.h"
#include <QPointer>
#include <QAbstractListModel>
#include <QThread>
#include <QColor>
#include <QQuickTextDocument>

// Routes and row identities belong to a column. The account, signer and
// reader worker are shared even when several columns display the same feed.
class FeedColumn : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QVariantMap threadNote READ threadNote NOTIFY changed)
    Q_PROPERTY(QString mode READ mode NOTIFY changed)
    Q_PROPERTY(QString target READ target NOTIFY changed)
    Q_PROPERTY(QVariantMap profile READ profile NOTIFY changed)
    Q_PROPERTY(int gridColumns READ gridColumns NOTIFY gridColumnsChanged)
public:
    int gridColumns() const { return span; }
    Q_INVOKABLE void setGridColumns(int columns);
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : rows.size(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "note"}}; }
    QVariantMap threadNote() const;
    QString mode() const { return page; }
    QString target() const { return argument; }
    QVariantMap profile() const { return metadata; }
    Q_INVOKABLE QVariantMap get(int i) const { return rows.value(i).toMap(); }
    Q_INVOKABLE int locate(QString id) const;
    Q_INVOKABLE int photoIndex(QString key) const;
    Q_INVOKABLE QVariantMap gridAlbum() const;
    Q_INVOKABLE QVariantMap findNote(QString id) const;
signals:
    void changed();
    void gridColumnsChanged();
    void beforeUpdate();
    void updated();
private:
    friend class Backend;
    void clear();
    void beginVisit(const QString &view, const QString &target, int serial, const QJsonObject &cached);
    bool canPrefetch(int first) const {
        return displayedGeneration == generation && first >= 0 && first < rows.size() && page != "notifications";
    }
    void apply(QVariantList items, QVariantMap profile, QSet<QString> hidden);
    QString page = "home", argument;
    int span = 3;
    QVariantList rows, photoNotes;
    QVariantMap metadata;
    QSet<QString> hiddenLinks;
    int generation = 0, displayedGeneration = -1;
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap threadNote READ threadNote NOTIFY changed)
    Q_PROPERTY(QString mode READ mode NOTIFY changed)
    Q_PROPERTY(QString target READ target NOTIFY changed)
    Q_PROPERTY(FeedColumn *currentColumn READ currentColumn NOTIFY currentColumnChanged)
    Q_PROPERTY(bool loggedIn READ loggedIn NOTIFY changed)
    Q_PROPERTY(bool rebroadcasting READ rebroadcasting NOTIFY rebroadcastingChanged)
    Q_PROPERTY(bool exporting READ exporting NOTIFY exportingChanged)
    Q_PROPERTY(int albumTotal READ albumTotal NOTIFY exportingChanged)
    Q_PROPERTY(int albumPosition READ albumPosition NOTIFY exportingChanged)
    Q_PROPERTY(bool uploadOnPick READ uploadOnPick WRITE setUploadOnPick NOTIFY changed)
    Q_PROPERTY(int deliveryMode READ deliveryMode WRITE setDeliveryMode NOTIFY changed)
    Q_PROPERTY(bool sensitive READ sensitive WRITE setSensitive NOTIFY changed)
    Q_PROPERTY(bool online READ online NOTIFY changed)
    Q_PROPERTY(bool cacheError READ cacheError NOTIFY changed)
    Q_PROPERTY(QVariantMap profile READ profile NOTIFY changed)
public:
    explicit Backend(QObject *parent = nullptr);
    Backend(QString path, QList<QUrl> urls);
    ~Backend() override;
    Blossom::Directory *blossomDirectory() const { return reader->blossomDirectory(); }
    Mentions *draftMentions() { return &mentions; }
    ProfileSearch *profileSearch() { return &search; }
    void setupMedia(QQmlEngine &engine, const QString &path = {});
    Q_INVOKABLE QString imageSource(QString url) const { return MediaProvider::source(account, url); }
    Q_INVOKABLE FeedColumn *column(int index) const { return columns.value(index); }
    FeedColumn *currentColumn() const { return columns.at(focused); }
    Q_INVOKABLE void setColumns(QList<int> visible, int selected);
    Q_INVOKABLE void setNotificationFilter(QString filter);
    QVariantMap threadNote() const { return currentColumn()->threadNote(); }
    QString mode() const { return currentColumn()->mode(); }
    QString target() const { return currentColumn()->target(); }
    bool loggedIn() const { return !account.isEmpty(); }
    bool uploadOnPick() const { return autoUpload; }
    void setUploadOnPick(bool enabled);
    int deliveryMode() const { return afterQuit; }
    void setDeliveryMode(int mode);
    void windowClosed() { if (afterQuit) closingOwner = account; }
    bool sensitive() const { return allowSensitive; }
    void setSensitive(bool enabled);
    Q_INVOKABLE void previewWords(QString owner, QStringList additions, QStringList removals);
    Q_INVOKABLE QString mutePhrase(QString selection, QString body, QString title) const;
    Q_INVOKABLE void previewMute(QString key, int state);
    Q_INVOKABLE QString npub(QString key) const;
    Q_INVOKABLE void searchNotifications(QString query);
    Q_INVOKABLE void requestContacts(QStringList keys);
    Q_INVOKABLE void focusVoters(QString poll, int first, int count);
    Q_INVOKABLE void focusBookmarks(QString list, int first);
    Q_INVOKABLE void requestSplitProfiles(QStringList keys);
    Q_INVOKABLE void unlock(QString eventId, QVariantList tags);
    bool online() const { return connected; }
    bool cacheError() const { return failed; }
    QVariantMap profile() const { return currentColumn()->profile(); }
    Q_INVOKABLE void login(QString key);
    Q_INVOKABLE void logout();
    Q_INVOKABLE QString addressLink(QString value, bool external = false) const { return Nostr::encodeAddress(value, external); }
    Q_INVOKABLE QString bookmarkLink(QString key, QString hint) const { return Nostr::bookmarkPointer(key, hint); }
    Q_INVOKABLE QVariantMap incomingLink(const QString &raw) const;
    Q_INVOKABLE bool isCurrentReference(const QString &raw) const;
    Q_INVOKABLE bool isSearchHashtag(const QString &query) const;
    Q_INVOKABLE bool isThreadLink(const QString &link) const {
        const auto ref = Nostr::decode(link.trimmed().left(8192));
        return !ref.profile && (!ref.key.isEmpty() || !ref.address.isEmpty());
    }
    Q_INVOKABLE bool isAddress(QString link) const {
        const auto ref = Nostr::decode(link);
        return !ref.address.isEmpty() || !ref.key.isEmpty();
    }
    Q_INVOKABLE void visit(QString view, QString target = {}, int depth = 0, int index = -1, QString pageStart = {}, QVariantMap expansion = {});
    Q_INVOKABLE void focusIndex(int column, int index, int capacity);
    Q_INVOKABLE void watchAudio(QString id);
    Q_INVOKABLE void inspectNote(QString id);
    Q_INVOKABLE void rememberMedia(QString url, QString source, QString mime);
    Q_INVOKABLE void forgetMedia();
    Q_INVOKABLE int watchPreview(QVariantMap reference);
    Q_INVOKABLE void cancelPreview(int token);
    bool exporting() const { return photoExport.total > 0; }
    int albumTotal() const { return photoExport.mode == ExportMode::All ? photoExport.total : 0; }
    int albumPosition() const { return albumTotal() - photoExport.remaining.size(); }
    Q_INVOKABLE void stopAlbumSave();
    Q_INVOKABLE void savePhoto(const QString &url);
    Q_INVOKABLE void savePhotos(QStringList urls);
    Q_INVOKABLE void copyPhoto(QString url);
    Q_INVOKABLE void openPhoto(QString url);
    Q_INVOKABLE void resolvePhoto(QString url);
    Q_INVOKABLE void cancelPhotoLink();
    Q_INVOKABLE void enqueue(QVariantMap event, QVariantMap context);
    bool rebroadcasting() const { return sendingNote; }
    Q_INVOKABLE void rebroadcast();
    Q_INVOKABLE void sendReport(QString target, QString reason, QString content, QVariantMap event);
    Q_INVOKABLE void published(QVariantMap event, QUrl accepted = {});
    Q_INVOKABLE void more();
    Q_INVOKABLE void expandThread(QString id);
    Q_INVOKABLE void bookmark(QString id);
    Q_INVOKABLE QString reference(const QVariantMap &note) const;
    Q_INVOKABLE void copy(QString id, bool profile);
    Q_INVOKABLE void copyRelay(QString relay);
    Q_INVOKABLE void prefetchImages(int first, int last, bool previews);
    Q_INVOKABLE QStringList videoWindow(int first, int last) const;
    Q_INVOKABLE QVariantMap get(int i) const { return currentColumn()->get(i); }
    Q_INVOKABLE QVariantList translatedParts(const QVariantMap &row, const QString &text) const;
    Q_INVOKABLE QString format(QString text, QColor linkColor, const QVariantMap &mentions,
                               const QVariantList &emoji, int box, const QVariantMap &indexed) const;
    Q_INVOKABLE QString foldText(const QString &html, const QFont &font, qreal width, int lines,
                                 bool expanded, bool interactive, bool hasCards) const;
    Q_INVOKABLE QString firstLink(QQuickTextDocument *document) const;
    Q_INVOKABLE QVariantList emojiPositions(QQuickTextDocument *document) const;
    Q_INVOKABLE void copySelection(QString text) const;
    Q_INVOKABLE int locate(QString id) const { return currentColumn()->locate(id); }
    Q_INVOKABLE int photoIndex(QString key) const { return currentColumn()->photoIndex(key); }
    Q_INVOKABLE QVariantMap gridAlbum() const { return currentColumn()->gridAlbum(); }
    Q_INVOKABLE QVariantMap findNote(QString id) const { return currentColumn()->findNote(id); }
signals:
    void queued(QString id, bool saved);
    void rebroadcastingChanged();
    void rebroadcastResult(QString id, QString error);
    void reportResult(QString target, QString status, QString id, QString diagnostic);
    void changed();
    void previewReady(int token, QVariantMap metadata);
    void photoSaved(QString path);
    void photoResolved(QString source, QUrl destination);
    void photosSaved(int saved, int total);
    void photoCopied(bool ok);
    void photoPrepared(QString key, QString path);
    void exportingChanged();
    void currentColumnChanged();
private:
    enum class ExportMode { One, All, Copy, Open, Browser };
    struct PhotoExport {
        QStringList remaining;
        QString key;
        ExportMode mode = ExportMode::One;
        int total = 0, saved = 0;
        bool clipboardChanged = false, stopping = false;
    } photoExport;
    void startExport(QStringList urls, ExportMode mode);
    void exportedPhoto(const QString &path, const QUrl &browserUrl);
    void navigate(int index, QString view, QString target, Nostr::Reference ref = {}, int depth = 0, QString pageStart = {}, QVariantMap expansion = {});
    void apply(int index, int serial, QVariantList items, QVariantMap profile, bool online, bool error,
               QSet<QString> hidden, QHash<QString, QJsonObject> profiles);
    Mentions mentions;
    QList<FeedColumn *> columns;
    QList<int> visibleColumns{0};
    int focused = 0, nextGeneration = 0;
    QString notificationFilter;
    QString account;
    QString closingOwner;
    bool autoUpload = false;
    int afterQuit = 0;
    bool allowSensitive = false, connected = false, failed = false;
    bool sendingNote = false;
    quint64 accountSession = 0;
    int nextPreview = 0;
    QPointer<MediaProvider> media;
    ProfileSearch search;
    Reader *reader;
    QThread thread;
};
