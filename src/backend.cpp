#include "backend.h"
#include "blossom.h"
#include "documentlinks.h"
#include "hashtags.h"
#include "content.h"
#include "issues.h"
#include "linklayout.h"
#include "mediastorage.h"
#include <QClipboard>
#include <QMimeData>
#include <QTextBlock>
#include <QNetworkInformation>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QSettings>
#include <QSaveFile>
#include <QDir>
#include <QUrl>

Backend::Backend(QObject *parent)
    : Backend(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation),
              RelayPlan::seeds()) {
    setParent(parent);
}

Backend::Backend(QString path, QList<QUrl> urls)
    : sessionPath(QDir(path).filePath("reading-session.json")), reader(new Reader(path, urls)) {
    for (int i = 0; i < Reader::MaxColumns; ++i) {
        auto *model = new FeedColumn(this);
        columns.append(model);
        connect(model, &FeedColumn::changed, this, [this, i] {
            if (i == focused && loggedIn()) emit changed();
        });
    }
    connect(&search, &ProfileSearch::observed, reader, &Reader::profileObserved);
    connect(&search, &ProfileSearch::selected, reader, &Reader::cacheProfile);
    connect(reader, &Reader::snapshot, this, &Backend::apply);
    connect(reader, &Reader::queued, this, &Backend::queued);
    connect(reader, &Reader::rebroadcastResult, this, [this](quint64 session, QString id, QString error) {
        if (!loggedIn() || accountSession != session) return;
        sendingNote = false;
        emit rebroadcastingChanged();
        emit rebroadcastResult(id, error);
    });
    connect(reader, &Reader::reportResult, this,
            [this](quint64 session, QString target, QString status, QString id, QString diagnostic) {
        if (loggedIn() && accountSession == session) emit reportResult(target, status, id, diagnostic);
    });
    connect(&thread, &QThread::finished, reader, &QObject::deleteLater);
    reader->moveToThread(&thread);
    thread.start();
    auto foreground = [worker = reader](Qt::ApplicationState state) {
        QMetaObject::invokeMethod(worker, [worker, state] { worker->foreground(state == Qt::ApplicationActive); });
    };
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, foreground);
    foreground(QGuiApplication::applicationState());
    if (QNetworkInformation::loadDefaultBackend()) {
        auto *info = QNetworkInformation::instance();
        auto network = [worker = reader](QNetworkInformation::Reachability state) {
            QMetaObject::invokeMethod(worker, [worker, state] {
                worker->reachable(state != QNetworkInformation::Reachability::Disconnected);
            });
        };
        connect(info, &QNetworkInformation::reachabilityChanged, this, network);
        network(info->reachability());
    }
}

Backend::~Backend() {
    QMetaObject::invokeMethod(reader, [this] {
        reader->shutdown(closingOwner == account ? closingOwner : QString{}, afterQuit >= 2);
    }, Qt::BlockingQueuedConnection);
    thread.quit();
    thread.wait();
}

QVariant FeedColumn::data(const QModelIndex &index, int role) const {
    return role == Qt::UserRole ? rows.value(index.row()) : QVariant{};
}

int FeedColumn::photoIndex(QString key) const {
    if (key.isEmpty()) return -1;
    int index = 0;
    for (const auto &row : rows) {
        const auto tiles = row.toMap().value("grid").toList();
        for (const auto &tile : tiles) {
            const auto entry = tile.toMap();
            if (entry.value("key") == key || entry.value("note").toMap().value("id") == key) return index;
            ++index;
        }
    }
    return -1;
}

QVariantMap FeedColumn::gridAlbum() const {
    QStringList photos, keys;
    for (const auto &row : rows) {
        const auto tiles = row.toMap().value("grid").toList();
        for (const auto &tile : tiles) {
            photos.append(tile.toMap().value("url").toString());
            keys.append(tile.toMap().value("key").toString());
        }
    }
    return {{"photos", photos}, {"keys", keys}};
}

int FeedColumn::locate(QString id) const {
    if (id.isEmpty()) return -1;
    if (!rows.isEmpty() && get(0).contains("grid")) {
        const int index = photoIndex(id);
        return index < 0 ? -1 : index / 3;
    }
    for (int i = 0; i < rows.size(); ++i)
        if (get(i)["id"] == id) return i;
    return -1;
}

QVariantMap FeedColumn::threadNote() const {
    // Navigation changes the target before the worker returns the new
    // rows. Never expose a previous thread or a hidden placeholder here.
    if (page != "thread" || displayedGeneration != generation) return {};
    const auto row = findNote(metadata.value("threadId").toString());
    if (row.contains("gap") || row.value("pointer").toString().isEmpty()) return {};
    return row;
}

