#include "delivery.h"
#include "publisher.h"
#include <QDateTime>
#include <QEventLoop>
#include <QSettings>
#include <algorithm>

Delivery::Delivery(QObject *parent)
    : QObject(parent), publisher(new Publisher(this)), retry(new QTimer(this)), background(new QTimer(this)),
      resume(new QTimer(this)) {
    clock.start();
    retry->setSingleShot(true);
    background->setSingleShot(true);
    resume->setSingleShot(true);
    connect(resume, &QTimer::timeout, this, [this] {
        if (!active && network && !owner.isEmpty() && !protectedIds.isEmpty()) {
            background->start(120000);
            wake();
        }
    });
    connect(retry, &QTimer::timeout, this, &Delivery::drain);
    connect(background, &QTimer::timeout, this, &Delivery::drain);
    connect(publisher, &Publisher::finished, this, &Delivery::finish);
    connect(publisher, &Publisher::accepted, this, [this](const QString &id, const QUrl &url) {
        emit accepted(id, url);
        if (publisher->broadcasting(id)) acknowledge(id);
    });
}

void Delivery::open(const QString &directory, const QString &account) {
    close();
    if (qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) return;
    if (!journal.open(directory, account)) return;
    owner = account;
    this->directory = directory;
    refresh();
    setRecovery(QSettings("dergigi", "feather-desktop").value("deliveryMode/" + account).toInt() == 3);
    if (!active && !protectedIds.isEmpty()) background->start(120000);
}

// Match Android's bounded delivery window. Keep the same signed records,
// relay choices, in-flight requests and retry deadlines. Never reopen a
// journal or start work on behalf of an account that has signed out.
void Delivery::finishAfterClose() {
    if (!available() || (protectedIds.isEmpty() && running.isEmpty())) return;
    QEventLoop window;
    QTimer handoff;
    handoff.setInterval(150);
    connect(&handoff, &QTimer::timeout, &window, [&] {
        if (journal.foregroundWaiting()) window.quit();
    });
    connect(this, &Delivery::changed, &window, [&] {
        if (protectedIds.isEmpty() && running.isEmpty()) window.quit();
    });
    QTimer::singleShot(120000, Qt::PreciseTimer, &window, &QEventLoop::quit);
    journal.yieldForeground();
    handoff.start();
    // The GUI no longer forwards reachability changes. Let the existing
    // retry schedule handle a connection returning during this window.
    reachable(true);
    foreground(true);
    window.exec();
}

void Delivery::close() {
    retry->stop();
    resume->stop();
    rest = 30000;
    background->stop();
    publisher->reset();
    journal.close();
    recovery = false;
    directory.clear();
    nonce.clear();
    owner.clear();
    fallback.clear();
    relays.clear();
    workerRoutes.clear();
    running.clear();
    settled.clear();
    failures.clear();
    due.clear();
    connected = false;
    refresh();
}

bool Delivery::enqueue(const Nostr::Event &event, const QJsonObject &context) {
    if (owner.isEmpty() || owner != event.author || !journal.enqueue(event, context)) return false;
    // The atomic journal transaction may have superseded in-flight social
    // events. A late OK must never settle a new action on the same note.
    for (const auto &id : QSet<QString>(running))
        if (!pending(id) && !publisher->broadcasting(id)) { publisher->cancel(id); running.remove(id); }
    for (const auto &id : due.keys())
        if (!pending(id)) { due.remove(id); failures.remove(id); settled.remove(id); }
    refresh();
    updateRecovery();
    if (!active) {
        resume->stop();
        rest = 30000;
        background->start(120000);
    }
    wake();
    return true;
}

void Delivery::refresh() {
    protectedIds.clear();
    reactions.clear();
    reposts.clear();
    for (const auto &event : journal.events()) {
        protectedIds.insert(event.id);
        const auto target = context(event.id)["id"].toString();
        if (!target.isEmpty()) protectedIds.insert(target);
        int kind = event.kind;
        if (kind == 5) {
            for (const auto &value : event.raw["tags"].toArray()) {
                const auto tag = value.toArray();
                if (tag.at(0) == "k") kind = tag.at(1).toString().toInt();
            }
        }
        const auto parent = event.kind == 5 ? target : event.parent;
        if (kind == 7) reactions[parent].append(event.id);
        if (kind == 6 || kind == 16) reposts[parent].append(event.id);
    }
}

void Delivery::annotate(QVariantMap &row, const QString &id) const {
    auto sending = [this](const QStringList &ids) {
        return std::any_of(ids.begin(), ids.end(), [this](const QString &key) { return running.contains(key); });
    };
    row["pending"] = pending(id);
    row["publishing"] = running.contains(id);
    row["pendingReaction"] = reactions.contains(id);
    row["pendingRepost"] = reposts.contains(id);
    row["publishingReaction"] = sending(reactions.value(id));
    row["publishingRepost"] = sending(reposts.value(id));
}

