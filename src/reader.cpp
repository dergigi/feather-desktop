#include "replyspam.h"
#include "reader.h"
#include "profilesweep.h"
#include "blossom.h"
#include "hashtags.h"
#include "topicfilters.h"
#include "issues.h"
#include "delivery.h"
#include "reportdelivery.h"
#include "publisher.h"
#include "linklayout.h"
#include "embeds.h"
#include "collections.h"
#include "engagement.h"
#include "content.h"
#include "polls.h"

#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QHostAddress>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>

namespace {
constexpr int activityStep = 16;
// Keep the first visible alert near the start of the lookup window.
constexpr int notificationStep = 8;
// Leave room for the visible cards and twelve upcoming clips before
// advancing the 24-entry bookmark window.
constexpr int bookmarkStep = 8;
const QUrl zapstore("wss://relay.zapstore.dev");

// The ordinary activity batch may mix app comments with unrelated notes and
// includes a signed-in author filter. Build a separate, public catalog scope.
struct AppActivity {
    QJsonArray ids, addresses, actions;

    void watch(const Nostr::Event &event, const Engagement::Events &events, const QSet<QString> &muted) {
        if (!event.appDiscussion() || ids.contains(event.id)) return;
        ids.append(event.id);
        const auto &address = event.kind == 32267 ? event.address : event.rootAddress;
        if (address.startsWith("32267:") && address.toUtf8().size() <= 512
            && !muted.contains(address.section(':', 1, 1)) && !addresses.contains(address))
            addresses.append(address);
        for (const auto *action : events) {
            if (actions.size() == 128) break;
            actions.append(action->id);
        }
    }

    void subscribe(RelayFilters::Filters &filters, QHash<QUrl, QSet<QString>> &special) const {
        if (ids.isEmpty()) return;
        auto &names = special[zapstore];
        QJsonArray deletions = ids;
        for (const auto &id : actions) deletions.append(id);
        QJsonArray requests{
            QJsonObject{{"kinds", QJsonArray{1, 1111, 1244}}, {"#e", ids}, {"limit", 300}},
            QJsonObject{{"kinds", QJsonArray{1111}}, {"#E", ids}, {"limit", 128}},
            QJsonObject{{"kinds", QJsonArray{6, 7, 16}}, {"#e", ids}, {"limit", 300}},
            QJsonObject{{"kinds", QJsonArray{9735}}, {"#e", ids}, {"limit", 300}},
            QJsonObject{{"kinds", QJsonArray{5}}, {"#e", deletions}, {"limit", 256}}
        };
        filters.insert("app-activity", requests);
        names.insert("app-activity");
        if (addresses.isEmpty()) return;
        // An older Zapstore comment may name just the uppercase root scope,
        // with no e tag at all. Query these addresses on base relays too.
        filters.insert("app-comments", {
            QJsonObject{{"kinds", QJsonArray{1111}}, {"#A", addresses}, {"limit", 200}},
            QJsonObject{{"kinds", QJsonArray{1111}}, {"#a", addresses}, {"limit", 200}},
            QJsonObject{{"kinds", QJsonArray{5}}, {"#a", addresses}, {"limit", 256}}
        });
        names.insert("app-comments");
    }
};

constexpr auto maxPolls = 12;
constexpr auto maxBallotBytes = 2 * 1024 * 1024;
constexpr auto maxEvent = 512 * 1024;
constexpr auto maxSources = 2 * 1024 * 1024;
constexpr int maxCachedEvents = 4096;
constexpr auto maxCache = 12 * 1024 * 1024;
// Do not include authenticated relay endpoints in public links or signatures.
QString relayHint(const QUrl &url) {
    const auto host = url.host();
    if (!url.isValid() || url.scheme() != "wss" || !url.userInfo().isEmpty() ||
        url.hasQuery() || url.hasFragment() || (!url.path().isEmpty() && url.path() != "/") ||
        !host.contains('.') || host.endsWith('.') || host.endsWith(".local") || host.endsWith(".internal")
        || host == "damus.io" || host.endsWith(".damus.io") || !QHostAddress(host).isNull()) return {};
    const auto value = url.toString(QUrl::FullyEncoded);
    return value.size() <= 240 ? value : QString();
}

QString profileWebsite(QString value) {
    value = value.trimmed();
    if (value.isEmpty() || value.size() > 2048 || value.contains('\\')) return {};
    for (const auto c : value)
        if (c.isSpace() || !c.isPrint()) return {};
    if (!value.contains("://")) value.prepend("https://");
    const QUrl url(value, QUrl::StrictMode);
    if (!url.isValid() || (url.scheme() != "https" && url.scheme() != "http")
        || url.host().isEmpty() || url.authority().contains('@') || !url.userInfo().isEmpty()) return {};
    return url.toString(QUrl::FullyEncoded);
}

// Retain one overflow character so the verifier rejects overlong claims
// instead of checking a different, truncated address.
QString identityClaim(const QJsonObject &metadata) {
    return metadata["nip05"].toString().trimmed().left(321);
}

QString safeImage(const QString &s) {
    if (s.startsWith("blossom:")) return Blossom::Source(s).valid() ? s : QString();
    const QUrl url(s, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty() || !url.userInfo().isEmpty()
        || url.port(443) != 443 || s.size() > 2048)
        return {};
    return url.toString(QUrl::FullyEncoded);
}
QJsonArray authorsFilter(const QStringList &keys, QJsonObject filter) {
    QJsonArray filters;
    for (int i = 0; i < keys.size(); i += 500) {
        filter["authors"] = QJsonArray::fromStringList(keys.mid(i, 500));
        filters.append(filter);
    }
    return filters;
}
QStringList sorted(const QSet<QString> &values) {
    auto result = values.values();
    result.sort();
    return result;
}

QJsonObject signedFields(const Nostr::Event &event) {
    QJsonObject original;
    for (const auto *key : {"id", "pubkey", "created_at", "kind", "tags", "content", "sig"})
        original.insert(key, event.raw.value(key));
    return original;
}

int notificationType(const Nostr::Event &event) {
    if (event.kind == 7) return 2;
    if (!event.zap.isEmpty()) return 4;
    if (event.kind == 6 || event.kind == 16) return 8;
    return event.parent.isEmpty() && event.parentAddress.isEmpty() && event.kind == 1 ? 16 : 1;
}

QJsonArray zapFilters(const QStringList &authors, int limit, qint64 until = 0) {
    const auto batch = QJsonArray::fromStringList(authors);
    const auto request = [&](int kind, const QString &field) {
        QJsonObject filter{{"kinds", QJsonArray{kind}}, {field, batch}, {"limit", limit}};
        if (until) filter["until"] = until;
        return filter;
    };
    return {request(9735, "#p"), request(9735, "#P"), request(9321, "authors"), request(9321, "#p")};
}

bool newer(const Nostr::Event &a, const Nostr::Event &b) {
    return a.time == b.time ? a.id < b.id : a.time > b.time;
}
}

Reader::Reader(QString path, QList<QUrl> urls) : directory(path), relays(urls) {
    reports = new ReportDelivery(this);
    connect(reports, &ReportDelivery::result, this, &Reader::reportResult);
    delivery = new Delivery(this);
    connect(delivery, &Delivery::changed, this, [this] {
        if (!batch->isActive()) batch->start(40);
    });
    connect(delivery, &Delivery::accepted, this, [this](const QString &id, const QUrl &url) {
        if (rememberRelay(id, url) && !batch->isActive()) batch->start(100);
        if (delivery->pending(id)) save();
    });
    pool = new RelayPool(this);
    profileSweep = new ProfileSweep(this);
    connect(profileSweep, &ProfileSweep::received, this, &Reader::receive);
    connect(profileSweep, &ProfileSweep::finished, this, [this] {
        if (active && !batch->isActive()) batch->start(45);
    });
    blossom = new Blossom::Directory(this);
    connect(pool, &RelayPool::ended, blossom, &Blossom::Directory::ended);
    connect(blossom, &Blossom::Directory::changed, this, [this] {
        if (active && !batch->isActive()) batch->start(40);
    });
    connect(pool, &RelayPool::received, this, &Reader::receive);
    connect(pool, &RelayPool::changed, this, [this] {
        if (active && !batch->isActive()) batch->start(120);
    });
    lookupClock.start();
    // Give each burst of verified events one trailing discovery pass. Unlike
    // relay discovery, this timer never requests events or polls an idle feed.
    feedDiscovery = new QTimer(this);
    feedDiscovery->setSingleShot(true);
    feedDiscovery->setTimerType(Qt::PreciseTimer);
    feedDiscovery->setInterval(5000);
    connect(feedDiscovery, &QTimer::timeout, this, [this] {
        if (!active || !feedDirty) return;
        for (const int id : visibleColumns) {
            const auto &pane = column(id);
            if (pane.mode == "notifications" || pane.target.isEmpty()) return update();
        }
    });
    suspend = new QTimer(this);
    suspend->setSingleShot(true);
    connect(suspend, &QTimer::timeout, this, [this] {
        if (!active) pool->reconcile({});
    });
    discovery = new QTimer(this);
    discovery->setInterval(30000);
    connect(discovery, &QTimer::timeout, this, &Reader::refreshRoutes);
    verifier = new ZapVerifier(this);
    connect(verifier, &ZapVerifier::changed, this, [this] {
        if (!batch->isActive()) batch->start(65);
    });
    sourceFlush = new QTimer(this);
    sourceFlush->setSingleShot(true);
    connect(sourceFlush, &QTimer::timeout, this, [this] { sources.flush(); });
    flush = new QTimer(this);
    flush->setSingleShot(true);
    connect(flush, &QTimer::timeout, this, &Reader::save);
    replySpam = new ReplySpam(this);
    connect(replySpam, &ReplySpam::changed, this, [this] {
        if (!batch->isActive()) batch->start(40);
    });
    batch = new QTimer(this);
    batch->setSingleShot(true);
    connect(batch, &QTimer::timeout, this, &Reader::update);
}

Reader::Column::Column(int id, Reader *reader) : id(id) {
    for (auto *timer : {&lookupDeadline, &topicDiscovery, &historyDeadline, &opening}) {
        timer->setParent(reader);
        timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, reader, &Reader::update);
    }
}

void Reader::Column::requestHistory(qint64 boundary) {
    lastBoundary = boundary;
    until = boundary - 1;
    historyDeadline.start(12000);
}

void Reader::setColumns(QList<int> visible, int focused) {
    visible.removeIf([](int id) { return id < 0 || id >= MaxColumns; });
    std::sort(visible.begin(), visible.end());
    visible.erase(std::unique(visible.begin(), visible.end()), visible.end());
    if (!visible.contains(focused) || (visible == visibleColumns && focused == focusedColumn)) return;
    if (focusedColumn != focused) profileSweep->reset();
    focusedColumn = focused;
    visibleColumns = std::move(visible);
    // Coalesce the initial visits and repeated resize notifications.
    if (!account.isEmpty()) batch->start(30);
}

void Reader::visit(int serial, QString key, QString page, QString argument, Nostr::Reference ref, bool allowSensitive, int id, int depth, QString pageStart, QVariantMap expansion) {
    if (id < 0 || id >= MaxColumns || !Nostr::isId(key)) return;
    if (!account.isEmpty() && account != key) stop();
    if (id == focusedColumn) profileSweep->reset();
    auto &pane = column(id);
    pane.generation = serial;
    if (account.isEmpty()) {
        account = key;
        sensitive = allowSensitive;
        blossom->session(account);
        fileName = directory + "/" + key + ".json";
        deletions.open(directory, account);
        activityStore.open(directory, account);
        sources.open(directory, account);
        delivery->open(directory, account);
        read(pane, page == "home" && argument.isEmpty() && !depth);
        for (const auto &event : delivery->records()) {
            const auto context = delivery->context(event.id);
            if (!context.isEmpty() && !cache.contains(context["id"].toString())) {
                const auto parent = Nostr::verify(context);
                if (!parent.id.isEmpty()) retain(parent);
            }
            // The journal verifies each signed event at load. Only a recorded
            // delivery of this exact ID settles it, even after timeline eviction.
            const bool seen = !sources.value(event.id).isEmpty();
            retain(event);
            if (seen) delivery->acknowledge(event.id);
        }
        if (active) discovery->start();
    }
    const bool refresh = pane.mode == page && pane.target == argument;
    if (!refresh) pane.voterPoll.clear();
    if (page == "home" || page == "profile") pane.homeFeed.begin(argument, refresh);
    if (refresh) {
        if (argument.isEmpty() || page == "notifications") feedDiscovery->stop();
        if (argument.isEmpty() && page == "home") discoveryUntil = 0;
        const bool profile = page != "thread" && page != "search" && Nostr::isId(argument);
        pool->refreshFeed(pane.id, page == "thread" ? argument : QString(),
                          profile ? relayBook.lists().value(argument).write : QList<QUrl>{});
    }
    pane.topicDiscovery.stop();
    if (!refresh && argument.startsWith('#') && page != "search") pane.topicDiscovery.start(250);
    pane.refreshing = refresh && page != "lookup" && page != "saved" && page != "search";
    if (pane.refreshing) {
        // Explicit refresh returns to the recent window. A normal Back
        // navigation keeps the larger page that held the saved anchor.
        pane.pages.remove(pane.mode + "/" + pane.target);
        pane.recentPages.removeOne(pane.mode + "/" + pane.target);
    } else if (!pane.mode.isEmpty() && pane.page.depth > 80) {
        const auto key = pane.mode + "/" + pane.target;
        pane.recentPages.removeOne(key);
        pane.recentPages.append(key);
        if (pane.recentPages.size() > 32) pane.pages.remove(pane.recentPages.takeFirst());
        pane.pages.insert(key, pane.page);
    }
    pane.tagSince = QDateTime::currentSecsSinceEpoch() - 86400;
    pane.historyDeadline.stop();
    pane.opening.start(12000);
    pane.lastBoundary = pane.visibleBoundary = 0;
    pane.emptyPages = 0;
    pane.cachedPage = false;
    if (!refresh && page == "home") ++discoveryPage;
    if (!refresh) pane.expanded.clear();
    pane.gapActions.clear();
    pane.requestedGap.clear();
    pane.lookupDeadline.stop();
    pane.missingSince.clear();
    pane.exhausted.clear();
    if (page == "thread") {
        if (threads.touch(argument) && !flush->isActive()) flush->start(1800);
        if (argument.contains(':')) {
            const auto retained = activityStore.lookup({argument}, cache, deletions);
            for (const auto &event : retained) retain(event);
        }
        QString id = argument;
        for (int i = 0; i < 32 && Nostr::isId(id); ++i) {
            restoreNote(pane, id);
            const auto event = cache.value(id);
            if (event.id.isEmpty() || event.parent == id) break;
            id = event.parent;
        }
        // Restore the graph before projecting rows so a saved selection
        // inside a previously expanded branch can be located immediately.
        if (!refresh || !expansion.isEmpty()) pane.threadVisit = {};
        if (!expansion.isEmpty()) {
            auto &state = pane.threadVisit;
            state.depth = qBound(31, expansion.value("ancestors").toInt(), 255);
            const auto branches = expansion.value("branches").toStringList();
            for (const auto &id : branches.last(qMin<qsizetype>(64, branches.size())))
                if (Nostr::isId(id) && !state.branches.contains(id)) state.branches.append(id);
        }
    }
    pane.mode = page;
    pane.target = argument;
    if (ref.kindHint == 32267 || !ref.relays.isEmpty() || !ref.author.isEmpty()) {
        pointerOrder.removeOne(pane.target);
        pointerOrder.append(pane.target);
        pointers.insert(pane.target, ref);
        if (pointerOrder.size() > 24) pointers.remove(pointerOrder.takeFirst());
    }
    if (!refresh || page != "thread") {
        pane.focus = 0;
        pane.bookmarkList.clear();
        pane.bookmarkStart = 0;
    }
    const int initialDepth = pane.mode == "home" && pane.target.isEmpty() ? HomeFeed::window : Column::pageSize;
    pane.page = pane.pages.value(pane.mode + "/" + pane.target, {initialDepth, {}});
    pane.advanceBefore = 0;
    pane.photoOrder.clear();
    pane.gridCapacity = 0;
    if (!refresh && depth == Column::timelineLimit && pane.mode != "notifications"
        && Nostr::isId(pageStart) && pageStart != pane.page.first)
        pane.page = {depth, pageStart};
    // A cached scroll anchor may be several pages below the initial window.
    if (!refresh && depth > pane.page.depth)
        pane.page.depth = qMin(depth, pane.maximum());
    if (pane.mode == "repository") {
        pane.page.depth = pane.target.section('/', 1, 1).toInt();
        pane.issueBrowser.open(pane.target.section('/', 2), cache);
    }
    pane.until = 0;
    if (id == focusedColumn) update();
    else batch->start(10);
}