QVariantMap FeedColumn::findNote(QString id) const {
    if (rows.isEmpty() || id.isEmpty()) return {};
    if (!get(0).contains("grid")) {
        const auto index = locate(id);
        if (index >= 0) return get(index);
        // Keep list navigation keyed to the receipt. An open engagement
        // sheet follows the verified post displayed inside it.
        for (const auto &entry : rows) {
            const auto row = entry.toMap();
            if (!row.contains("zap")) continue;
            const auto post = row.value("quotes").toList().value(0).toMap();
            if (post.value("zapTarget").toBool() && post.value("id") == id) return post;
        }
        return {};
    }
    const auto index = photoIndex(id);
    if (index < 0) return {};
    return get(index / 3).value("grid").toList().value(index % 3).toMap().value("note").toMap();
}

void FeedColumn::clear() {
    if (!generation) return;
    beginResetModel();
    generation = 0;
    displayedGeneration = -1;
    page = "home";
    argument.clear();
    rows.clear();
    metadata.clear();
    hiddenLinks.clear();
    endResetModel();
    emit changed();
}

void Backend::setColumns(QList<int> visible, int selected) {
    if (!loggedIn() || !visible.contains(selected) || visible.size() > columns.size()) return;
    for (int index : visible)
        if (!column(index) || visible.count(index) != 1) return;
    const bool switching = focused != selected;
    if (!switching && visibleColumns == visible) return;
    visibleColumns = visible;
    focused = selected;
    // Keep the worker's focus in lockstep with subsequent queued actions.
    // Previously opened columns resume their routes without a fresh visit.
    QMetaObject::invokeMethod(reader, [worker = reader, visible, selected] {
        worker->setColumns(visible, selected);
    });
    for (int index : visible) {
        const auto *model = column(index);
        if (model->mode() == "notifications" && model->target() != notificationFilter) {
            navigate(index, "notifications", notificationFilter);
        }
    }
    if (switching) {
        emit currentColumnChanged();
        emit changed();
    }
}

void Backend::setNotificationFilter(QString filter) {
    if (!loggedIn() || filter == notificationFilter) return;
    notificationFilter = filter;
    for (int index : std::as_const(visibleColumns))
        if (column(index)->mode() == "notifications")
            navigate(index, "notifications", filter);
}

QString Backend::login(QString key, bool resume) {
    if (account == key) return {};
    logout();
    if (Nostr::isId(key)) {
        account = key;
        search.session(key);
        if (media) media->session(key);
        QSettings settings("dergigi", "feather-desktop");
        autoUpload = settings.value("uploadOnPick/" + key, true).toBool();
        const int previous = settings.value("finishDelivery/" + key, false).toBool() ? 1 : 0;
        afterQuit = settings.value("deliveryMode/" + key, previous).toInt();
        if (afterQuit < 0 || afterQuit > 3) afterQuit = 0;
        allowSensitive = QSettings("dergigi", "feather-desktop").value("sensitive/" + key, false).toBool();
        if (!resume) QFile::remove(sessionPath);
        else {
            QFile snapshot(sessionPath);
            if (snapshot.open(QIODevice::ReadOnly) && snapshot.size() <= 2 * 1024 * 1024)
                return QString::fromUtf8(snapshot.readAll());
        }
    }
    return {};
}

void Backend::saveReader(QString value) const {
    if (!loggedIn() || value.isEmpty() || value.size() > 524288) return;
    if (!QDir().mkpath(QFileInfo(sessionPath).absolutePath())) return;
    QSaveFile file(sessionPath);
    const auto bytes = value.toUtf8();
    if (file.open(QIODevice::WriteOnly) && file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
        && file.write(bytes) == bytes.size()) file.commit();
}

void Backend::setUploadOnPick(bool enabled) {
    if (!loggedIn() || enabled == autoUpload) return;
    autoUpload = enabled;
    QSettings("dergigi", "feather-desktop").setValue("uploadOnPick/" + account, enabled);
    emit changed();
}

void Backend::setDeliveryMode(int mode) {
    if (!loggedIn() || mode == afterQuit || mode < 0 || mode > 3) return;
    afterQuit = mode;
    QSettings settings("dergigi", "feather-desktop");
    settings.setValue("deliveryMode/" + account, mode);
    settings.remove("finishDelivery/" + account);
    settings.sync();
    QMetaObject::invokeMethod(reader, [worker = reader, owner = account, mode] {
        worker->setDeliveryRecovery(owner, mode == 3);
    });
    emit changed();
}

void Backend::logout() {
    if (loggedIn()) QFile::remove(sessionPath);
    ++accountSession;
    search.session({});
    if (media) media->session({});
    QMetaObject::invokeMethod(reader, &Reader::stop);
    account.clear();
    if (sendingNote) {
        sendingNote = false;
        emit rebroadcastingChanged();
    }
    closingOwner.clear();
    afterQuit = 0;
    autoUpload = false;
    const bool interrupted = exporting();
    photoExport = {};
    mentions.setProfiles({});
    allowSensitive = connected = failed = false;
    notificationFilter.clear();
    const bool switching = focused != 0;
    focused = 0;
    visibleColumns = {0};
    for (auto *model : std::as_const(columns)) model->clear();
    if (switching) emit currentColumnChanged();
    if (interrupted) emit exportingChanged();
    emit changed();
}

