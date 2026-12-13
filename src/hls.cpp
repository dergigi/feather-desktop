#include "hls.h"
#include "streamformat.h"

#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <QStringTokenizer>
#include <utility>
#include <limits>
#include <tuple>

namespace {
using Attributes = QHash<QString, QString>;

Hls::Playlist fail(const QString &message = QObject::tr("Invalid HLS playlist")) {
    Hls::Playlist result;
    result.error = message;
    return result;
}

// RFC 8216 attribute lists can contain commas inside CODECS and URI strings.
Attributes attributes(const QString &text) {
    static const QRegularExpression pair(R"re(([A-Z0-9-]+)=(?:"([^"]*)"|([^,"\s]+))(,|\z))re");
    Attributes result;
    for (qsizetype i = 0; i < text.size();) {
        const auto m = pair.match(text, i, QRegularExpression::NormalMatch,
                                  QRegularExpression::AnchorAtOffsetMatchOption);
        if (!m.hasMatch() || result.contains(m.captured(1)) || result.size() >= 64) return {};
        result.insert(m.captured(1), m.hasCaptured(2) ? m.captured(2) : m.captured(3));
        i = m.capturedEnd();
    }
    return text.endsWith(',') ? Attributes{} : result;
}

QUrl resolve(const QUrl &base, const QString &value) {
    if (value.isEmpty() || value.size() > 2048 || value.contains('\\')) return {};
    const QUrl ref(value, QUrl::StrictMode);
    if (!ref.isValid() || ref.hasFragment()) return {};
    const auto url = base.resolved(ref);
    if (!StreamFormat::mediaUrl(url) || url.authority().contains('@')) return {};
    const QHostAddress ip(url.host());
    if (!ip.isNull() && (!ip.isGlobal() || ip.isPrivateUse() || ip.isLoopback())) return {};
    return url; // The downloader checks the resolved addresses on every hop.
}

qint64 number(const QString &text) {
    if (text.isEmpty() || text.size() > 19) return -1;
    for (const auto c : text)
        if (c < '0' || c > '9') return -1;
    bool ok;
    const auto n = text.toLongLong(&ok);
    return ok ? n : -1;
}

bool setRange(Hls::Part &part, const QString &range, const QList<Hls::Part> &parts) {
    const auto at = range.indexOf('@');
    part.length = number(at < 0 ? range : range.left(at));
    if (part.length <= 0 || part.length > 256 * 1024 * 1024) return false;
    if (at >= 0) part.offset = number(range.mid(at + 1));
    else {
        if (parts.isEmpty() || parts.last().url != part.url || !parts.last().length) return false;
        part.offset = parts.last().offset + parts.last().length;
    }
    return part.offset >= 0 && part.offset <= std::numeric_limits<qint64>::max() - part.length;
}

struct Variant {
    QUrl url;
    QString audio, subtitles;
    qint64 height, bitrate;
    bool muxed;

    auto rank() const {
        // Prefer a complete rendition near 720p. Without RESOLUTION use
        // bandwidth as a proxy. Among equivalent pictures take fewer bytes.
        const auto size = height ? height : bitrate * 720 / 3000000;
        return std::tuple{!muxed, size > 720, qAbs(size - 720), bitrate};
    }
};
}

Hls::Playlist Hls::parse(const QByteArray &bytes, const QUrl &base) {
    if (bytes.size() > 512 * 1024 || !bytes.isValidUtf8() || !StreamFormat::mediaUrl(base)) return fail();
    auto text = QString::fromUtf8(bytes);
    text.replace("\r\n", "\n");
    if (!text.startsWith("#EXTM3U\n")) return fail();
    for (const auto c : text)
        if (c != '\n' && c.category() == QChar::Other_Control) return fail();

    Playlist result;
    QList<Variant> variants;
    struct Audio { QUrl url; int rank; QString name; };
    QHash<QString, QList<Audio>> audioGroups;
    QHash<QString, Subtitles> subtitleGroups;
    qint64 durationMs = 0;
    Attributes stream;
    Encryption encryption;
    QString range;
    qint64 sequence = 0;
    bool media = false, master = false, duration = false, target = false, numbered = false;
    for (const auto row : QStringView(text).sliced(8).tokenize(u'\n')) {
        if (row.isEmpty()) continue;
        if (row.size() > 8192) return fail();
        const auto line = row.toString();
        if (!line.startsWith('#')) {
            const auto url = resolve(base, line);
            if (url.isEmpty()) return fail();
            if (!stream.isEmpty()) {
                const auto rate = number(stream.value("BANDWIDTH"));
                const auto resolution = stream.value("RESOLUTION");
                const auto x = resolution.indexOf('x');
                const auto height = resolution.isEmpty() ? 0 : number(resolution.mid(x + 1));
                if (variants.size() >= 256 || rate <= 0 || rate > 1000000000 ||
                    (!resolution.isEmpty() && (x <= 0 || number(resolution.left(x)) <= 0 ||
                                                height <= 0 || height > 65536))) return fail();
                const auto codecs = stream.value("CODECS").toLower();
                static const QRegularExpression video(R"((avc|hvc|hev|vp0|av01|dvhe|dvh1))");
                static const QRegularExpression audio(R"((mp4a|opus|ac-3|ec-3|flac))");
                const bool sound = codecs.contains(audio);
                const bool picture = height || codecs.contains(video);
                if (picture || !sound)
                    variants.append({url, stream.value("AUDIO"), stream.value("SUBTITLES"), height, rate, sound && picture});
                stream.clear();
            } else {
                if (!duration || result.parts.size() >= 2048) return fail();
                Part part{url, 0, 0, false, sequence++, durationMs, encryption};
                if (!range.isEmpty() && !setRange(part, range, result.parts)) return fail();
                result.parts.append(part);
                range.clear();
                duration = false;
            }
            continue;
        }

        if (!line.startsWith("#EXT")) continue;
        if (!stream.isEmpty()) return fail();
        const auto colon = line.indexOf(':');
        const auto tag = colon < 0 ? line : line.left(colon);
        const auto data = colon < 0 ? QString{} : line.mid(colon + 1);
        if (tag == "#EXT-X-STREAM-INF" || tag == "#EXT-X-MEDIA") {
            master = true;
            const auto attrs = attributes(data);
            if (attrs.isEmpty()) return fail();
            if (tag == "#EXT-X-STREAM-INF") stream = attrs;
            else if (attrs.value("TYPE") == "SUBTITLES") {
                const auto group = attrs.value("GROUP-ID");
                const auto url = resolve(base, attrs.value("URI"));
                if (group.isEmpty() || url.isEmpty() || url == base) continue;
                auto &choices = subtitleGroups[group];
                if (choices.urls.size() >= 64 || choices.urls.contains(url)) continue;
                auto name = attrs.value("NAME").simplified().left(96);
                if (name.isEmpty()) name = attrs.value("LANGUAGE").simplified().left(32);
                if (name.isEmpty()) name = QObject::tr("Track %1").arg(choices.urls.size() + 1);
                if (choices.names.contains(name)) name += QStringLiteral(" (%1)").arg(choices.urls.size() + 1);
                choices.urls.append(url);
                choices.names.append(name);
            } else if (attrs.value("TYPE") == "AUDIO") {
                const auto group = attrs.value("GROUP-ID");
                if (group.isEmpty()) return fail();
                const auto url = resolve(base, attrs.value("URI"));
                if (attrs.contains("URI") && url.isEmpty()) continue;
                const int rank = attrs.value("DEFAULT") == "YES" ? 2 : attrs.value("AUTOSELECT") == "YES";
                auto &choices = audioGroups[group];
                if (choices.size() >= 64) continue;
                auto name = attrs.value("NAME").simplified().left(96);
                if (name.isEmpty()) name = attrs.value("LANGUAGE").simplified().left(32);
                choices.append({url, rank, name});
            }
        } else if (tag == "#EXT-X-KEY" || tag == "#EXT-X-SESSION-KEY") {
            const bool session = tag == "#EXT-X-SESSION-KEY";
            const auto attrs = attributes(data);
            Encryption next;
            if (attrs.value("METHOD") == "AES-128" &&
                attrs.value("KEYFORMAT", "identity") == "identity" &&
                attrs.value("KEYFORMATVERSIONS", "1") == "1") {
                next.key = resolve(base, attrs.value("URI"));
                if (next.key.isEmpty()) return fail();
                if (attrs.contains("IV")) {
                    static const QRegularExpression hex(R"(\A0[xX][a-fA-F0-9]{1,32}\z)");
                    const auto iv = attrs.value("IV");
                    if (!hex.match(iv).hasMatch()) return fail();
                    next.iv = QByteArray::fromHex(iv.mid(2).toLatin1().rightJustified(32, '0'));
                }
            } else if (session || data != "METHOD=NONE") {
                return fail(QObject::tr("Unsupported HLS encryption method"));
            }
            // A session key only advertises a possible preload. Wait for
            // the selected media playlist to request its actual key.
            if (session) master = true;
            else {
                media = true;
                encryption = next;
            }
        } else if (tag == "#EXT-X-TARGETDURATION") {
            const auto seconds = number(data);
            if (target || seconds < 1 || seconds > 86400) return fail();
            result.targetSeconds = int(seconds);
            media = target = true;
        } else if (tag == "#EXT-X-MEDIA-SEQUENCE") {
            sequence = number(data);
            if (numbered || !result.parts.isEmpty() || sequence < 0 ||
                sequence > std::numeric_limits<qint64>::max() - 2048) return fail();
            media = numbered = true;
        } else if (tag == "#EXTINF") {
            static const QRegularExpression time(R"(\A([0-9]+(?:\.[0-9]+)?)(?:,.*)?\z)");
            const auto match = time.match(data);
            const auto seconds = match.captured(1).toDouble();
            if (duration || !(seconds > 0 && seconds <= 86400)) return fail();
            durationMs = qMax<qint64>(1, qRound64(seconds * 1000));
            media = duration = true;
        } else if (tag == "#EXT-X-BYTERANGE") {
            if (!range.isEmpty() || data.isEmpty()) return fail();
            range = data;
            media = true;
        } else if (tag == "#EXT-X-MAP") {
            const auto attrs = attributes(data);
            Part part{resolve(base, attrs.value("URI")), 0, 0, true, sequence, 0, encryption};
            if (!encryption.key.isEmpty() && encryption.iv.isEmpty()) return fail();
            if (part.url.isEmpty() || result.parts.size() >= 2048 ||
                (attrs.contains("BYTERANGE") && !setRange(part, attrs.value("BYTERANGE"), result.parts)))
                return fail();
            result.parts.append(part);
            media = true;
        } else if (tag == "#EXT-X-ENDLIST") {
            if (result.ended || colon >= 0) return fail();
            media = result.ended = true;
        } else if (tag == "#EXTM3U" || tag == "#EXT-X-I-FRAMES-ONLY" ||
                   tag == "#EXT-X-GAP" || tag == "#EXT-X-SKIP") return fail();
        if (media && master) return fail();
    }

    if (master) {
        if (!stream.isEmpty()) return fail();
        const Variant *best = nullptr;
        for (const auto &variant : std::as_const(variants)) {
            if (!variant.audio.isEmpty() && !audioGroups.contains(variant.audio)) continue;
            if (!best || variant.rank() < best->rank()) best = &variant;
        }
        if (!best) return fail(QObject::tr("No playable HLS rendition"));
        result.variant = best->url;
        auto &tracks = result.tracks;
        tracks.video = best->url;
        tracks.subtitles = subtitleGroups.value(best->subtitles);
        int rank = -1;
        for (const auto &choice : audioGroups.value(best->audio)) {
            if (choice.url == base || choice.url == best->url) continue;
            auto index = tracks.urls.indexOf(choice.url);
            if (index < 0) {
                index = tracks.urls.size();
                tracks.urls.append(choice.url);
                auto name = choice.name;
                if (name.isEmpty()) name = QObject::tr("Track %1").arg(index + 1);
                if (tracks.names.contains(name)) name += QStringLiteral(" (%1)").arg(index + 1);
                tracks.names.append(name);
            }
            if (choice.rank > rank) {
                rank = choice.rank;
                tracks.selected = index;
            }
        }
        if (!best->audio.isEmpty() && tracks.urls.isEmpty()) return fail();
    } else if (!target || duration || !range.isEmpty() || result.parts.isEmpty() || result.parts.last().init)
        return fail();
    return result;
}