void Reader::watchAudio(const QString &owner, const QString &id) {
    if (owner != account || audioId == id) return;
    audioId = Nostr::isId(id) ? id : QString{};
    update();
}

void Reader::inspectNote(QString id) {
    column(focusedColumn).expanded = Nostr::isId(id) ? id : QString();
    if (!account.isEmpty()) update();
}

void Reader::reachable(bool enabled) {
    delivery->reachable(enabled);
}

void Reader::foreground(bool enabled) {
    delivery->foreground(enabled);
    active = enabled;
    if (!enabled) {
        verifier->pause();
        discovery->stop();
        profileSweep->pause();
        pool->pauseDiscovery();
        suspend->start(15000);
    } else if (!account.isEmpty()) {
        suspend->stop();
        discovery->start();
        if (!batch->isActive()) batch->start(250);
    }
}

void Reader::setDeliveryRecovery(const QString &owner, bool enabled) {
    if (account == owner) delivery->setRecovery(enabled);
}

void Reader::stop() {
    delivery->setRecovery(false);
    stopReading();
    sources.close();
    delivery->close();
}

void Reader::shutdown(const QString &owner, bool retry) {
    if (owner.isEmpty() || owner != account) return stop();
    // The UI, signer and wallet are gone. Only the publisher and its
    // acknowledgement log should be active during the last window.
    delivery->disconnect(this);
    active = false;
    stopReading();
    connect(delivery, &Delivery::accepted, this, [this](const QString &id, const QUrl &url) {
        if (sources.record(id, url)) sources.flush();
    });
    if (!retry || !delivery->handOff()) delivery->finishAfterClose();
    sources.close();
    delivery->close();
}

void Reader::stopReading() {
    columns.clear();
    visibleColumns = {0};
    focusedColumn = 0;
    detectedMedia.clear();
    audioId.clear();
    verifier->reset();
    batch->stop();
    feedDiscovery->stop();
    feedDirty = false;
    activeHashtagList.clear();
    discovery->stop();
    suspend->stop();
    blossom->session({});
    profileSweep->reset();
    pool->reset();
    base.clear();
    seedOffset = 0;
    foundPersonal = false;
    if (flush->isActive())
        save();
    flush->stop();
    reports->close();
    delete rebroadcastJob;
    rebroadcastJob = nullptr;
    activityStore.close();
    emojiCollection = {};
    deletions.close();
    threads = {};
    account.clear();
    highlights.clear();
    cache.clear();
    relayBook = {};
    pointers.clear();
    pointerOrder.clear();
    sourceFlush->stop();
    legacySources = {};
    ballots.clear();
    pollOrder.clear();
    bytesHeld = 0;
    profiles.clear();
    following.clear();
    replySpam->reset();
    decrypted.clear();
    activeMuteList.clear();
    pendingMutes.clear();
    pendingWords.clear();
    mutedText.clear();
    sensitive = false;
    categories.clear();
    discoveryUntil = 0;
    recentProfiles.clear();
    visibleContacts.clear();
    splitKeys.clear();
    discoveryPage = 0;
    saved.clear();
    order.clear();
    cacheProblem.clear();
}

void Reader::read(Column &pane, bool home) {
    QFile file(fileName);
    if (!file.exists())
        return;
    if (!file.open(QIODevice::ReadOnly)) {
        cacheProblem = tr("Feather couldn’t open the local timeline cache.");
        return;
    }
    if (file.size() > maxCache + RelayBook::maxBytes + maxSources + maxEvent + maxPolls * maxBallotBytes) {
        cacheProblem = tr("The local timeline cache exceeds the size limit.");
        return;
    }
    const auto o = QJsonDocument::fromJson(file.readAll()).object();
    if (!o["events"].isArray()) {
        cacheProblem = tr("Feather couldn’t read the local timeline cache.");
        return;
    }
    const auto records = o["events"].toArray();
    const auto checked = home ? initialHome(pane, records, o["saved"].toArray()) : QHash<qsizetype, Nostr::Event>{};
    threads.load(o["threads"].toArray());
    for (qsizetype i = 0; i < records.size(); ++i) {
        const auto known = checked.constFind(i);
        const auto event = known == checked.cend() ? Nostr::verify(records.at(i).toObject()) : known.value();
        if (!event.id.isEmpty())
            retain(event);
    }
    relayBook.read(o["relayLists"].toArray());
    // Before 0.23, the timeline stored up to five observed origins per
    // event. Only import entries whose signed event survived verification.
    legacySources = o["sources"].toObject();
    bool migrated = true;
    int count = 0;
    for (auto it = legacySources.constBegin(); it != legacySources.constEnd(); ++it) {
        if (!cache.contains(it.key())) continue;
        const auto entries = it.value().toArray();
        for (int i = qMin<int>(entries.size(), 12) - 1; i >= 0; --i) {
            const auto url = QUrl(entries.at(i).toString(), QUrl::StrictMode);
            if (relayHint(url).isEmpty() || !sources.record(it.key(), url)) continue;
            if (++count % 128 == 0 && !sources.flush()) migrated = false;
        }
    }
    if (sources.flush() && migrated) legacySources = {};
    for (const auto &item : o["ballots"].toArray()) {
        const auto event = Nostr::verify(item.toObject());
        if (event.kind == 1018 && !event.id.isEmpty()) retain(event);
    }
    for (const auto &item : o["partialPolls"].toArray())
        if (ballots.contains(item.toString())) ballots[item.toString()].partial = true;
    for (const auto &item : o["saved"].toArray())
        if (cache.contains(item.toString()) && saved.size() < 100)
            saved.insert(item.toString());
    prune();
}

void Reader::save() {
    if (account.isEmpty()) return;
    if (cache.size() > maxCachedEvents) prune();
    activityStore.flush();
    sources.flush();
    deletions.save();
    if (cacheError())
        return;
    QJsonArray events;
    // A large outbox must never make the separate timeline cache unreadable.
    // Pinned records beyond its budget are restored from the journal.
    qint64 size = 0;
    for (int pass = 0; pass < 2; ++pass) {
        for (const auto &id : std::as_const(order)) {
            const auto &event = cache.value(id);
            if (int(delivery->pinned(id)) != pass || size + event.bytes > maxCache) continue;
            events.append(event.raw);
            size += event.bytes;
        }
    }
    QJsonArray votes, partial;
    for (const auto &id : std::as_const(pollOrder)) {
        const auto group = ballots.constFind(id);
        if (group->partial) partial.append(id);
        for (const auto &response : group->events)
            votes.append(response.raw);
    }
    const auto bytes = QJsonDocument(QJsonObject{{"events", events}, {"threads", threads.save()}, {"relayLists", relayBook.save()}, {"sources", legacySources}, {"ballots", votes}, {"partialPolls", partial},
        {"saved", QJsonArray::fromStringList(saved.values())}}).toJson(QJsonDocument::Compact);
    QSaveFile file(fileName);
    if (!QDir().mkpath(directory) || !file.open(QIODevice::WriteOnly)
        || file.write(bytes) != bytes.size() || !file.commit()) {
        cacheProblem = tr("Feather couldn’t save the local timeline cache. Check disk space and write permissions.");
        update();
    }
}

void Reader::refreshRoutes() {
    if (!active || account.isEmpty() || relays.isEmpty()) return;
    if (!foundPersonal || !pool->online(base)) seedOffset = (seedOffset + 4) % relays.size();
    if (following.size() > 200 && std::any_of(visibleColumns.cbegin(), visibleColumns.cend(), [this](int id) {
            const auto &pane = column(id);
            return pane.mode == "home" && pane.target.isEmpty();
        })) ++discoveryPage;
    update();
}

bool Reader::rememberRelay(const QString &id, const QUrl &url) {
    if (!sources.record(id, url)) return false;
    if (!sourceFlush->isActive()) sourceFlush->start(1000);
    return true;
}

void Reader::receive(QUrl url, QString sub, QJsonObject raw, QJsonArray request) {
    if (raw["kind"].toInt() == 10063) {
        if (sub.startsWith("blossom-")) {
            const auto event = Nostr::verify(raw);
            if (!event.id.isEmpty()) rememberRelay(event.id, url);
            blossom->observe(event);
        }
        return;
    }
    if (raw["kind"].toInt() == 10002 && raw["pubkey"] != account) {
        if (relayBook.knows(raw)) {
            rememberRelay(raw["id"].toString(), url);
            return;
        }
        const auto list = Nostr::verify(raw);
        if (!list.id.isEmpty()) rememberRelay(list.id, url);
        if (relayBook.remember(list)) {
            if (!flush->isActive()) flush->start(1800);
            if (!batch->isActive()) batch->start(300);
        }
        return;
    }
    const bool vote = sub.startsWith("vote-");
    if (vote != (raw["kind"].toInt() == 1018)) return;
    QString pollId;
    if (vote) {
        const auto filter = request.at(0).toObject();
        pollId = filter["#e"].toArray().at(0).toString();
        const auto group = ballots.constFind(pollId);
        if (group != ballots.cend()) {
            const auto known = group->events.constFind(raw["id"].toString());
            if (known != group->events.cend()) {
                if (signedFields(*known) == raw) rememberRelay(known->id, url);
                return;
            }
        }
        const auto at = raw["created_at"].toInteger();
        if (at < filter["since"].toInteger() || (filter.contains("until") && at > filter["until"].toInteger())) return;
    }
    const auto known = cache.constFind(raw["id"].toString());
    if (known != cache.cend()) {
        if (signedFields(*known) != raw) return;
        const auto id = known->id;
        // Preserve relay hints for the next projection. Another copy of a
        // cached note alone needs no timeline rebuild.
        rememberRelay(id, url);
        if (delivery->pending(id)) {
            save();
            delivery->acknowledge(id);
            if (!batch->isActive()) batch->start(40);
        }
        return;
    }
    const auto event = Nostr::verify(raw);
    if (event.id.isEmpty())
        return;
    if (sub == "discover-public" && !event.recipe && !(event.kind == 1 && Hashtags::matches(event))) return;
    if (vote && event.parent != pollId) return;
    retain(event);
    rememberRelay(event.id, url);
    if (!flush->isActive())
        flush->start(1800);
    const auto &target = column(focusedColumn).target;
    const bool scoped = (sub == "feed" || sub.startsWith("older"))
        && (target.startsWith('#') || Nostr::isId(target));
    const int delay = scoped ? 45 : 180;
    if (!batch->isActive() || batch->remainingTime() > delay) batch->start(delay);
}

void Reader::unlock(QString eventId, QJsonArray privateTags) {
    const auto event = cache.constFind(eventId);
    if (event == cache.cend() || event->author != account || event->text.trimmed().isEmpty()
        || (event->kind != 10000 && event->kind != 10015 && event->kind != 30000)
        || privateTags.size() > 5000 || QString::fromUtf8(QJsonDocument(privateTags).toJson(QJsonDocument::Compact)).size() > 262144)
        return;
    for (const auto &entry : std::as_const(privateTags)) {
        if (!entry.isArray()) return;
        for (const auto &field : entry.toArray()) if (!field.isString()) return;
    }
    // Never modify the verified event or write plaintext to the cache.
    decrypted.insert(eventId, privateTags);
    mutedText.clear();
    feedDiscovery->stop();
    update();
}

void Reader::searchNotifications(QString query) {
    auto &pane = column(focusedColumn);
    query = query.trimmed().left(256);
    if (query == pane.notificationQuery) return;
    pane.notificationQuery = query;
    if (pane.mode == "notifications") update();
}

void Reader::focusVoters(int serial, QString poll, int first, int count) {
    auto &pane = column(focusedColumn);
    if (serial != pane.generation || account.isEmpty() || !Nostr::isId(poll)
        || first < 0 || first >= Polls::maxResponses || count < 0 || count > 24) return;
    if (!count && pane.voterPoll != poll) return;
    if (pane.voterPoll == poll && pane.voterStart == first && pane.voterCount == count) return;
    pane.voterPoll = count ? poll : QString();
    pane.voterStart = first;
    pane.voterCount = count;
    if (!batch->isActive()) batch->start(100);
}

void Reader::focusBookmarks(QString list, int first) {
    auto &pane = column(focusedColumn);
    if (account.isEmpty() || pane.mode != "thread" || !Nostr::isId(list) || first < 0 || first >= 5000) return;
    if (pane.bookmarkList == list && pane.bookmarkStart == first) return;
    pane.bookmarkList = list;
    pane.bookmarkStart = first;
    if (!batch->isActive()) batch->start(100);
}

void Reader::requestContacts(QStringList keys) {
    if (account.isEmpty() || visibleContacts == keys) return;
    visibleContacts = keys.mid(0, 48);
    if (!batch->isActive()) batch->start(100);
}

