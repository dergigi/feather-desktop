// Adapted from Feather Android and Wisp. See nspam/NOTICE and NSPAM-LICENSE.txt.
#include "nspam.h"
#include <QCryptographicHash>
#include <QDataStream>
#include <QFile>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <QtEndian>
#include <cmath>

namespace NSpam {
namespace {
constexpr int Buckets = 131072;
constexpr int Structural = 2 * Buckets;
constexpr int Group = Structural + 17;

// MurmurHash3 x86_32, seed zero. Signed feature hashing, as in the training model.
quint32 hash32(const QByteArray &bytes) {
    auto mix = [](quint32 k) {
        k *= 0xcc9e2d51u;
        return ((k << 15) | (k >> 17)) * 0x1b873593u;
    };
    quint32 hash = 0;
    int i = 0;
    for (; i + 4 <= bytes.size(); i += 4) {
        hash ^= mix(qFromLittleEndian<quint32>(bytes.constData() + i));
        hash = ((hash << 13) | (hash >> 19)) * 5 + 0xe6546b64u;
    }
    quint32 tail = 0;
    for (int j = 0; i + j < bytes.size(); ++j)
        tail |= quint32(quint8(bytes.at(i + j))) << (8 * j);
    hash ^= mix(tail) ^ quint32(bytes.size());
    hash = (hash ^ (hash >> 16)) * 0x85ebca6bu;
    hash = (hash ^ (hash >> 13)) * 0xc2b2ae35u;
    return hash ^ (hash >> 16);
}

void add(QVector<float> &features, QStringView token, int offset) {
    const auto hash = hash32(token.toUtf8());
    const bool negative = hash >> 31;
    features[offset + (negative ? 0u - hash : hash) % Buckets] += negative ? -1.f : 1.f;
}

QRegularExpression pattern(const QString &source) {
    return QRegularExpression(source, QRegularExpression::UseUnicodePropertiesOption);
}

QVector<float> extract(const QList<Nostr::Event> &sample) {
    static const auto invisible = pattern(QStringLiteral("[\u180e\u200b-\u200f\u202a-\u202e\u2060-\u2064\u2066-\u2069\ufeff]"));
    static const auto url = pattern(R"((?i)https?://([^\s/]+))");
    static const auto fullUrl = pattern(R"((?i)https?://([^\s/]+)(/\S*)?)");
    static const auto mention = pattern(R"((?i)\b(?:nostr:)?(?:npub1|note1|nprofile1|nevent1|naddr1)[0-9a-z]+)");
    static const auto hashtag = pattern(R"(#\w+)");
    static const auto number = pattern(R"(\p{N})");
    static const auto punct = pattern(R"(\p{P})");
    static const auto token = pattern(R"(\p{L}[\p{L}\p{M}\p{N}_]*|\p{N}+|https?://\S+|[#@]\w+)");
    static const auto words = pattern(R"([\p{L}\p{N}_]{2,})");
    static const auto emoji = [] {
        auto re = pattern(R"([\p{Emoji_Presentation}\p{Extended_Pictographic}])");
        return re.isValid() ? re : pattern(R"([\x{1F300}-\x{1FAFF}\x{2600}-\x{27BF}])");
    }();

    QVector<float> f(Group + 6);
    QSet<QString> bodies;
    QList<QSet<QString>> tokens;
    QHash<QString, int> first;
    QString previous;
    for (const auto &event : sample) {
        const auto raw = event.raw["content"].toString();
        auto normalized = raw.normalized(QString::NormalizationForm_KC);
        // Use UTF-16 offsets for the character n-grams, including word boundaries.
        for (const auto &word : normalized.simplified().split(' ', Qt::SkipEmptyParts)) {
            const QString padded = ' ' + word + ' ';
            for (int len = 3; len <= 5; ++len)
                for (int i = 0; i + len <= padded.size(); ++i)
                    add(f, QStringView(padded).mid(i, len), 0);
        }
        normalized.remove(invisible).replace(fullUrl, QStringLiteral("http://\\1"));
        const auto cleaned = normalized.toLower();
        for (const auto &match : words.globalMatch(cleaned)) {
            const auto word = match.captured();
            add(f, word, Buckets);
            if (!previous.isEmpty()) add(f, previous + ' ' + word, Buckets);
            previous = word;
        }
        QSet<QString> domains;
        for (const auto &match : url.globalMatch(raw)) {
            ++f[Structural + 2];
            domains.insert(match.captured(1).toLower());
        }
        const float length = raw.size();
        f[Structural] += length;
        f[Structural + 1] += raw.simplified().split(' ', Qt::SkipEmptyParts).size();
        f[Structural + 3] += domains.size();
        f[Structural + 4] += raw.count(mention);
        f[Structural + 5] += raw.count(hashtag);
        for (const auto &tag : event.raw["tags"].toArray()) {
            const auto values = tag.toArray();
            if (values.isEmpty()) continue;
            const auto key = values.first().toString();
            ++f[Structural + (key == "p" ? 6 : key == "e" ? 7 : key == "t" ? 8 : 9)];
        }
        const float pictographs = raw.count(emoji);
        f[Structural + 10] += pictographs;
        f[Structural + 11] += pictographs / length;
        f[Structural + 12] += raw.count(invisible);
        int letters = 0, upper = 0;
        for (auto c : raw) if (c.isLetter()) {
            ++letters;
            if (c.isUpper()) ++upper;
        }
        if (letters) f[Structural + 13] += float(upper) / letters;
        f[Structural + 14] += raw.count(number) / length;
        f[Structural + 15] += raw.count(punct) / length;
        // The last structural feature is reserved and always zero.
        const auto body = QString(raw).remove(invisible).trimmed().toLower().left(200);
        if (!body.isEmpty()) bodies.insert(body);
        QSet<QString> unique;
        const auto lower = raw.toLower();
        for (const auto &match : token.globalMatch(lower)) {
            if (unique.isEmpty()) ++first[match.captured()];
            unique.insert(match.captured());
        }
        tokens.append(unique);
    }
    const float count = sample.size();
    for (int i = Structural; i < Group; ++i) f[i] /= count;
    f[Group] = count;
    f[Group + 1] = float(sample.first().time - sample.last().time) / 3600;
    f[Group + 2] = bodies.size();
    if (count > 1) {
        double variance = 0, similarity = 0;
        int pairs = 0;
        for (int i = 0; i < sample.size(); ++i) {
            const float delta = sample[i].raw["content"].toString().size() - f[Structural];
            variance += delta * delta;
            for (int j = 0; j < i; ++j) {
                const auto common = (tokens.at(i) & tokens.at(j)).size();
                const auto total = tokens.at(i).size() + tokens.at(j).size() - common;
                if (total) similarity += double(common) / total;
                ++pairs;
            }
        }
        f[Group + 3] = std::sqrt(variance / count);
        for (const auto frequency : first) f[Group + 4] = qMax(f[Group + 4], frequency / count);
        f[Group + 5] = similarity / pairs;
    }
    return f;
}

struct Tree {
    qint32 index[62];
    float threshold[62];
    qint8 left[62], right[62];
    float leaves[63];

