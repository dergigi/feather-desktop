#include "webvtt.h"
#include "streamformat.h"

#include <QRegularExpression>
#include <QStringList>

namespace {
constexpr qint64 wrap = 1LL << 33;

qint64 timestamp(QStringView value) {
    static const QRegularExpression pattern(R"(\A(?:(\d{2,6}):)?([0-5]\d):([0-5]\d)\.(\d{3})\z)");
    const auto match = pattern.matchView(value);
    if (!match.hasMatch()) return -1;
    return match.capturedView(1).toLongLong() * 3600000 + match.capturedView(2).toInt() * 60000
        + match.capturedView(3).toInt() * 1000 + match.capturedView(4).toInt();
}

QString plain(QString text) {
    // Only decode WebVTT text escapes. Never send cue markup to a rich text renderer.
    static const QRegularExpression tags("<[^<>\\n]*>");
    return text.remove(tags).replace("&lt;", "<").replace("&gt;", ">").replace("&nbsp;", " ")
        .replace("&lrm;", QChar(0x200e)).replace("&rlm;", QChar(0x200f)).replace("&amp;", "&").trimmed();
}
}

qint64 Hls::WebVtt::firstPts(QByteArrayView data) {
    if (!StreamFormat::transportStream(data)) return -1;
    for (int i = 0; i + 188 <= data.size(); i += 188) {
        const auto *packet = reinterpret_cast<const uchar *>(data.data() + i);
        if (packet[0] != 0x47 || !(packet[1] & 0x40) || !(packet[3] & 0x10)) continue;
        const int offset = 4 + ((packet[3] & 0x20) ? 1 + packet[4] : 0);
        if (offset + 14 > 188) continue;
        const auto *p = packet + offset;
        if (p[0] || p[1] || p[2] != 1 || (p[3] & 0xf0) != 0xe0 || !(p[7] & 0x80) || p[8] < 5) continue;
        return (qint64(p[9] & 14) << 29) | (p[10] << 22) | ((p[11] & 254) << 14)
            | (p[12] << 7) | (p[13] >> 1);
    }
    return -1;
}

bool Hls::WebVtt::append(const QByteArray &data, bool init, qint64 start, qint64 duration) {
    auto text = QString::fromUtf8(data);
    text.replace("\r\n", "\n").replace('\r', '\n');
    if (init) {
        if (text.size() > 8192 || !text.startsWith("WEBVTT")) return false;
        header = text.trimmed() + "\n\n";
        return true;
    }
    if (!text.startsWith("WEBVTT")) text.prepend(header);
    if (!text.startsWith("WEBVTT") || (text.size() > 6 && !text[6].isSpace())) return false;
    const auto lines = text.split('\n');
    qint64 shift = 0, local = -1, pts = -1;
    int i = 1;
    for (; i < lines.size() && !lines[i].trimmed().isEmpty(); ++i) {
        if (!lines[i].startsWith("X-TIMESTAMP-MAP=")) continue;
        local = pts = -1;
        for (const auto &field : QStringView(lines[i]).mid(16).split(',')) {
            const auto part = field.trimmed();
            if (part.startsWith(u"LOCAL:")) local = timestamp(part.mid(6));
            if (part.startsWith(u"MPEGTS:")) {
                bool ok = false;
                pts = part.mid(7).toLongLong(&ok);
                if (!ok) return false;
            }
        }
        if (local < 0 || pts < 0 || pts >= wrap) return false;
    }
    bool mapped = pts < 0;
    while (i < lines.size()) {
        if (lines[i].trimmed().isEmpty()) { ++i; continue; }
        const int first = i;
        while (i < lines.size() && !lines[i].trimmed().isEmpty()) ++i;
        if (lines[first].startsWith("NOTE") || lines[first] == "STYLE" || lines[first] == "REGION") continue;
        const int timing = first + !lines[first].contains("-->");
        if (timing + 1 >= i) continue;
        const auto time = lines[timing].simplified().split(' ');
        if (time.size() < 3 || time[1] != "-->") continue;
        const auto a = timestamp(time[0]), b = timestamp(time[2]);
        if (a < 0 || b <= a) continue;
        if (!mapped) {
            // Fragmented MP4 has no TS packet clock. A shared header may
            // describe absolute cues, even when the first request is a seek.
            if (origin < 0) {
                const bool absolute = a < start + duration && b > start;
                origin = (pts - (local + (absolute ? 0 : start)) * 90) & (wrap - 1);
            }
            // Unwrap the 90 kHz clock near the expected segment time.
            const auto delta = (pts - origin - start * 90 + wrap / 2) & (wrap - 1);
            shift = start + (delta - wrap / 2) / 90 - local;
            mapped = true;
        }
        if (b + shift <= start || a + shift >= start + duration) continue;
        QString cue;
        for (int j = timing + 1; j < i && cue.size() < 2048; ++j) cue += lines[j].left(2048) + '\n';
        cue = plain(cue.left(2048));
        if (cue.isEmpty()) continue;
        if (cues.size() >= 4096) return false;
        cues.append({a + shift, b + shift, cue});
    }
    return true;
}

QString Hls::WebVtt::at(qint64 position) const {
    QStringList active;
    for (const auto &cue : cues) {
        if (cue.start <= position && position < cue.end && !active.contains(cue.text))
            active.append(cue.text);
        if (active.size() == 3) break;
    }
    return active.join('\n');
}

void Hls::WebVtt::trim(qint64 before) {
    cues.removeIf([before](const auto &cue) { return cue.end <= before; });
}
