// Adapted from Feather's EmojiSearchPicker (MIT, Gigi).
#include "emojiindex.h"

#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QVariantMap>
#include <algorithm>
#include <array>
#include <utility>

namespace {
constexpr int limit = 200;

struct Entry {
    QString emoji, name, category, exact;
    QStringList words;
    QVariantMap choice() const {
        return {{"content", emoji}, {"image", QString()}, {"name", name}};
    }
};

QStringList words(const QString &text) {
    static const QRegularExpression breaks(R"([^\p{L}\p{N}]+)");
    auto tokens = text.toLower().split(breaks, Qt::SkipEmptyParts);
    tokens.removeDuplicates();
    return tokens;
}

QList<Entry> loadCatalog() {
    // The Android TSV follows Unicode group order. Mark the first emoji
    // of each group so adding variants doesn't move the boundaries.
    const QHash<QString, QString> groups{
        {"😀", "smileys"}, {"👋", "people"}, {"🐵", "nature"}, {"🍇", "food"},
        {"🌍", "travel"}, {"🎃", "activities"}, {"👓", "objects"}, {"🏧", "symbols"}, {"🏁", "flags"}
    };
    QFile file(":/emoji/emoji-search.tsv");
    if (!file.open(QIODevice::ReadOnly)) return {};
    QString category;
    QList<Entry> entries;
    while (!file.atEnd()) {
        const auto fields = QString::fromUtf8(file.readLine()).trimmed().split('\t');
        if (fields.size() < 2) continue;
        const auto &emoji = fields.first();
        const auto start = groups.constFind(emoji);
        if (start != groups.cend()) category = *start;
        entries.append(Entry{emoji, fields[1], category, QString(emoji).remove(QChar(0xfe0f)),
                             words(fields[1] + ' ' + fields.value(2))});
    }
    return entries;
}

QVariantList findChoices(const QList<Entry> &entries, const QString &query,
                         const QVariantList &custom, const QString &category) {
    QVariantList result;
    if (query.isEmpty()) {
        for (const auto &entry : entries)
            if (category.isEmpty() || category == entry.category) result.append(entry.choice());
        return result;
    }

    const auto tokens = words(query);
    const auto matches = [&tokens](const QStringList &names) {
        return !tokens.isEmpty() && std::all_of(tokens.cbegin(), tokens.cend(), [&](const QString &token) {
            return std::any_of(names.cbegin(), names.cend(), [&](const QString &name) {
                return name.startsWith(token);
            });
        });
    };
    for (const auto &choice : custom) {
        auto item = choice.toMap();
        const auto code = item.value("content").toString();
        if (!matches(words(code))) continue;
        item.insert("name", code.mid(1, code.size() - 2));
        result.append(item);
        if (result.size() == limit) return result;
    }

    // Preserve Unicode order within each rank. Exact matches outrank
    // word prefixes, with tone variants last unless explicitly requested.
    const auto exact = QString(query).remove(QChar(0xfe0f));
    std::array<QList<const Entry *>, 4> ranks;
    for (const auto &entry : entries) {
        const bool same = entry.exact == exact;
        if (!same && !matches(entry.words)) continue;
        const int rank = same ? 0 : !entry.name.compare(query, Qt::CaseInsensitive) ? 1
            : entry.name.contains("skin tone") ? 3 : 2;
        if (ranks[rank].size() < limit) ranks[rank].append(&entry);
    }
    for (const auto &rank : ranks) {
        for (const auto *entry : rank) {
            result.append(entry->choice());
            if (result.size() == limit) return result;
        }
    }
    return result;
}
}

EmojiIndex::EmojiIndex(QObject *parent) : QObject(parent) {
    worker.setMaxThreadCount(1);
    debounce.setSingleShot(true);
    connect(&debounce, &QTimer::timeout, this, [this] {
        worker.start([this, id = generation, query = term, custom = std::move(choices), category = group] {
            static const auto entries = loadCatalog();
            const auto items = findChoices(entries, query, custom, category);
            QMetaObject::invokeMethod(this, [this, id, items] {
                if (id != generation) return;
                rows = items;
                loading = false;
                unavailable = entries.isEmpty();
                emit changed();
            }, Qt::QueuedConnection);
        });
    });
}

EmojiIndex::~EmojiIndex() {
    worker.clear();
    worker.waitForDone();
}

void EmojiIndex::search(QString query, QVariantList custom, QString category) {
    ++generation;
    worker.clear();
    rows.clear();
    term = query.left(100).trimmed();
    group = std::move(category);
    choices = std::move(custom);
    loading = true;
    unavailable = false;
    debounce.start(term.isEmpty() ? 0 : 100);
    emit changed();
}

void EmojiIndex::clear() {
    ++generation;
    debounce.stop();
    worker.clear();
    rows.clear();
    term.clear();
    group.clear();
    choices.clear();
    loading = false;
    unavailable = false;
    emit changed();
}