void Reader::requestSplitProfiles(const QString &owner, QStringList keys) {
    if (owner.isEmpty() || owner != account) return;
    keys.removeIf([](const QString &key) { return !Nostr::isId(key); });
    keys.removeDuplicates();
    if (keys == splitKeys) return;
    splitKeys = std::move(keys);
    if (!batch->isActive()) batch->start(40);
}

void Reader::detected(QString owner, QString url, QString source, QString mime) {
    if (owner == account && !owner.isEmpty() && detectedMedia.remember(url, source, mime)
        && !batch->isActive()) batch->start(60);
}

void Reader::forgetMedia() {
    if (detectedMedia.clear() && !batch->isActive()) batch->start(40);
}

void Reader::showSensitive(bool enabled) {
    if (sensitive == enabled) return;
    sensitive = enabled;
    feedDiscovery->stop();
    update();
}

void Reader::profileObserved(const QString &owner, const QString &id, const QUrl &relay) {
    if (!account.isEmpty() && owner == account) rememberRelay(id, relay);
}

void Reader::cacheProfile(const QJsonObject &raw) {
    if (account.isEmpty()) return;
    const auto event = Nostr::verify(raw);
    if (event.kind != 0 || event.id.isEmpty()) return;
    retain(event);
    if (!flush->isActive()) flush->start(1800);
}

