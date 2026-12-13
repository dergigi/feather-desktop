#include "zapactivity.h"
#include "content.h"
#include "linklayout.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

namespace {
QString field(const QJsonArray &tags, const QString &name) {
    for (const auto &entry : tags) {
        const auto tag = entry.toArray();
        if (tag.size() > 1 && tag.at(0) == name) return tag.at(1).toString();
    }
    return {};
}

// A BOLT11 invoice encodes an amount in the human-readable prefix. Check
// its Bech32 checksum but make no claim that the invoice has been paid.
QString invoiceAmount(const QString &raw) {
    if (raw.size() > 8192 || (raw != raw.toLower() && raw != raw.toUpper())) return {};
    const auto text = raw.toLower();
    const auto split = text.lastIndexOf('1');
    if (split < 5 || text.size() - split - 1 < 117) return {};
    const auto prefix = text.left(split);
    static const QRegularExpression pattern(R"(^ln(?:bc|tb|bcrt|tbs)([0-9]{1,20})([munp]?)$)");
    const auto match = pattern.match(prefix);
    if (!match.hasMatch()) return {};

    quint32 checksum = 1;
    const auto step = [&](int value) {
        constexpr quint32 generators[]{0x3b6a57b2, 0x26508e6d, 0x1ea119fa, 0x3d4233dd, 0x2a1462b3};
        const auto top = checksum >> 25;
        checksum = ((checksum & 0x1ffffff) << 5) ^ value;
        for (int i = 0; i < 5; ++i)
            if ((top >> i) & 1) checksum ^= generators[i];
    };
    for (const auto c : prefix) step(c.unicode() >> 5);
    step(0);
    for (const auto c : prefix) step(c.unicode() & 31);
    constexpr auto alphabet = QLatin1StringView("qpzry9x8gf2tvdw0s3jn54khce6mua7l");
    for (int i = split + 1; i < text.size(); ++i) {
        const auto word = alphabet.indexOf(text.at(i));
        if (word < 0) return {};
        step(word);
    }
    if (checksum != 1) return {};

    const auto unit = match.captured(2);
    const int shift = unit == "p" ? -4 : unit == "n" ? -1 : unit == "u" ? 2 : unit == "m" ? 5 : 8;
    auto digits = match.captured(1);
    while (digits.startsWith('0')) digits.remove(0, 1);
    if (digits.isEmpty() || (unit == "p" && !digits.endsWith('0'))) return {};
    if (shift >= 0) return digits + QString(shift, '0');
    digits = digits.rightJustified(1 - shift, '0');
    digits.insert(digits.size() + shift, '.');
    while (digits.endsWith('0')) digits.chop(1);
    if (digits.endsWith('.')) digits.chop(1);
    return digits;
}

QString proofAmount(const QJsonArray &tags) {
    // At most a thousand 18-digit proof denominations. Keep the sum exact
    // even when it exceeds a 64-bit integer, without exposing proof secrets.
    constexpr qint64 base = 1000000000000000000LL;
    qint64 high = 0, low = 0;
    int count = 0, length = 0;
    for (const auto &entry : tags) {
        const auto tag = entry.toArray();
        if (tag.at(0) != "proof") continue;
        const auto json = tag.at(1).toString();
        length += json.size();
        if (++count > 1000 || length > 262144) return {};
        const auto amount = QJsonDocument::fromJson(json.toUtf8()).object().value("amount");
        qint64 value = amount.toInteger(-1);
        if (amount.isString()) {
            const auto digits = amount.toString();
            if (digits.isEmpty() || digits.size() > 18) return {};
            for (const auto c : digits) if (c < '0' || c > '9') return {};
            value = digits.toLongLong();
        }
        if (value <= 0 || value >= base) return {};
        low += value;
        if (low >= base) { ++high; low -= base; }
    }
    if (!count) return {};
    if (!high) return QString::number(low);
    return QString::number(high) + QString::number(low).rightJustified(18, '0');
}

QString address(const QString &value) {
    if (value.count(':') < 2) return {};
    const auto kind = value.section(':', 0, 0).toInt();
    const auto author = value.section(':', 1, 1).toLower();
    const auto canonical = QString::number(kind) + ":" + author + ":" + value.section(':', 2);
    return Nostr::encodeAddress(canonical).isEmpty() ? QString() : canonical;
}

void imageFields(QVariantMap &zap, const Nostr::Event &media) {
    auto caption = media.text;
    if (!media.photos.isEmpty()) {
        static const QRegularExpression breaks("\n{3,}");
        int removed = 0;
        for (auto it = LinkLayout::tokens().globalMatch(media.text); it.hasNext();) {
            const auto match = it.next();
            const auto url = LinkLayout::tokenText(match.captured());
            if (!media.photos.contains(media.resolvedLinks.value(url, url))) continue;
            caption.remove(match.capturedStart() - removed, url.size());
            removed += url.size();
        }
        caption = caption.trimmed().replace(breaks, "\n\n");
    }
    zap["caption"] = caption;
    zap["photos"] = media.photos;
    zap["mediaInfo"] = Content::mediaInfo(media);
}

QVariantMap preview(Nostr::Event &receipt, const Nostr::Event &source, const QJsonArray &tags,
                    const QString &sender, const QString &recipient, const QString &amount, const QString &unit) {
    // Parse only the signed comment and its own imeta, never the invoice
    // provider's content or metadata. Retain the order for late image discovery.
    Nostr::Event media;
    media.kind = 1;
    media.text = QString(source.text).remove(QChar::ObjectReplacementCharacter).left(2000);
    media.raw = source.raw;
    Content::parse(media);
    if (std::any_of(media.attachments.cbegin(), media.attachments.cend(),
                    [](const auto &item) { return item.kind == Nostr::Event::Attachment::Unknown; }))
        receipt.attachments = media.attachments;
    auto id = field(tags, "e").toLower();
    if (!Nostr::isId(id)) id.clear();
    QVariantMap zap{{"sender", sender}, {"recipient", recipient}, {"amount", amount}, {"unit", unit},
            {"comment", media.text},
            {"nutzap", source.kind == 9321}, {"sensitive", source.sensitive},
            {"id", id}, {"address", id.isEmpty() ? address(field(tags, "a")) : QString()}};
    imageFields(zap, media);
    return zap;
}
}

