// Adapted from Feather's ZapSplits.kt (MIT, Gigi).
#include "zapsplits.h"

#include <QHash>
#include <QJsonArray>
#include <QRegularExpression>
#include <array>

namespace {
// At most 32 integer digits or 30 fractional digits, 64 recipients, and
// a multiplier up to 2,000. Accumulate exact decimal columns and carry
// only when comparing, so halfway percentages cannot drift below the tie.
using Weight = std::array<int, 68>;

Weight scaled(Weight digits, int multiplier) {
    int carry = 0;
    for (auto it = digits.rbegin(); it != digits.rend(); ++it) {
        const int value = *it * multiplier + carry;
        *it = value % 10;
        carry = value / 10;
    }
    return digits;
}

QString percentage(const Weight &weight, const Weight &total) {
    // Tenths of a percent, rounded half up: test weight/total >= (n - 0.5)/1000.
    const auto numerator = scaled(weight, 2000);
    int low = 0, high = 1000;
    while (low < high) {
        const int mid = (low + high + 1) / 2;
        if (numerator >= scaled(total, 2 * mid - 1)) low = mid;
        else high = mid - 1;
    }
    auto result = QString::number(low / 10);
    if (low % 10) result += "." + QString::number(low % 10);
    return result + "%";
}
}

QVariantList ZapSplits::describe(const Nostr::Event &post, const std::function<QVariantMap(QString)> &identity) {
    QList<QJsonArray> tags;
    bool weighted = false;
    for (const auto &entry : post.raw["tags"].toArray()) {
        const auto tag = entry.toArray();
        if (tag.at(0) != "zap") continue;
        if (tags.size() >= 64) return {};
        tags << tag;
        if (tag.size() > 3) weighted = true;
    }

    static const QRegularExpression decimal(R"(^[0-9]+(?:\.[0-9]+)?\z)");
    Weight total{};
    QHash<QString, Weight> weights;
    QStringList order;
    for (const auto &tag : std::as_const(tags)) {
        const auto key = tag.at(1).toString();
        if (!Nostr::isId(key)) return {};
        if (weighted && tag.size() < 4) continue;
        auto raw = weighted ? tag.at(3).toString() : QStringLiteral("1");
        if (raw.size() > 32 || !decimal.match(raw).hasMatch()) return {};
        const int point = raw.indexOf('.');
        const int whole = point < 0 ? raw.size() : point;
        raw.remove('.');
        if (raw.count('0') == raw.size()) continue;

        if (!weights.contains(key)) {
            weights.insert(key, Weight{});
            order.append(key);
        }
        auto &weight = weights[key];
        int column = int(total.size()) - 30 - whole;
        for (const auto c : std::as_const(raw)) {
            weight[column] += c.digitValue();
            total[column] += c.digitValue();
            ++column;
        }
    }

    QVariantList result;
    for (const auto &key : std::as_const(order)) {
        const auto person = identity(key);
        result << QVariantMap{{"author", key}, {"name", person.value("name")}, {"avatar", person.value("avatar")},
                              {"percentage", percentage(weights.value(key), total)}};
    }
    return result;
}
