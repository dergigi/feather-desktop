#include "detectedmedia.h"
#include "content.h"
#include <QUrl>

namespace {
QString key(const QString &raw) {
    if (raw.size() > 2048) return {};
    QUrl url(raw, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty()
        || !url.userInfo().isEmpty() || url.port(443) != 443) return {};
    url.setFragment({});
    return url.toString(QUrl::FullyEncoded);
}
}

bool DetectedMedia::remember(const QString &url, const QString &source, const QString &mime) {
    if (mime == "video/youtube" || (!mime.startsWith("image/") && !mime.startsWith("video/")
        && !mime.startsWith("audio/") && !Content::hlsMime(mime))) return false;
    const auto id = key(url), target = key(source);
    if (id.isEmpty() || target.isEmpty()) return false;
    const auto *old = entries.object(id);
    if (old && old->source == target && old->mime == mime) return false;
    entries.insert(id, new Entry{target, mime});
    return true;
}

bool DetectedMedia::clear() {
    if (entries.isEmpty()) return false;
    entries.clear();
    return true;
}

QString DetectedMedia::image(const QString &url) const {
    const auto *entry = entries.object(key(url));
    return entry && entry->mime.startsWith("image/") ? entry->source : QString();
}

void DetectedMedia::project(QHash<QString, Nostr::Event> &view) const {
    if (entries.isEmpty()) return;
    // Keep signed events and the persistent cache intact. Resolve only
    // untyped links in this snapshot before feed selection and quote layout.
    QList<Nostr::Event> changed;
    for (const auto &original : std::as_const(view)) {
        if (original.untyped.isEmpty()) continue;
        Nostr::Event event;
        for (const auto &url : original.untyped) {
            const auto *entry = entries.object(url.lookup);
            if (!entry) continue;
            if (event.id.isEmpty()) event = original;
            const auto &source = entry->source;
            if (entry->mime.startsWith("image/")) {
                if (!event.photos.contains(source)) {
                    if (event.photos.size() >= 32) continue;
                    // Preserve the published order even when previews finish
                    // in reverse or the album also contains ordinary JPEGs.
                    const int inserted = event.photos.size() - original.photos.size();
                    event.photos.insert(url.precedingPhotos + inserted, source);
                    event.photo = event.photos.first();
                }
            } else if (entry->mime.startsWith("audio/")) {
                if (!event.audio.isEmpty() && event.audio != source) continue;
                event.audio = source;
                if (event.video.isEmpty() && !url.poster.isEmpty()) event.poster = url.poster;
            } else {
                if (!event.video.isEmpty() && event.video != source) continue;
                event.video = source;
                event.videoRatio = url.videoRatio;
                if (!url.poster.isEmpty()) event.poster = url.poster;
                event.hls = Content::hlsMime(entry->mime);
            }
            event.resolvedLinks.insert(url.published, source);
        }
        if (!event.resolvedLinks.isEmpty()) changed.append(std::move(event));
    }
    for (const auto &event : std::as_const(changed)) view.insert(event.id, event);
}
