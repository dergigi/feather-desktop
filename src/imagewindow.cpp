#include "imagewindow.h"

#include <QRegularExpression>
#include <QUrlQuery>
#include <QUrl>

namespace {
QString youtubePoster(const QString &link) {
    const QUrl url(link);
    if (url.scheme() != "https" || !url.userInfo().isEmpty() || url.port(443) != 443) return {};
    const auto host = url.host();
    const auto path = url.path().section('/', 1, 1);
    QString id;
    if (host == "youtu.be") id = path;
    else if (host == "youtube.com" || host == "www.youtube.com" || host == "m.youtube.com"
             || host == "music.youtube.com" || host == "www.youtube-nocookie.com") {
        if (path == "watch") id = QUrlQuery(url).queryItemValue("v");
        else if (path == "live" || path == "shorts" || path == "embed") id = url.path().section('/', 2, 2);
    }
    static const QRegularExpression valid("^[A-Za-z0-9_-]{11}\\z");
    return valid.match(id).hasMatch() ? "https://i.ytimg.com/vi/" + id + "/hqdefault.jpg" : QString{};
}
}

ImageWindow::ImageWindow(const QVariantList &rows, int first, int last, bool previews) {
    QSet<QString> seen, posts;
    auto collect = [&](const QVariantMap &note, bool showing) {
        auto add = [&](QString url, bool avatar = false, bool small = false) {
            if (url.isEmpty()) return;
            ImageCandidate image{url, avatar, small};
            const auto key = image.key();
            if (showing) visible.insert(key);
            else if (!seen.contains(key) && upcoming.size() < 40) upcoming.append(image);
            seen.insert(key);
        };
        switch (note.value("kind").toInt()) {
        case 3: case 30000: case 30617: return;
        case 30023: return add(note.value("photo").toString());
        case 32267: return add(note.value("catalog").toMap().value("icon").toString(), false, true);
        }
        add(note.value("avatar").toString(), true);
        add(note.value("reactionImage").toString(), false, true);
        for (const auto &url : note.value("photos").toStringList()) add(url);
        add(note.value("poster").toString());
        for (const auto &block : note.value("blocks").toList())
            add(block.toMap().value("poster").toString());
        for (const auto &option : note.value("poll").toMap().value("options").toList())
            add(option.toMap().value("image").toString());
        if (previews) {
            for (const auto &part : note.value("parts").toList()) {
                const auto ref = part.toMap().value("reference").toMap();
                if (!ref.isEmpty()) add(youtubePoster(ref.value("url").toString()));
            }
        }
    };
    // A grid row can contain three posts, or continue an album from the previous row.
    auto scan = [&](int start, int end, int step, int remaining, bool showing) {
        for (int i = start; i != end && remaining > 0; i += step) {
            const auto row = rows.at(i).toMap();
            if (row.contains("gap") || row.contains("notification") || row.contains("mutedText")) continue;
            const auto grid = row.value("grid").toList();
            if (grid.isEmpty()) {
                collect(row, showing);
                --remaining;
                continue;
            }
            for (int j = 0; j < grid.size() && remaining > 0; ++j) {
                const auto note = grid.at(step > 0 ? j : grid.size() - 1 - j).toMap().value("note").toMap();
                const auto id = note.value("id").toString();
                if (posts.contains(id)) continue;
                posts.insert(id);
                collect(note, showing);
                --remaining;
            }
        }
    };
    scan(first, last + 1, 1, rows.size() * 3, true);
    scan(last + 1, rows.size(), 1, 6, false);
    scan(first - 1, -1, -1, 2, false);
}
