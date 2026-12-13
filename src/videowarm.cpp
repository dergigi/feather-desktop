#include "videowarm.h"
#include "blossom.h"
#include "content.h"
#include "mediastorage.h"
#include "streamformat.h"

#include <QCryptographicHash>
#include <QFileInfo>
#include <QHostInfo>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>
#include <algorithm>
#include <utility>

namespace {
constexpr qint64 limit = 4 * 1024 * 1024;
constexpr qint64 maxFile = 256 * 1024 * 1024;

// A playlist prefix cannot prime a decoder and a live manifest can go
// stale before the clip enters the viewport. Check redirects here too.
bool progressiveUrl(const QUrl &url) {
    return StreamFormat::mediaUrl(url) && !url.path().endsWith(".m3u8", Qt::CaseInsensitive);
}

QString identity(const QString &source) {
    return source.startsWith("blossom:") ? source : QString::fromLatin1(QUrl(source, QUrl::StrictMode).toEncoded());
}

// Partial files have separate identities in the same LRU. A partial can
// never be opened by the decoder or exported as if it were complete.
QString partial(const QString &source) {
    return "video-prefix-v1:" + identity(source);
}

bool strong(const QByteArray &tag) {
    return tag.size() >= 2 && tag.size() <= 512 && tag.front() == '"' && tag.back() == '"'
        && std::all_of(tag.cbegin() + 1, tag.cend() - 1, [](unsigned char ch) {
            return ch >= 0x21 && ch != '"' && ch != 0x7f;
        });
}

bool usable(const VideoWarm::Prefix &p, const Blossom::Source &blob) {
    return p.data.size() >= 12 && p.data.size() <= limit && p.total > p.data.size() && p.total <= maxFile
        && progressiveUrl(p.url) && !StreamFormat::extension(p.data).isEmpty()
        && (!blob.size || p.total == blob.size) && (p.etag.isEmpty() ? blob.valid() : strong(p.etag));
}
}

struct VideoWarm::Job final : QObject {
    using QObject::QObject;
    QString source, path;
    Blossom::Source blob;
    Prefix prefix;
    QNetworkReply *reply = nullptr;
    int lookupId = -1, redirects = 0;
    qint64 remaining = limit;
    qint64 start = 0, end = 0;
    bool accepted = false, done = false;
    QTimer connecting;

    void cancel() {
        connecting.stop();
        if (lookupId >= 0) QHostInfo::abortHostLookup(lookupId);
        lookupId = -1;
        if (reply) {
            reply->disconnect(this);
            reply->abort();
            reply->deleteLater();
            reply = nullptr;
        }
    }

    bool headers() {
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto mime = reply->header(QNetworkRequest::ContentTypeHeader).toString().section(';', 0, 0).trimmed().toLower();
        if (Content::hlsMime(mime)) return false;
        const auto encoding = reply->rawHeader("Content-Encoding").trimmed().toLower();
        if (!encoding.isEmpty() && encoding != "identity") return false;
        bool known = false;
        const auto length = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong(&known);
        if (known && (length <= 0 || length > maxFile)) return false;
        const auto tag = reply->rawHeader("ETag");
        qint64 total = 0;
        if (status == 206) {
            static const QRegularExpression range(R"(^bytes ([0-9]+)-([0-9]+)/([0-9]+)$)");
            const auto match = range.match(QString::fromLatin1(reply->rawHeader("Content-Range")));
            bool valid = false;
            const auto first = match.captured(1).toLongLong(&valid);
            if (!valid || first != start) return false;
            const auto last = match.captured(2).toLongLong(&valid);
            if (!valid || last < first || last >= limit) return false;
            total = match.captured(3).toLongLong(&valid);
            if (!valid || total <= last || total > maxFile) return false;
            end = last + 1;
            if (known && length != end - start) return false;
            if (start && (total != prefix.total || (!blob.valid() && tag != prefix.etag))) return false;
        } else if (status == 200) {
            // If-Range may have selected a newer object. Never append a
            // complete response to the old representation.
            start = 0;
            total = known ? length : blob.size;
            end = total;
        } else return false;
        if (blob.size && total != blob.size) return false;
        if (!start) prefix.data.clear();
        prefix.total = total;
        prefix.url = reply->url();
        prefix.etag = strong(tag) ? tag : QByteArray();
        return true;
    }
};

VideoWarm::VideoWarm(QObject *owner, MediaDisk *disk, Blossom::Directory *directory)
    : QObject(owner), disk(disk), directory(directory), epoch(disk->generation()) {
    clock.start();
    connect(disk, &MediaDisk::measured, this, [this] {
        if (epoch == this->disk->generation()) return;
        epoch = this->disk->generation();
        wanted.clear();
        deadlines.clear();
        recent.clear();
        for (auto *job : jobs.values()) stop(job, End::Discard);
    });
}