void Backend::setSensitive(bool enabled) {
    if (!loggedIn() || enabled == allowSensitive) return;
    allowSensitive = enabled;
    QSettings("dergigi", "feather-desktop").setValue("sensitive/" + account, enabled);
    QMetaObject::invokeMethod(reader, [worker = reader, enabled] { worker->showSensitive(enabled); });
    emit changed();
}

void Backend::searchNotifications(QString query) {
    if (loggedIn())
        QMetaObject::invokeMethod(reader, [worker = reader, query] { worker->searchNotifications(query); });
}

void Backend::focusVoters(QString poll, int first, int count) {
    if (!loggedIn()) return;
    QMetaObject::invokeMethod(reader, [worker = reader, serial = currentColumn()->generation, poll, first, count] {
        worker->focusVoters(serial, poll, first, count);
    });
}

void Backend::focusBookmarks(QString list, int first) {
    if (loggedIn())
        QMetaObject::invokeMethod(reader, [worker = reader, list, first] { worker->focusBookmarks(list, first); });
}

void Backend::requestContacts(QStringList keys) {
    if (loggedIn())
        QMetaObject::invokeMethod(reader, [worker = reader, keys] { worker->requestContacts(keys); });
}

void Backend::requestSplitProfiles(QStringList keys) {
    if (!loggedIn() || keys.size() > 64) return;
    QMetaObject::invokeMethod(reader, [worker = reader, owner = account, keys] {
        worker->requestSplitProfiles(owner, keys);
    });
}

void Backend::unlock(QString eventId, QVariantList tags) {
    if (!loggedIn() || !Nostr::isId(eventId)) return;
    QMetaObject::invokeMethod(reader, [worker = reader, eventId, data = QJsonArray::fromVariantList(tags)] {
        worker->unlock(eventId, data);
    });
}

QVariantMap Backend::incomingLink(const QString &raw) const {
    const auto ref = Nostr::incoming(raw);
    if (ref.key.isEmpty() && ref.address.isEmpty()) return {};
    const auto author = ref.profile ? ref.key : ref.author;
    const auto target = ref.address.isEmpty() ? ref.key : ref.address;
    const bool blocked = (!ref.profile && currentColumn()->hiddenLinks.contains(target))
        || (!author.isEmpty() && currentColumn()->metadata.value("muted").toStringList().contains(author));
    return {{"blocked", blocked}, {"external", ref.external},
            {"profile", ref.profile}, {"key", ref.key}};
}

bool Backend::isCurrentReference(const QString &raw) const {
    const auto page = mode();
    const auto argument = target();
    if (page != "thread" && page != "profile") return false;
    const auto ref = Nostr::decode(raw.trimmed());
    if (ref.profile != (page == "profile")) return false;
    // Addressable threads retain the original URI for refresh and Back.
    // Different relay hints still identify the same kind, author and d tag.
    if (!ref.address.isEmpty()) return ref.address == Nostr::decode(argument).address;
    return !ref.key.isEmpty() && ref.key == argument;
}

bool Backend::isSearchHashtag(const QString &query) const {
    // Match the complete reader token. Legacy #[n] mentions are not tags.
    if (!query.startsWith('#') || query.startsWith("#[") || query.size() > 129) return false;
    return LinkLayout::tokens().match(query).capturedLength() == query.size();
}

// Store public coordinates only. In particular a thread can have been opened
// via a URL containing arbitrary query parameters or private relay hints.
QString Backend::savedTarget(QString page, QString target) const {
    if (page == "thread") {
        if (Nostr::isId(target)) return target;
        return Nostr::encodeAddress(Nostr::decode(target).address);
    }
    if (page == "repository") {
        const auto parts = target.split('/');
        if (parts.size() < 3 || !QStringList{"open", "closed", "all"}.contains(parts[0])
            || !Issues::valid(target.section('/', 2))) return {};
        const int count = parts[1].toInt();
        return count >= 100 && count <= 600 && count % 100 == 0 ? target : QString{};
    }
    if (Nostr::isId(target)) return target;
    if (target.startsWith('#') && target.count(' ') <= 1
        && (!target.contains(' ') || Nostr::isId(target.section(' ', 1)))
        && !Hashtags::normalize(target.section(' ', 0, 0).mid(1)).isEmpty()) return target;
    return {};
}

void Backend::visit(QString view, QString target, int depth, int index, QString pageStart, QVariantMap expansion) {
    if (account.isEmpty())
        return;
    Nostr::Reference ref;
    if (view == "search") {
        target = target.trimmed().left(8192);
        if (target.isEmpty() || target.contains("nsec1", Qt::CaseInsensitive))
            return;
        if (target.startsWith('#')) {
            const auto tag = Hashtags::normalize(target.mid(1));
            if (!tag.isEmpty()) {
                target = "#" + tag;
                view = "home";
            }
        }
        ref = Nostr::decode(target);
        if (!ref.key.isEmpty()) {
            view = ref.profile ? "profile" : "thread";
            target = ref.key;
        } else if (!ref.address.isEmpty()) {
            view = "thread";
        }
    }
    if (view == "repository") {
        const auto filter = target.section('/', 0, 0);
        const int count = target.section('/', 1, 1).toInt();
        if ((filter != "all" && filter != "open" && filter != "closed")
            || count < 100 || count > 600 || count % 100 || !Issues::valid(target.section('/', 2))) return;
    }
    if (view == "profile" && !Nostr::isId(target)) return;
    if (view == "thread" && !Nostr::isId(target)) {
        // Keep the original NIP-19 link in history for Back and refresh.
        if (ref.address.isEmpty()) ref = Nostr::decode(target);
        if (ref.address.isEmpty()) return;
    }
    if (index == -1) index = focused;
    if (column(index)) navigate(index, view, target, ref, depth, pageStart, expansion);
}