// Resolve on a snapshot. Keeping the media index separate prevents an audio
// or video URL in a comment from turning a receipt into a playable post.
void ZapActivity::refreshImages(Nostr::Event &event) {
    Nostr::Event media;
    media.kind = 1;
    media.text = event.zap.value("comment").toString();
    media.attachments = event.attachments;
    media.resolvedLinks = event.resolvedLinks;
    Content::indexMedia(media);
    imageFields(event.zap, media);
}

QVariantMap ZapActivity::parse(Nostr::Event &event) {
    if (event.kind != 9735 && event.kind != 9321) return {};
    const auto tags = event.raw["tags"].toArray();
    const auto recipient = field(tags, "p").toLower();
    if (!Nostr::isId(recipient)) return {};
    if (event.kind == 9321) {
        const auto amount = proofAmount(tags);
        auto unit = field(tags, "unit").trimmed();
        if (unit.isEmpty() || unit == "sat") unit = "sats";
        if (amount.isEmpty() || unit.size() > 12) return {};
        for (const auto c : unit) if (!c.isLetterOrNumber()) return {};
        return preview(event, event, tags, event.author, recipient, amount, unit);
    }

    const auto description = field(tags, "description");
    if (description.isEmpty() || description.size() > 32768) return {};
    const auto raw = QJsonDocument::fromJson(description.toUtf8()).object();
    if (raw["kind"].toInt(-1) != 9734) return {};
    const auto request = Nostr::verify(raw);
    if (request.id.isEmpty()) return {};
    const auto inner = request.raw["tags"].toArray();
    const auto sender = field(tags, "P");
    if (field(inner, "p") != recipient || (!sender.isNull() && sender != request.author)) return {};
    for (const auto *name : {"e", "a"}) {
        const auto requested = field(inner, name), received = field(tags, name);
        if (requested.isNull() != received.isNull() || requested != received) return {};
    }
    const bool anonymous = std::any_of(inner.cbegin(), inner.cend(), [](const QJsonValue &entry) {
        return entry.toArray().at(0) == "anon";
    });
    auto result = preview(event, request, tags, anonymous ? QString() : request.author, recipient,
                          invoiceAmount(field(tags, "bolt11")), "sats");
    if (event.sensitive) result["sensitive"] = true;
    return result;
}
