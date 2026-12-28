#include "threadgraph.h"
#include "content.h"
#include <QJsonArray>
#include <algorithm>
#include <utility>

namespace ThreadGraph {
namespace {
using Event = Nostr::Event;
constexpr int MaxRows = 320;

bool chronological(const Event *a, const Event *b) {
    return a->time != b->time ? a->time < b->time : a->id < b->id;
}

bool concealed(const QString &reason) {
    return reason == "muted" || reason == "spam";
}

// Adapted from Feather's ReplySpam.kt (MIT, Gigi). Desktop shares a cache
// across threads. Start with this conversation's chain and direct replies,
// then fill the bounded pool from root-scoped and parent-only replies.
using Children = QHash<QString, QList<const Event *>>;
QSet<QString> repeatedReplies(const Event &selected, const QHash<QString, Event> &cache,
                              const QHash<QString, QString> &parents, const Children &children,
                              const QList<const Event *> &orphans, const QSet<QString> &trusted, QStringList &candidates) {
    QList<const Event *> pool;
    QSet<QString> seen;
    const auto include = [&](const Event *event) {
        if (pool.size() == MaxRows || seen.contains(event->id)) return false;
        seen.insert(event->id);
        pool.append(event);
        return true;
    };
    for (auto *cursor = &selected; include(cursor); ) {
        const auto parent = cache.constFind(parents.value(cursor->id));
        if (parent == cache.cend()) break;
        cursor = &parent.value();
    }
    for (const auto *event : children.value(selected.id)) include(event);
    for (const auto *event : orphans) include(event);
    for (const auto *event : children.value(parents.value(selected.id))) include(event);
    for (int i = 0; i < pool.size() && pool.size() < MaxRows; ++i) {
        for (const auto *event : children.value(pool.at(i)->id)) include(event);
    }

    // Equality covers every tag field and its order, including the parent.
    // Repeated deliveries have the same ID and count only once.
    QHash<QJsonArray, QStringList> groups;
    for (const auto *event : std::as_const(pool)) {
        if (trusted.contains(event->author) || parents.value(event->id).isEmpty()
            || (event->kind != 1 && event->kind != 1111 && event->kind != 1244)) continue;
        if (event->kind == 1) candidates.append(event->id);
        const auto text = event->raw["content"].toString();
        if (text.size() < 60) continue;
        if (text.size() < 180 && text.startsWith("nostr:") && !Nostr::incoming(text).key.isEmpty()) continue;
        groups[QJsonArray{event->author, text, event->raw["tags"]}].append(event->id);
    }
    QSet<QString> ids;
    for (const auto &group : std::as_const(groups))
        if (group.size() >= 5) ids.unite(QSet<QString>(group.cbegin(), group.cend()));
    return ids;
}

bool openGap(const QString &reason) {
    return reason == "earlier" || reason == "missing" || reason == "deleted";
}
}

Projection build(const QString &selected, const QHash<QString, Event> &cache,
                 const QHash<QString, QString> &parents, const QSet<QString> &hidden,
                 const QSet<QString> &deleted, const QSet<QString> &mutedRows,
                 const QSet<QString> &trusted, const QSet<QString> &flagged, int ancestorLimit,
                 const QStringList &expanded, int focus) {
    Projection out;
    auto &rows = out.rows;
    if (selected.isEmpty()) return out;
    const auto lookup = [&](const QString &id) -> const Event * {
        auto i = cache.constFind(id);
        return i == cache.cend() ? nullptr : &i.value();
    };
    const auto *note = lookup(selected);
    Children children;
    QList<const Event *> orphans;
    for (const auto &event : cache) {
        if (event.kind != 1 && event.kind != 1111 && event.kind != 1244) continue;
        const auto parent = parents.value(event.id);
        if (parent.isEmpty()) continue;
        children[parent].append(&event);
        if (event.root == selected || (note && !note->address.isEmpty() && event.rootAddress == note->address))
            orphans.append(&event);
    }
    for (auto i = children.begin(); i != children.end(); ++i) {
        const auto *parent = lookup(i.key());
        if (!parent) {
            std::sort(i->begin(), i->end(), chronological);
            continue;
        }
        std::sort(i->begin(), i->end(), [&](const Event *a, const Event *b) {
            const bool selfA = a->author == parent->author, selfB = b->author == parent->author;
            return selfA != selfB ? selfA : chronological(a, b);
        });
    }
    std::sort(orphans.begin(), orphans.end(), chronological);
    auto spam = note ? repeatedReplies(*note, cache, parents, children, orphans, trusted, out.candidates) : QSet<QString>{};
    for (const auto &id : out.candidates)
        if (flagged.contains(id)) spam.insert(id);
    const auto quiet = [&](const QString &id) {
        return mutedRows.contains(id) || (spam.contains(id) && !hidden.contains(id));
    };
    const auto gap = [&](const QString &id, const Event *child = nullptr) -> QString {
        if (deleted.contains(id)) return "deleted";
        if (mutedRows.contains(id)) return "muted";
        if (hidden.contains(id)) return "hidden";
        if (spam.contains(id)) return "spam";
        if (const auto *event = lookup(id))
            return Content::displayable(*event) ? QString{} : QStringLiteral("unsupported");
        bool known = false;
        int kind = -1;
        if (id.contains(':')) kind = id.section(':', 0, 0).toInt(&known);
        else if (child) kind = child->parentKind.toInt(&known);
        return known && !Content::readable(kind) ? "unsupported" : "missing";
    };
    const auto discover = [&](const QString &id) {
        if (out.discover.size() < 12 && Nostr::isId(id) && !out.discover.contains(id))
            out.discover.append(id);
    };
    const auto reason = gap(selected);
    if (!reason.isEmpty() && reason != "deleted" && !concealed(reason)) {
        rows.append(Row{selected, reason});
        if (reason == "missing") discover(selected);
        return out;
    }
    if (reason.isEmpty()) discover(selected);
    QSet<QString> used;
    ancestorLimit = std::clamp(ancestorLimit, 31, 255);
    // Only the immediate-parent map can extend a chain. A root tag supplies
    // context for an orphan, never an edge across its missing parent.
    auto ancestry = [&](const Event *first, QList<const Event *> &chain) -> Row {
        QSet<QString> seen;
        for (auto *cursor = first; ; ) {
            seen.insert(cursor->id);
            chain.append(cursor);
            const auto id = parents.value(cursor->id);
            if (id.isEmpty() || used.contains(id)) return {};
            if (quiet(id) && parents.value(id) == selected && used.contains(selected)) return {};
            if (seen.contains(id)) return {"cycle:" + cursor->id, "cycle"};
            const auto why = gap(id, cursor);
            if (!why.isEmpty() && !concealed(why) && why != "missing") return {id, why};
            if (chain.size() > ancestorLimit) {
                return {"earlier:" + cursor->id, "earlier"};
            }
            if (why == "missing") return {id, why};
            cursor = lookup(id);
        }
    };
    auto append = [&](Row row, bool connect) {
        if (connect && !rows.isEmpty()) {
            rows.last().railBelow = true;
            row.railAbove = true;
        }
        used.insert(row.id);
        rows.append(row);
    };
    QList<const Event *> chain;
    const auto boundary = reason == "deleted" ? Row{selected, reason} : ancestry(note, chain);
    if (!boundary.id.isEmpty()) append(boundary, false);
    bool connect = openGap(boundary.gap);
    for (auto i = chain.crbegin(); i != chain.crend(); ++i) {
        append({(*i)->id, gap((*i)->id)}, connect);
        connect = true;
    }
    const int firstReply = rows.size();
    const auto recent = expanded.mid(std::max<qsizetype>(0, expanded.size() - 64));
    const QSet<QString> opened(recent.cbegin(), recent.cend());
    auto unshown = [&](const QString &id) -> const Event * {
        for (auto child : children.value(id))
            if (!used.contains(child->id)) return child;
        return nullptr;
    };
    // Finish the connected preview before appending any expanded side branches.
    // Row indices remain stable even when recursive appends reallocate the list.
    auto branch = [&](auto &&self, const Event *next, bool join, int depth) -> void {
        const int start = rows.size();
        const bool collapsed = quiet(next->id) && !opened.contains(next->id);
        bool continuation = true;
        int extended = 0;
        while (next && rows.size() < MaxRows && !used.contains(next->id)) {
            continuation = continuation && note && next->author == note->author;
            if (rows.size() - start >= std::max(extended, collapsed ? 1 : continuation ? 24 : 3)) break;
            const auto why = gap(next->id);
            const bool connected = why.isEmpty() || why == "deleted" || concealed(why);
            append({next->id, why}, join && connected);
            if (!connected) break;
            if (opened.contains(next->id)) extended = rows.size() - start + 3;
            next = unshown(next->id);
            join = true;
        }
        const int end = rows.size();
        for (int i = start; i < end; ++i) {
            if (!rows.at(i).gap.isEmpty() && rows.at(i).gap != "deleted" && !concealed(rows.at(i).gap)) continue;
            const auto id = rows.at(i).id;
            if (opened.contains(id) && depth < 31) {
                for (auto child : children.value(id)) {
                    if (rows.size() >= MaxRows) break;
                    if (!used.contains(child->id)) self(self, child, false, depth + 1);
                }
            }
            rows[i].moreBranch = unshown(id) != nullptr;
        }
    };
    const bool root = parents.value(selected).isEmpty() && (!note || note->kind == 1 || note->kind == 1222);
    const auto direct = children.value(selected);
    for (auto child : direct) {
        if (rows.size() >= MaxRows) break;
        if ((!hidden.contains(child->id) && !spam.contains(child->id)) || deleted.contains(child->id))
            branch(branch, child, root && rows.size() == firstReply, 0);
    }
    int remaining = 12;
    for (auto orphan : orphans) {
        if (!remaining || rows.size() + 2 > MaxRows) break;
        if (used.contains(orphan->id) || !gap(orphan->id).isEmpty()) continue;
        --remaining;
        chain.clear();
        const auto broken = ancestry(orphan, chain);
        if (broken.id.isEmpty() || broken.gap == "hidden" || used.contains(broken.id)) continue;
        append(broken, false);
        branch(branch, chain.last(), openGap(broken.gap), 0);
    }
    for (auto child : direct) {
        if (rows.size() >= MaxRows) break;
        if (!used.contains(child->id) && !quiet(child->id)) branch(branch, child, false, 0);
    }
    // Keep concealed direct replies at the end. Descendants stay behind the dots until expanded.
    for (const auto reason : {"muted", "spam"}) {
        for (auto child : direct) {
            if (rows.size() >= MaxRows) break;
            if (used.contains(child->id) || gap(child->id) != reason) continue;
            const int start = rows.size();
            branch(branch, child, false, 0);
            rows[start].mutedSection = true;
        }
    }

    QSet<QString> replies;
    for (int i = firstReply; i < rows.size(); ++i)
        if (rows.at(i).gap.isEmpty()) replies.insert(rows.at(i).id);
    for (int i = recent.size() - 1; i >= 0 && i >= recent.size() - 4; --i)
        if (replies.contains(recent.at(i))) discover(recent.at(i));
    focus = std::clamp(focus, 0, int(rows.size()) - 1);
    for (int i = std::max(firstReply, focus - 3); i <= focus + 3 && i < rows.size(); ++i)
        if (rows.at(i).gap.isEmpty()) discover(rows.at(i).id);
    int initial = 6;
    for (int i = firstReply; initial && i < rows.size(); ++i) {
        if (!rows.at(i).gap.isEmpty()) continue;
        discover(rows.at(i).id);
        --initial;
    }
    return out;
}
}