void FeedColumn::beginVisit(const QString &view, const QString &target, int serial, const QJsonObject &cached) {
    generation = serial;
    if (page == view && argument == target) return; // Refresh in place.

    // Account state stays live while the worker prepares the destination.
    // In particular, keep the mute lists and hiddenLinks for incoming links.
    QVariantMap pending;
    const auto retain = [&](std::initializer_list<const char *> keys) {
        for (const auto *key : keys) {
            const auto it = metadata.constFind(key);
            if (it != metadata.cend()) pending.insert(it.key(), it.value());
        }
    };
    retain({"self", "people", "lists", "locked", "following", "muted", "words", "hashtags",
            "outbox", "restoring", "deliveryUnavailable", "suggestions", "recentReactions",
            "customReactions", "splitPeople", "audioSource", "connectedRelays", "cacheProblem"});
    const auto scope = [](const QString &mode, const QString &key) -> QString {
        if (mode == "thread" || mode == "search") return {};
        return key.startsWith('#') || Nostr::isId(key) ? key : QString{};
    };
    const auto owner = scope(view, target);
    if (owner == scope(page, argument)) retain({"categories", "topicAuthor"});
    if (Nostr::isId(owner)) {
        pending["isProfile"] = true;
        pending["author"] = owner;
        if (metadata.value("isProfile").toBool() && metadata.value("author") == owner) {
            retain({"name", "avatar", "banner", "handle", "about", "bioMentions", "bioParts",
                    "bioQuotes", "website", "nip05", "lightning", "lud06", "lud16"});
        } else {
            const auto person = Reader::profileIdentity(owner, cached);
            pending["name"] = person.value("name");
            pending["avatar"] = person.value("avatar");
        }
    }
    pending["loadingFeed"] = true;

    // Leave the saved scroll anchor alone until apply() gets the first
    // snapshot for this route. No delegate from the previous route can act.
    beginResetModel();
    rows.clear();
    page = view;
    argument = target;
    metadata = std::move(pending);
    endResetModel();
}

void Backend::navigate(int index, QString view, QString target, Nostr::Reference ref, int depth, QString pageStart, QVariantMap expansion) {
    if (index == focused && media) media->prefetchImages(account);
    auto *model = column(index);
    const auto serial = ++nextGeneration;
    model->beginVisit(view, target, serial, mentions.profile(target));
    if (!ref.address.isEmpty()) target = ref.address;
    QMetaObject::invokeMethod(reader, [worker = reader, serial, key = account, view, target, ref,
                                       sensitive = allowSensitive, index, depth, pageStart, expansion] {
        worker->visit(serial, key, view, target, ref, sensitive, index, depth, pageStart, expansion);
    });
    emit model->changed();
}

void Backend::watchAudio(QString id) {
    if (loggedIn()) QMetaObject::invokeMethod(reader, [worker = reader, owner = account, id] {
        worker->watchAudio(owner, id);
    });
}

void Backend::inspectNote(QString id) {
    if (loggedIn()) QMetaObject::invokeMethod(reader, [worker = reader, id] { worker->inspectNote(id); });
}

void Backend::focusIndex(int id, int index) {
    const auto *model = column(id);
    if (!loggedIn() || !model || model->generation != model->displayedGeneration
        || index < 0 || index >= model->rowCount()) return;
    const auto tiles = model->get(index).value("grid").toList();
    if (!tiles.isEmpty()) index = tiles.first().toMap().value("post").toInt();
    QMetaObject::invokeMethod(reader, [worker = reader, id, serial = model->generation, index] {
        worker->focusIndex(id, serial, index);
    });
}

void Backend::savePhoto(const QString &url) {
    startExport({url}, ExportMode::One);
}

void Backend::savePhotos(QStringList urls) {
    startExport(std::move(urls), ExportMode::All);
}

void Backend::stopAlbumSave() {
    if (!albumTotal() || photoExport.stopping) return;
    photoExport.stopping = true;
    media->stopExport();
}

void Backend::copyPhoto(QString url) {
    startExport({url}, ExportMode::Copy);
}

void Backend::openPhoto(QString url) {
    startExport({url}, ExportMode::Open);
}

void Backend::resolvePhoto(QString url) {
    if (Blossom::Source(url).valid()) startExport({url}, ExportMode::Browser);
}

