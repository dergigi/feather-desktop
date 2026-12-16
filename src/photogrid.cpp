#include "photogrid.h"

QVariantList PhotoGrid::rows(const QVariantList &notes, int columns) {
    // One note can span rows. Keep its signed identity with every attachment,
    // even when different people post the same URL.
    QVariantList result, tiles;
    int count = 0;
    auto append = [&] {
        result.append(QVariantMap{{"id", tiles.first().toMap().value("key")}, {"grid", tiles},
                                  {"historyTime", tiles.last().toMap().value("note").toMap().value("time")}});
        tiles.clear();
    };
    for (int i = 0; i < notes.size(); ++i) {
        const auto note = notes.at(i).toMap();
        const auto urls = note.value("photos").toStringList();
        const auto id = note.value("id").toString();
        for (int j = 0; j < urls.size(); ++j) {
            tiles.append(QVariantMap{{"key", id + "/" + QString::number(j)}, {"post", i},
                                     {"url", urls.at(j)}, {"note", note}});
            if (tiles.size() == columns) append();
            if (++count == 600) {
                if (!tiles.isEmpty()) append();
                return result;
            }
        }
    }
    if (!tiles.isEmpty()) append();
    return result;
}
