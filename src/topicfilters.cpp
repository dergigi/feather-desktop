#include "topicfilters.h"
#include "content.h"
#include <QJsonObject>

void TopicFilters::add(RelayFilters::Filters &filters, const QString &mode, const QString &tag,
                       const QString &author, qint64 until, bool discover) {
    // All constraints belong on the same filter. Separate filters are an OR.
    const auto request = [&](QJsonArray kinds, int limit) {
        QJsonObject filter{{"kinds", kinds}, {"#t", QJsonArray{tag}}, {"limit", limit}};
        if (!author.isEmpty()) filter["authors"] = QJsonArray{author};
        return filter;
    };
    auto feed = request(Content::kinds(mode), mode == "hashtags" ? 200 : 80);
    filters.insert("feed", {feed});
    if (until) {
        feed["until"] = until;
        filters.insert("older", {feed});
    }
    if (!discover) return;
    // A busy text relay shouldn't crowd every other kind out of discovery.
    QJsonArray group;
    int index = 0;
    for (const int kind : {1, 6, 16, 1111, 20, 21, 22, 34235, 34236, 7, 17, 1222, 1244, 1068,
                            9802, 30023, 1621, 30617, 31871, 10003, 30003, 3, 30000, 32267, 30030, 9735, 9321}) {
        group.append(request({kind}, 4));
        if (group.size() == 5) {
            filters.insert("discover-" + QString::number(index++), group);
            group = {};
        }
    }
    if (!group.isEmpty()) filters.insert("discover-" + QString::number(index), group);
}