void Backend::cancelPhotoLink() {
    if (photoExport.mode != ExportMode::Browser || photoExport.stopping) return;
    photoExport.stopping = true;
    media->stopExport();
}

void Backend::startExport(QStringList urls, ExportMode mode) {
    if (!media || !loggedIn() || exporting()) return;
    // The largest gallery is the photo grid with 200 rows of three.
    if (urls.isEmpty() || urls.size() > 600) {
        if (mode == ExportMode::All) emit photosSaved(0, urls.size());
        return;
    }
    photoExport.mode = mode;
    if (mode == ExportMode::Browser) photoExport.key = urls.first();
    if (mode == ExportMode::Open) photoExport.key = "image:" + urls.first();
    photoExport.total = urls.size();
    photoExport.remaining = std::move(urls);
    media->savePhoto(account, photoExport.remaining.takeFirst(), mode == ExportMode::Copy || mode == ExportMode::Open,
                     mode == ExportMode::Browser);
    emit exportingChanged();
}

void Backend::exportedPhoto(const QString &path, const QUrl &browserUrl) {
    if (!exporting() || !loggedIn()) return;
    if (!path.isEmpty()) ++photoExport.saved;
    if (!photoExport.stopping && !photoExport.remaining.isEmpty()) {
        media->savePhoto(account, photoExport.remaining.takeFirst(), false);
        emit exportingChanged();
        return;
    }
    const auto result = photoExport;
    photoExport = {};
    if (result.mode == ExportMode::Browser) {
        if (!result.stopping) emit photoResolved(result.key, browserUrl);
    } else if (result.mode == ExportMode::Open) emit photoPrepared(result.key, path);
    else if (result.mode == ExportMode::Copy) {
        // A slow download must never replace a more recent clipboard selection.
        const bool ok = !path.isEmpty() && !result.clipboardChanged;
        if (ok) {
            auto *data = new QMimeData;
            data->setUrls({QUrl::fromLocalFile(path)});
            QGuiApplication::clipboard()->setMimeData(data);
        }
        emit photoCopied(ok);
    } else if (result.mode == ExportMode::All) emit photosSaved(result.saved, result.total);
    else emit photoSaved(path);
    emit exportingChanged();
}

void Backend::rebroadcast() {
    // Use the focused thread's verified fields, never an arbitrary QML payload.
    const auto note = threadNote();
    if (!loggedIn() || sendingNote || !note.value("canRebroadcast").toBool()) return;
    const auto raw = QJsonObject::fromVariantMap(note.value("original").toMap());
    if (raw.isEmpty() || raw["id"].toString() != note.value("id").toString()) return;
    sendingNote = true;
    QMetaObject::invokeMethod(reader, [worker = reader, session = accountSession, owner = account, raw] {
        worker->rebroadcast(session, owner, raw);
    });
    emit rebroadcastingChanged();
}

void Backend::sendReport(QString target, QString reason, QString content, QVariantMap event) {
    if (!loggedIn()) return;
    QMetaObject::invokeMethod(reader, [worker = reader, session = accountSession, owner = account,
                                        target, reason, content, raw = QJsonObject::fromVariantMap(event)] {
        worker->sendReport(session, owner, target, reason, content, raw);
    });
}

void Backend::enqueue(QVariantMap event, QVariantMap context) {
    if (!loggedIn() || event.value("pubkey").toString() != account) {
        emit queued(event.value("id").toString(), false);
        return;
    }
    QMetaObject::invokeMethod(reader, [worker = reader, raw = QJsonObject::fromVariantMap(event),
                                        parent = QJsonObject::fromVariantMap(context)] {
        worker->enqueue(raw, parent);
    });
}

void Backend::published(QVariantMap event, QUrl accepted) {
    if (loggedIn())
        QMetaObject::invokeMethod(reader, [worker = reader, raw = QJsonObject::fromVariantMap(event), accepted] {
            worker->published(raw, accepted);
        });
}

void Backend::more() {
    const int count = currentColumn()->rowCount();
    if (!count) return;
    const auto last = get(count - 1);
    const auto oldest = last.value("historyTime", last.value("time")).toLongLong();
    QMetaObject::invokeMethod(reader, [worker = reader, oldest] { worker->more(oldest); });
}

void Backend::expandThread(QString id) {
    if (loggedIn() && mode() == "thread")
        QMetaObject::invokeMethod(reader, [worker = reader, id] { worker->expandThread(id); });
}

void Backend::bookmark(QString id) {
    QMetaObject::invokeMethod(reader, [worker = reader, id] { worker->bookmark(id); });
}

void Backend::copy(QString id, bool profile) {
    if (!loggedIn() || !Nostr::isId(id)) return;
    const auto note = findNote(id);
    if (!profile && note.value("kind").toInt() == 1621) {
        const auto link = note.value("issue").toMap().value("link").toString();
        if (!link.isEmpty()) return copySelection(link);
    }
    if (!profile && !note.value("hints").toStringList().isEmpty()) {
        const auto pointer = reference(note);
        if (!pointer.isEmpty()) return copySelection(pointer);
    }
    copySelection("nostr:" + Nostr::encode(id, profile));
}

