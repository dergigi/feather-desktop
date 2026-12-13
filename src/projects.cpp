// Adapted from Feather's ArticlesProjects.kt (MIT, Gigi).
#include "projects.h"
#include <QJsonArray>
#include <QUrl>

namespace {
QString projectUrl(const Nostr::Event &event) {
    // Each web tag may advertise several mirrors. Ignore clone URLs and
    // unrelated tags, and never open a non-web scheme supplied by a project.
    for (const auto &entry : event.raw["tags"].toArray()) {
        const auto tag = entry.toArray();
        if (tag.at(0) != "web") continue;
        for (qsizetype i = 1; i < tag.size(); ++i) {
            const auto source = tag.at(i).toString();
            if (source.size() > 8192) continue;
            const QUrl url(source, QUrl::StrictMode);
            if (url.isValid() && (url.scheme() == "https" || url.scheme() == "http")
                && !url.host().isEmpty() && url.userInfo().isEmpty() && url.port() != 0)
                return url.toString(QUrl::FullyEncoded);
        }
    }
    const auto pointer = Nostr::encodeAddress(event.address);
    return pointer.isEmpty() ? QString() : "https://njump.to/" + pointer;
}
}

QVariantMap Projects::presentation(const Nostr::Event &event) {
    if (event.kind != 30617) return {};
    auto title = event.tags.value("name").trimmed();
    if (title.isEmpty()) title = event.tags.value("d");
    return {{"title", title}, {"description", event.tags.value("description").trimmed()},
            {"url", projectUrl(event)}};
}
