#pragma once

#include <QUrl>
#include <algorithm>

namespace StreamFormat {
// Bound whole files on disk. Larger HTTPS recordings can use in-memory ranges.
// Live HLS uses a separate rolling buffer and never writes a complete clip.
inline constexpr qint64 fileLimit = 512LL * 1024 * 1024;

inline bool strongETag(const QByteArray &tag) {
    return tag.size() >= 2 && tag.size() <= 512 && tag.front() == '"' && tag.back() == '"'
        && std::all_of(tag.cbegin() + 1, tag.cend() - 1, [](unsigned char ch) {
            return ch >= 0x21 && ch != '"' && ch != 0x7f;
        });
}

inline bool mediaUrl(const QUrl &url) {
    return url.isValid() && url.scheme() == "https" && !url.host().isEmpty()
        && url.port(443) == 443 && url.userInfo().isEmpty() && url.toEncoded().size() <= 2048;
}

inline bool transportStream(QByteArrayView data) {
    return data.size() >= 3 * 188 && data[0] == 0x47 && data[188] == 0x47 && data[376] == 0x47;
}

// Only hand standalone media to the native player. In particular an HTML
// response or a playlist must never cause the decoder to open another URL.
inline QString extension(QByteArrayView b) {
    if (transportStream(b)) return "ts";
    if (b.size() < 12) return {};
    if (b.sliced(4, 4) == "ftyp") return b.sliced(8, 3) == "M4A" ? "m4a" : "mp4";
    if (b.startsWith("\x1a\x45\xdf\xa3")) return "webm";
    if (b.startsWith("OggS")) return "ogg";
    if (b.startsWith("fLaC")) return "flac";
    if (b.startsWith("RIFF") && b.sliced(8, 4) == "WAVE") return "wav";
    if (b.startsWith("FORM") && (b.sliced(8, 4) == "AIFF" || b.sliced(8, 4) == "AIFC")) return "aiff";
    if (b.startsWith("#!AMR\n") || b.startsWith("#!AMR-WB\n")) return "amr";
    if (b.startsWith("ID3") || (uchar(b[0]) == 255 && (uchar(b[1]) & 224) == 224))
        return (uchar(b[1]) & 246) == 240 ? "aac" : "mp3";
    return {};
}
}
