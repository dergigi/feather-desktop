#include "invoice.h"
#include "bech32.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QRegularExpression>
#include <secp256k1_recovery.h>

namespace {
// Tagged fields must have canonical zero padding. Only the signed message
// itself may need extra zero bits to complete its final byte.
QByteArray unpack(QByteArrayView words, bool pad = false) {
    quint32 acc = 0;
    int bits = 0;
    QByteArray result("");
    for (auto word : words) {
        acc = (acc << 5) | word;
        bits += 5;
        if (bits >= 8) {
            bits -= 8;
            result += char(acc >> bits);
        }
    }
    if (bits && pad) result += char(acc << (8 - bits));
    else if (bits >= 5 || (acc & ((1u << bits) - 1))) return {};
    return result;
}

bool signedByPayee(const QByteArray &hrp, QByteArrayView data, const QByteArray &payee) {
    const auto signature = unpack(data.last(104));
    const auto *compact = reinterpret_cast<const unsigned char *>(signature.constData());
    if (signature.size() != 65 || compact[64] > 3) return false;
    const auto hash = QCryptographicHash::hash(hrp + unpack(data.chopped(104), true), QCryptographicHash::Sha256);
    const auto *message = reinterpret_cast<const unsigned char *>(hash.constData());
    const auto *ctx = secp256k1_context_static;
    secp256k1_pubkey key;
    if (payee.isEmpty()) {
        // Recovery also validates the signature. BOLT 11 accepts high-S
        // signatures here, but requires low-S with an explicit payee.
        secp256k1_ecdsa_recoverable_signature recoverable;
        return secp256k1_ecdsa_recoverable_signature_parse_compact(ctx, &recoverable, compact, compact[64])
            && secp256k1_ecdsa_recover(ctx, &key, &recoverable, message);
    }
    secp256k1_ecdsa_signature sig;
    return secp256k1_ec_pubkey_parse(ctx, &key, reinterpret_cast<const unsigned char *>(payee.constData()), payee.size())
        && secp256k1_ecdsa_signature_parse_compact(ctx, &sig, compact)
        && secp256k1_ecdsa_verify(ctx, &sig, message, &key);
}
}

QVariantMap Invoice::parse(const QString &encoded) {
    if (encoded.size() > 4122 || (encoded != encoded.toLower() && encoded != encoded.toUpper())) return {};
    const auto raw = encoded.toLower().toLatin1();
    const auto split = raw.lastIndexOf('1');
    const auto length = raw.size() - split - 1;
    if (split < 4 || length < 117 || length > 4096) return {};
    const auto hrp = raw.left(split);
    static const QRegularExpression prefix(R"(\Alnbc(?:([1-9][0-9]{0,19})([munp]?))?\z)");
    const auto match = prefix.match(QString::fromLatin1(hrp));
    if (!match.hasMatch()) return {};
    QString msats;
    if (match.hasCaptured(1)) {
        auto digits = match.captured(1);
        qint64 scale = 100000000000;
        const auto suffix = match.captured(2);
        if (suffix == "m") scale = 100000000;
        if (suffix == "u") scale = 100000;
        if (suffix == "n") scale = 100;
        if (suffix == "p") {
            if (!digits.endsWith('0')) return {};
            digits.chop(1);
            scale = 1;
        }
        // Preserve the full decimal amount even above JavaScript's safe integer range.
        const auto amount = digits.toLongLong();
        if (amount <= 0 || amount > 2100000000000000000LL / scale) return {};
        msats = QString::number(amount * scale);
    }

    auto sum = Bech32::prefix(hrp);
    QByteArray words;
    words.reserve(length);
    for (char c : QByteArrayView(raw).sliced(split + 1)) {
        const auto index = QByteArrayView(Bech32::alphabet).indexOf(c);
        if (index < 0 || index > 31) return {};
        sum = Bech32::step(sum, index);
        words += char(index);
    }
    if (sum != 1) return {};
    words.chop(6);
    qint64 created = 0, expiry = 3600;
    for (char word : QByteArrayView(words).first(7)) created = created * 32 + word;
    constexpr qint64 maxSeconds = 8640000000000LL; // JavaScript Date
    auto fields = QByteArrayView(words).sliced(7, words.size() - 7 - 104);
    QByteArray hash, payee;
    bool description = false, secret = false, duration = false;
    while (!fields.isEmpty()) {
        if (fields.size() < 3) return {};
        const auto tag = Bech32::alphabet[int(fields[0])];
        const int size = fields[1] * 32 + fields[2];
        if (size > fields.size() - 3) return {};
        const auto value = fields.sliced(3, size);
        fields = fields.sliced(3 + size);
        if (tag == 'p') {
            if (!hash.isEmpty()) return {};
            hash = unpack(value);
            if (hash.size() != 32) return {};
        } else if (tag == 's') {
            if (secret || unpack(value).size() != 32) return {};
            secret = true;
        } else if (tag == 'd' || tag == 'h') {
            const auto payload = unpack(value);
            if (description || payload.isNull() || (tag == 'h' ? payload.size() != 32 : !payload.isValidUtf8())) return {};
            description = true;
        } else if (tag == 'n') {
            if (!payee.isEmpty()) return {};
            payee = unpack(value);
            if (payee.size() != 33) return {};
        } else if (tag == 'x') {
            if (duration) return {};
            duration = true;
            expiry = 0;
            for (char word : value) {
                expiry = expiry * 32 + word;
                if (expiry > maxSeconds - created) return {};
            }
        }
    }
    if (hash.isEmpty() || !description || !signedByPayee(hrp, words, payee)) return {};
    return {{"encoded", QString::fromLatin1(raw)}, {"hash", QString::fromLatin1(hash.toHex())},
            {"payable", secret && !msats.isEmpty() && created <= QDateTime::currentSecsSinceEpoch() + 300},
            {"msats", msats}, {"expiresMillis", (created + expiry) * 1000}};
}
