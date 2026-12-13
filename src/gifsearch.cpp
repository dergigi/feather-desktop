#include "gifsearch.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <utility>

namespace {
constexpr int maxResponse = 2 * 1024 * 1024;

QString normalized(QString raw) {
    if (raw.size() > 500) return {};
    raw = raw.normalized(QString::NormalizationForm_KC).toLower();
    // Reject secrets before punctuation removal or truncation can disguise them.
    static const QRegularExpression secret(
        R"(gnb_|(?:nsec|ncryptsec|nbunksec)1|(?:nostr\+?walletconnect|bunker|nostrconnect):|[0-9a-f]{64}|\b(?:xprv|tprv|lnbc|lnurl1)|private key)");
    if (secret.match(raw).hasMatch()) return {};
    static const QRegularExpression unwanted(R"([^\p{L}\p{N}\p{M}\p{So}\x{200D}\x{FE0F}'\s])");
    auto points = raw.replace(unwanted, " ").simplified().toStdU32String();
    if (points.size() > 100) points.resize(100);
    if ((points.size() == 1 && QChar::script(points.front()) == QChar::Script_Latin)
        || std::none_of(points.begin(), points.end(), [](char32_t c) {
            return QChar::isLetterOrNumber(c) || QChar::category(c) == QChar::Symbol_Other;
        })) return "gm";
    return QString::fromStdU32String(points);
}

QString media(const QJsonValue &value) {
    const auto raw = value.toString();
    if (raw.size() > 2048 || !raw.startsWith("https://gifs.nostr.build/") || raw.contains('\\')) return {};
    const QUrl url(raw, QUrl::StrictMode);
    if (!url.isValid() || url.host() != "gifs.nostr.build") return {};
    const auto encoded = url.toString(QUrl::FullyEncoded);
    return encoded.size() <= 2048 ? encoded : QString();
}

QVariantList parse(const QJsonArray &items) {
    QSet<QString> seen;
    QVariantList rows;
    static const QRegularExpression controls(R"(\p{Cc})");
    for (int i = 0; i < items.size() && i < 200; ++i) {
        const auto item = items.at(i).toObject();
        const auto url = media(item["url"]);
        const auto width = item["width"].toInt(), height = item["height"].toInt();
        const auto format = item["format"].toString();
        if (url.isEmpty() || seen.contains(url) || (format != "gif" && format != "webp")
            || width < 1 || width > 32768 || height < 1 || height > 32768) continue;
        seen.insert(url);
        const auto previews = item["previews"].toObject();
        const auto preview = previews["w240"].isObject() ? previews["w240"].toObject() : previews["small"].toObject();
        const auto thumbnail = [&](const QString &type) {
            const auto source = media(preview.contains(type) ? preview[type] : item[type]);
            return source == url ? QString() : source;
        };
        auto title = item["title"].toString().remove(controls).left(300);
        if (!title.isEmpty() && title.back().isHighSurrogate()) title.chop(1);
        QVariantMap row{{"url", url}, {"width", width}, {"height", height}, {"format", format},
                        {"title", title}, {"mp4", media(item["mp4"])},
                        {"animated", thumbnail("animated")}, {"still", thumbnail("still")}};
        const auto bytes = item["bytes"].toInteger(-1);
        if (bytes >= 0 && bytes <= 9007199254740991LL) row.insert("bytes", bytes);
        rows.append(row);
    }
    return rows;
}
}

GifSearch::GifSearch(QByteArray apiKey, QObject *parent) : QObject(parent), token(apiKey.trimmed()) {
    static const QRegularExpression keyPattern(R"(\Agnb_[A-Za-z0-9_-]+\z)");
    if (token.size() > 4096 || !keyPattern.match(QString::fromLatin1(token)).hasMatch()) token.clear();
    retry.setSingleShot(true);
    retry.setTimerType(Qt::PreciseTimer);
    connect(&retry, &QTimer::timeout, this, &GifSearch::changed);
}

QVariantList GifSearch::restored(const QVariantList &gifs) const {
    return parse(QJsonArray::fromVariantList(gifs.mid(0, 32)));
}

void GifSearch::reset() {
    if (reply) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
        reply = nullptr;
    }
    retry.stop();
    canRetry = false;
    current.clear();
    rows.clear();
    failure.clear();
}

void GifSearch::clear() {
    reset();
    emit changed();
}

void GifSearch::forget() {
    cache.clear();
    clear();
}

void GifSearch::search(QString query, bool refresh) {
    query = normalized(query);
    if (reply && query == current) return;
    reset();
    current = query;
    cache.removeIf([](const Entry &entry) { return entry.expires.hasExpired(); });
    if (!registered()) failure = tr("GIF search is not registered.");
    else if (query.isEmpty()) failure = tr("Try another search.");
    else {
        for (const auto &entry : std::as_const(cache)) {
            if (!refresh && entry.query == query) {
                rows = entry.items;
                emit changed();
                return;
            }
        }
        if (!blockedUntil.hasExpired()) {
            failure = tr("Too many searches. Please wait before trying again.");
            canRetry = true;
            retry.start(qMax<qint64>(1, blockedUntil.remainingTime()));
        }
    }
    if (!failure.isEmpty()) {
        emit changed();
        return;
    }

    // Only the JSON endpoint gets authorization. Thumbnails use the public media cache.
    if (!network) network = new QNetworkAccessManager(this);
    QNetworkRequest request(QUrl::fromEncoded("https://gifs.nostr.build/api/v1/search?q="
                                              + QUrl::toPercentEncoding(query) + "&limit=200"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    request.setRawHeader("Authorization", "Bearer " + token);
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("Accept-Encoding", "identity");
    reply = network->get(request);
    reply->setReadBufferSize(maxResponse + 1);
    QTimer::singleShot(15000, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::readyRead, this, [this] {
        if (reply->bytesAvailable() > maxResponse) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, &GifSearch::finish);
    emit changed();
}

void GifSearch::finish() {
    auto *response = reply;
    reply = nullptr;
    response->disconnect(this);
    response->deleteLater();
    const auto status = response->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 401 || status == 403) {
        token.clear();
        failure = tr("GIF search is not registered.");
    } else if (status == 400) {
        failure = tr("Try another search.");
    } else if (status == 429) {
        bool ok;
        const auto seconds = response->rawHeader("Retry-After").toLongLong(&ok);
        const int delay = ok ? std::clamp<qint64>(seconds, 1, 3600) * 1000 : 60000;
        blockedUntil = QDeadlineTimer(delay);
        failure = tr("Too many searches. Please wait before trying again.");
        canRetry = true;
        retry.start(delay);
    } else {
        QJsonValue items;
        if (status == 200 && response->error() == QNetworkReply::NoError && response->bytesAvailable() <= maxResponse)
            items = QJsonDocument::fromJson(response->readAll()).object().value("items");
        if (items.isArray()) {
            rows = parse(items.toArray());
            cache.removeIf([this](const Entry &entry) { return entry.query == current; });
            if (cache.size() >= 24) cache.removeFirst();
            cache.append({current, rows, QDeadlineTimer(60000)});
        } else {
            failure = tr("Search is unavailable right now.");
            canRetry = true;
            retry.start(5000);
        }
    }
    emit changed();
}
