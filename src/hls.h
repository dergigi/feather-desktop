#pragma once

#include <QList>
#include <QUrl>

namespace Hls {
struct Encryption {
    QUrl key;
    QByteArray iv; // Empty means the segment's sequence number.
};

struct Part {
    QUrl url;
    qint64 offset = 0, length = 0; // Zero length requests the entire resource.
    bool init = false;
    qint64 sequence = 0; // A map shares its first media segment's number.
    qint64 durationMs = 0;
    Encryption encryption;
};

struct Playlist {
    QUrl variant, audio;
    QList<Part> parts;
    bool ended = false;
    int targetSeconds = 6;
    QString error;
};

// Resolve references against the final response URL, including after redirects.
Playlist parse(const QByteArray &bytes, const QUrl &base);
}