void Delivery::foreground(bool enabled) {
    active = enabled;
    resume->stop();
    rest = 30000;
    if (enabled) background->stop();
    else if (!protectedIds.isEmpty()) background->start(120000);
    wake();
}

void Delivery::reachable(bool enabled) {
    if (network == enabled) return;
    network = enabled;
    if (network) {
        due.clear();
        if (!active && !protectedIds.isEmpty()) {
            resume->stop();
            background->start(120000);
        }
    }
    wake();
}

void Delivery::reconcile(const QList<QUrl> &base, const QHash<QString, RelayPlan::List> &lists,
                         const QSet<QString> &deleted, bool online) {
    const bool firstPlan = fallback.isEmpty() && !base.isEmpty();
    fallback = base;
    relays = lists;
    if (online && !connected) due.clear();
    connected = online;
    if (owner.isEmpty() || (protectedIds.isEmpty() && running.isEmpty())) return;
    for (const auto &id : running.values()) {
        if (!deleted.contains(id)) continue;
        publisher->cancel(id);
        running.remove(id);
    }
    for (const auto &event : journal.events())
        if (deleted.contains(event.id)) acknowledge(event.id);
    if (firstPlan) updateRecovery();
    if (!retry->isActive() && running.size() < 2) wake();
}

void Delivery::wake() {
    if (!owner.isEmpty()) retry->start(0);
}

void Delivery::acknowledge(const QString &id) {
    if (!pending(id) || settled.contains(id)) return;
    // A verified echo can arrive before the first OK. Neither should
    // interrupt delivery of the post to the rest of the author's outbox.
    if (!publisher->broadcasting(id) && running.remove(id)) publisher->cancel(id);
    remove(id);
    emit changed();
    wake();
}

void Delivery::remove(const QString &id) {
    if (!journal.confirm(id)) {
        // Retry the local commit only. A disk error after acceptance is not
        // a reason to transmit an already confirmed event again.
        if (!settled.contains(id)) {
            settled.insert(id);
            updateRecovery();
        }
        due.insert(id, clock.elapsed() + 10000);
        return;
    }
    settled.remove(id);
    failures.remove(id);
    due.remove(id);
    refresh();
    updateRecovery();
}

void Delivery::finish(const QString &id, bool confirmed) {
    if (!running.remove(id)) return;
    if (!pending(id) || settled.contains(id)) {
        emit changed();
        wake();
        return;
    }
    if (confirmed) remove(id);
    else {
        const int attempt = qMin(4, failures.value(id));
        failures[id] = attempt + 1;
        due[id] = clock.elapsed() + (5000 << attempt);
    }
    emit changed();
    wake();
}

QList<QUrl> Delivery::destinations(int eventKind, const QJsonObject &target) const {
    const bool post = Publisher::isPost(eventKind);
    const auto writers = relays.value(owner).write.mid(0, post ? Publisher::maxWriters : 2);
    auto urls = writers + relays.value(target["pubkey"].toString()).read.mid(0, 2);
    const auto kind = target["kind"].toInt();
    if (kind == 1621) urls << QUrl("wss://relay.ngit.dev") << QUrl("wss://gitnostr.com");
    const bool useFallback = !post || writers.isEmpty();
    if (useFallback) {
        urls += fallback;
        urls += RelayPlan::seeds().mid(0, 4);
    }
    QList<QUrl> selected;
    for (const auto &url : urls) {
        if (!selected.contains(url)) selected << url;
        if (selected.size() == (useFallback ? 4 : Publisher::maxDestinations)) break;
    }
    return selected;
}

void Delivery::drain() {
    retry->stop();
    if (owner.isEmpty() || journal.foregroundWaiting()) return;
    if (!network || (!active && !background->isActive())) {
        // While the app is open, space out successive background windows.
        if (network && !resume->isActive() && !protectedIds.isEmpty()) {
            resume->start(rest);
            rest = qMin(900000, rest * 2);
        }
        if (!running.isEmpty()) {
            publisher->reset();
            running.clear();
            emit changed();
        }
        return;
    }
    const auto now = clock.elapsed();
    qint64 next = -1;
    bool changedState = false;
    for (const auto &event : journal.events()) {
        const auto &id = event.id;
        if (running.contains(id) || event.author != owner) continue;
        const auto target = context(id);
        if (event.kind != 5 && (pending(event.parent) || pending(target["id"].toString()))) continue;
        if (due.value(id) > now) {
            if (next < 0 || due.value(id) < next) next = due.value(id);
            continue;
        }
        if (settled.contains(id) || (event.expires && event.expires <= QDateTime::currentSecsSinceEpoch())) {
            remove(id);
            if (settled.contains(id)) next = now + 10000;
            else changedState = true;
            continue;
        }
        if (running.size() >= 2) continue;
        running.insert(id);
        publisher->start(event, workerRoutes.isEmpty() ? destinations(event.kind, target) : workerRoutes.value(id), target);
        changedState = true;
    }
    if (next >= 0) retry->start(int(qMax<qint64>(1, next - now)));
    if (changedState) emit changed();
}