VideoWarm::Prefix VideoWarm::prefix(const QString &owner, const QString &source) {
    QFile file(disk->path(owner, partial(source)));
    if (QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly) || file.size() > limit + 8192) return {};
    const auto header = QJsonDocument::fromJson(file.readLine(8192)).object();
    Prefix result;
    result.url = QUrl::fromEncoded(header["url"].toString().toLatin1(), QUrl::StrictMode);
    result.etag = QByteArray::fromBase64(header["etag"].toString().toLatin1());
    result.total = header["total"].toInteger();
    result.data = file.read(limit + 1);
    if (!usable(result, Blossom::Source(source))
        || QCryptographicHash::hash(result.data, QCryptographicHash::Sha256).toHex() != header["digest"].toString().toLatin1())
        return {};
    disk->touch(file);
    return result;
}

void VideoWarm::update(QString owner, QStringList sources) {
    wanted.clear();
    if (Nostr::isId(owner) && !qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) {
        QSet<QString> keys;
        for (const auto &source : sources) {
            if (source.isEmpty() || source.size() > 8192 || keys.contains(identity(source))) continue;
            const Blossom::Source blob(source);
            if (blob.size > maxFile || blob.extension == "m3u8"
                || (!blob.valid() && !progressiveUrl(QUrl(source, QUrl::StrictMode)))) continue;
            keys.insert(identity(source));
            wanted.append(source);
            if (wanted.size() == 3) break;
        }
    }
    for (auto *job : jobs.values())
        if (owner != account || !wanted.contains(job->source)) stop(job, End::Cancel);
    if (owner != account) {
        recent.clear();
        deadlines.clear();
        account = owner;
    }
    pump();
}

void VideoWarm::takeOver(const QString &owner, const QString &source) {
    if (owner != account) return;
    const auto key = identity(source);
    wanted.removeIf([&](const QString &item) { return identity(item) == key; });
    if (auto *job = jobs.value(key)) stop(job, End::Cancel);
    pump();
}

void VideoWarm::pump() {
    for (const auto &source : std::as_const(wanted)) {
        if (jobs.size() >= 2) break;
        const auto key = identity(source);
        if (jobs.contains(key) || deadlines.value(key) > clock.elapsed()) continue;
        const auto path = disk->path(account, key);
        if (!disk->prepare(path) || QFileInfo::exists(path)) continue;
        auto *job = new Job(this);
        jobs.insert(key, job);
        job->source = source;
        job->path = path;
        job->blob = Blossom::Source(source);
        job->prefix = prefix(account, source);
        if (job->prefix.data.size() == limit) {
            stop(job, End::Ready);
            continue;
        }
        job->connecting.setSingleShot(true);
        connect(&job->connecting, &QTimer::timeout, job, [this, job] { next(job); });
        QTimer::singleShot(30000, job, [this, job] { stop(job, End::Interrupted); });
        if (job->blob.valid()) next(job);
        else lookup(job, QUrl(source, QUrl::StrictMode));
    }
}

void VideoWarm::next(Job *job) {
    if (job->done) return;
    job->cancel();
    if (!job->blob.valid() || !job->remaining) return stop(job, End::Interrupted);
    job->redirects = 0;
    job->blob.next(directory, job, account, [this, job](const QUrl &url) {
        if (job->done) return;
        if (url.isEmpty()) return stop(job, End::Interrupted);
        lookup(job, url);
    });
}

void VideoWarm::lookup(Job *job, const QUrl &url) {
    if (!progressiveUrl(url)) return next(job);
    job->connecting.start(4000);
    job->lookupId = QHostInfo::lookupHost(url.host(), job, [this, job, url](const QHostInfo &host) {
        if (job->done || host.lookupId() != job->lookupId) return;
        job->lookupId = -1;
        const auto addresses = host.addresses();
        if (addresses.isEmpty() || !std::all_of(addresses.begin(), addresses.end(), [](const auto &ip) {
            return ip.isGlobal() && !ip.isPrivateUse() && !ip.isLoopback();
        })) return next(job);
        fetch(job, url);
    });
}

