// Adapted from Feather's SoftwareApps and EmojiCollection (MIT, Gigi).
#include "catalog.h"
#include "blossom.h"
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <QtEndian>

namespace {
QString https(const QString &source) {
    if (source.isEmpty() || source.size() > 2048) return {};
    const QUrl url(source, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty()
        || !url.userInfo().isEmpty() || url.port(443) != 443)
        return {};
    return url.toString(QUrl::FullyEncoded);
}

QString appImage(const QString &source) {
    if (source.startsWith("blossom:")) return Blossom::Source(source).valid() ? source : QString();
    return https(source);
}

QString zapstore(const Nostr::Event &event) {
    const auto identifier = event.tags.value("d").toUtf8();
    if (identifier.size() > 255 || !Nostr::isId(event.author)) return {};
    QByteArray data;
    auto field = [&](char type, const QByteArray &bytes) {
        data.append(type).append(char(bytes.size())).append(bytes);
    };
    field(0, identifier);
    field(1, "wss://relay.zapstore.dev");
    field(2, QByteArray::fromHex(event.author.toLatin1()));
    const auto kind = qToBigEndian(quint32(event.kind));
    field(3, QByteArray(reinterpret_cast<const char *>(&kind), sizeof(kind)));
    return "https://zapstore.dev/apps/" + Nostr::encodeBech32("naddr", data);
}

QString emojiImage(const QJsonArray &tag) {
    static const QRegularExpression code(R"(\A[a-zA-Z0-9_-]{1,62}\z)");
    if (tag.at(0) != "emoji" || !code.match(tag.at(1).toString()).hasMatch()) return {};
    return https(tag.at(2).toString());
}
}

bool Catalog::matches(const Nostr::Event &event) {
    if (event.kind != 32267 && event.kind != 30030) return false;
    if (event.tags.value("d").trimmed().isEmpty()) return false;
    if (event.kind == 32267) return true;
    for (const auto &value : event.raw["tags"].toArray())
        if (!emojiImage(value.toArray()).isEmpty()) return true;
    return false;
}

QVariantMap Catalog::presentation(const Nostr::Event &event) {
    if (!matches(event)) return {};
    const bool app = event.kind == 32267;
    const auto identifier = event.tags.value("d");
    auto title = event.tags.value(app ? "name" : "title").trimmed();
    if (title.isEmpty()) title = identifier;
    QVariantMap data{{"app", app}, {"identifier", identifier}, {"title", title.left(app ? 100 : 300)},
                     {"id", event.id}, {"author", event.author}};
    if (!app) {
        // Only public NIP-30 tags. A shortcode can refer to multiple images.
        QSet<QPair<QString, QString>> seen;
        QVariantList emojis;
        for (const auto &value : event.raw["tags"].toArray()) {
            const auto tag = value.toArray();
            const auto image = emojiImage(tag);
            if (image.isEmpty()) continue;
            const auto code = ":" + tag.at(1).toString() + ":";
            if (seen.contains({code, image})) continue;
            seen.insert({code, image});
            emojis.append(QVariantMap{{"code", code}, {"image", image}});
            if (emojis.size() == 256) break;
        }
        data["emojis"] = emojis;
        return data;
    }

    QStringList screenshots;
    QMap<QString, QString> links;
    for (const auto &value : event.raw["tags"].toArray()) {
        const auto tag = value.toArray();
        const auto key = tag.at(0).toString();
        if (key == "image" && screenshots.size() < 20) {
            const auto image = appImage(tag.at(1).toString());
            if (!image.isEmpty() && !screenshots.contains(image)) screenshots.append(image);
        } else if (key == "icon" || key == "website" || key == "repository" || key == "license") {
            if (!links.contains(key)) links.insert(key, tag.at(1).toString());
        }
    }
    data["screenshots"] = screenshots;
    data["summary"] = event.tags.value("summary").trimmed().left(500);
    data["icon"] = appImage(links.value("icon"));
    data["zapstore"] = zapstore(event);
    auto website = https(links.value("website"));
    if (website.isEmpty()) website = https(event.tags.value("url"));
    data["website"] = website;
    data["repository"] = https(links.value("repository"));
    data["license"] = links.value("license").trimmed().left(80);
    return data;
}