void Reader::rebroadcast(quint64 session, const QString &owner, const QJsonObject &note) {
    if (owner.isEmpty() || owner != account || rebroadcastJob) return;
    relayBook.expire();
    auto writers = relayBook.lists().value(owner).write;
    // A write-only relay can decline subscriptions and still accept posts.
    if (writers.isEmpty()) {
        const auto unavailable = pool->unavailable();
        writers = relays;
        writers.removeIf([&](const QUrl &url) { return unavailable.contains(url); });
        writers = writers.mid(0, 4);
    }
    if (writers.isEmpty() || qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT"))
        return emit rebroadcastResult(session, note["id"].toString(), tr("No available publishing relays."));

    // One explicit attempt, independent of signed outbox delivery and retries.
    rebroadcastJob = new Publisher(this);
    connect(rebroadcastJob, &Publisher::accepted, this, [this](const QString &id, const QUrl &url) {
        if (rememberRelay(id, url) && !batch->isActive()) batch->start(100);
    });
    connect(rebroadcastJob, &Publisher::finished, this, [this, session](const QString &id, bool confirmed) {
        rebroadcastJob->deleteLater();
        rebroadcastJob = nullptr;
        emit rebroadcastResult(session, id, confirmed ? QString() : tr("No relay confirmed the rebroadcast."));
    });
    rebroadcastJob->rebroadcast(note, writers.mid(0, Publisher::maxWriters));
}

void Reader::sendReport(quint64 session, QString owner, QString actor, QString reason, QString content, QJsonObject event) {
    if (owner.isEmpty() || owner != account) return;
    reports->send(session, directory, owner, actor, reason, content, event);
}

void Reader::enqueue(QJsonObject raw, QJsonObject context) {
    const auto event = Nostr::verify(raw);
    if (event.id.isEmpty() || event.author != account) {
        emit queued(raw["id"].toString(), false);
        return;
    }
    if (context.isEmpty() && cache.contains(event.parent)) context = signedFields(cache.value(event.parent));
    if (!delivery->enqueue(event, context)) {
        emit queued(event.id, false);
        return;
    }
    retain(event);
    if (!flush->isActive()) flush->start(1800);
    // Publish the signed state before the UI drops its pending reaction.
    update();
    emit queued(event.id, true);
}

void Reader::published(const QJsonObject &raw, const QUrl &accepted) {
    if (account.isEmpty()) return;
    auto event = Nostr::verify(raw);
    if (event.id.isEmpty() || event.author != account) return;
    const bool observed = event.kind == 1621 && !accepted.isEmpty() && rememberRelay(event.id, accepted);
    if (cache.contains(event.id) && !observed) return;
    retain(std::move(event));
    if (!flush->isActive()) flush->start(1800);
    update();
}

void Reader::retain(Nostr::Event event) {
    if (event.kind == 5) deletions.put(event);
    if (event.kind == 9734) return; // Only used to verify a receipt's nested request.
    if (event.kind == 1018) {
        // Busy polls must not evict the timeline or the account's contact list.
        pollOrder.removeOne(event.parent);
        pollOrder.append(event.parent);
        if (pollOrder.size() > maxPolls) ballots.remove(pollOrder.takeFirst());
        auto &group = ballots[event.parent];
        if (group.events.contains(event.id)) return;
        group.events.insert(event.id, event);
        group.ordered.insert({-event.time, event.id}, event.id);
        group.bytes += event.bytes;
        while (group.events.size() > Polls::maxResponses || group.bytes > maxBallotBytes) {
            group.partial = true;
            group.bytes -= group.events.take(group.ordered.last()).bytes;
            group.ordered.erase(std::prev(group.ordered.end()));
        }
        return;
    }
    if (cache.contains(event.id)) return;
    if (Content::accountList(event) && event.kind != 3 && event.author != account) return;
    if (event.kind == 17 && !Content::displayable(event)) return;
    if (event.kind == 0 || event.kind == 10003 || Content::accountList(event) || event.kind == 30000 || event.kind == 30003) {
        for (auto it = cache.begin(); it != cache.end(); ++it) {
            if (it->author != event.author || it->kind != event.kind || it->address != event.address)
                continue;
            if (!newer(event, *it))
                return;
            decrypted.remove(it.key());
            order.removeOne(it.key());
            bytesHeld -= it->bytes;
            cache.erase(it);
            break;
        }
    }
    if (event.kind == 6 || event.kind == 16) {
        if (event.parent.isEmpty()) return;
        if (!cache.contains(event.parent) && !event.text.isEmpty()) {
            const auto inner = Nostr::verify(QJsonDocument::fromJson(event.text.toUtf8()).object());
            if (Content::readable(inner.kind) && inner.id == event.parent && (event.kind == 16 || inner.kind == 1)) retain(inner);
        }
    }
    for (auto &[id, pane] : columns) pane.issueBrowser.observe(event);
    activityStore.observe(event);
    bytesHeld += event.bytes;
    order.append(event.id);
    cache.insert(event.id, event);
    if (event.kind != 0) feedDirty = true;
    // Amortize eviction across a relay burst. update() and save() trim
    // the short overflow before projecting or writing a snapshot.
    if (cache.size() >= maxCachedEvents + 128 || bytesHeld > maxCache)
        prune();
}

void Reader::prune() {
    const auto now = QDateTime::currentSecsSinceEpoch();
    qint64 bytes = 0;
    int count = 0, podcastReactions = 0;
    QHash<int, int> boundedCounts;
    auto recent = threads.protectedIds(cache);
    QSet<QString> pageIds, pageAuthors;
    for (int id : std::as_const(visibleColumns)) {
        pageIds.unite(column(id).pageIds);
        pageAuthors.unite(column(id).pageAuthors);
    }
    const auto protectedPost = [&](const Nostr::Event &event) {
        if (event.kind == 0 ? pageAuthors.contains(event.author) : pageIds.contains(event.id)) return true;
        return std::any_of(visibleColumns.cbegin(), visibleColumns.cend(), [&](int id) {
            return column(id).homeFeed.protects(event);
        });
    };
    for (const auto &id : std::as_const(emojiCollection.sources)) recent.insert(id);
    // Preserve signed list versions even if saved notes fill the cache.
    QStringList priorities[4];
    for (auto it = order.crbegin(); it != order.crend(); ++it) {
        const auto &id = *it;
        const auto &event = *cache.constFind(id);
        const bool owner = event.author == account && (event.kind == 0 || Content::accountList(event));
        const bool keep = recent.contains(id) || protectedPost(event);
        const int priority = (owner || id == audioId) ? 0 : saved.contains(id) ? 1 : keep && !deletions.hides(event) ? 2 : 3;
        priorities[priority].append(id);
    }
    for (const auto &group : priorities) {
        for (const auto &id : group) {
            const auto &event = *cache.constFind(id);
            const auto size = event.bytes;
            if (delivery->pinned(id) && !(event.expires && event.expires <= now)) {
                if (bytes + size <= maxCache) bytes += size;
                ++count;
                continue;
            }
            const bool bounded = event.kind == 1621 || event.kind == 30617 || event.kind == 31871 || Issues::isStatus(event.kind);
            if ((bounded && ++boundedCounts[event.kind] > 300)
                || (event.kind == 17 && ++podcastReactions > 300) || (event.expires && event.expires <= now) || bytes + size > maxCache || count >= maxCachedEvents) {
                bytesHeld -= size;
                decrypted.remove(id);
                mutedText.remove(id);
                cache.remove(id);
                saved.remove(id);
            } else {
                bytes += size;
                ++count;
            }
        }
    }
    if (order.size() != cache.size())
        order.removeIf([this](const QString &id) { return !cache.contains(id); });
}

QVariantMap Reader::identity(QString key) const {
    return profileIdentity(key, profiles.value(key));
}

QVariantMap Reader::profileIdentity(const QString &key, const QJsonObject &profile) {
    QString name = profile["display_name"].toString().simplified();
    if (name.isEmpty())
        name = profile["name"].toString().simplified();
    if (name.isEmpty())
        name = Nostr::encode(key, true).left(13) + "…";
    return {{"author", key}, {"name", name.left(100)}, {"about", profile["about"].toString().left(2000).remove(QChar::ObjectReplacementCharacter)},
            {"banner", safeImage(profile["banner"].toString())}, {"handle", profile["name"].toString().left(64)},
            {"avatar", safeImage(profile["picture"].toString())}, {"lud06", profile["lud06"].toString().size() <= 8192 ? profile["lud06"].toString() : QString()},
            {"lud16", profile["lud16"].toString().size() <= 8192 ? profile["lud16"].toString() : QString()}};
}

// Embedded posts can be replied to without opening their thread. Give them
// the same verified scope and public hints, without duplicating raw events.
QVariantMap Reader::replyContext(const Nostr::Event &event) const {
    QVariantMap result{{"address", event.address}};
    // Use the same fields as matchesWord, even for translated text and
    // compact quotes whose display copy has already lost its links.
    if (Content::readable(event.kind) && !Content::collection(event.kind)) {
        result.insert("muteBody", event.text);
        result.insert("muteTitle", muteTitle(event));
        const auto preview = Embeds::replyPreview(event.kind, &event);
        result.insert("replyIcon", preview.icon);
        result.insert("replyExcerpt", preview.excerpt);
    }
    result.insert("root", event.root);
    const auto observed = sources.value(event.id);
    // Paths can carry secrets. Keep them out of public hints even when a
    // user can inspect and copy the full observed URL locally.
    QStringList hints;
    for (const auto &relay : observed) {
        const auto hint = relayHint(QUrl(relay));
        if (!hint.isEmpty()) hints << hint;
        if (hints.size() == 2) break;
    }
    // Keep actual provenance separate from advertised fallback hints.
    if (hints.isEmpty() && event.kind == 32267) hints << zapstore.toString();
    if (hints.isEmpty()) {
        for (const auto &url : relayBook.lists().value(event.author).write) {
            const auto hint = relayHint(url);
            if (!hint.isEmpty()) hints << hint;
            if (hints.size() == 2) break;
        }
    }
    result.insert("hints", hints);
    const bool comment = event.kind == 1111 || event.kind == 1244;
    QString rootHint, rootType, external;
    QString rootAuthor = event.rootAuthor, rootKind = event.rootKind;
    QStringList participants;
    for (const auto &tag : event.raw["tags"].toArray()) {
        const auto parts = tag.toArray();
        const auto type = parts.at(0).toString();
        const auto value = parts.at(1).toString();
        if (type == "client" && !result.contains("client")) {
            const auto client = value.left(128).trimmed();
            if (!client.isEmpty()) result.insert("client", client);
        }
        if (event.kind == 1) {
            if (type == "p" && participants.size() < 63 && value != event.author
                && Nostr::isId(value) && !participants.contains(value)) participants << value;
            if (type == "e" && !event.root.isEmpty() && value == event.root) {
                if (rootHint.isEmpty()) rootHint = relayHint(QUrl(parts.at(2).toString(), QUrl::StrictMode));
                if (Nostr::isId(parts.at(4).toString())) rootAuthor = parts.at(4).toString();
            }
        }
        if (comment && rootType.isEmpty() && (type == "E" || type == "A" || type == "I")
            && !value.trimmed().isEmpty()) {
            rootType = type;
            if (type == "I") external = value;
            else rootHint = relayHint(QUrl(parts.at(2).toString(), QUrl::StrictMode));
            if (type == "E" && Nostr::isId(parts.at(3).toString())) rootAuthor = parts.at(3).toString();
        }
    }
    if (!participants.isEmpty()) result.insert("participants", participants);
    if (rootType == "E") {
        const auto known = cache.constFind(event.root);
        if (known != cache.cend()) {
            rootKind = QString::number(known->kind);
            rootAuthor = known->author;
        }
    }
    if (rootHint.isEmpty() && rootType != "I") {
        for (const auto &relay : sources.value(rootType == "A" ? event.rootAddress : event.root)) {
            rootHint = relayHint(QUrl(relay));
            if (!rootHint.isEmpty()) break;
        }
    }
    if (rootHint.isEmpty() && event.rootAddress.startsWith("32267:")) rootHint = zapstore.toString();
    if (comment) result.insert("rootType", rootType);
    if (!external.isEmpty()) result.insert("rootIdentifier", external);
    result.insert("rootHint", rootHint);
    result.insert("rootAddress", event.rootAddress);
    result.insert("rootKind", rootKind);
    result.insert("rootAuthor", rootAuthor);
    return result;
}

QVariantMap Reader::row(Column &pane, const Nostr::Event &event) {
    auto result = identity(event.author);
    result.insert("id", event.id);
    delivery->annotate(result, event.id);
    // Relay-added properties have no signature coverage. Forward only the
    // verified event fields when the user explicitly chooses to repost.
    if (!Content::collection(event.kind) && event.zap.isEmpty()) result.insert("original", signedFields(event));
    result.insert("kind", event.kind);
    result.insert("parent", event.parent);
    result.insert("relays", sources.value(event.id));
    result.insert(replyContext(event));
    result.insert("time", event.time);
    result.insert("text", Content::collection(event.kind) ? QString() : event.text);
    result.insert("photo", safeImage(event.photo));
    const bool detail = pane.mode == "thread" && (pane.target == event.id || pane.target == event.address);
    if (detail) {
        const auto hint = result.value("hints").toStringList().value(0);
        result.insert("pointer", Nostr::publicPointer(event, hint));
        result.insert("canRebroadcast", Publisher::canRebroadcast(event.kind));
    }
    if (detail && (event.kind == 30023 || event.kind == 32267 || event.kind == 1621)) {
        if (pane.document.source.id != event.id) {
            pane.document = {};
            pane.document.source = event;
            pane.document.presentation = Content::presentation(event, true);
            pane.document.links.scan(pane.document.presentation, pane.document.source);
        }
        result.insert(pane.document.presentation);
    } else result.insert(Content::presentation(event, detail));
    result.insert("saved", saved.contains(event.id));
    return result;
}

Reader::Audience Reader::audience(const ActivityStore::Events &view, QSet<QString> &hidden) {
    Audience result;
    auto &[own, contacts, muted, words, hashtags, lists, locked] = result;
    for (const auto &e : std::as_const(view)) {
        if (!Content::accountList(e) || e.author != account || hidden.contains(e.id)) continue;
        own.insert(e.kind, &e);
        // Keep read-only emoji lists out of both the editor and unlock flows.
        if (e.kind == 10030) {
            hidden.insert(e.id);
            continue;
        }
        lists.insert(QString::number(e.kind), signedFields(e));
    }

    const auto *mute = own.value(10000, own.value(30000));
    const auto muteId = mute ? mute->id : QString();
    if (activeMuteList != muteId) {
        activeMuteList = muteId;
        feedDiscovery->stop();
        mutedText.clear();
    }
    for (const auto *list : {own.value(3), mute, own.value(10015)}) {
        if (!list) continue;
        if (list->kind != 3 && !list->text.trimmed().isEmpty() && !decrypted.contains(list->id))
            locked << signedFields(*list);
        for (const auto &tags : {list->raw["tags"].toArray(), decrypted.value(list->id)}) {
            for (const auto &entry : tags) {
                const auto tag = entry.toArray();
                const auto key = tag.at(0).toString(), value = tag.at(1).toString();
                if (list->kind == 10015) {
                    if (key != "t" || hashtags.size() >= 256) continue;
                    const auto name = Hashtags::normalize(value);
                    if (!name.isEmpty()) hashtags.insert(name);
                } else if (key == "p" && Nostr::isId(value.toLower())) {
                    (list->kind == 3 ? contacts : muted).insert(value.toLower());
                } else if (list == mute && key == "word" && words.size() < 5000) {
                    const auto word = value.trimmed().toLower();
                    if (!word.isEmpty()) words.insert(word);
                }
            }
        }
    }
    // Keep the signed list and its decrypted entries intact until the signer
    // and relays settle the edit. The override is local to this account.
    for (auto it = pendingMutes.cbegin(); it != pendingMutes.cend(); ++it) {
        if (it.value()) muted.insert(it.key());
        else muted.remove(it.key());
    }

    return result;
}

void Reader::applyVisibility(const ActivityStore::Events &view, const Audience &scope, QSet<QString> &hidden) {
    const auto &muted = scope.muted;
    const auto &words = scope.words;
    // All presentation paths, including search, quotes and saved notes,
    // use the same local visibility decisions. Preserve metadata for unmuting.
    const auto filterContent = [&](const Nostr::Event &e) {
        if ((Content::accountList(e) && e.kind != 3) || e.kind == 5) return;
        if ((e.kind != 0 && muted.contains(e.author)) || (!sensitive && e.sensitive)) {
            hidden.insert(e.id);
            return;
        }
        if (words.isEmpty() || !Content::readable(e.kind) || Content::collection(e.kind)) return;
        if (matchesWord(e, words)) hidden.insert(e.id);
    };
    const auto filterReference = [&](const Nostr::Event &e) {
        if (!e.zap.isEmpty()) {
            if (muted.contains(e.zap.value("sender").toString()) || muted.contains(e.zap.value("recipient").toString())
                || hidden.contains(e.zap.value("id").toString())) hidden.insert(e.id);
            return;
        }
        if (e.kind != 6 && e.kind != 7 && e.kind != 16) return;
        QString author;
        for (const auto &entry : e.raw["tags"].toArray()) {
            const auto tag = entry.toArray();
            if (tag.at(0) == "p" && tag.size() >= 2) {
                author = tag.at(1).toString();
                if (e.kind != 7) break;
            }
        }
        if (hidden.contains(e.parent) || muted.contains(author.toLower())) hidden.insert(e.id);
    };
    for (const auto &e : std::as_const(view)) filterContent(e);
    for (const auto &e : std::as_const(view)) filterReference(e);

}

void Reader::update() {
    if (account.isEmpty()) return;
    prune();
    RelayPool::Routes routes;
    QList<Projection> results;
    QHash<QString, QStringList> threadMembers;
    replySpam->begin();
    // Plan the focused column first so it has first choice of relay slots.
    auto priority = visibleColumns;
    priority.move(priority.indexOf(focusedColumn), 0);
    for (const int id : priority) {
        auto &pane = column(id);
        if (!pane.mode.isEmpty()) results.append(project(pane, routes, threadMembers));
    }
    replySpam->submit();
    // Two columns can show different branches of the same conversation.
    // Merge once per refresh so the branches don't overwrite each other.
    for (auto it = threadMembers.cbegin(); it != threadMembers.cend(); ++it)
        if (threads.remember(it.key(), it.value()) && !flush->isActive()) flush->start(1800);
    if (!results.isEmpty()) reconcile(routes, results.constFirst().personal);
    for (auto &result : results) present(result);
}

Reader::Projection Reader::project(Column &pane, RelayPool::Routes &routes, QHash<QString, QStringList> &threadMembers) {
    const auto &mode = pane.mode;
    const auto &target = pane.target;
    const auto &expanded = pane.expanded;
    // Restored notifications participate in the usual visibility and preview
    // passes without evicting timeline entries or entering unrelated feeds.
    QSet<QString> missingDeleted, threadQuotes;
    auto view = cache;
    const auto repository = mode == "repository" ? target.section('/', 2) : QString();
    const auto issueFilter = target.section('/', 0, 0);
    if (!repository.isEmpty()) pane.issueBrowser.merge(view);
    if (mode == "notifications")
        view.insert(activityStore.notifications(cache, deletions, &missingDeleted));
    if (mode == "thread") {
        // A retained count should also lead to readable replies offline.
        QList<Nostr::Event> anchors;
        if (cache.contains(target)) anchors.append(cache.value(target));
        else if (!Nostr::isId(target)) {
            for (const auto &event : std::as_const(cache))
                if (event.address == target) anchors.append(event);
        }
        for (const auto &id : pane.threadVisit.branches)
            if (cache.contains(id)) anchors.append(cache.value(id));
        if (!anchors.isEmpty()) {
            // Reopen the same inline quotes that supplied notification text.
            // Keep these out of the timeline and apply visibility below.
            for (const auto &post : std::as_const(anchors))
                for (const auto &key : post.quotes) threadQuotes.insert(key);
            if (!threadQuotes.isEmpty()) {
                const auto retained = activityStore.lookup(threadQuotes.values(), cache, deletions, &missingDeleted);
                for (const auto &quote : retained)
                    if (Content::readable(quote.kind) && !Content::collection(quote.kind)) view.insert(quote.id, quote);
            }
            const auto children = activityStore.evidence(anchors, cache, deletions);
            for (const auto &event : children)
                if (event.kind == 1 || event.kind == 1111 || event.kind == 1244) view.insert(event.id, event);
        }
    }
    if (mode != "notifications") detectedMedia.project(view);
    profiles.clear();
    const auto previousFollowing = following;
    following = {account};
    QHash<QString, QList<Nostr::Event>> replies;
    QSet<QString> hidden;
    QHash<QString, Engagement::Events> engagement;
    Engagement::Events myReactions;
    const auto deleted = deletions.resolve(view);
    threads.forget(deleted);
    hidden = deleted;
    hidden.unite(missingDeleted);
    for (const auto &group : std::as_const(ballots))
        for (const auto &vote : group.events)
            if (deletions.hides(vote)) hidden.insert(vote.id);
    auto scope = audience(view, hidden);
    // Keep the signed words separate for list reconciliation. Only the
    // visibility pass should see the latest queued intent for each word.
    const auto signedWords = scope.words;
    for (auto it = pendingWords.cbegin(); it != pendingWords.cend(); ++it) {
        if (it.value()) scope.words.insert(it.key());
        else scope.words.remove(it.key());
    }
    const auto &[own, contacts, muted, words, hashtags, lists, locked] = scope;
    following.unite(contacts);
    const auto unavailableEvents = hidden;
    applyVisibility(view, scope, hidden);
    for (const auto &group : std::as_const(ballots))
        for (const auto &vote : group.events)
            if (muted.contains(vote.author) || (!sensitive && vote.sensitive)) hidden.insert(vote.id);

    QHash<QString, QString> latestVersion;
    for (const auto &event : std::as_const(view)) {
        // A hidden revocation must not resurrect an earlier "valid" claim.
        // A notification and its thread must agree on the latest revision,
        // even when a mute hides it and an older copy is available.
        if (event.address.isEmpty() || (event.kind != 31871 && hidden.contains(event.id)
            && mode != "notifications" && !threadQuotes.contains(event.address))) continue;
        const auto previous = latestVersion.value(event.address);
        if (previous.isEmpty() || newer(event, view.value(previous)))
            latestVersion.insert(event.address, event.id);
    }
    const auto *emojiList = own.value(10030);
    if (emojiList && !sensitive && emojiList->sensitive) emojiList = nullptr;
    emojiCollection.refresh(emojiList, view, latestVersion, muted);
    // Resolve addressable parents before joining replies. A hidden or deleted
    // version is a boundary only when no visible replacement exists.
    auto versions = latestVersion;
    for (const auto &event : std::as_const(view)) {
        if (event.address.isEmpty() || latestVersion.contains(event.address)) continue;
        const auto previous = versions.value(event.address);
        if (previous.isEmpty() || newer(event, view.value(previous))) versions.insert(event.address, event.id);
    }
    QHash<QString, QString> parents;
    for (const auto &event : std::as_const(view)) {
        if (event.kind != 1 && event.kind != 1111 && event.kind != 1244) continue;
        const auto parent = event.parentAddress.isEmpty() ? event.parent
            : versions.value(event.parentAddress, event.parentAddress);
        if (!parent.isEmpty()) parents.insert(event.id, parent);
    }
    const bool profile = mode == "profile" || (mode != "thread" && mode != "search" && Nostr::isId(target));
    const auto topic = target.startsWith('#') && mode != "search"
        ? Hashtags::normalize(target.section(' ', 0, 0).mid(1)) : QString();
    const auto topicAuthor = !topic.isEmpty() && Nostr::isId(target.section(' ', 1))
        ? target.section(' ', 1) : QString();
    const auto belongs = [&](const Nostr::Event &e) {
        if (!topic.isEmpty())
            return (topicAuthor.isEmpty() || e.author == topicAuthor) && Hashtags::matches(e, topic);
        const auto includes = [&](const QString &key) { return profile ? key == target : following.contains(key); };
        if (e.zap.isEmpty()) return includes(e.author);
        return includes(e.zap.value("recipient").toString()) || includes(e.zap.value("sender").toString());
    };
    relayBook.expire();
    const auto personal = own.contains(10002)
        ? RelayPlan::parse(own.value(10002)->raw["tags"].toArray()) : RelayPlan::List{};
    foundPersonal = own.contains(10002);
    auto destinationLists = relayBook.lists();
    destinationLists.insert(account, personal);
    if (pane.id == focusedColumn) delivery->reconcile(base, destinationLists, deleted, pool->online(base));
    QStringList outbox;
    for (const auto &url : personal.write.mid(0, Publisher::maxWriters)) outbox << url.toString();
    for (const auto &e : std::as_const(view)) {
        if (hidden.contains(e.id)) continue;
        if (e.kind == 6 || e.kind == 16 || e.kind == 7) engagement[e.parent].append(&e);
        if (e.kind == 7 && e.author == account && !delivery->pending(e.id)) myReactions << &e;
        if (e.kind == 9735) engagement[e.zap.value("id").toString()].append(&e);
        if (e.kind == 0)
            profiles.insert(e.author, QJsonDocument::fromJson(e.text.toUtf8()).object());
        if (parents.contains(e.id)) replies[parents.value(e.id)] << e;
    }
    QHash<QString, QJsonArray> filters;

    filters.insert("relays", {QJsonObject{{"kinds", QJsonArray{10002}}, {"authors", QJsonArray{account}}, {"limit", 1}}});
    filters.insert("my-reactions", {
        QJsonObject{{"kinds", QJsonArray{7}}, {"authors", QJsonArray{account}}, {"limit", 200}},
        QJsonObject{{"kinds", QJsonArray{5}}, {"authors", QJsonArray{account}}, {"limit", 256}}
    });
    QJsonArray listFilters;
    for (int kind : {3, 10000, 10015, 10030, 30000}) {
        QJsonObject request{{"kinds", QJsonArray{kind}}, {"authors", QJsonArray{account}}, {"limit", 1}};
        if (kind == 30000) request["#d"] = QJsonArray{"mute"};
        listFilters.append(request);
    }
    filters.insert("contacts", listFilters);
    QList<Nostr::Event> visible;
    QHash<QString, QStringList> repostedBy;
    QStringList authors = following.values();
    authors.sort();
    // Keep discovered tab names for the visit, even if a mute or a change
    // in follows empties a page. Only the rows depend on current visibility.
    // Stop the throttle so newly eligible categories appear immediately.
    if (previousFollowing != following) feedDiscovery->stop();
    const auto tagList = own.value(10015);
    const auto tagListId = tagList ? tagList->id : QString();
    if (activeHashtagList != tagListId) {
        activeHashtagList = tagListId;
        feedDiscovery->stop();
    }
    const QString owner = profile || !topic.isEmpty() ? target : QString();
    if (!owner.isEmpty()) {
        recentProfiles.removeOne(target);
        recentProfiles.append(target);
        if (recentProfiles.size() > 16) categories.remove(recentProfiles.takeFirst());
    }
    auto &discovered = categories[owner];
    const bool mainFeed = owner.isEmpty() && mode != "thread" && mode != "search" && mode != "repository";
    if (!owner.isEmpty() || (mainFeed && (discovered.isEmpty() || !feedDiscovery->isActive()))) {
        if (discovered.isEmpty()) {
            discovered << "home";
            if (mainFeed) discovered << "photos" << "videos";
        }
        static const QStringList tabs{"photos", "videos", "voice", "polls", "highlights",
            "articles", "recipes", "replies", "reposts", "issues", "projects", "attestations",
            "people", "bookmarks", "reactions", "apps", "emoji", "podcasts", "zaps"};
        auto missing = tabs;
        if (mainFeed) {
            feedDirty = false;
            feedDiscovery->start();
            // The main Hashtags and Recipes pages draw from all authors.
            // Use the reader's actual 24-hour sample, excluding notification
            // history that won't be available when the page opens.
            if (!discovered.contains("hashtags") && !Hashtags::ranked(cache, hidden).isEmpty())
                discovered << "hashtags";
        } else {
            missing << "hashtags";
        }
        for (const auto &tab : std::as_const(discovered)) missing.removeOne(tab);
        const auto &events = mainFeed ? cache : view;
        for (const auto &e : events) {
            if (missing.isEmpty()) break;
            if (hidden.contains(e.id) || (!e.address.isEmpty() && latestVersion.value(e.address) != e.id)) continue;
            if ((e.kind == 6 || e.kind == 16) && hidden.contains(e.parent)) continue;
            if (!belongs(e)) {
                if (mainFeed && e.recipe && missing.removeOne("recipes")) discovered << "recipes";
                continue;
            }
            for (int i = missing.size() - 1; i >= 0; --i) {
                if (missing.at(i) == "hashtags" && !Hashtags::matches(e, topic, !topic.isEmpty())) continue;
                if (Content::matches(e, missing.at(i))) discovered << missing.takeAt(i);
            }
        }
    }

    const Issues::Index issues(view, hidden);
    QList<Nostr::Event> issuePage;
    bool moreIssues = false;
    pane.rawBoundary = 0;
    const auto selectedKinds = Content::kinds(mode == "profile" ? "home" : mode);
    QJsonObject filter{{"kinds", selectedKinds}, {"limit", 80}};
    // Only count filtered candidates from this view. A deletion, a different
    // profile or an unrelated muted note must not explain an empty timeline.
    bool filtered = (profile && muted.contains(target)) || muted.contains(topicAuthor);
    const auto consider = [&](const Nostr::Event &event) {
        if (hidden.contains(event.id)) filtered = true;
        else visible << event;
    };
    QString threadId;
    QHash<QString, QVariantMap> threadRows;
    QHash<QUrl, QSet<QString>> special;
    QStringList people{account};
    if (profile) people << target;
    if (!topicAuthor.isEmpty()) people << topicAuthor;
    const Engagement::Context engagementContext{account, verifier, profiles, [this](const QString &key) { return identity(key); }};
    auto prepareActions = [&](QVariantMap &card, const Nostr::Event &post) {
        card["original"] = signedFields(post);
        card["address"] = post.address;
        const auto author = identity(post.author);
        card["lud06"] = author.value("lud06");
        card["lud16"] = author.value("lud16");
        delivery->annotate(card, post.id);
    };
    Embeds embeds{view, versions, hidden, muted, filters, special, people,
                  [this](const QString &key) { return identity(key); },
                  [this](const Nostr::Event &event) { return replyContext(event); },
                  [&](QVariantMap &card, const Nostr::Event &post) {
                      prepareActions(card, post);
                      Engagement::populate(card, post, engagementContext, engagement.value(post.id), {}, false, false, people);
                  }, highlights, cacheError()};
    if (mode == "thread") {
        authors.clear();
        threadId = projectThread(pane, threadMembers[target], authors, view, versions, parents, hidden, deleted, muted, words, visible, threadRows, filters, special);
    } else if (mode == "lookup") {
        // Vertex owns the profile results. Retain the account and discovered
        // tabs here without subscribing to another timeline or routing a name.
        authors.clear();
        pane.cachedPage = false;
        pane.visibleBoundary = 0;
    } else {
        if (profile) authors = {target};
        if (profile || (mode == "home" && topic.isEmpty())) {
            // Give less frequent kinds their own limits. Bound both the number of
            // subscriptions and each REQ's wire size, even for large follow lists.
            auto sample = authors;
            if (!profile && authors.size() > 200) {
                // Cycle the extra per-kind probes on the discovery timer as well
                // as on visits. The main and dedicated feeds use every author.
                sample.removeOne(account);
                const int pages = (sample.size() + 198) / 199;
                sample = sample.mid((discoveryPage % pages) * 199, 199);
                sample << account;
            }
            const auto scope = QJsonArray::fromStringList(sample);
            QJsonArray requests;
            if (mode != "zaps") requests = zapFilters(sample, profile ? 1 : 8);
            for (int kind : ProfileSweep::authorKinds) {
                if (profile && selectedKinds.contains(kind) && mode != "recipes") continue;
                const int limit = !profile || kind == 10003 || kind == 30003 || kind == 30000 ? 8
                                  : kind == 1 ? 80 : 1;
                requests.append(QJsonObject{{"kinds", QJsonArray{kind}}, {"authors", scope}, {"limit", limit}});
            }
            if (mode != "recipes")
                requests.append(QJsonObject{{"kinds", QJsonArray{30023}}, {"authors", scope},
                    {"#t", QJsonArray{"zapcooking", "nostrcooking"}}, {"limit", profile ? 1 : 8}});
            if (mode != "podcasts") {
                for (const auto &tag : {"#k", "#K"})
                    requests.append(QJsonObject{{"kinds", QJsonArray{1, 1111, 17}}, {"authors", scope},
                        {tag, QJsonArray{"podcast:item:guid", "podcast:guid"}}, {"limit", profile ? 1 : 8}});
            }
            // At most 800 public keys per message, even on a large home feed.
            const int width = sample.size() <= 100 ? 8 : 4;
            for (int i = 0; i < requests.size(); i += width) {
                QJsonArray group;
                for (int j = i; j < qMin(i + width, int(requests.size())); ++j) group.append(requests.at(j));
                filters.insert("discover-" + QString::number(i / width), group);
            }
        }
        if (!topic.isEmpty()) {
            authors = topicAuthor.isEmpty() ? QStringList{} : QStringList{topicAuthor};
            TopicFilters::add(filters, mode, topic, topicAuthor, pane.until, !pane.topicDiscovery.isActive());
        } else if (!repository.isEmpty()) {
            authors.clear();
            filters.insert("feed", {Issues::issueFilter(repository, pane.page.depth)});
            filters.insert("repository", {Issues::repositoryFilter(repository)});
            for (const auto &url : issues.relays(repository, pane.issueBrowser.hints()))
                special[url].unite({"feed", "repository"});
        } else if (mode == "hashtags") {
            QJsonObject sample{{"kinds", QJsonArray{1}}, {"limit", 200}};
            if (profile) sample["authors"] = QJsonArray{target};
            else {
                authors.clear();
                sample["since"] = pane.tagSince;
            }
            filters.insert("feed", {sample});
        } else {
            if (mode == "podcasts") {
                for (const auto kind : {1, 1111, 17}) {
                    for (const auto &tag : {"#k", "#K"}) {
                        if (kind != 1111 && QString(tag) == "#K") continue;
                        QJsonObject topics{{"kinds", QJsonArray{kind}}, {"limit", 80},
                            {tag, QJsonArray{"podcast:item:guid", "podcast:guid"}}};
                        const auto sub = "podcast-" + QString::number(kind) + tag;
                        filters.insert(sub, authorsFilter(authors, topics));
                        if (pane.until) {
                            topics["until"] = pane.until;
                            filters.insert("older-" + sub, authorsFilter(authors, topics));
                        }
                    }
                }
            }
            if (mode == "recipes") filter["#t"] = QJsonArray{"zapcooking", "nostrcooking"};
            if (mode == "notifications") {
                QJsonArray windows, older;
                for (const auto &kind : Content::kinds(mode)) {
                    QJsonObject window{{"kinds", QJsonArray{kind}}, {"#p", QJsonArray{account}}, {"limit", 100}};
                    windows.append(window);
                    if (pane.until) { window["until"] = pane.until; older.append(window); }
                }
                filters.insert("notifications", windows);
                if (pane.until) filters.insert("older-notifications", older);
            }
            if (mode == "zaps") {
                // Four participant filters fit in one bounded subscription.
                for (int i = 0; i < authors.size(); i += 200) {
                    const auto batch = authors.mid(i, 200);
                    const auto sub = "zaps-" + QString::number(i / 200);
                    filters.insert(sub, zapFilters(batch, 80));
                    if (pane.until) filters.insert("older-" + sub, zapFilters(batch, 80, pane.until));
                }
            }
            if (!profile && mode == "home" && !hashtags.isEmpty()) {
                QJsonObject topics{{"kinds", QJsonArray{1}}, {"#t", QJsonArray::fromStringList(sorted(hashtags))}, {"limit", 80}};
                filters.insert("topics", {topics});
                if (pane.until) {
                    topics["until"] = pane.until;
                    filters.insert("older-topics", {topics});
                }
            }
            if (mode != "notifications" && mode != "zaps" && mode != "saved" && mode != "search") {
                const bool global = mode == "recipes" && !profile;
                const auto pageFilters = [&]() {
                    if (global) return QJsonArray{filter};
                    if (!profile) return authorsFilter(authors, filter);
                    QJsonArray page;
                    for (const auto &kind : selectedKinds) {
                        auto single = filter;
                        single["authors"] = QJsonArray{target};
                        single["kinds"] = QJsonArray{kind};
                        page.append(single);
                    }
                    return page;
                };
                filters.insert("feed", pageFilters());
                if (pane.until) {
                    filter["until"] = pane.until;
                    filters.insert("older", pageFilters());
                }
            }
        }
        // Catalogs often hold the only copy. A direct link can open any
        // profile tab without visiting Posts first.
        if (profile || (mode == "home" && target.isEmpty())) {
            const int probe = profile ? 8 : 4;
            if (mode != "apps") {
                filters.insert("app-discovery", authorsFilter(authors, {{"kinds", QJsonArray{32267}}, {"limit", probe}}));
                special[zapstore].insert("app-discovery");
            }
            if (mode != "issues") {
                filters.insert("issue-discovery", authorsFilter(authors, {{"kinds", QJsonArray{1621}}, {"limit", probe}}));
                for (const auto &url : Issues::grasp()) special[url].insert("issue-discovery");
            }
        }
        if (mode == "issues") {
            for (const auto &url : Issues::grasp()) special[url].unite({"feed", "older"});
        }
        // A relay page can contain only text in Photos, or only replies
        // in Posts. Keep the oldest in-scope event before display filters.
        const bool scanHistory = mode != "notifications" && mode != "saved" && mode != "search"
            && mode != "repository" && mode != "recipes";
        for (const auto &e : std::as_const(view)) {
            if (mode == "hashtags") break;
            if (scanHistory && e.time > 1 && (!pane.rawBoundary || e.time < pane.rawBoundary)
                && selectedKinds.contains(e.kind) && (belongs(e) || (mode == "home" && target.isEmpty()
                    && e.kind == 1 && !Hashtags::followed(e, hashtags).isEmpty())))
                pane.rawBoundary = e.time;
            if (hidden.contains(e.id) && (filtered || unavailableEvents.contains(e.id)
                || mode == "search" || (mode == "notifications" && !pane.notificationQuery.isEmpty()) || !repository.isEmpty())) continue;
            if (!topic.isEmpty() && !belongs(e)) continue;
            if (mode == "notifications") {
                if (!Content::kinds(mode).contains(e.kind) || e.author == account || e.zap.value("sender") == account) continue;
                const int mask = target.toInt();
                if (mask && !(mask & notificationType(e))) continue;
                bool addressed = false;
                for (const auto &entry : e.raw["tags"].toArray()) {
                    const auto tag = entry.toArray();
                    if (tag.at(0) == "p" && tag.at(1) == account) { addressed = true; break; }
                }
                if (!addressed || (!e.zap.isEmpty() && e.zap.value("recipient") != account)) continue;
                const auto address = e.zap.value("address").toString();
                if (!address.isEmpty() && (missingDeleted.contains(address) || !embeds.allowed(address, {}))) continue;
                if (!pane.notificationQuery.isEmpty()) {
                    const auto actor = e.zap.isEmpty() ? e.author : e.zap.value("sender").toString();
                    const auto matches = [&](const QString &field) {
                        return field.contains(pane.notificationQuery, Qt::CaseInsensitive);
                    };
                    const auto person = profiles.value(actor);
                    const bool identityMatch = actor.isEmpty() ? matches(tr("Anonymous"))
                        : matches(person["name"].toString()) || matches(person["display_name"].toString())
                        || matches(person["nip05"].toString()) || matches(actor) || matches(Nostr::encode(actor, true));
                    const auto ref = view.value(!address.isEmpty() ? versions.value(address)
                        : e.zap.isEmpty() ? e.parent : e.zap.value("id").toString());
                    const bool previewMatch = Content::readable(ref.kind) && !Content::collection(ref.kind)
                        && !hidden.contains(ref.id) && (matches(ref.tags.value("title")) || matches(ref.text));
                    if (!identityMatch && !previewMatch && !matches(embeds.notificationText(e))
                        && !matches(e.tags.value("title"))
                        && !matches(e.zap.value("comment").toString()) && !matches(e.zap.value("caption").toString())
                        && (e.kind == 6 || e.kind == 16 || !e.zap.isEmpty() || !matches(e.text))) continue;
                }
                consider(e);
                continue;
            }
            if (!e.zap.isEmpty()) {
                if (mode == "zaps" && belongs(e)) consider(e);
                continue;
            }
            if (e.kind == 7) {
                if (mode == "reactions" && belongs(e))
                    consider(e);
                continue;
            }
            if (!Content::readable(e.kind)) continue;
            if (Content::collection(e.kind) && mode != "people" && mode != "bookmarks"
                && !(mode == "saved" && saved.contains(e.id) && Content::displayable(e))) continue;
            if (mode != "saved" && !e.address.isEmpty() && versions.value(e.address) != e.id) continue;
            bool include = false;
            if (!repository.isEmpty())
                include = e.kind == 1621 && Issues::repositories(e).contains(repository);
            else if (mode == "profile")
                include = e.author == target && Content::matches(e, "home");
            else if (!topic.isEmpty())
                include = Content::matches(e, mode);
            else if (mode == "home" && e.kind == 1 && !Hashtags::followed(e, hashtags).isEmpty())
                include = Content::matches(e, "home");
            else if (mode == "search")
                include = e.text.contains(target, Qt::CaseInsensitive)
                    || identity(e.author)["name"].toString().contains(target, Qt::CaseInsensitive);
            else if (mode == "saved")
                include = saved.contains(e.id);
            else if (profile ? target == e.author : (mode == "recipes" || following.contains(e.author)))
                include = Content::matches(e, mode);
            if (include)
                consider(e);
        }
        // Keep the tail under the reader when older posts arrive. Anchor
        // by ID because reposts can be pinned out of chronological order.
        // Fall back to the signed time if a deletion removes that anchor.
        const auto window = [&](const auto &all, auto timestamp, auto count) {
            qsizetype start = 0;
            if (!pane.page.first.isEmpty()) {
                const auto begin = std::find_if(all.cbegin(), all.cend(), [&](const auto &row) {
                    return row.id == pane.page.first;
                });
                if (begin != all.cend()) start = begin - all.cbegin();
                else if (pane.page.ceiling) {
                    while (start < all.size() && timestamp(all.at(start)) > pane.page.ceiling) ++start;
                } else pane.page.first.clear();
            }
            auto length = count(start, pane.page.depth);
            if (pane.advanceBefore && start + length < all.size()) {
                // A fresh live post alone must not move a window waiting
                // for older relay results. Cached pages can share a timestamp.
                if (pane.advanceBefore < 0 || std::any_of(all.cbegin() + start, all.cend(), [&](const auto &row) {
                    return timestamp(row) < pane.advanceBefore;
                })) {
                    start += count(start, Column::pageSize);
                    length = count(start, pane.page.depth);
                    pane.advanceBefore = 0;
                }
            }
            if (start < all.size() && (start || !pane.page.first.isEmpty())) {
                pane.page.first = all.at(start).id;
                pane.page.ceiling = timestamp(all.at(start));
            }
            pane.cachedPage = start + length < all.size();
            return all.mid(start, length);
        };
        if (mode == "home" || mode == "profile" || mode == "reposts") {
            QList<const Nostr::Event *> shares;
            for (const auto &event : std::as_const(view)) {
                if ((event.kind != 6 && event.kind != 16) || !belongs(event)) continue;
                if (!hidden.contains(event.id) && !hidden.contains(event.parent)) shares.append(&event);
                else if (!unavailableEvents.contains(event.id) && !unavailableEvents.contains(event.parent))
                    filtered = true;
            }
            const auto groups = pane.homeFeed.compose(visible, shares, view, target, mode != "reposts");
            if (mode == "home" && target.isEmpty()) pane.homeFeed.remember(groups, view);
            visible.clear();
            const auto page = window(groups, [](const auto &group) { return group.activityTime; },
                                     [](qsizetype, int limit) { return limit; });
            pane.visibleBoundary = 0;
            for (const auto &group : page) {
                // Keep the signed time intact for timestamps, polls and replies.
                // A pinned card may no longer be the oldest at the bottom.
                if (visible.isEmpty() || group.activityTime < pane.visibleBoundary) pane.visibleBoundary = group.activityTime;
                auto &attributes = threadRows[group.id];
                attributes["historyTime"] = group.activityTime;
                if (!group.reposters.isEmpty()) repostedBy.insert(group.id, group.reposters);
                auto original = view.value(group.id);
                if (original.id.isEmpty()) {
                    original.id = group.id;
                    attributes["id"] = group.id;
                    attributes["gap"] = "repost";
                    attributes["shareId"] = group.newestShare;
                }
                visible.append(original);
            }
            if (!visible.isEmpty()) threadRows[visible.constLast().id]["historyTime"] = pane.visibleBoundary;
        } else {
            std::sort(visible.begin(), visible.end(), newer);
            // The grid and Save All share a 600-photo limit. Count tiles
            // here so the history boundary always belongs to the last
            // displayed post, even when an album spans several rows.
            const auto count = [&](qsizetype start, int limit) -> qsizetype {
                if (mode != "photos") return limit;
                auto end = start;
                while (end < visible.size()) {
                    const auto tiles = visible.at(end).photos.size();
                    if (tiles > limit) break;
                    limit -= tiles;
                    ++end;
                }
                return end - start;
            };
            visible = window(visible, [](const auto &event) { return event.time; }, count);
            if (!repository.isEmpty()) {
                // Filter the requested window only after collecting its status
                // targets, otherwise a closed-only view can never discover closes.
                issuePage = visible;
                moreIssues = visible.size() >= pane.page.depth && pane.page.depth < 600;
                if (issueFilter != "all") visible.removeIf([&](const Nostr::Event &event) {
                    const auto status = issues.status(event);
                    const bool closed = status == 1631 || status == 1632;
                    return closed != (issueFilter == "closed");
                });
            }
            pane.visibleBoundary = visible.isEmpty() ? 0 : visible.last().time;
        }
    }
    QSet<QString> spamAlerts;
    if (mode == "notifications") {
        for (const auto &event : std::as_const(visible)) {
            if (following.contains(event.author) || hidden.contains(event.id)) continue;
            replySpam->include(event);
            if (replySpam->flagged().contains(event.id)) spamAlerts.insert(event.id);
        }
        // Keep pagination chronological. Move concealed replies only within this page.
        if (!spamAlerts.isEmpty())
            std::stable_partition(visible.begin(), visible.end(), [&](const auto &event) {
                return !spamAlerts.contains(event.id);
            });
    }
    if (mode == "photos") {
        // Page by timestamp first. In the expanded grid, preserve surviving
        // albums and put each incoming batch after them until refresh.
        if (pane.gridCapacity && !pane.photoOrder.isEmpty()) {
            const auto rank = [&pane](const Nostr::Event &event) {
                return pane.photoOrder.value(event.id, Column::timelineLimit);
            };
            std::stable_sort(visible.begin(), visible.end(), [&](const auto &a, const auto &b) {
                return rank(a) < rank(b);
            });
        }
        pane.photoOrder.clear();
        for (int i = 0; i < visible.size(); ++i) pane.photoOrder.insert(visible.at(i).id, i);
    }
    if ((mode == "home" || mode == "profile") && topic.isEmpty()) {
        // Match Android's Posts preview. The first occurrence wins, even
        // when a later repost would also put a continuation on the timeline.
        QSet<QString> shown;
        QList<Nostr::Event> grouped;
        for (const auto &anchor : std::as_const(visible)) {
            if (shown.contains(anchor.id)) continue;
            shown.insert(anchor.id);
            grouped.append(anchor);
            if (anchor.kind != 1) continue;
            for (int depth = 1; depth < 3; ++depth) {
                const auto parent = grouped.constLast().id;
                const auto candidates = replies.value(parent);
                const Nostr::Event *next = nullptr;
                for (const auto &reply : candidates) {
                    if (reply.author != anchor.author || reply.kind != 1 || shown.contains(reply.id)
                        || !Content::displayable(reply)) continue;
                    if (!next || reply.time < next->time || (reply.time == next->time && reply.id < next->id))
                        next = &reply;
                }
                if (!next) break;
                threadRows[parent]["railBelow"] = true;
                threadRows[next->id]["railAbove"] = true;
                threadRows[next->id]["historyTime"] = threadRows.value(anchor.id).value("historyTime", anchor.time);
                grouped.append(*next);
                shown.insert(next->id);
            }
            if (grouped.constLast().id != anchor.id)
                threadRows[grouped.constLast().id]["moreBranch"] = true;
        }
        visible.swap(grouped);
        if (!visible.isEmpty()) threadRows[visible.constLast().id]["historyTime"] = pane.visibleBoundary;
    }
    // A burst of activity from another column must not evict the cards
    // around the viewport. Keep a single page even in a long scrollback.
    pane.pageIds.clear();
    pane.pageAuthors.clear();
    const int protectedCount = qMax(Column::pageSize, pane.gridCapacity + Column::pageSize / 4);
    const int pageStart = qBound(0, pane.focus - Column::pageSize / 4,
                                 qMax(0, int(visible.size()) - protectedCount));
    for (int i = pageStart; i < visible.size() && i < pageStart + protectedCount; ++i) {
        pane.pageIds.insert(visible.at(i).id);
        pane.pageAuthors.insert(visible.at(i).author);
    }
    QList<int> polls;
    for (int i = 0; i < visible.size(); ++i)
        if (visible.at(i).kind == 1068) polls << i;
    pane.trackingPolls = !polls.isEmpty();
    std::stable_sort(polls.begin(), polls.end(), [&pane](int a, int b) {
        return qAbs(a - pane.focus) < qAbs(b - pane.focus);
    });
    if (mode == "recipes") special[QUrl("wss://pantry.zap.cooking")] = {"feed", "older"};
    if (mode == "apps") special[zapstore].unite({"feed", "older"});
    if (mode == "thread" && target.startsWith("32267:")) special[zapstore].insert("address");
    if (mode == "thread" && pointers.value(target).kindHint == 32267 && Nostr::isId(target))
        special[zapstore].insert(target);
    for (int index : polls.mid(0, 8)) {
        // A repost's timeline timestamp is not the start of the poll.
        const auto &poll = view.value(visible.at(index).id);
        const auto request = Polls::filter(poll);
        if (request.isEmpty()) continue;
        const auto sub = "vote-" + poll.id.left(48);
        filters.insert(sub, {request});
        for (const auto &url : Polls::relays(poll))
            if (special.size() < 4 || special.contains(url)) special[url].insert(sub);
    }
    QVariantList items;
    if (mode == "hashtags") {
        const auto author = profile ? target : topicAuthor;
        const auto ranked = Hashtags::ranked(view, hidden, topic, author);
        if (ranked.isEmpty() && !filtered && hidden.size() > unavailableEvents.size())
            filtered = !Hashtags::ranked(view, unavailableEvents, topic, author).isEmpty();
        for (const auto &tag : ranked)
            items.append(QVariantMap{{"id", "#" + tag}, {"tag", tag}, {"tagAuthor", author}});
    }
    if (repository.isEmpty()) {
        // Outside a tracker, limit extra queries to issues near the cursor.
        const int begin = qMax(0, pane.focus / 4 * 4 - 2);
        for (int i = begin; i < visible.size() && i < begin + 8; ++i)
            if (visible.at(i).kind == 1621) issuePage.append(visible.at(i));
    }
    if (!issuePage.isEmpty()) {
        QJsonArray announcements;
        if (repository.isEmpty()) {
            for (const auto &issue : std::as_const(issuePage)) {
                for (const auto &address : Issues::repositories(issue)) {
                    const auto request = Issues::repositoryFilter(address);
                    if (announcements.size() < 8 && !announcements.contains(request)) announcements.append(request);
                }
            }
            if (!announcements.isEmpty()) filters.insert("repository", announcements);
        }
        const auto updates = issues.statusFilters(issuePage);
        const auto routes = repository.isEmpty() ? Issues::grasp() : issues.relays(repository, pane.issueBrowser.hints());
        QSet<QString> subscriptions{"repository"};
        for (int i = 0; i < updates.size() && i < 24; i += 3) {
            QJsonArray group;
            for (int j = i; j < qMin(i + 3, int(updates.size())); ++j) group.append(updates.at(j));
            const auto name = "issue-status-" + QString::number(i / 3);
            filters.insert(name, group);
            subscriptions.insert(name);
        }
        if (mode == "thread" && view.value(threadId).kind == 1621) {
            subscriptions.insert("children");
            subscriptions.insert(threadId);
        }
        for (const auto &url : routes)
            if (special.size() < 6 || special.contains(url)) special[url].unite(subscriptions);
        // Keep repository-supplied relays scoped to their own issues.
        if (repository.isEmpty()) {
            int n = 0;
            for (const auto &issue : std::as_const(issuePage)) {
                const auto address = Issues::repositories(issue).value(0);
                if (address.isEmpty()) continue;
                const auto sub = "issue-scope-" + QString::number(n++);
                auto requests = issues.statusFilters({issue});
                requests.append(Issues::repositoryFilter(address));
                for (const auto &url : issues.relays(address, Issues::hints(issue))) {
                    if (routes.contains(url) || (special.size() >= 6 && !special.contains(url))) continue;
                    filters.insert(sub, requests);
                    special[url].insert(sub);
                    if (issue.id == threadId) special[url].unite({"children", threadId});
                }
            }
        }
    }
    QJsonArray activity;
    AppActivity appActivity;
    QStringList ownIds, otherIds;
    const auto first = qMax(0, pane.focus / activityStep * activityStep - activityStep / 2);
    // Fetch evidence for the entire loaded page. Moving the focus window
    // should change network requests, never subtract previously known counts.
    ActivityStore::Events evidence;
    // Keep receipt IDs for navigation, but collect engagement only for
    // resolved posts. A sender, recipient or amount is never an action target.
    const auto zapKey = [](const Nostr::Event &receipt) {
        const auto id = receipt.zap.value("id").toString();
        return id.isEmpty() ? receipt.zap.value("address").toString() : id;
    };
    const auto zapPost = [&](const Nostr::Event &receipt) -> const Nostr::Event * {
        const auto key = zapKey(receipt);
        const auto it = view.constFind(versions.value(key, key));
        if (key.isEmpty() || it == view.cend() || hidden.contains(it->id)
            || !Content::readable(it->kind) || Content::collection(it->kind)) return nullptr;
        return &it.value();
    };
    QSet<QString> nearbyPosts;
    QHash<QString, QVariantMap> zapCards;
    // The persistent player outlives its delegate, including quoted audio.
    // Bind its action to a verified, still-visible source, never the cursor.
    const auto audio = view.constFind(audioId);
    const bool playing = audio != view.cend() && !hidden.contains(audioId)
        && Content::readable(audio->kind) && !Content::collection(audio->kind)
        && audio->kind != 17 && audio->kind != 30030;
    if (playing || (mode != "notifications" && !visible.isEmpty())) {
        auto subjects = mode == "notifications" ? QList<Nostr::Event>{} : visible;
        for (int i = 0; i < subjects.size(); ++i) {
            if (visible.at(i).zap.isEmpty()) continue;
            const auto *post = zapPost(visible.at(i));
            subjects[i] = post ? *post : Nostr::Event{};
        }
        const auto window = subjects.mid(first, 2 * activityStep);
        activityStore.touch(window);
        for (const auto &post : window)
            if (!post.id.isEmpty() && !Content::collection(post.kind)) nearbyPosts.insert(post.id);
        if (playing) subjects.append(*audio);
        evidence = activityStore.evidence(subjects, view, deletions);
        applyVisibility(evidence, scope, hidden);
        for (const auto &e : std::as_const(evidence)) {
            if (hidden.contains(e.id)) continue;
            if (e.kind == 7 && e.author == account && !delivery->pending(e.id)) myReactions << &e;
            if (e.kind == 6 || e.kind == 16 || e.kind == 7) engagement[e.parent].append(&e);
            else if (e.kind == 9735) engagement[e.zap.value("id").toString()].append(&e);
            else if (e.kind == 1 || e.kind == 1111 || e.kind == 1244) {
                const auto parent = e.parentAddress.isEmpty() ? e.parent : versions.value(e.parentAddress);
                if (!parent.isEmpty()) replies[parent].append(e);
            }
        }
    }
    if (mode == "home" || mode == "profile" || mode == "reposts")
        resolveReposts(pane, visible, first, 2 * activityStep, threadRows, filters);
    QSet<QString> publicDirectory;
    if (!pane.document.source.id.isEmpty() && (pane.document.source.id != threadId || hidden.contains(threadId)))
        pane.document = {};
    QSet<QString> reactionTargets;
    auto mentionNames = [&](const Nostr::Event &source) {
        QVariantMap mentions;
        for (auto it = source.mentions.cbegin(); it != source.mentions.cend(); ++it) {
            if (embeds.muted.contains(it.value())) continue;
            if (people.size() < 160 && !people.contains(it.value())) people.append(it.value());
            if (profiles.contains(it.value())) mentions.insert(it.key(), identity(it.value())["name"]);
        }
        return mentions;
    };
    auto header = identity(profile ? target : account);
    if (playing) {
        const auto events = engagement.value(audioId);
        const bool sent = std::any_of(events.cbegin(), events.cend(), [this](const auto *event) {
            return event->kind == 7 && event->author == account && event->text == QStringLiteral("🧡");
        });
        header["audioSource"] = QVariantMap{{"id", audioId}, {"author", audio->author}, {"kind", audio->kind},
            {"name", identity(audio->author).value("name")}, {"original", signedFields(*audio)},
            {"hints", replyContext(*audio).value("hints")}, {"heartSent", sent}};
    }
    QVariantList bioQuotes;
    if (profile && !header.value("about").toString().isEmpty()) {
        Nostr::Event bio;
        bio.kind = 0;
        bio.text = header.value("about").toString();
        Nostr::scanReferences(bio);
        header["bioMentions"] = mentionNames(bio);
        QVariantMap context;
        auto cards = embeds.project(context, bio, reactionTargets);
        // Keep links inside URLs intact and unresolved pointers tappable.
        // Remove suppressed references in both the compact and expanded bio.
        const auto suppressed = context.value("hiddenQuotes").toStringList();
        QString compact;
        QVariantList parts;
        qsizetype start = 0, paragraph = 0;
        auto prose = [&] {
            const auto text = compact.mid(paragraph).trimmed();
            if (!text.isEmpty()) parts << QVariantMap{{"text", text}};
        };
        for (auto it = LinkLayout::tokens().globalMatch(bio.text); it.hasNext();) {
            const auto match = it.next();
            const auto token = LinkLayout::tokenText(match.captured());
            const auto key = bio.quotes.value(token);
            if (key.isEmpty()) continue;
            compact += bio.text.mid(start, match.capturedStart() - start);
            start = match.capturedStart() + token.size();
            if (suppressed.contains(key)) continue;
            for (qsizetype i = 0; i < cards.size(); ++i) {
                if (cards.at(i).toMap().value("key") != key) continue;
                prose();
                parts << QVariantMap{{"quote", bioQuotes.size()}};
                bioQuotes << cards.takeAt(i);
                paragraph = compact.size() + token.size();
                break;
            }
            compact += token;
        }
        compact += bio.text.mid(start);
        prose();
        header["about"] = compact.trimmed();
        header["bioQuotes"] = bioQuotes;
        header["bioParts"] = parts;
    }
    const int referenceStart = mode == "bookmarks" ? qMax(0, pane.focus / bookmarkStep * bookmarkStep - 2)
                                                   : qMax(0, pane.focus / activityStep * activityStep - 4);
    int remainingReferences = 5000;
    // A long inbox can exhaust profile, quote and post lookups before
    // reaching the viewport. Project those rows first, keeping the model
    // in chronological order and the request limits shared with other rows.
    const bool inbox = mode == "notifications";
    const int start = inbox && pane.focus < visible.size() ? pane.focus / notificationStep * notificationStep : 0;
    if (inbox) {
        items.resize(visible.size());
        for (int i = start; i < visible.size() && i < start + 2 * activityStep; ++i) {
            const auto &event = visible.at(i);
            if (spamAlerts.contains(event.id)) continue;
            const auto actor = event.zap.isEmpty() ? event.author : event.zap.value("sender").toString();
            if (!actor.isEmpty() && !people.contains(actor)) people.append(actor);
        }
    }
    for (int n = 0; n < visible.size(); ++n) {
        const int index = n + start < visible.size() ? n + start : n + start - visible.size();
        const auto &e = visible.at(index);
        if (spamAlerts.contains(e.id)) {
            QVariantMap gap{{"id", e.id}, {"gap", "spam"}, {"time", e.time}, {"historyTime", pane.visibleBoundary},
                            {"spamStart", index == visible.size() - spamAlerts.size()},
                            {"mutedAuthor", e.author}, {"mutedName", identity(e.author).value("name")},
                            {"mutedText", e.raw["content"].toString()}};
            if (e.expires) gap["expires"] = e.expires;
            items[index] = gap;
            continue;
        }
        if (mode == "bookmarks" || mode == "people") {
            if (!remainingReferences) break;
            const auto group = Collections::presentation(e);
            const auto entries = group.value("entries").toList();
            bool heading = true;
            for (const auto &link : entries) {
                if (!remainingReferences) break;
                --remainingReferences;
                auto entry = link.toMap();
                const auto key = entry.value("key").toString();
                const bool nearby = items.size() >= referenceStart && items.size() < referenceStart + 24;
                // The same reference can belong to multiple lists. Keep the
                // cursor on the pair, separate from the signed target ID.
                QVariantMap item{{"id", e.id + ":" + key}, {"gap", mode}, {"listId", e.id},
                                 {"historyTime", pane.visibleBoundary}};
                if (mode == "people") {
                    if (muted.contains(key)) continue;
                    if (nearby && people.size() < 160 && !people.contains(key)) people.append(key);
                    if (profiles.contains(key)) {
                        const auto person = identity(key);
                        for (const auto *part : {"name", "avatar", "handle"}) entry.insert(part, person.value(part));
                        entry["nip05"] = identityClaim(profiles.value(key));
                    }
                    item["person"] = key;
                    item["directory"] = entry;
                    if (heading) item["title"] = group.value("title");
                    heading = false;
                } else {
                    auto card = embeds.bookmark(entry, nearby);
                    if (card.isEmpty()) continue;
                    card["hint"] = entry.value("hint");
                    if (card.contains("unresolved") && entry.contains("browser")) card["browser"] = true;
                    item["title"] = group.value("title");
                    item["quotes"] = QVariantList{card};
                }
                items.append(item);
            }
            continue;
        }
        auto attributes = threadRows.value(e.id);
        const auto reposters = repostedBy.value(e.id);
        if (!reposters.isEmpty()) {
            QVariantList names;
            for (const auto &key : reposters) {
                const auto person = identity(key);
                names << QVariantMap{{"author", key}, {"name", person["name"]}, {"avatar", person["avatar"]}};
                if (people.size() < 160 && !people.contains(key)) people.append(key);
            }
            attributes["reposters"] = names;
            attributes["reposter"] = names.constFirst().toMap().value("name");
            attributes["reposterKey"] = reposters.constFirst();
        }
        if (attributes.contains("gap")) {
            if (attributes.value("gap") == "repost") {
                const auto share = view.constFind(attributes.take("shareId").toString());
                if (share != view.cend()) attributes["reference"] = embeds.missingActivity(*share, e.id);
            }
            items.append(attributes);
            continue;
        }
        auto item = row(pane, e);
        if (e.kind == 1621) item["issueStatus"] = issues.status(e);
        item.insert(attributes);
        if ((mode == "thread" || attributes.contains("railBelow")) && !parents.contains(e.id))
            item["conversationRoot"] = true;
        if (mode != "notifications" && (mode == "thread"
            ? e.id == threadId && (attributes.contains("parentMissing") || !parents.contains(e.id))
            : !attributes.value("railAbove").toBool()))
            embeds.parentSummary(item, e, mode == "thread");
        if (mode == "home" && topic.isEmpty() && e.kind == 1 && !hashtags.isEmpty())
            item["matchedTags"] = Hashtags::followed(e, hashtags);
        if (!e.zap.isEmpty() || e.kind == 7 || e.kind == 6 || e.kind == 16)
            item["saved"] = saved.contains(e.zap.isEmpty() ? e.parent : e.zap.value("id").toString());
        if (mode == "notifications") {
            static const QMap<int, QString> names{{1,"reply"},{2,"reaction"},{4,"zap"},{8,"repost"},{16,"mention"}};
            item["notification"] = names.value(notificationType(e));
            QStringList excerpts;
            item["notificationText"] = embeds.notificationText(e, &excerpts);
            activityStore.rememberQuotes(e.id, excerpts, view, versions);
            if (e.kind == 6 || e.kind == 16) item["text"] = "";
        }
        const Nostr::Event *cited = nullptr;
        if (!e.zap.isEmpty()) {
            auto zap = e.zap;
            const auto sender = zap.value("sender").toString(), recipient = zap.value("recipient").toString();
            const auto actor = sender.isEmpty() ? QVariantMap{{"name", tr("Anonymous")}, {"author", ""}} : identity(sender);
            zap["senderPerson"] = actor;
            zap["recipientPerson"] = identity(recipient);
            item["author"] = sender;
            item["name"] = actor.value("name");
            item["avatar"] = actor.value("avatar");
            item["text"] = zap.value("caption");
            item["photos"] = zap.value("photos");
            item["mediaInfo"] = zap.value("mediaInfo");
            for (const auto &key : {sender, recipient})
                if (!key.isEmpty() && people.size() < 160 && !people.contains(key)) people << key;
            const auto key = zapKey(e);
            cited = zapPost(e);
            if (cited) {
                zap["excerpt"] = cited->tags.value("title", cited->text).simplified().left(320);
                item["excerpt"] = zap["excerpt"];
            } else if (embeds.allowed(key, {}) && !view.contains(versions.value(key, key))) {
                if (Nostr::isId(key)) {
                    if (reactionTargets.size() < 160) reactionTargets << key;
                } else embeds.request(key, false, {});
                zap["unresolved"] = true;
            }
            item["zap"] = zap;
        }
        if (Content::collection(e.kind)) {
            auto collection = item.value("collection").toMap();
            const bool expanded = mode == "thread" && e.id == threadId;
            const int first = pane.bookmarkList == e.id ? pane.bookmarkStart : 0;
            const auto links = collection.value("entries").toList();
            QVariantList entries;
            int total = 0;
            for (const auto &link : links) {
                auto entry = link.toMap();
                const auto key = entry.value("key").toString();
                const auto id = versions.value(key, key);
                const auto author = entry.value("author").toString();
                if (!embeds.allowed(key, author)) continue;
                const bool nearby = expanded && entries.size() >= first && entries.size() < first + 24;
                if (expanded && entry.value("type") == "profile") publicDirectory.insert(key);
                if (!expanded && entries.size() >= 3) {
                    ++total;
                    continue;
                }
                if (entry.value("type") == "profile") {
                    if (profiles.contains(key)) {
                        const auto person = identity(key);
                        for (const auto *part : {"name", "avatar", "handle"}) entry.insert(part, person.value(part));
                        if (collection.value("people").toBool()) entry["nip05"] = identityClaim(profiles.value(key));
                    }
                    if (entries.size() < 3 && people.size() < 160 && !people.contains(key)) people << key;
                } else if (view.contains(id)) {
                    const auto cited = view.value(id);
                    if (muted.contains(cited.author) || !Content::displayable(cited)) continue;
                    entry.remove("browser");
                    entry["id"] = id;
                    const auto person = identity(cited.author);
                    entry["name"] = person.value("name");
                    if (nearby || !expanded) {
                        if (people.size() < 160 && !people.contains(cited.author)) people << cited.author;
                        entry["avatar"] = person.value("avatar");
                        if (cited.kind == 30023) entry["cover"] = safeImage(cited.photo);
                    }
                    if (cited.kind == 30023) {
                        auto title = cited.tags.value("title").trimmed();
                        if (title.isEmpty() && (nearby || !expanded))
                            title = Content::presentation(cited, false).value("title").toString();
                        entry["excerpt"] = title.left(160);
                    } else if (!Content::collection(cited.kind))
                        entry["excerpt"] = cited.tags.value("title", cited.text).simplified().left(160);
                }
                if (nearby && !collection.value("people").toBool())
                    embeds.requestBookmark(entry);
                ++total;
                entries << entry;
            }
            collection["entries"] = entries;
            collection["total"] = total;
            item["collection"] = collection;
        }
        if (e.kind == 1068) {
            const auto group = ballots.value(e.id);
            auto poll = Polls::tally(view.value(e.id), group.events, hidden, account, profiles, detectedMedia);
            if (group.partial && !poll.isEmpty()) poll["limited"] = true;
            item.insert("poll", poll);
            if (e.id == pane.voterPoll) {
                // Use the same verified, filtered order as the open voter list.
                for (const auto &vote : poll.value("ballots").toList().mid(pane.voterStart, pane.voterCount)) {
                    const auto key = vote.toMap().value("author").toString();
                    if (people.size() < 160 && !muted.contains(key) && !people.contains(key)) people << key;
                }
            }
        }
        const bool markdown = item.value("markdown").toBool();
        const auto &source = markdown ? pane.document.source : e;
        const auto mentions = mentionNames(source);
        item.insert("mentions", mentions);
        auto quotes = embeds.project(item, source, reactionTargets, !markdown && mode == "thread" && e.id == threadId);
        if (markdown) pane.document.links.render(item, mentions, quotes);
        if (mode != "notifications" && item.value("zap").toMap().value("unresolved").toBool())
            quotes.append(embeds.missingActivity(e, zapKey(e)));
        item.insert("quotes", quotes);
        if (e.zap.isEmpty() && mode != "notifications")
            LinkLayout::prepare(item, e, mode == "thread" && e.id == threadId
                ? LinkLayout::View::Thread : LinkLayout::View::Feed);
        if (mode != "notifications" && (e.zap.isEmpty() || cited)) {
            const auto &post = cited ? *cited : e;
            const bool inspect = expanded == post.id;
            // Many receipts can refer to one event. Project it once per
            // snapshot, even when only a later receipt is near the cursor.
            if (cited && zapCards.contains(post.id)) {
                auto card = zapCards.value(post.id);
                if (card.value("key") != zapKey(e)) card["key"] = zapKey(e);
                item["quotes"] = QVariantList{card};
                items.append(item);
                continue;
            }
            const bool nearby = nearbyPosts.contains(post.id);
            if (nearby && !activity.contains(post.id)) activity.append(post.id);
            const auto events = engagement.value(post.id);
            if (nearby || inspect || threadId == post.id) appActivity.watch(post, events, muted);
            if (nearby || inspect) {
                for (const auto *event : events) (event->author == account ? ownIds : otherIds).append(event->id);
            }
            QVariantMap card;
            if (cited) {
                card = embeds.preview(post, zapKey(e), false);
                card["zapTarget"] = true;
                if (!card.contains("original")) prepareActions(card, post);
                card["saved"] = saved.contains(post.id);
            }
            Engagement::populate(cited ? card : item, post, engagementContext, events, replies.value(post.id),
                active && (expanded.isEmpty() ? nearby : inspect), inspect, people);
            if (cited) {
                zapCards.insert(post.id, card);
                item["quotes"] = QVariantList{card};
            }
        }
        if (inbox) items[index] = item;
        else items.append(item);
        if (e.zap.isEmpty() && people.size() < 160 && !people.contains(e.author))
            people.append(e.author);
    }
    appActivity.subscribe(filters, special);
    if (!expanded.isEmpty() && view.contains(expanded) && !hidden.contains(expanded)) {
        QJsonArray detail;
        for (const auto &kinds : {QJsonArray{1, 1111, 1244}, QJsonArray{6, 16}, QJsonArray{7}, QJsonArray{9735}})
            detail.append(QJsonObject{{"kinds", kinds}, {"#e", QJsonArray{expanded}}, {"limit", 80}});
        const auto address = view.value(expanded).address;
        if (!address.isEmpty())
            detail.append(QJsonObject{{"kinds", QJsonArray{1111, 1244}}, {"#a", QJsonArray{address}}, {"limit", 80}});
        filters.insert("details", detail);
    }
    if (!activity.isEmpty()) {
        // Keep the signed-in user's activity visible even on busy notes.
        filters.insert("activity", {
            QJsonObject{{"kinds", QJsonArray{1, 1111, 1244}}, {"#e", activity}, {"limit", 80}},
            QJsonObject{{"kinds", QJsonArray{9735}}, {"#e", activity}, {"limit", 64}},
            QJsonObject{{"kinds", QJsonArray{6, 7, 16}}, {"#e", activity}, {"limit", 160}},
            QJsonObject{{"kinds", QJsonArray{6, 7, 16}}, {"authors", QJsonArray{account}},
                        {"#e", activity}, {"limit", 128}}
        });
        // Undo events reference the engagement ID, not the original note.
        auto ids = (ownIds + otherIds).mid(0, 256);
        ids.sort();
        if (!ids.isEmpty())
            filters.insert("undos", {QJsonObject{{"kinds", QJsonArray{5}},
                {"#e", QJsonArray::fromStringList(ids)}, {"limit", 128}}});
    }
    // Check deletion targets across feeds, embedded notes and open threads.
    // Addresses cover older versions without hiding future replacements.
    QJsonArray watched, addresses;
    auto watch = [&](const QString &id) {
        if (watched.size() >= 48 || !view.contains(id) || watched.contains(id)) return;
        if (hidden.contains(id) && !threadRows.value(id).contains("mutedText")) return;
        watched.append(id);
        pane.pageIds.insert(id);
        const auto address = view.value(id).address;
        if (!address.isEmpty() && !addresses.contains(address)) addresses.append(address);
    };
    for (const auto &quote : std::as_const(bioQuotes)) {
        const auto card = quote.toMap();
        watch(card.value("id").toString());
        watch(card.value("attestation").toMap().value("preview").toMap().value("id").toString());
    }
    for (int i = first; i < items.size() && i < first + 2 * activityStep; ++i) {
        const auto item = items.at(i).toMap();
        watch(item.value("listId", item.value("id")).toString());
        auto watchAssertion = [&](const QVariantMap &entry) {
            watch(entry.value("attestation").toMap().value("preview").toMap().value("id").toString());
        };
        watchAssertion(item);
        for (const auto &quote : item.value("quotes").toList()) {
            watch(quote.toMap().value("id").toString());
            watchAssertion(quote.toMap());
        }
        watch(item.value("zap").toMap().value("id").toString());
    }
    if (!watched.isEmpty()) {
        QJsonArray requests{QJsonObject{{"kinds", QJsonArray{5}}, {"#e", watched}, {"limit", 128}}};
        if (!addresses.isEmpty())
            requests.append(QJsonObject{{"kinds", QJsonArray{5}}, {"#a", addresses}, {"limit", 128}});
        filters.insert("deletions", requests);
    }
    if (!reactionTargets.isEmpty())
        filters.insert("reactions", {QJsonObject{{"ids", QJsonArray::fromStringList(sorted(reactionTargets))}}});
    // A verified zap split has its own short-lived subscription. Use the
    // normal profile routes and leave payment relay hints for final review.
    QStringList missingSplits;
    QVariantMap splitPeople;
    for (const auto &key : std::as_const(splitKeys)) {
        if (muted.contains(key)) continue;
        if (profiles.contains(key)) {
            const auto person = identity(key);
            splitPeople.insert(key, QVariantMap{{"name", person["name"]}, {"avatar", person["avatar"]}});
        } else if (!people.contains(key)) {
            missingSplits.append(key);
        }
    }
    if (!missingSplits.isEmpty())
        filters.insert("split-profiles", authorsFilter(missingSplits,
            {{"kinds", QJsonArray{0}}, {"limit", missingSplits.size()}}));
    // Only public contacts are eligible for directory lookups. A private mute
    // must never turn into a profile request when the user opens the sheet.
    QStringList directoryKeys;
    for (const auto &key : std::as_const(visibleContacts))
        if ((contacts.contains(key) || publicDirectory.contains(key)) && !people.contains(key)) directoryKeys << key;
    if (!directoryKeys.isEmpty())
        filters.insert("directory", authorsFilter(directoryKeys, {{"kinds", QJsonArray{0}}, {"limit", directoryKeys.size()}}));
    people.sort();
    filters.insert("profiles", authorsFilter(people, {{"kinds", QJsonArray{0}}, {"limit", people.size()}}));
    const auto threadAuthor = mode != "thread" ? QString()
        : view.contains(threadId) ? view.value(threadId).author
        : target.contains(':') ? target.section(':', 1, 1) : pointers.value(target).author;
    route(pane, routes, filters, special, authors, profile ? target : topicAuthor, threadAuthor, personal);
    if (pane.id == focusedColumn) {
        auto reportWriters = personal.write;
        const auto unavailable = pool->unavailable();
        reportWriters.removeIf([&](const QUrl &url) { return unavailable.contains(url); });
        reports->routes(reportWriters, base);
        if (profile && active && !relays.isEmpty() && !qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) {
            const auto writers = destinationLists.value(target).write;
            profileSweep->read(target, mode, writers.isEmpty() ? base : writers, pane.until);
        }
    }
    if (profile) {
        const auto metadata = profiles.value(target);
        header["nip05"] = identityClaim(metadata);
        header["website"] = profileWebsite(metadata["website"].toString());
        const auto address = metadata["lud16"].toString().trimmed();
        static const QRegularExpression lightning(R"(\A[a-zA-Z0-9._+-]{1,128}@[a-zA-Z0-9.-]{1,253}\z)");
        if (lightning.match(address).hasMatch()) header["lightning"] = address;
    }
    if (!repository.isEmpty()) {
        QStringList writes;
        for (const auto &relay : issues.writeRelays(repository)) writes.append(relay.toString());
        header["issueRepository"] = repository;
        header["issueRelays"] = writes;
        header["moreIssues"] = moreIssues;
    }
    header["cacheProblem"] = cacheProblem;
    header["filteredPage"] = items.isEmpty() && filtered;
    if (mode == "thread" && items.size() == 1) {
        const auto row = threadRows.value(threadId);
        header["statusGap"] = row.value("gap");
        header["statusPending"] = row.value("loading");
    }
    // Status snapshots only identify public targets. Never include a local
    // search query, account settings, bearer tokens or relay hints.
    if (profile) header["statusTarget"] = target;
    else if (mode == "thread") header["statusTarget"] = target;
    else if (!repository.isEmpty()) header["statusTarget"] = repository;
    else if (!topic.isEmpty()) header["statusTarget"] = "#" + topic;
    header["deliveryUnavailable"] = !delivery->available() && !qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT");
    const auto options = ReactionChoices::options(myReactions, emojiCollection.choices);
    header["suggestions"] = options.suggestions;
    header["recentReactions"] = options.recent;
    header["customReactions"] = options.custom;
    header["threadId"] = threadId;
    if (mode == "thread") {
        const auto &state = pane.threadVisit;
        if (state.depth > 31 || !state.branches.isEmpty())
            header["expansion"] = QVariantMap{{"ancestors", state.depth}, {"branches", state.branches}};
    }
    header["lists"] = lists;
    header["locked"] = locked;
    header["following"] = sorted(contacts);
    header["muted"] = sorted(muted);
    header["words"] = sorted(signedWords);
    header["hashtags"] = sorted(hashtags);
    QVariantList directoryEntries;
    // Lists.qml already has the full keys. Only send display data for known profiles.
    for (const auto &key : sorted(contacts | muted))
        if (profiles.contains(key)) directoryEntries << identity(key);
    header["people"] = directoryEntries;
    if (!splitPeople.isEmpty()) header["splitPeople"] = splitPeople;
    header["categories"] = discovered;
    header["mainCategories"] = categories.value(QString{});
    header["pageLimit"] = pane.page.depth;
    header["pageStart"] = pane.page.first;
    header["isProfile"] = profile;
    if (!topicAuthor.isEmpty()) header["topicAuthor"] = identity(topicAuthor);
    header["self"] = identity(account);
    header.insert("outbox", outbox.mid(0, 4));
    header.insert("writeRelays", outbox);
    // A desktop link can target a cached post outside the current feed.
    // Carry the same visibility decisions as this snapshot, including the
    // resolved version of a replaceable post, without exposing them to QML.
    for (auto it = versions.cbegin(); it != versions.cend(); ++it)
        if (hidden.contains(it.value())) hidden.insert(it.key());
    return {pane.id, std::move(items), std::move(header), std::move(hidden), profiles, personal};
}

void Reader::present(Projection &result) {
    auto &[id, items, header, hidden, people, personal] = result;
    auto &pane = column(id);
    const bool sweeping = id == focusedColumn && profileSweep->loadingFeed();
    if (pane.until && !(id == focusedColumn && profileSweep->loadingHistory())
        && (!pool->loadingHistory(id) || !pane.historyDeadline.isActive())) {
        pane.historyDeadline.stop();
        pane.advanceBefore = 0;
        pane.until = 0;
        if (!batch->isActive()) batch->start(100);
    }
    if (pane.refreshing) {
        const auto thread = pane.mode == "thread" ? pane.target : QString();
        if (!pane.opening.isActive() || (active && !pool->loadingSelection(id, thread) && !sweeping)) {
            pane.opening.stop();
            pane.refreshing = false;
        }
    } else if (!items.isEmpty() || pane.mode == "lookup" || pane.mode == "saved"
               || (pane.mode == "search" && !pane.target.startsWith('#'))
               || (active && !pool->loadingFeed(id) && !sweeping)) {
        pane.opening.stop();
    }
    // An empty list cannot trigger scroll pagination. Like Android,
    // try up to three older pages, only while the selected feed advances.
    if (!items.isEmpty()) pane.emptyPages = 0;
    else if (active && id == focusedColumn && !pane.opening.isActive() && !sweeping
             && !pane.until && pane.emptyPages < 3 && pane.rawBoundary
             && (!pane.lastBoundary || pane.rawBoundary < pane.lastBoundary)
             && pool->connectedCount() > 0) {
        ++pane.emptyPages;
        pane.requestHistory(pane.rawBoundary);
        if (!batch->isActive()) batch->start(100);
    }
    header["refreshing"] = pane.refreshing;
    header["loadingFeed"] = pane.opening.isActive() || (items.isEmpty() && pane.until);
    header["loadingHistory"] = !items.isEmpty() && pane.until > 0;
    header["connectedRelays"] = pool->connectedCount();
    emit snapshot(id, pane.generation, items, header, pool->online(base), cacheError(), hidden, people);
}

void Reader::focusIndex(int id, int serial, int index, int capacity) {
    if (!visibleColumns.contains(id)) return;
    auto &pane = column(id);
    if (pane.generation != serial || index < 0) return;
    if (pane.mode == "photos") pane.gridCapacity = qBound(0, capacity, pane.maximum());
    // A wide grid can fit more than a page. Grow the local window without
    // requesting history or advancing past the newest photos.
    if (pane.mode == "photos" && qMin(capacity, pane.maximum()) > pane.page.depth) {
        pane.page.depth = qMin(capacity, pane.maximum());
        if (!batch->isActive()) batch->start(30);
    }
    if (index == pane.focus) return;
    const int step = pane.mode == "bookmarks" ? bookmarkStep
                   : pane.mode == "notifications" ? notificationStep : activityStep;
    const bool newWindow = index / step != pane.focus / step;
    pane.focus = index;
    if ((pane.mode == "thread" || pane.trackingPolls || newWindow) && !batch->isActive()) batch->start(100);
}

void Reader::more(qint64 oldest) {
    auto &pane = column(focusedColumn);
    if (pane.mode == "repository") return;
    const int maximum = pane.maximum();
    if ((pane.page.depth >= maximum && pane.mode == "notifications") || pane.mode == "hashtags" || pane.mode == "thread"
        || pane.until || oldest <= 1 || oldest != pane.visibleBoundary) return;
    // A cached page says nothing about older notes on other outboxes.
    const bool profile = Nostr::isId(pane.target) && pane.mode != "search";
    if (!pane.cachedPage || (profile && active && (!pane.lastBoundary || oldest < pane.lastBoundary))) {
        if (!active || pane.mode == "lookup" || pane.mode == "saved"
            || (pane.mode == "search" && !pane.target.startsWith('#'))) return;
        // An older page with no matching posts leaves the last visible
        // row unchanged. Continue from the events we actually received.
        auto boundary = oldest;
        if (pane.lastBoundary && oldest >= pane.lastBoundary) {
            if (!pane.rawBoundary || pane.rawBoundary >= pane.lastBoundary) return;
            boundary = pane.rawBoundary;
        }
        pane.requestHistory(boundary);
    }
    // A negative boundary allows cached posts tied at the same second.
    pane.advanceBefore = pane.page.depth < maximum ? 0 : (pane.cachedPage ? -1 : oldest);
    pane.page.depth = qMin(maximum, pane.page.depth + Column::pageSize);
    update();
}

void Reader::restoreNote(Column &pane, const QString &id) {
    if (cache.contains(id) || !Nostr::isId(id)) return;
    auto event = pane.issueBrowser.lookup(id);
    if (event.id.isEmpty()) event = activityStore.lookup({id}, cache, deletions).value(id);
    if (!event.id.isEmpty() && Content::readable(event.kind)) retain(event);
}

void Reader::bookmark(QString id) {
    restoreNote(column(focusedColumn), id);
    if (!cache.contains(id))
        return;
    if (!saved.remove(id) && saved.size() < 100)
        saved.insert(id);
    flush->start(100);
    update();
}

void Reader::previewWords(QString owner, QHash<QString, bool> changes) {
    if (owner != account || account.isEmpty() || changes == pendingWords) return;
    pendingWords = std::move(changes);
    mutedText.clear();
    feedDiscovery->stop();
    update();
}

void Reader::previewMute(QString owner, QString key, int state) {
    if (owner != account || account.isEmpty()) return;
    if (state < 0) pendingMutes.remove(key);
    else pendingMutes.insert(key, state != 0);
    feedDiscovery->stop();
    update();
}