    float margin(const QVector<float> &features) const {
        int node = 0;
        while (node >= 0)
            node = features[index[node]] <= threshold[node] ? left[node] : right[node];
        return leaves[-node - 1];
    }
};

struct Model {
    float x[4], y[4];
    QVector<Tree> trees;
    Model() {
        QFile file(":/nspam/nspam.bin");
        if (!file.open(QIODevice::ReadOnly)) return;
        const auto data = file.readAll();
        // Pin the trusted fixed-layout tree indices before evaluating them.
        if (QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()
            != "7dca40e0cbda03978e76cf4833374df22be1d2f73fa916fe98d550264f79c512") return;
        QDataStream in(data);
        in.setFloatingPointPrecision(QDataStream::SinglePrecision);
        in.skipRawData(4); // NSP1
        for (auto &v : x) in >> v;
        for (auto &v : y) in >> v;
        trees.resize(500);
        for (auto &tree : trees) {
            for (auto &v : tree.index) in >> v;
            for (auto &v : tree.threshold) in >> v;
            for (auto &v : tree.left) in >> v;
            for (auto &v : tree.right) in >> v;
            for (auto &v : tree.leaves) in >> v;
        }
        if (in.status() != QDataStream::Ok || !in.atEnd()) trees.clear();
    }
};
}

float score(const QList<Nostr::Event> &sample) {
    static const Model model;
    if (model.trees.isEmpty() || sample.isEmpty()) return 0;
    const auto features = extract(sample);
    double margin = 0;
    for (const auto &tree : model.trees) margin += tree.margin(features);
    const float p = 1.0 / (1.0 + std::exp(-margin));
    if (p <= model.x[0]) return model.y[0];
    for (int i = 1; i < 4; ++i) {
        if (p < model.x[i]) {
            const float t = (p - model.x[i-1]) / (model.x[i] - model.x[i-1]);
            return model.y[i-1] + t * (model.y[i] - model.y[i-1]);
        }
    }
    return model.y[3];
}
}
