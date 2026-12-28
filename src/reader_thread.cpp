#include "replyspam.h"
#include "reader.h"
#include "content.h"
#include "issues.h"
#include "threadgraph.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <algorithm>

namespace {
constexpr int lookupTimeout = 15000;
QJsonArray addressRequest(const QString &address) {
    return {QJsonObject{{"kinds", QJsonArray{address.section(':', 0, 0).toInt()}},
                        {"authors", QJsonArray{address.section(':', 1, 1)}},
                        {"#d", QJsonArray{address.section(':', 2)}}, {"limit", 1}}};
}

QString subscription(const QString &id, const QString &selected) {
    if (Nostr::isId(id)) return id;
    if (id == selected) return "address";
    return "parent-" + QString::fromLatin1(QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha256).toHex().left(48));
}
}

void Reader::expandThread(QString id) {
    auto &pane = column(focusedColumn);
    if (account.isEmpty() || pane.mode != "thread" || !pane.gapActions.contains(id)) return;
    auto &state = pane.threadVisit;
    const auto action = pane.gapActions.value(id);
    if (action == "earlier") state.depth = qMin(255, state.depth + 32);
    else if (action == "missing") {
        if (pane.missingSince.contains(id)) return;
        pane.exhausted.remove(id);
        pane.requestedGap = id;
    } else {
        state.branches.removeOne(id);
        state.branches.append(id);
        if (state.branches.size() > 64) state.branches.removeFirst();
    }
    update();
}

QString Reader::muteTitle(const Nostr::Event &event) {
    for (const auto &entry : event.raw["tags"].toArray()) {
        const auto tag = entry.toArray();
        if (tag.at(0) == "title" || (event.kind == 1621 && tag.at(0) == "subject")) {
            return tag.at(1).toString();
        }
    }
    return {};
}

// Muted authors skip the ordinary word filter. Use the same check before
// offering a cached copy, including replies restored from activity history.
bool Reader::matchesWord(const Nostr::Event &event, const QSet<QString> &words) {
    if (words.isEmpty()) return false;
    if (mutedText.contains(event.id)) return mutedText.value(event.id);
    const auto body = event.text.toLower();
    const auto title = muteTitle(event).toLower();
    const bool match = std::any_of(words.cbegin(), words.cend(), [&](const QString &phrase) {
        return body.contains(phrase) || title.contains(phrase);
    });
    if (cache.contains(event.id)) mutedText.insert(event.id, match);
    return match;
}

