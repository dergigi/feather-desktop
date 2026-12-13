#include "detectedmedia.h"
#include "content.h"
#include "zapactivity.h"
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
        using Media = Nostr::Event::Attachment;
        Nostr::Event event;
        for (int i = 0; i < original.attachments.size(); ++i) {
            const auto &item = original.attachments.at(i);
            if (item.kind != Media::Unknown) continue;
            const auto *entry = entries.object(item.lookup);
            if (!entry || (!original.zap.isEmpty() && !entry->mime.startsWith("image/"))) continue;
            if (event.id.isEmpty()) event = original;
            auto &resolved = event.attachments[i];
            resolved.url = entry->source;
            resolved.kind = entry->mime.startsWith("image/") ? Media::Photo
                          : entry->mime.startsWith("audio/") ? Media::Audio : Media::Video;
            resolved.hls = Content::hlsMime(entry->mime);
            event.resolvedLinks.insert(item.url, entry->source);
        }
        if (!event.resolvedLinks.isEmpty()) {
            if (event.zap.isEmpty()) Content::indexMedia(event);
            else ZapActivity::refreshImages(event);
            changed.append(std::move(event));
        }
    }
    for (const auto &event : std::as_const(changed)) view.insert(event.id, event);
}