QString Backend::reference(const QVariantMap &note) const {
    const auto id = note.value("id").toString(), author = note.value("author").toString();
    if (!loggedIn() || !Nostr::isId(id) || !Nostr::isId(author)) return {};
    QByteArray data;
    data.append(char(0)).append(char(32)).append(QByteArray::fromHex(id.toLatin1()));
    // Only the reader's filtered hints belong in a public reference.
    for (const auto &relay : note.value("hints").toStringList().mid(0, 2)) {
        const auto url = relay.toUtf8();
        if (url.size() <= 240) data.append(char(1)).append(char(url.size())).append(url);
    }
    data.append(char(2)).append(char(32)).append(QByteArray::fromHex(author.toLatin1()));
    return "nostr:" + Nostr::encodeBech32("nevent", data);
}

void Backend::copyRelay(QString relay) {
    if (loggedIn() && relay.startsWith("wss://")) QGuiApplication::clipboard()->setText(relay);
}

void Backend::apply(int index, int serial, QVariantList items, QVariantMap profile, bool online, bool error,
                    QSet<QString> hidden, QHash<QString, QJsonObject> profiles) {
    auto *model = column(index);
    if (!model || serial != model->generation || !loggedIn()) return;
    const bool statusChanged = index == focused && (connected != online || failed != error);
    if (index == focused) {
        mentions.setProfiles(std::move(profiles));
        connected = online;
        failed = error;
    }
    model->apply(std::move(items), std::move(profile), std::move(hidden));
    if (statusChanged) emit changed();
}

void FeedColumn::apply(QVariantList items, QVariantMap profile, QSet<QString> hidden) {
    const bool opening = displayedGeneration != generation;
    hiddenLinks = std::move(hidden);
    if (!opening && rows == items) {
        if (metadata != profile) {
            metadata = std::move(profile);
            emit changed();
        }
        return;
    }

    // Live relay batches can insert new posts and evict old ones in the
    // same frame. Keep the delegates for surviving posts (and their media).
    auto keys = [](const QVariantList &list) {
        QStringList ids;
        ids.reserve(list.size());
        for (const auto &row : list) ids.append(row.toMap().value("id").toString());
        return ids;
    };
    auto current = keys(rows);
    const auto next = keys(items);
    const bool reorder = current != next;
    bool anchor = opening || reorder;
    if (!anchor && page == "thread") {
        for (int i = 0; i < items.size(); ++i) {
            if (get(i).value("gap") != items.at(i).toMap().value("gap")) {
                anchor = true;
                break;
            }
        }
    }
    if (anchor) emit beforeUpdate();
    displayedGeneration = generation;
    metadata = std::move(profile);
    if (reorder) {
        // A grid packs three tiles per row. Inserting a single photo shifts
        // every row key, so keep the slots and update their tiles in place.
        const bool grid = page == "photos";
        const QSet<QString> wanted(next.cbegin(), next.cend());
        auto remove = [this, &current](int first, int count) {
            beginRemoveRows({}, first, first + count - 1);
            rows.remove(first, count);
            current.remove(first, count);
            endRemoveRows();
        };
        for (int end = current.size(); !grid && end > 0;) {
            int start = end;
            while (start && !wanted.contains(current.at(start - 1))) --start;
            if (start < end) remove(start, end - start);
            end = start - 1;
        }
        const QSet<QString> retained(current.cbegin(), current.cend());
        for (int i = 0; i < next.size();) {
            if (i < current.size() && (grid || current.at(i) == next.at(i))) {
                ++i;
                continue;
            }
            const int from = current.indexOf(next.at(i), i);
            if (from >= 0) {
                beginMoveRows({}, from, from, {}, i);
                rows.move(from, i);
                current.move(from, i);
                endMoveRows();
                ++i;
                continue;
            }
            int end = i + 1;
            while (end < next.size() && (grid || !retained.contains(next.at(end)))) ++end;
            beginInsertRows({}, i, end - 1);
            for (; i < end; ++i) {
                rows.insert(i, items.at(i));
                current.insert(i, next.at(i));
            }
            endInsertRows();
        }
        if (current.size() > next.size()) remove(next.size(), current.size() - next.size());
    }
    for (int i = 0; i < items.size(); ++i) {
        if (rows.at(i) == items.at(i)) continue;
        rows[i] = items.at(i);
        emit dataChanged(index(i), index(i), {Qt::UserRole});
    }
    emit changed();
    if (anchor) emit updated();
}

