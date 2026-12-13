// Adapted from Feather's ProfileContent.kt (MIT, Gigi).
#include "highlightsource.h"
#include "nostr.h"
#include <QJsonArray>
#include <QUrl>

namespace {
QString publicKey(QString value) {
    value = value.trimmed();
    if (value.startsWith("nostr:")) value.remove(0, 6);
    if (value.size() == 64 && Nostr::isId(value.toLower())) return value.toLower();
    if (!value.startsWith("npub1") && !value.startsWith("nprofile1")) return {};
    const auto ref = Nostr::decode(value);
    return ref.profile ? ref.key : QString{};
}
}

QVariantMap HighlightSource::presentation(const Nostr::Event &event) {
    if (event.kind != 9802) return {};
    // Roles are positional. A mention or editor tag doesn't identify the
    // original author, even when it precedes the source in the signed tags.
    QString named, person, page, note, address;
    for (const auto &value : event.raw["tags"].toArray()) {
        const auto tag = value.toArray();
        if (tag.size() < 2) continue;
        const auto key = tag.at(0), target = tag.at(1);
        if (key == "p") {
            const auto role = tag.at(3);
            if (named.isNull() && role == "author") named = target.toString();
            if (person.isNull() && role != "mention" && role != "editor") person = target.toString();
        } else if (key == "r" && page.isNull() && tag.at(2) != "mention") page = target.toString();
        else if (key == "e" && note.isNull()) note = target.toString();
        else if (key == "a" && address.isNull()) address = target.toString();
    }

    QVariantMap result;
    const auto publisher = publicKey(address.section(':', 1, 1));
    const auto author = !named.isNull() ? publicKey(named) : !person.isNull() ? publicKey(person) : publisher;
    if (!author.isEmpty()) result["author"] = author;

    if (!page.isEmpty() && page.size() <= 4096) {
        const QUrl url(page, QUrl::StrictMode);
        if (url.isValid() && (url.scheme() == "https" || url.scheme() == "http")
            && !url.host().isEmpty() && url.userInfo().isEmpty() && url.port() != 0) {
            const auto host = url.host();
            result["host"] = host.startsWith("www.") ? host.mid(4) : host;
            result["url"] = url.toString(QUrl::FullyEncoded);
            return result;
        }
    }

    const auto id = publicKey(note);
    if (!id.isEmpty()) {
        result["key"] = id;
    } else if (!publisher.isEmpty() && address.count(':') >= 2) {
        const auto kind = address.section(':', 0, 0).toInt();
        const auto canonical = QString::number(kind) + ":" + publisher + ":" + address.section(':', 2);
        // Keep colons inside the identifier. Unsupported kinds can still
        // open through Feather's external naddr fallback.
        if (!Nostr::encodeAddress(canonical, true).isEmpty()) result["key"] = canonical;
    }
    return result;
}
