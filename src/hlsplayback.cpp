#include "hlsplayback.h"
#include "streamformat.h"

#include <QCoreApplication>
#include <QtEndian>
#include <memory>
#include <openssl/crypto.h>
#include <openssl/evp.h>

namespace Hls {
namespace {
QString tr(const char *text) { return QCoreApplication::translate("Hls", text); }

// RFC 8216 section 5.2. The implicit IV is the unsigned media sequence
// number in big-endian order, left padded with zeros to 128 bits.
bool decrypt(const Part &part, const QByteArray &key, QByteArray &bytes) {
    if (key.size() != 16 || bytes.size() % 16) return false;
    auto iv = part.encryption.iv;
    if (iv.isEmpty()) {
        iv = QByteArray(16, 0);
        qToBigEndian<quint64>(part.sequence, iv.data() + 8);
    }
    if (iv.size() != 16) return false;
    std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> ctx(
        EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    if (!ctx || EVP_DecryptInit_ex(ctx.get(), EVP_aes_128_cbc(), nullptr,
            reinterpret_cast<const uchar *>(key.constData()),
            reinterpret_cast<const uchar *>(iv.constData())) != 1) return false;
    auto *data = reinterpret_cast<uchar *>(bytes.data());
    int written = 0, tail = 0;
    if (EVP_DecryptUpdate(ctx.get(), data, &written, data, int(bytes.size())) != 1 ||
        EVP_DecryptFinal_ex(ctx.get(), data + written, &tail) != 1) return false;
    bytes.truncate(written + tail);
    return !bytes.isEmpty();
}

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

Playback::~Playback() { clearKey(); }

void Playback::clearKey() {
    if (!key.isEmpty()) OPENSSL_cleanse(key.data(), key.size());
    key.clear();
}

bool Playback::receiveKey(QByteArray &bytes) {
    if (!needsKey() || bytes.size() != 16) return false;
    key.swap(bytes);
    return true;
}

QString Playback::load(const QByteArray &manifest, const QUrl &base) {
    const auto list = parse(manifest, base);
    if (!list.error.isEmpty()) return list.error;
    refresh = QDeadlineTimer();
    if (!list.variant.isEmpty()) {
        if (captions || started || ++depth > 3 || list.variant == base) return tr("Invalid video playlist");
        if (!list.tracks.urls.isEmpty()) {
            if (soundtrack || !tracks.urls.isEmpty()) return tr("Invalid video playlist");
            tracks.urls = list.tracks.urls;
            tracks.names = list.tracks.names;
            tracks.selected = list.tracks.selected;
            tracks.video = list.variant;
            audio = tracks.urls.at(tracks.selected);
        }
        if (!soundtrack && tracks.subtitles.urls.isEmpty()) tracks.subtitles = list.tracks.subtitles;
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
        } else if (map.url != init.url || map.offset != init.offset || map.length != init.length
                   || map.encryption.key != init.encryption.key || map.encryption.iv != init.encryption.iv) {
            return tr("Video format changed during playback");
        }
        queue.append(next);
    }
    if (!live && !started) recording = queue;
    started = true;
    total = queue.size();
    if (queue.isEmpty() && !ended && ++unchanged > 8) return tr("Live stream stopped updating");
    if (!queue.isEmpty()) unchanged = 0;
    if (!ended) refresh.setRemainingTime(qBound(1000, list.targetSeconds * 500, 10000));
    return {};
}

qint64 Playback::edgeMs() const {
    qint64 edge = elapsedMs;
    for (const auto &part : queue) edge += part.durationMs;
    return edge;
}

// Start a fresh decoder at a media boundary. Use the same validated playlist
// and original sequence numbers for encrypted parts, never a shared key.
bool Playback::startAt(const Playback &source, qint64 position, bool nextBoundary) {
    if (started || source.recording.isEmpty()) return false;
    queue = source.recording;
    if (queue.first().init) init = queue.takeFirst();
    while (queue.size() > 1 && elapsedMs + queue.first().durationMs <= position)
        elapsedMs += queue.takeFirst().durationMs;
    // A soundtrack switch can let the original player run up to the
    // next cut. Ordinary seeks and audio alignment need the preceding cut.
    if (nextBoundary && elapsedMs < position && !queue.isEmpty())
        elapsedMs += queue.takeFirst().durationMs;
    if (queue.isEmpty()) return false;
    if (init.init) queue.prepend(init);
    total = queue.size();
    started = ended = true;
    return true;
}

void Playback::seekCaptions(qint64 position) {
    if (recording.isEmpty() || (!queue.isEmpty() && queue.first().init)) return;
    clearKey();
    elapsedMs = 0;
    queue = recording;
    while (!queue.isEmpty() && (queue.first().init || elapsedMs + queue.first().durationMs <= position)) {
        elapsedMs += queue.first().durationMs;
        queue.removeFirst();
    }
}

qint64 Playback::limit() const {
    if (readingList()) return 512 * 1024;
    if (needsKey()) return 16;
    if (captions) return 512 * 1024;
    return (part().init ? 2 : 32) * 1024 * 1024;
}

QString Playback::validate(QByteArray &data) const {
    const auto bad = tr("Unsupported video segment");
    if (data.isEmpty() || data.size() > limit()) return bad;
    if (!part().encryption.key.isEmpty() && !decrypt(part(), key, data))
        return tr("Couldn’t decrypt this video segment");
    if (captions) return data.isValidUtf8() ? QString{} : bad;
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
    const auto previous = part().encryption.key;
    queue.removeFirst();
    if (readingList() || part().encryption.key != previous) clearKey();
}
}