QVariantList Backend::translatedParts(const QVariantMap &row, const QString &text) const {
    if (text.isEmpty()) return row.value("parts").toList();
    if (row.contains("rich")) {
        const auto figures = row.value("figures").toList();
        auto part = Content::markdown(text, &figures);
        if (row.value("markdown").toBool()) {
            DocumentLinks links;
            Nostr::Event translated;
            translated.kind = row.value("kind").toInt();
            translated.id = row.value("id").toString();
            links.scan(part, translated);
            auto cards = row.value("quotes").toList();
            part.insert("hiddenQuotes", row.value("hiddenQuotes"));
            links.render(part, row.value("mentions").toMap(), cards, true);
        }
        return {part};
    }

    // Reuse signed emoji definitions, quotes and media. The translated copy
    // is only for layout and must never introduce a new preview request.
    auto copy = row;
    copy["text"] = text;
    Nostr::Event original;
    original.raw = QJsonObject::fromVariantMap(row.value("original").toMap());
    const auto quotes = row.value("quoteTokens").toMap();
    for (auto it = quotes.cbegin(); it != quotes.cend(); ++it)
        original.quotes.insert(it.key(), it.value().toString());
    LinkLayout::prepare(copy, original, LinkLayout::View::Translation);
    return copy.value("parts").toList();
}

QString Backend::format(QString text, QColor linkColor, const QVariantMap &mentions,
                        const QVariantList &emoji, int box, const QVariantMap &indexed) const {
    // Escape the entire note, including link captions and attributes. Rich text must
    // never turn relay-provided markup into images, styling or local file links.
    QString html = "<div style=\"line-height:135%; white-space:pre-wrap\">";
    int last = 0, index = 0;
    auto prose = [&](int end) {
        while (index < emoji.size()) {
            const auto entry = emoji.at(index).toMap();
            const auto start = entry.value("start").toInt();
            if (start >= end) break;
            ++index;
            const auto code = entry.value("code").toString();
            if (start < last || start + code.size() > end) continue;
            html += text.mid(last, start - last).toHtmlEscaped();
            // The text document only sees a local transparent spacer. The
            // account's media provider handles the actual image in LinkBody.
            html += QStringLiteral("<img src='qrc:/icons/inline-box.svg' width='%1' height='%1' "
                                   "style='vertical-align:middle' alt='%2'>")
                .arg(box).arg(code.toHtmlEscaped());
            last = start + code.size();
        }
        html += text.mid(last, end - last).toHtmlEscaped();
    };
    for (auto it = LinkLayout::tokens().globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        const auto token = LinkLayout::tokenText(match.captured());
        const bool web = token.startsWith("http", Qt::CaseInsensitive);
        const auto pointerText = token.startsWith("#[") ? indexed.value(token).toString() : token;
        if (pointerText.isEmpty()) continue;
        const auto ref = LinkLayout::reference(pointerText);
        if (!web && !token.startsWith('#') && ref.key.isEmpty() && ref.address.isEmpty()) continue;
        prose(match.capturedStart());
        auto href = token;
        auto caption = token;
        if (!ref.address.isEmpty() || !ref.key.isEmpty()) {
            // Keep the entire pointer, including relay hints. Opening an naddr
            // must resolve the current version even if an old one was quoted.
            const auto key = ref.address.isEmpty() ? ref.key : ref.address;
            if (!web) {
                auto pointer = pointerText;
                if (pointer.startsWith("nostr:", Qt::CaseInsensitive)) pointer.remove(0, 6);
                href = "nostr:" + pointer;
            }
            caption = ref.profile ? "@" + mentions.value(token, key.left(8) + "…" + key.right(4)).toString()
                                  : "↗ " + key.left(8) + "…" + key.right(4);
        }
        html += "<a style=\"text-decoration:none;color:" + linkColor.name() + "\" href=\""
            + href.toHtmlEscaped() + "\">" + caption.toHtmlEscaped() + "</a>";
        last = match.capturedStart() + token.size();
    }
    prose(text.size());
    return html.replace('\n', "<br>") + "</div>";
}

// Use the rendered anchors so folded text, code spans and hidden markup
// cannot supply an unseen destination for the reader shortcut.
QString Backend::firstLink(QQuickTextDocument *document) const {
    const auto *doc = document ? document->textDocument() : nullptr;
    if (!doc) return {};
    for (auto block = doc->begin(); block.isValid(); block = block.next()) {
        for (auto i = block.begin(); !i.atEnd(); ++i) {
            const auto href = i.fragment().charFormat().anchorHref();
            if (href.startsWith("https://", Qt::CaseInsensitive) || href.startsWith("http://", Qt::CaseInsensitive)
                || href.startsWith("nostr:note") || href.startsWith("nostr:nevent") || href.startsWith("nostr:naddr"))
                return href;
        }
    }
    return {};
}

QVariantList Backend::emojiPositions(QQuickTextDocument *document) const {
    // Mention captions, paragraph breaks and HTML entities change offsets.
    // Read real document positions so adjacent images copy as separate codes.
    QVariantList positions;
    const auto *doc = document ? document->textDocument() : nullptr;
    if (!doc) return positions;
    for (auto block = doc->begin(); block.isValid(); block = block.next()) {
        for (auto i = block.begin(); !i.atEnd(); ++i) {
            const auto fragment = i.fragment();
            if (!fragment.charFormat().isImageFormat()) continue;
            for (int j = 0; j < fragment.length(); ++j)
                positions.append(fragment.position() + j);
        }
    }
    return positions;
}