void VideoWarm::fetch(Job *job, const QUrl &url) {
    if (!network) network = new QNetworkAccessManager(this);
    QNetworkRequest query(url);
    query.setTransferTimeout(8000);
    query.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    query.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    query.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    query.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    query.setRawHeader("Accept-Encoding", "identity");
    job->accepted = false;
    job->start = job->prefix.url == url ? job->prefix.data.size() : 0;
    const auto last = qMin(limit, job->start + job->remaining) - 1;
    query.setRawHeader("Range", "bytes=" + QByteArray::number(job->start) + "-" + QByteArray::number(last));
    if (job->start && !job->prefix.etag.isEmpty()) query.setRawHeader("If-Range", job->prefix.etag);
    auto *reply = job->reply = network->get(query);
    reply->setReadBufferSize(64 * 1024);
    connect(reply, &QNetworkReply::readyRead, job, [this, job] { read(job); });
    connect(reply, &QNetworkReply::finished, job, [this, job, reply] {
        if (job->done || job->reply != reply) return;
        if (reply->bytesAvailable()) read(job);
        if (job->done || job->reply != reply) return;
        job->connecting.stop();
        job->reply = nullptr;
        reply->deleteLater();
        const auto redirect = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
        if (!redirect.isEmpty() && !job->accepted && ++job->redirects <= 3)
            return lookup(job, reply->url().resolved(redirect));
        if (reply->error() != QNetworkReply::NoError || !job->accepted) return next(job);
        const auto bytes = job->prefix.data.size();
        if (!bytes || (job->end && bytes != job->end)) return next(job);
        const bool full = !job->prefix.total || bytes == job->prefix.total;
        if (full && job->blob.valid() && !job->blob.matches(job->prefix.data)) {
            job->prefix = {};
            return next(job);
        }
        stop(job, store(job, full) ? End::Ready : End::Failed);
    });
}

void VideoWarm::read(Job *job) {
    auto *reply = job->reply;
    if (!reply || job->done) return;
    job->connecting.stop();
    if (!job->accepted) {
        // Never drain an unbounded redirect body against the warm-up budget.
        const auto redirect = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
        if (!redirect.isEmpty()) {
            const auto target = reply->url().resolved(redirect);
            job->cancel();
            if (++job->redirects > 3) return next(job);
            return lookup(job, target);
        }
        if (!job->headers()) return next(job);
        job->accepted = true;
    }
    auto &data = job->prefix.data;
    const auto count = qMin<qint64>(job->remaining, limit - data.size());
    const auto chunk = reply->read(count);
    data.append(chunk);
    job->remaining -= chunk.size();
    if (data.size() >= 12 && StreamFormat::extension(data).isEmpty()) {
        job->prefix = {};
        return next(job);
    }
    if (job->end && data.size() > job->end) {
        job->prefix = {};
        return next(job);
    }
    if ((!job->remaining || data.size() == limit) && (reply->bytesAvailable() || job->end > data.size()))
        stop(job, End::Interrupted);
}

bool VideoWarm::store(Job *job, bool complete) {
    const auto &p = job->prefix;
    if (epoch != disk->generation() || StreamFormat::extension(p.data).isEmpty() || QFileInfo::exists(job->path)) return false;
    if (!complete && !usable(p, job->blob)) return false;
    const auto path = complete ? job->path : disk->path(account, partial(job->source));
    if (!disk->prepare(path)) return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)) return false;
    if (!complete) {
        const QJsonObject metadata{{"url", QString::fromLatin1(p.url.toEncoded())},
            {"etag", QString::fromLatin1(p.etag.toBase64())}, {"total", p.total},
            {"digest", QString::fromLatin1(QCryptographicHash::hash(p.data, QCryptographicHash::Sha256).toHex())}};
        const auto header = QJsonDocument(metadata).toJson(QJsonDocument::Compact) + '\n';
        if (file.write(header) != header.size()) return false;
    }
    if (file.write(p.data) != p.data.size()) return false;
    const auto bytes = file.size();
    if (!file.commit()) return false;
    disk->stored(path, bytes);
    return true;
}

void VideoWarm::stop(Job *job, End result) {
    if (job->done) return;
    job->done = true;
    job->cancel();
    const auto key = identity(job->source);
    jobs.remove(key);
    if (result == End::Cancel || result == End::Interrupted) {
        const bool kept = store(job, false);
        if (kept && result == End::Interrupted && job->prefix.data.size() == limit) result = End::Ready;
    }
    if (result != End::Discard && result != End::Cancel) {
        deadlines.insert(key, clock.elapsed() + (result == End::Ready ? 300000 : 30000));
        recent.removeOne(key);
        recent.append(key);
        if (recent.size() > 128) deadlines.remove(recent.takeFirst());
        QTimer::singleShot(0, this, [this] { pump(); });
    }
    job->deleteLater();
}
