#include "hlsplayback.h"
#include "streamformat.h"

#include <QCoreApplication>
#include <QtEndian>

namespace Hls {
namespace {
QString tr(const char *text) { return QCoreApplication::translate("Hls", text); }

// Accept complete fragmented MP4 boxes. Do not concatenate an arbitrary
// response onto a valid initialization header.
bool fragment(QByteArrayView data, bool init) {
    bool first = true, movie = false, payload = false;
    int boxes = 0;
    while (!data.isEmpty()) {
        if (data.size() < 8 || ++boxes > 4096) return false;
        quint64 size = qFromBigEndian<quint32>(data.data());
        const auto type = data.sliced(4, 4);
        if (size == 1) {
            if (data.size() < 16) return false;
            size = qFromBigEndian<quint64>(data.data() + 8);
            if (size < 16) return false;
        }
        if (size < 8 || size > quint64(data.size())) return false;
        if (init && first && type != "ftyp") return false;
        if (type == (init ? "moov" : "moof")) movie = true;
        else if (!init && type == "mdat" && movie) payload = true;
        else if (!(init && first && type == "ftyp") && type != "free" && type != "skip"
                 && type != "sidx" && type != "styp" && type != "emsg" && type != "prft"
                 && type != "mfra") return false;
        data = data.sliced(qsizetype(size));
        first = false;
    }
    return movie && (init || payload);
}
}

QString Playback::load(const QByteArray &manifest, const QUrl &base) {
    const auto list = parse(manifest, base);
    if (!list.error.isEmpty()) return list.error;
    refresh = QDeadlineTimer();
    if (!list.variant.isEmpty()) {
        if (started || ++depth > 3 || list.variant == base) return tr("Invalid video playlist");
        if (!list.audio.isEmpty()) {
            if (soundtrack || !audio.isEmpty() || list.audio == list.variant || list.audio == base)
                return tr("Invalid video playlist");
            audio = list.audio;
        }
        playlist = list.variant;
        return {};
    }
    if (list.parts.isEmpty()) return tr("Empty video playlist");
    if (!started) live = !list.ended;
    ended = list.ended;
    playlist = base;
    // Begin a live stream near the live edge. Refreshed windows overlap.
    int first = 0;
    if (live && !started) {
        int count = 0;
        for (int i = list.parts.size() - 1; i >= 0; --i) {
            if (!list.parts.at(i).init && ++count == 3) { first = i; break; }
        }
    }
    Part map;
    for (int i = 0; i < list.parts.size(); ++i) {
        const auto &next = list.parts.at(i);
        if (next.init) { map = next; continue; }
        if (i < first || next.sequence <= last) continue;
        if (!started && queue.isEmpty() && !map.url.isEmpty()) {
            init = map;
            queue.append(init);
        } else if (map.url != init.url || map.offset != init.offset || map.length != init.length) {
            return tr("Video format changed during playback");
        }
        queue.append(next);
    }
    started = true;
    total = queue.size();
    if (queue.isEmpty() && !ended && ++unchanged > 8) return tr("Live stream stopped updating");
    if (!queue.isEmpty()) unchanged = 0;
    if (!ended) refresh.setRemainingTime(qBound(1000, list.targetSeconds * 500, 10000));
    return {};
}

qint64 Playback::limit() const {
    if (readingList()) return 512 * 1024;
    return (part().init ? 2 : 32) * 1024 * 1024;
}

QString Playback::validate(QByteArray &data) const {
    const auto bad = tr("Unsupported video segment");
    if (data.isEmpty() || data.size() > limit()) return bad;
    if (!init.url.isEmpty()) return fragment(data, part().init) ? QString{} : bad;

    // Some TS encoders prefix timed ID3 metadata. Strip only complete tags.
    if (data.startsWith("ID3") && data.size() >= 10) {
        int size = 0;
        for (int i = 6; i < 10; ++i) {
            if (uchar(data[i]) > 127) return bad;
            size = (size << 7) | uchar(data[i]);
        }
        const int offset = size + ((data[5] & 16) ? 20 : 10);
        if (offset >= data.size()) return bad;
        data.remove(0, offset);
    }
    // Packed AAC may follow an ID3 timestamp. Require whole ADTS frames.
    if (soundtrack && StreamFormat::extension(data) == "aac") {
        for (qsizetype i = 0; i < data.size();) {
            const auto *p = reinterpret_cast<const uchar *>(data.constData() + i);
            if (data.size() - i < 7 || p[0] != 255 || (p[1] & 246) != 240) return bad;
            const int size = ((p[3] & 3) << 11) | (p[4] << 3) | (p[5] >> 5);
            if (size < 7 || size > data.size() - i) return bad;
            i += size;
        }
        return {};
    }
    if (!StreamFormat::transportStream(data) || data.size() % 188) return bad;
    for (int i = 0; i < data.size(); i += 188)
        if (data[i] != 0x47) return bad;
    return {};
}

void Playback::consumed() {
    if (!part().init) {
        last = part().sequence;
        elapsedMs += part().durationMs;
    }
    queue.removeFirst();
}
}
