#include "nostr.h"
#include "content.h"
#include "issues.h"
#include "relayplan.h"
#include "zapactivity.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QtEndian>
#include <QUrl>
#include <QSet>
#include <algorithm>
#include <secp256k1_schnorrsig.h>

namespace Nostr {
bool isId(const QString &value) {
    return value.size() == 64 && std::all_of(value.begin(), value.end(), [](QChar c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    });
}

QByteArray digest(const QJsonObject &o) {
    const QJsonArray canonical{0, o["pubkey"], o["created_at"], o["kind"], o["tags"], o["content"]};
    return QCryptographicHash::hash(QJsonDocument(canonical).toJson(QJsonDocument::Compact),
                                    QCryptographicHash::Sha256);
}

Reference tokenReference(const QString &token, const Event &source) {
    if (!token.startsWith("#[")) return decode(token);
    // Legacy references index the original signed tags, including unrelated
    // tags. Never borrow the enclosing post's tags for a quoted note.
    if (!token.endsWith(']') || token.size() < 4 || token.size() > 7) return {};
    bool ok = false;
    const auto index = QStringView(token).sliced(2, token.size() - 3).toInt(&ok);
    if (!ok || index < 0) return {};
    const auto tag = source.raw["tags"].toArray().at(index).toArray();
    const auto key = tag.at(1).toString().toLower();
    if ((tag.at(0) != "p" && tag.at(0) != "e") || !isId(key)) return {};
    Reference result;
    result.key = key;
    result.profile = tag.at(0) == "p";
    if (tag.at(2).isString()) result.relays.append(tag.at(2).toString());
    return result;
}

void scanReferences(Event &e) {
    // Match whole URLs first so a pointer in a path or query does not
    // trigger a separate Nostr lookup.
    static const QRegularExpression pointer(
        R"((?:https?://|blossom:)[^\s<>"']+|(?<![\w/])(?:nostr:)?(?:npub|note|nevent|nprofile|naddr)1[0-9a-z]+|#\[[0-9]{1,4}\])",
        QRegularExpression::CaseInsensitiveOption);
    QSet<QString> selected;
    int scanned = 0;
    for (auto it = pointer.globalMatch(e.text); it.hasNext() && scanned < 24;) {
        auto token = it.next().captured();
        if (token.startsWith("blossom:", Qt::CaseInsensitive)) continue;
        if (token.startsWith("http", Qt::CaseInsensitive)) {
            if (!token.startsWith("https://attestr.xyz", Qt::CaseInsensitive)) continue;
            while (QStringLiteral(".,)]!?").contains(token.back())) token.chop(1);
        }
        ++scanned;
        const auto ref = tokenReference(token, e);
        const auto target = ref.address.startsWith("31871:") || ref.address.startsWith("30023:")
            || ref.address.startsWith("30030:") || ref.address.startsWith("32267:") ? ref.address : ref.key;
        if (target.isEmpty() || (ref.kindHint >= 0 && !Content::readable(ref.kindHint))) continue;
        if (ref.profile) e.mentions.insert(token, ref.key);
        else if (target != e.parent && target != e.parentAddress && target != e.id
                 && (selected.size() < 3 || selected.contains(target))) {
            selected.insert(target);
            e.quotes.insert(token, target);
            if (!ref.author.isEmpty()) e.quoteAuthors.insert(token, ref.author);
        }
    }
}

static Event verifyEvent(const QJsonObject &o, bool report) {
    Event e;
    e.author = o["pubkey"].toString();
    e.id = o["id"].toString();
    e.time = o["created_at"].toInteger(-1);
    e.kind = o["kind"].toInt(-1);
    const auto sig = o["sig"].toString();
    const auto now = QDateTime::currentSecsSinceEpoch();
    if (!isId(e.author) || !isId(e.id) || !isId(sig.left(64)) || !isId(sig.mid(64))
        || e.time < 0 || e.time > now + 600 || !o["tags"].isArray() || !o["content"].isString()
        || (report ? e.kind != 1984 : !Content::supported(e.kind)))
        return {};
    QString first, last, lastHint, rootHint, addressHint;
    QSet<QString> quoted;
    const auto tags = o["tags"].toArray();
    if (Issues::isStatus(e.kind) || e.kind == 1621 || e.kind == 30617 || e.kind == 10063) {
        if (tags.size() > 5000 || o["content"].toString().size() > (e.kind == 1621 ? 262144 : 32768)) return {};
    }
    if (e.kind == 1) {
        for (const auto &tag : tags)
            if (tag.toArray().at(0) == "q") quoted.insert(tag.toArray().at(1).toString());
    }
    const auto address = [](const QString &value) {
        const auto kind = value.section(':', 0, 0).toInt();
        return value.count(':') >= 2 && kind >= 30000 && kind < 40000
            && isId(value.section(':', 1, 1));
    };
    for (const auto &tag : o["tags"].toArray()) {
        const auto parts = tag.toArray();
        if (!tag.isArray()) return {};
        if (parts.isEmpty()) {
            if (Content::accountList(e.kind)) continue;
            return {};
        }
        for (const auto &part : parts)
            if (!part.isString())
                return {};
        const auto k = parts.at(0).toString(), value = parts.at(1).toString();
        if (k == "-") return {};
        // Never match a clipped pack identifier or an omitted value as an empty d.
        if (k == "d" && (e.kind == 30617 || e.kind == 30030)
            && (value.size() > 2048 || (e.kind == 30030 && parts.size() < 2))) return {};
        if (Issues::isStatus(e.kind) && k == "e" && parts.at(3) == "root" && e.root.isEmpty() && isId(value))
            e.root = value;
        const auto label = k.toLower();
        if (label == "content-warning" || label == "nsfw"
            || (label == "t" && (value.toLower() == "nsfw" || value.toLower() == "porn" || value.toLower() == "pornography"))
            || (label == "l" && (parts.at(2).toString().toLower() == "content-warning" || value.toLower() == "nsfw")))
            e.sensitive = true;
        if (k == "expiration") {
            e.expires = value.toLongLong();
            if (e.expires <= now)
                return {};
        }
        if (e.kind == 1018 && k == "e" && e.parent.isEmpty()) {
            if (!isId(value)) return {};
            e.parent = value;
        }
        if (e.kind == 1111 || e.kind == 1244) {
            if (k == "A" && e.rootAddress.isEmpty() && address(value)) {
                e.rootAddress = value;
                rootHint = parts.at(2).toString();
            }
            if (k == "a" && e.parentAddress.isEmpty() && address(value)) {
                e.parentAddress = value;
                addressHint = parts.at(2).toString();
            }
            if (k == "E" && e.root.isEmpty() && isId(value)) e.root = value;
            if (k == "K" && e.rootKind.isEmpty()) e.rootKind = value;
            if (k == "k" && e.parentKind.isEmpty()) e.parentKind = value;
            if (k == "P" && e.rootAuthor.isEmpty()) e.rootAuthor = value;
            if (k == "e" && e.parent.isEmpty() && isId(value)) {
                e.parent = value;
                e.parentHint = parts.at(2).toString();
            }
            continue;
        }
        // Reposts name the first event. Reactions can copy thread tags, then
        // append the actual target last, regardless of earlier reply markers.
        if (e.kind == 6 || e.kind == 16 || e.kind == 7) {
            if (k == "e" && parts.size() >= 2 && (e.kind == 7 || e.parent.isEmpty())) {
                if (e.kind != 7 && !isId(value)) return {};
                e.parent = value;
                e.parentHint = parts.at(2).toString();
            }
            continue;
        }
        if (e.kind != 1) continue;
        if (k != "e" || !isId(value))
            continue;
        const auto marker = parts.at(3).toString();
        if (marker == "reply" && e.parent.isEmpty()) {
            e.parent = value;
            e.parentHint = parts.at(2).toString();
        } else if (marker == "root" && e.root.isEmpty()) {
            e.root = value;
            rootHint = parts.at(2).toString();
        } else if (marker.isEmpty() && !quoted.contains(value)) {
            if (first.isEmpty()) first = value;
            last = value;
            lastHint = parts.at(2).toString();
        }
    }
    if (e.kind == 1 && e.parent.isEmpty()) {
        e.parent = e.root.isEmpty() ? last : e.root;
        e.parentHint = e.root.isEmpty() ? lastHint : rootHint;
        if (e.root.isEmpty()) e.root = first;
    }
    if (e.kind == 1111 || e.kind == 1244) {
        // Uppercase NIP-22 scope is not an immediate parent. Older Zapstore
        // top-level comments are the exception.
        const int kind = e.parentKind.toInt();
        if (kind && (kind < 30000 || kind > 39999)) e.parentAddress.clear();
        if (!e.parentAddress.isEmpty()) e.parentHint = addressHint;
        else if (e.parent.isEmpty() && e.rootKind == "32267" && kind != 1111
                 && e.rootAddress.startsWith("32267:")) {
            e.parentAddress = e.rootAddress;
            e.parentHint = rootHint;
        }
    }

    if (Issues::isStatus(e.kind) && e.root.isEmpty()) return {};
    if ((e.kind == 1018 || e.kind == 6 || e.kind == 16 || e.kind == 7) && !isId(e.parent)) return {};
    const auto hash = digest(o);
    if (hash.toHex() != e.id.toLatin1())
        return {};
    const auto key = QByteArray::fromHex(e.author.toLatin1()), signature = QByteArray::fromHex(sig.toLatin1());
    secp256k1_xonly_pubkey pub;
    if (!secp256k1_xonly_pubkey_parse(secp256k1_context_static, &pub,
                                      reinterpret_cast<const unsigned char *>(key.constData()))
        || !secp256k1_schnorrsig_verify(secp256k1_context_static,
                                       reinterpret_cast<const unsigned char *>(signature.constData()),
                                       reinterpret_cast<const unsigned char *>(hash.constData()), 32, &pub))
        return {};

    e.bytes = QJsonDocument(o).toJson(QJsonDocument::Compact).size() + 1;
    e.raw = o;
    e.text = o["content"].toString();
    if (report) return e;
    if (e.kind == 1 || e.kind == 20 || e.kind == 1068 || e.kind == 1111 || e.kind == 31871) {
        scanReferences(e);
    }
    if (e.kind == 9735 || e.kind == 9321) {
        e.zap = ZapActivity::parse(e);
        if (e.zap.isEmpty()) return {};
        e.sensitive |= e.zap.value("sensitive").toBool();
    }
    Content::parse(e);
    if ((e.kind == 31871 || e.kind == 30030) && !e.tags.contains("d")) return {};
    return e;
}

Event verify(const QJsonObject &o) {
    return verifyEvent(o, false);
}

bool validReport(const QString &owner, const QString &target, const QString &reason, const QString &content) {
    static const QSet<QString> reasons{"spam", "impersonation", "nudity", "profanity", "malware", "illegal", "other"};
    const bool ai = reason == "other" && content.startsWith("AI slop\n\n");
    return isId(owner) && isId(target) && owner != target && reasons.contains(reason)
        && content.size() <= (ai ? 1009 : 1000) && content.isValidUtf16();
}

Event verifyReport(const QJsonObject &o) {
    const auto tags = o["tags"].toArray();
    const auto tag = tags.at(0).toArray();
    if (tags.size() != 1 || tag.size() != 3 || tag.at(0) != "p" ||
        !validReport(o["pubkey"].toString(), tag.at(1).toString(), tag.at(2).toString(), o["content"].toString()))
        return {};
    QJsonObject raw;
    for (const auto *key : {"id", "pubkey", "sig", "created_at", "kind", "tags", "content"})
        raw.insert(key, o[key]);
    return verifyEvent(raw, true);
}

// NIP-19 uses the original Bech32 checksum, including for long TLV pointers.
namespace {
constexpr char alphabet[] = "qpzry9x8gf2tvdw0s3jn54khce6mua7l";
quint32 step(quint32 sum, quint8 value) {
    constexpr quint32 generators[] = {0x3b6a57b2, 0x26508e6d, 0x1ea119fa, 0x3d4233dd, 0x2a1462b3};
    auto next = ((sum & 0x1ffffff) << 5) ^ value;
    for (int i = 0; i < 5; ++i)
        if ((sum >> (25 + i)) & 1)
            next ^= generators[i];
    return next;
}
quint32 prefix(const QByteArray &hrp) {
    quint32 sum = 1;
    for (char c : hrp)
        sum = step(sum, c >> 5);
    sum = step(sum, 0);
    for (char c : hrp)
        sum = step(sum, c & 31);
    return sum;
}
}

QString encode(const QString &hex, bool profile) {
    if (!isId(hex))
        return {};
    return encodeBech32(profile ? "npub" : "note", QByteArray::fromHex(hex.toLatin1()));
}

static QString pointer(bool address, const QByteArray &key, const QString &author, quint32 kind,
                       const QByteArray &relay = {}) {
    QByteArray data;
    data.append(char(0)).append(char(key.size())).append(key);
    if (!relay.isEmpty() && relay.size() <= 255)
        data.append(char(1)).append(char(relay.size())).append(relay);
    data.append(char(2)).append(char(32)).append(QByteArray::fromHex(author.toLatin1()));
    const auto number = qToBigEndian(kind);
    data.append(char(3)).append(char(4)).append(reinterpret_cast<const char *>(&number), 4);
    return encodeBech32(address ? "naddr" : "nevent", data);
}

QString publicPointer(const Event &event, const QString &relayHint) {
    if (!isId(event.id) || !isId(event.author) || event.kind < 0 || event.kind > 65535) return {};
    // A missing d tag differs from a present, empty identifier. Never
    // truncate a long identifier to fit the single-byte TLV length.
    if (event.kind >= 30000 && event.kind < 40000) {
        for (const auto &entry : event.raw["tags"].toArray()) {
            const auto tag = entry.toArray();
            if (tag.at(0) != "d") continue;
            const auto identifier = tag.at(1).toString().toUtf8();
            if (tag.at(1).isString() && identifier.size() <= 255)
                return pointer(true, identifier, event.author, event.kind, relayHint.toUtf8());
            break;
        }
    }
    return pointer(false, QByteArray::fromHex(event.id.toLatin1()), event.author, event.kind, relayHint.toUtf8());
}

// Encode the public tag only when opened. A bookmark can point to an
// event kind outside the reader, or name a replaceable event with no d tag.
QString bookmarkPointer(const QString &key, const QString &hint) {
    const auto relay = RelayPlan::canonical(QUrl(hint)).toEncoded();
    if (isId(key)) {
        if (relay.isEmpty() || relay.size() > 255) return encode(key, false);
        QByteArray data;
        data.append(char(0)).append(char(32)).append(QByteArray::fromHex(key.toLatin1()));
        data.append(char(1)).append(char(relay.size())).append(relay);
        return encodeBech32("nevent", data);
    }
    bool ok = false;
    const auto kind = key.section(':', 0, 0).toUInt(&ok);
    const auto author = key.section(':', 1, 1);
    const auto identifier = key.section(':', 2).toUtf8();
    if (!ok || key.count(':') < 2 || !isId(author) || identifier.size() > 255) return {};
    if (kind < 30000 || kind > 39999) {
        if (!identifier.isEmpty() || !(kind == 0 || kind == 3 || (kind >= 10000 && kind < 20000))) return {};
    }
    return pointer(true, identifier, author, kind, relay);
}

QString encodeAddress(const QString &address, bool allowUnsupported) {
    const auto kind = address.section(':', 0, 0).toUInt();
    const auto author = address.section(':', 1, 1);
    const auto identifier = address.section(':', 2).toUtf8();
    if (kind < 30000 || kind > 39999 || (!allowUnsupported && !Content::readable(kind)) || !isId(author)
        || address.count(':') < 2 || identifier.size() > 255) return {};
    return pointer(true, identifier, author, kind);
}

QString encodeBech32(QByteArray result, const QByteArray &data) {
    quint32 sum = prefix(result), acc = 0;
    int bits = 0;
    result += '1';
    auto push = [&](int v) {
        result += alphabet[v];
        sum = step(sum, v);
    };
    for (quint8 byte : data) {
        acc = (acc << 8) | byte;
        bits += 8;
        while (bits >= 5) {
            bits -= 5;
            push((acc >> bits) & 31);
        }
    }
    if (bits)
        push((acc << (5 - bits)) & 31);
    for (int i = 0; i < 6; ++i)
        sum = step(sum, 0);
    sum ^= 1;
    for (int i = 5; i >= 0; --i)
        result += alphabet[(sum >> (5 * i)) & 31];
    return QString::fromLatin1(result);
}

static Reference decodePointer(const QString &text, bool activation);

Reference incoming(QString raw) {
    if (raw.size() > 8192 || !raw.startsWith("nostr:", Qt::CaseInsensitive)
        || std::any_of(raw.cbegin(), raw.cend(), [](QChar c) { return c.unicode() > 127; }))
        return {};
    return decodePointer(raw.mid(6), true);
}

Reference decode(QString text) {
    if (text.startsWith("https://gitworkshop.dev/", Qt::CaseInsensitive)) {
        const QUrl url(text, QUrl::StrictMode);
        if (!url.isValid() || url.host() != "gitworkshop.dev" || url.port(443) != 443 || !url.userInfo().isEmpty())
            return {};
        const auto pointer = url.path().mid(1);
        if (!pointer.startsWith("nevent1") && !pointer.startsWith("note1")) return {};
        return decode(pointer);
    }
    if (text.startsWith("https://attestr.xyz", Qt::CaseInsensitive)) {
        const QUrl url(text, QUrl::StrictMode);
        if (!url.isValid() || url.host() != "attestr.xyz" || url.port(443) != 443 || !url.userInfo().isEmpty()
            || !url.path().startsWith("/attestations/naddr1")) return {};
        const auto ref = decode(url.path().mid(14));
        return ref.address.startsWith("31871:") ? ref : Reference{};
    }
    if (text.startsWith("nostr:", Qt::CaseInsensitive))
        text.remove(0, 6);
    return decodePointer(text, false);
}

static Reference decodePointer(const QString &text, bool activation) {
    if (text.size() > 8192 || (text != text.toLower() && text != text.toUpper()))
        return {};
    const auto raw = text.toLower().toLatin1();
    const auto hrp = raw.left(raw.indexOf('1'));
    const bool profile = hrp == "npub" || hrp == "nprofile";
    const bool address = hrp == "naddr";
    if (!profile && !address && hrp != "note" && hrp != "nevent")
        return {};
    quint32 sum = prefix(hrp), acc = 0;
    int bits = 0;
    QByteArray data;
    for (int i = hrp.size() + 1; i < raw.size(); ++i) {
        const int v = QByteArrayView(alphabet).indexOf(raw[i]);
        if (v < 0 || v > 31)
            return {};
        sum = step(sum, v);
        if (i >= raw.size() - 6)
            continue;
        acc = (acc << 5) | v;
        bits += 5;
        if (bits >= 8) {
            bits -= 8;
            data += char(acc >> bits);
        }
    }
    if (sum != 1 || bits >= 5 || (acc & ((1u << bits) - 1)))
        return {};
    QString author, external;
    QStringList relays;
    int kindHint = -1;
    if (hrp.size() > 4) {
        QByteArray key;
        bool hasKey = false, hasKind = false;
        quint32 kind = 0;
        for (int i = 0; i < data.size();) {
            if (i + 2 > data.size())
                return {};
            const int type = quint8(data[i++]), size = quint8(data[i++]);
            if (i + size > data.size())
                return {};
            if (type == 0) {
                // An address identifier may be empty and may contain colons.
                if (hasKey || (!address && size != 32))
                    return {};
                hasKey = true;
                key = data.mid(i, size);
            } else if (type == 1) {
                const auto hint = data.mid(i, size);
                if (activation && (hint.isEmpty() || !hint.isValidUtf8())) return {};
                if (relays.size() < 8 && size > 0 && hint.isValidUtf8())
                    relays.append(QString::fromUtf8(hint));
            } else if (type == 2 && (!profile || activation)) {
                if ((address || activation) && (profile || size != 32 || !author.isEmpty()))
                    return {};
                if (size == 32 && author.isEmpty())
                    author = QString::fromLatin1(data.mid(i, size).toHex());
            } else if (type == 3 && hrp == "nevent" && !activation) {
                // A hint describes a missing reference. It never establishes the event's kind.
                const auto hint = size == 4 ? qFromBigEndian<quint32>(data.constData() + i) : 65536u;
                kindHint = !hasKind && hint <= 65535 ? int(hint) : -1;
                hasKind = true;
            } else if (type == 3 && (address || activation)) {
                if (profile || size != 4 || hasKind)
                    return {};
                hasKind = true;
                kind = qFromBigEndian<quint32>(data.constData() + i);
                if (kind > 65535) return {};
                kindHint = int(kind);
                if ((address && (kind < 30000 || kind > 39999)) || !Content::readable(int(kind))) {
                    if (!activation) return {};
                    // Pass only the checksummed public entity to the HTTPS fallback.
                    external = QString::fromLatin1(raw);
                }
            }
            i += size;
        }
        if (address) {
            if (!hasKey || !key.isValidUtf8() || author.isEmpty() || !hasKind)
                return {};
            return {{}, false, author, QString::number(kind) + ":" + author + ":" + QString::fromUtf8(key), relays, external, int(kind)};
        }
        data = key;
    }
    return data.size() == 32 ? Reference{QString::fromLatin1(data.toHex()), profile, author, {}, relays, external, kindHint} : Reference{};
}
}
