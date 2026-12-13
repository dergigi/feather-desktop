#include "reader.h"
#include "content.h"
#include "threadgraph.h"
#include <QCryptographicHash>
#include <QDateTime>

namespace {
constexpr int lookupTimeout = 12000;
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
    if (account.isEmpty() || mode != "thread" || !gapActions.contains(id)) return;
    auto &state = visits[target];
    const auto action = gapActions.value(id);
    if (action == "earlier") state.depth = qMin(255, state.depth + 32);
    else if (action == "missing") {
        if (missingSince.contains(id)) return;
        exhausted.remove(id);
        requestedGap = id;
    } else {
        state.branches.removeOne(id);
        state.branches.append(id);
        if (state.branches.size() > 64) state.branches.removeFirst();
    }
    update();
}

QString Reader::projectThread(const ActivityStore::Events &view, const QHash<QString, QString> &versions, const QHash<QString, QString> &parents,
                              const QSet<QString> &hidden, const QSet<QString> &deleted, const QSet<QString> &muted,
                              QList<Nostr::Event> &visible, QHash<QString, QVariantMap> &attributes,
                              RelayFilters::Filters &filters, QHash<QUrl, QSet<QString>> &special) {
    const auto selected = versions.value(target, target);
    if (!Nostr::isId(target) && selected != target) filters.insert("address", addressRequest(target));
    const auto &state = visits[target];
    const auto projection = ThreadGraph::build(selected, view, parents, hidden, deleted,
                                                state.depth, state.branches, focus);
    QStringList members, missing;
    gapActions.clear();
    for (const auto &row : projection.rows) {
        const auto &id = row.id;
        QVariantMap data{{"id", id}, {"railAbove", row.railAbove}, {"railBelow", row.railBelow},
                         {"moreBranch", row.moreBranch}};
        if (row.moreBranch) gapActions.insert(id, "branch");
        if (row.gap.isEmpty()) {
            visible.append(view.value(id));
            members << id;
        } else {
            // Gap delegates receive neither the event nor its media and action metadata.
            Nostr::Event placeholder;
            placeholder.id = id;
            visible.append(placeholder);
            data["gap"] = row.gap;
            if (row.gap == "missing" || row.gap == "earlier") gapActions.insert(id, row.gap);
            if (row.gap == "missing") missing.append(id);
            if (row.gap == "unsupported") {
                const auto pointer = Nostr::isId(id) ? Nostr::encode(id, false) : Nostr::encodeAddress(id, true);
                if (!pointer.isEmpty()) data["externalUrl"] = "https://njump.me/" + pointer;
            }
            if (row.gap == "deleted") {
                const auto original = view.constFind(id);
                if (original != view.cend() && Content::readable(original->kind) && !Content::collection(original->kind)
                    && !muted.contains(original->author) && !mutedText.value(id) && (sensitive || !original->sensitive)
                    && (!original->expires || original->expires > QDateTime::currentSecsSinceEpoch()))
                    data["deletedText"] = original->text;
            }
        }
        attributes.insert(id, data);
    }
    if (members.removeOne(selected)) members.prepend(selected);
    if (threads.remember(selected, members) && !flush->isActive()) flush->start(1800);

    // Share exact lookups with quotes and stop waiting after EOSE or a deadline.
    // The explicitly requested gap gets first choice of the eight parent slots.
    if (missing.removeOne(requestedGap)) missing.prepend(requestedGap);
    missingSince.removeIf([&](auto it) { return !missing.contains(it.key()); });
    lookupDeadline->stop();
    const auto now = lookupClock.elapsed();
    int budget = 8;
    for (const auto &id : std::as_const(missing)) {
        const auto name = subscription(id, selected);
        if (missingSince.contains(id) && (now - missingSince.value(id) >= lookupTimeout ||
                                          (active && !pool->awaiting(name)))) {
            missingSince.remove(id);
            exhausted.insert(id);
        }
        if (exhausted.contains(id) || cacheError || !active || relays.isEmpty()
            || qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT") || (id != selected && budget-- <= 0)) {
            missingSince.remove(id);
            continue;
        }
        if (!missingSince.contains(id)) missingSince.insert(id, now);
        const auto wait = int(lookupTimeout - (now - missingSince.value(id)));
        if (!lookupDeadline->isActive() || wait < lookupDeadline->remainingTime())
            lookupDeadline->start(qMax(1, wait));
        attributes[id]["loading"] = true;
        filters.insert(name, Nostr::isId(id) ? QJsonArray{QJsonObject{{"ids", QJsonArray{id}}}} : addressRequest(id));
        if (id == selected || special.size() >= 2) continue;
        for (const auto &child : std::as_const(visible)) {
            if (parents.value(child.id) != id || child.parentHint.isEmpty()) continue;
            const auto urls = RelayPlan::parse({QJsonArray{"r", child.parentHint}}).read;
            if (!urls.isEmpty()) special[urls.first()].insert(name);
            break;
        }
    }
    if (!missingSince.contains(requestedGap)) requestedGap.clear();
    const auto parent = parents.value(selected);
    if (!parent.isEmpty() && !members.contains(parent) && members.contains(selected)) {
        attributes[selected]["parentSummary"] = tr("Reply");
        attributes[selected]["parentPending"] = missingSince.contains(parent);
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
    if (!address.isEmpty() && !hidden.contains(selected)) {
        for (const auto &key : {"#a", "#A"})
            children.append(QJsonObject{{"kinds", QJsonArray{1111, 1244}}, {key, QJsonArray{address}}, {"limit", 160}});
    }
    if (!children.isEmpty()) filters.insert("children", children);
    return selected;
}