void Backend::copySelection(QString text) const {
    if (loggedIn() && !text.isEmpty()) QGuiApplication::clipboard()->setText(text);
}

void Backend::setupMedia(QQmlEngine &engine, const QString &path) {
    media = new MediaProvider(path.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/images" : path, blossomDirectory());
    connect(media->disk(), &MediaDisk::cleared, this, &Backend::forgetMedia);
    connect(media, &MediaProvider::previewReady, this, &Backend::previewReady);
    connect(media, &MediaProvider::photoSaved, this, &Backend::exportedPhoto);
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, [this] {
        if (photoExport.mode == ExportMode::Copy) photoExport.clipboardChanged = true;
    });
    engine.addImageProvider("media", media);
}

void Backend::rememberMedia(QString url, QString source, QString mime) {
    if (!loggedIn() || currentColumn()->displayedGeneration != currentColumn()->generation) return;
    QMetaObject::invokeMethod(reader, [worker = reader, owner = account, url, source, mime] {
        worker->detected(owner, url, source, mime);
    });
}

void Backend::forgetMedia() {
    QMetaObject::invokeMethod(reader, &Reader::forgetMedia);
}

int Backend::watchPreview(QVariantMap ref) {
    if (!media || !loggedIn()) return 0;
    media->watchPreview(++nextPreview, ref);
    return nextPreview;
}

void Backend::cancelPreview(int token) {
    if (media && token > 0) media->cancelPreview(token);
}

QString Backend::mutePhrase(QString selection, QString body, QString title) const {
    if (!loggedIn() || selection.size() > 256) return {};
    const auto phrase = selection.trimmed().toLower();
    if (phrase.isEmpty() || phrase.size() > 256 || phrase.contains("nsec1")) return {};
    return body.toLower().contains(phrase) || title.toLower().contains(phrase) ? phrase : QString();
}

void Backend::previewWords(QString owner, QStringList additions, QStringList removals) {
    if (!loggedIn() || owner != account) return;
    QHash<QString, bool> changes;
    for (const auto &word : std::as_const(additions)) changes.insert(word, true);
    for (const auto &word : std::as_const(removals)) changes.insert(word, false);
    QMetaObject::invokeMethod(reader, [worker = reader, owner, changes] {
        worker->previewWords(owner, changes);
    });
}

void Backend::previewMute(QString key, int state) {
    if (!loggedIn() || key == account || !Nostr::isId(key)) return;
    QMetaObject::invokeMethod(reader, [worker = reader, key, state, owner = account] {
        worker->previewMute(owner, key, state);
    });
}

QString Backend::npub(QString key) const {
    return loggedIn() && Nostr::isId(key) ? Nostr::encode(key, true) : QString();
}

// Bookmark rows use the reference delegate. Only resolved public posts
// carry a kind and a verified ID. Other gaps never supply media URLs.
static QVariantMap mediaRow(QVariantMap row) {
    if (row.value("gap") != "bookmarks") return row;
    auto card = row.value("quotes").toList().value(0).toMap();
    if (!card.contains("kind") || !card.contains("id")) return {};
    if (card.contains("bookmarkBlocks")) {
        card["blocks"] = card.take("bookmarkBlocks");
        card["photos"] = card.take("bookmarkPhotos");
    }
    return card;
}

void Backend::prefetchImages(int first, int last, bool previews) {
    if (!media || !loggedIn()) return;
    const auto *model = currentColumn();
    if (!model->canPrefetch(first))
        return media->prefetchImages(account);
    last = qBound(first, last, qMin(first + 64, model->rowCount() - 1));
    const auto start = qMax(0, first - 2);
    auto window = model->rows.mid(start, last + 7 - start);
    if (model->mode() == "bookmarks")
        for (auto &row : window) row = mediaRow(row.toMap());
    media->prefetchImages(account, window, first - start, last - start, previews);
}

QStringList Backend::videoWindow(int first, int last) const {
    QStringList sources;
    const auto *model = currentColumn();
    if (!loggedIn() || !model->canPrefetch(first)) return sources;
    last = qBound(first, last, qMin(first + 64, model->rowCount() - 1));
    auto clip = [&](const QVariantMap &row) {
        if (row.value("hls").toBool()) return;
        const auto url = row.value("clip").toString();
        if (!url.isEmpty() && !sources.contains(url)) sources.append(url);
    };
    auto append = [&](int i) {
        const auto row = mediaRow(get(i));
        if (row.contains("gap") || row.contains("notification") || row.contains("mutedText")) return;
        clip(row);
        for (const auto &value : row.value("blocks").toList()) {
            const auto block = value.toMap();
            if (block.value("type") != "video" || block.value("hls").toBool()) continue;
            const auto url = block.value("key").toString();
            if (!sources.contains(url)) sources.append(url);
        }
        for (const auto &quote : row.value("quotes").toList()) clip(quote.toMap());
    };
    for (int i = first; i <= last + 12 && i < model->rowCount(); ++i) append(i);
    for (int i = first - 1; i >= 0 && i >= first - 2; --i) append(i);
    return sources;
}