QString Reader::projectThread(Column &pane, QStringList &members, QStringList &branchAuthors, const ActivityStore::Events &view, const QHash<QString, QString> &versions, const QHash<QString, QString> &parents,
                              const QSet<QString> &hidden, const QSet<QString> &deleted, const QSet<QString> &muted, const QSet<QString> &words,
                              QList<Nostr::Event> &visible, QHash<QString, QVariantMap> &attributes,
                              RelayFilters::Filters &filters, QHash<QUrl, QSet<QString>> &special) {
    const auto &target = pane.target;
    const auto selected = versions.value(target, target);
    if (!Nostr::isId(target) && selected != target && !muted.contains(target.section(':', 1, 1)))
        filters.insert("address", addressRequest(target));
    QSet<QString> mutedRows;
    const auto timestamp = QDateTime::currentSecsSinceEpoch();
    for (const auto &id : hidden) {
        const auto event = view.constFind(id);
        if (event == view.cend() || deleted.contains(id)
            || (!sensitive && event->sensitive) || (event->expires && event->expires <= timestamp)
            || Content::collection(event->kind) || !Content::displayable(*event)) continue;
        if (muted.contains(event->author) || matchesWord(*event, words)) mutedRows.insert(id);
    }
    const auto &state = pane.threadVisit;
    const auto projection = ThreadGraph::build(selected, view, parents, hidden, deleted, mutedRows, following, replySpam->flagged(),
                                                state.depth, state.branches, pane.focus);
    for (const auto &id : projection.candidates) {
        const auto event = view.constFind(id);
        if (event != view.cend() && !hidden.contains(id) && !following.contains(event->author))
            replySpam->include(*event);
    }
    QStringList missing;
    bool firstMuted = true, firstSpam = true;
    pane.gapActions.clear();
    for (const auto &row : projection.rows) {
        const auto &id = row.id;
        QVariantMap data{{"id", id}, {"railAbove", row.railAbove}, {"railBelow", row.railBelow},
                         {"moreBranch", row.moreBranch}};
        if (row.moreBranch) pane.gapActions.insert(id, "branch");
        if (row.gap.isEmpty()) {
            visible.append(view.value(id));
            members << id;
        } else {
            // Gap delegates receive neither the event nor its media and action metadata.
            Nostr::Event placeholder;
            placeholder.id = id;
            visible.append(placeholder);
            data["gap"] = row.gap;
            if (row.gap == "earlier" && state.depth >= 255) data["ancestorLimit"] = state.depth;
            else if (row.gap == "missing" || row.gap == "earlier") pane.gapActions.insert(id, row.gap);
            if (row.gap == "missing") missing.append(id);
            if (row.gap == "unsupported") {
                const auto pointer = Nostr::isId(id) ? Nostr::encode(id, false) : Nostr::encodeAddress(id, true);
                if (!pointer.isEmpty()) data["externalUrl"] = "https://njump.me/" + pointer;
            }
            const bool concealed = row.gap == "muted" || row.gap == "spam";
            if (concealed) {
                members << id;
                if (row.mutedSection && row.gap == "muted") {
                    data["mutedSection"] = true;
                    data["mutedStart"] = firstMuted;
                    firstMuted = false;
                } else if (row.mutedSection && row.gap == "spam") {
                    data["spamStart"] = firstSpam;
                    firstSpam = false;
                }
            }
            if (row.gap == "deleted" || concealed) {
                const auto original = view.constFind(id);
                if (row.gap == "muted" && original != view.cend() && !muted.contains(original->author))
                    data["wordMatch"] = true;
                // Revealing a muted row bypasses both mute filters for that row
                // only. A deleted copy still has to pass both filters.
                if (original != view.cend() && Content::readable(original->kind) && !Content::collection(original->kind)
                    && (sensitive || !original->sensitive)
                    && (!original->expires || original->expires > timestamp) && (row.gap == "spam" || !original->text.trimmed().isEmpty())
                    && (row.gap == "muted" || (!muted.contains(original->author) && !matchesWord(*original, words)))) {
                    if (original->expires) data["expires"] = original->expires;
                    if (row.gap == "deleted") data["deletedText"] = original->text;
                    else {
                        data["mutedAuthor"] = original->author;
                        data["mutedName"] = identity(original->author).value("name");
                        data["mutedText"] = row.gap == "spam" ? original->raw["content"].toString() : original->text;
                    }
                }
            }
        }
        attributes.insert(id, data);
    }
    if (members.removeOne(selected)) members.prepend(selected);

    // Share exact lookups with quotes and stop waiting after EOSE or a deadline.
    // The explicitly requested gap gets first choice of the eight parent slots.
    if (missing.removeOne(pane.requestedGap)) missing.prepend(pane.requestedGap);
    pane.missingSince.removeIf([&](auto it) { return !missing.contains(it.key()); });
    pane.lookupDeadline.stop();
    const auto now = lookupClock.elapsed();
    int budget = 8;
    for (const auto &id : std::as_const(missing)) {
        const auto name = subscription(id, selected);
        if (pane.missingSince.contains(id) && (now - pane.missingSince.value(id) >= lookupTimeout ||
                                               (active && !pool->awaiting(pane.id, name)))) {
            pane.missingSince.remove(id);
            pane.exhausted.insert(id);
        }
        if (pane.exhausted.contains(id) || cacheError() || !active || relays.isEmpty()
            || qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT") || (id != selected && budget-- <= 0)) {
            pane.missingSince.remove(id);
            continue;
        }
        if (!pane.missingSince.contains(id)) pane.missingSince.insert(id, now);
        const auto wait = int(lookupTimeout - (now - pane.missingSince.value(id)));
        if (!pane.lookupDeadline.isActive() || wait < pane.lookupDeadline.remainingTime())
            pane.lookupDeadline.start(qMax(1, wait));
        attributes[id]["loading"] = true;
        filters.insert(name, Nostr::isId(id) ? QJsonArray{QJsonObject{{"ids", QJsonArray{id}}}} : addressRequest(id));
        if (id.startsWith("32267:"))
            special[QUrl("wss://relay.zapstore.dev")].insert(name);
        if (id == selected) continue;
        for (const auto &child : std::as_const(visible)) {
            if (parents.value(child.id) != id) continue;
            if (child.appDiscussion() && Nostr::isId(id))
                special[QUrl("wss://relay.zapstore.dev")].insert(name);
            if (special.size() >= 2 || child.parentHint.isEmpty()) continue;
            const auto urls = RelayPlan::parse({QJsonArray{"r", child.parentHint}}).read;
            if (!urls.isEmpty()) special[urls.first()].insert(name);
            break;
        }
    }
    if (!pane.missingSince.contains(pane.requestedGap)) pane.requestedGap.clear();
    const auto parent = parents.value(selected);
    if (!parent.isEmpty() && !members.contains(parent) && members.contains(selected)) {
        attributes[selected]["parentMissing"] = true;
        attributes[selected]["parentPending"] = pane.missingSince.contains(parent);
    }

    // Root scopes provide candidates, never a join. Only the resolved parent
    // map decides which branch receives each reply.
    const auto scope = view.value(selected);
    QJsonArray children;
    const auto ids = QJsonArray::fromStringList(projection.discover);
    if (!ids.isEmpty()) {
        children.append(QJsonObject{{"kinds", QJsonArray{1, 1111, 1244}}, {"#e", ids}, {"limit", 320}});
        QJsonArray roots{selected};
        if (!scope.root.isEmpty() && scope.root != selected && !hidden.contains(scope.root)) {
            roots.append(scope.root);
            children.append(QJsonObject{{"kinds", QJsonArray{1}}, {"#e", QJsonArray{scope.root}}, {"limit", 128}});
        }
        children.append(QJsonObject{{"kinds", QJsonArray{1111, 1244}}, {"#E", roots}, {"limit", 128}});
    }
    const auto address = scope.address.isEmpty() ? scope.rootAddress : scope.address;
    if (!address.isEmpty() && !hidden.contains(selected) && !muted.contains(address.section(':', 1, 1))) {
        for (const auto &key : {"#a", "#A"})
            children.append(QJsonObject{{"kinds", QJsonArray{1111, 1244}}, {key, QJsonArray{address}}, {"limit", 160}});
    }
    if (!children.isEmpty()) filters.insert("children", children);

    // Only actual thread rows belong in this subscription. The ordinary
    // deletion watch can include quotes, receipts and unrelated profile links.
    QStringList known, addresses;
    for (const auto &event : std::as_const(visible)) {
        if (event.author.isEmpty()) continue; // gaps and concealed rows
        known.append(event.id);
        if (!event.address.isEmpty()) addresses.append(event.address);
        if (branchAuthors.size() < 4 && projection.discover.contains(event.id)
            && !branchAuthors.contains(event.author)) branchAuthors.append(event.author);
    }
    if (!known.isEmpty()) {
        known.sort();
        QJsonArray requests{QJsonObject{{"kinds", QJsonArray{5}}, {"#e", QJsonArray::fromStringList(known)}, {"limit", 256}}};
        if (!addresses.isEmpty()) {
            addresses.removeDuplicates();
            addresses.sort();
            requests.append(QJsonObject{{"kinds", QJsonArray{5}}, {"#a", QJsonArray::fromStringList(addresses)}, {"limit", 256}});
        }
        filters.insert("thread-deletions", requests);
    }
    if (scope.kind == 1621 || (scope.kind == 1111 && scope.rootKind == "1621")) {
        for (const auto &url : Issues::grasp()) special[url].insert("children");
    }
    return selected;
}
