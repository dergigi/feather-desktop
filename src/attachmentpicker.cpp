// File picker adapted from Omacut (MIT, copyright David Heinemeier Hansson).
#include "attachmentpicker.h"
#include "apng.h"
#include "incomingmedia.h"
#include "nostr.h"
#include "linklayout.h"
#include "streamformat.h"
#include <QJsonDocument>
#include <QSaveFile>
#include <QRegularExpression>
#include <QStringTokenizer>
#include <QUrl>

#include <QBuffer>
#include <QImageReader>
#include <QImageWriter>
#include <QTemporaryFile>
#include <QCoreApplication>
#ifdef Q_OS_LINUX
#include <QDBusConnection>
#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif
#include <QDir>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QStandardPaths>
#ifdef Q_OS_UNIX
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {
#ifdef Q_OS_LINUX
struct PortalFilterRule {
    uint type;
    QString pattern;
};

using PortalFilterRules = QList<PortalFilterRule>;

struct PortalFileFilter {
    QString name;
    PortalFilterRules rules;
};

using PortalFileFilters = QList<PortalFileFilter>;

QDBusArgument &operator<<(QDBusArgument &argument, const PortalFilterRule &rule) {
    argument.beginStructure();
    argument << rule.type << rule.pattern;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PortalFilterRule &rule) {
    argument.beginStructure();
    argument >> rule.type >> rule.pattern;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const PortalFileFilter &filter) {
    argument.beginStructure();
    argument << filter.name << filter.rules;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PortalFileFilter &filter) {
    argument.beginStructure();
    argument >> filter.name >> filter.rules;
    argument.endStructure();
    return argument;
}

#endif

constexpr int draftLimit = 8000;
// A queued file can have a long percent-encoded local URL plus its receipt.
constexpr int maxDraftBytes = 4 * 1024 * 1024;

bool includesReference(const QString &text, const QString &key, bool profile) {
    // Match the same public pointers that the publisher turns into p and q tags.
    static const QRegularExpression pointers(
        R"(\b(?:nostr:(?:note|nevent)1[a-z0-9]{6,2048}|(?:nostr:)?(?:npub|nprofile)1[a-z0-9]{6,2048})\b)",
        QRegularExpression::CaseInsensitiveOption);
    auto matches = pointers.globalMatch(text);
    while (matches.hasNext()) {
        const auto ref = Nostr::decode(matches.next().captured());
        if (ref.profile == profile && ref.key == key) return true;
    }
    return false;
}

// Positions in a saved draft refer to serialized nostr: pointers, before
// Mentions::restore substitutes their display names in the editor.
void prefill(QVariantMap &draft, const QString &target, QString selection,
             const QVariantMap &person, const QString &reference) {
    const auto text = draft.value("text").toString();
    QString prefix, suffix;
    QVariantMap mention;
    if (Nostr::isId(target)) {
        selection = selection.trimmed();
        if (selection.isEmpty()) return;
        selection.replace("\r\n", "\n").replace('\r', '\n');
        selection.replace(QChar::ParagraphSeparator, '\n').replace(QChar::LineSeparator, '\n');
        for (auto line : QStringTokenizer{selection, u'\n'}) {
            prefix += line.isEmpty() ? ">" : "> ";
            prefix += line;
            prefix += '\n';
            if (prefix.size() > draftLimit) break;
        }
        prefix += '\n';
        if (text.startsWith(prefix)) return;
    } else if (target == "compose" || target == "picture") {
        const auto author = person.value("author").toString();
        if (Nostr::isId(author) && !includesReference(text, author, true)) {
            const auto pointer = "nostr:" + Nostr::encode(author, true);
            auto name = person.value("name").toString().trimmed().left(64);
            if (name.isEmpty() || name == author) name = author.left(8) + "…" + author.right(4);
            prefix = pointer + " ";
            mention = {{"position", 0}, {"name", name}, {"reference", pointer}};
        }
        if (!reference.isEmpty()) {
            const auto ref = Nostr::decode(reference);
            if (!Nostr::isId(ref.key) || ref.profile || !reference.startsWith("nostr:")) {
                draft["warning"] = AttachmentPicker::tr("Could not add that note link.");
                return;
            }
            if (!includesReference(text, ref.key, false)) suffix = "\n" + reference;
            else if (text.endsWith("\n" + reference)) draft["tailLength"] = reference.size() + 1;
        }
    }
    if (prefix.isEmpty() && suffix.isEmpty()) return;
    if (prefix.size() + text.size() + suffix.size() > draftLimit) {
        draft["warning"] = Nostr::isId(target)
            ? AttachmentPicker::tr("The quote and draft exceed 8,000 characters. Select less text or shorten the draft.")
            : AttachmentPicker::tr("Shorten the saved draft before adding this reference.");
        return;
    }
    auto spans = draft.value("mentions").toList();
    for (auto &value : spans) {
        auto span = value.toMap();
        const int position = span.value("position", -1).toInt();
        if (position < 0 || position >= text.size()) continue;
        span["position"] = position + prefix.size();
        value = span;
    }
    if (!mention.isEmpty()) spans.prepend(mention);
    draft["mentions"] = spans;
    draft["text"] = prefix + text + suffix;
    draft["prefilled"] = true;
    if (!suffix.isEmpty()) draft["tailLength"] = suffix.size();
}

QString draftPath(const QString &account, const QString &target) {
    if (!Nostr::isId(account) || (target != "compose" && target != "picture" && !Nostr::isId(target)))
        return {};
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
        + "/drafts/" + account + "/" + target + ".json";
}
// Each draft owns its clipboard copies. Never unlink a path read from JSON.
void pruneImages(const QString &path) {
    if (path.isEmpty()) return;
    QDir folder(path + ".media");
    if (!folder.exists() || QFileInfo(folder.path()).isSymLink()) return;
    QSet<QString> keep;
    QFile file(path);
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly) || file.size() > maxDraftBytes) return;
        const auto saved = QJsonDocument::fromJson(file.readAll());
        if (!saved.isObject()) return;
        for (const auto &item : saved.toVariant().toMap().value("attachments").toList())
            keep.insert(item.toMap().value("source").toString());
    }
    const QStringList copies{"Screenshot-*.png", "Image-*.gif", "Image-*.webp", "Image-*.apng"};
    for (const auto &image : folder.entryInfoList(copies, QDir::Files | QDir::NoSymLinks))
        if (!keep.contains(QUrl::fromLocalFile(image.absoluteFilePath()).toString(QUrl::FullyEncoded)))
            folder.remove(image.fileName());
    if (folder.isEmpty()) QDir().rmdir(folder.path());
}
}

AttachmentPicker::AttachmentPicker(QObject *parent) : FilePicker(parent), storage(new QObject) {
#ifdef Q_OS_LINUX
    qDBusRegisterMetaType<PortalFilterRule>();
    qDBusRegisterMetaType<PortalFilterRules>();
    qDBusRegisterMetaType<PortalFileFilter>();
    qDBusRegisterMetaType<PortalFileFilters>();
#endif
    storage->moveToThread(&thread);
    connect(&thread, &QThread::finished, storage, &QObject::deleteLater);
    thread.start();
}

AttachmentPicker::~AttachmentPicker() {
    cancel();
    // Drain queued draft writes before releasing the storage thread.
    QMetaObject::invokeMethod(storage, [] {}, Qt::BlockingQueuedConnection);
    thread.quit();
    thread.wait();
}

#ifdef Q_OS_LINUX
void AttachmentPicker::cancel() {
    ++m_pendingGeneration;
    closePendingRequest();
    clearPending();
}

void AttachmentPicker::open(bool imagesOnly, bool upload) {
    cancel();
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        emit failed(tr("File picker unavailable. Drop files here instead."));
        return;
    }
    const QString title = imagesOnly ? tr("Add pictures") : tr("Add pictures or videos");
    PortalFilterRules rules{{1, "image/*"}};
    if (!imagesOnly) rules.append({1, "video/*"});
    const QString token = QStringLiteral("feather_%1").arg(QRandomGenerator::global()->generate());
    const PortalFileFilters filters{{title, rules}, {tr("All files"), {{0, "*"}}}};
    QVariantMap options{{"handle_token", token}, {"multiple", true}, {"modal", true},
                        {"filters", QVariant::fromValue(filters)}, {"current_filter", QVariant::fromValue(filters.first())}};
    uploadSelection = upload;
    if (upload) options.insert("accept_label", tr("Upload publicly"));
    // Listen before the portal can answer, including portals that answer immediately.
    QString sender = bus.baseService().mid(1);
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    const QString predictedPath =
        QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);

    if (!connectToRequestPath(predictedPath)) {
        clearPending();
        emit failed(tr("Could not listen for the portal file picker response."));
        return;
    }

    const int generation = ++m_pendingGeneration;
    auto call = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop",
        "/org/freedesktop/portal/desktop", "org.freedesktop.portal.FileChooser", "OpenFile");
    call << QString() << (upload ? tr("Upload to Blossom") : title) << options;
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call, 15000), this);
    m_pendingWatcher = watcher;

    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, generation]() {
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        watcher->deleteLater();
        if (m_pendingWatcher == watcher)
            m_pendingWatcher = nullptr;

        // Superseded by a newer request, or a response may already have
        // been handled while the reply was in flight.
        if (generation != m_pendingGeneration || m_pendingPath.isEmpty())
            return;

        if (reply.isError()) {
            clearPending();
            emit failed(tr("The portal file picker failed: %1")
                            .arg(reply.error().message()));
            return;
        }

        // Old portal versions can hand back a different request path than the
        // handle_token predicts; move our subscription over if so.
        const QString actualPath = reply.value().path();
        if (actualPath != m_pendingPath) {
            QDBusConnection::sessionBus().disconnect(
                QStringLiteral("org.freedesktop.portal.Desktop"), m_pendingPath,
                QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
                this, SLOT(handleResponse(uint,QVariantMap)));
            if (!connectToRequestPath(actualPath)) {
                clearPending();
                emit failed(tr("Could not listen for the portal file picker response."));
            }
        }
    });
}

bool AttachmentPicker::connectToRequestPath(const QString &path) {
    m_pendingPath = path;
    return QDBusConnection::sessionBus().connect(
        QStringLiteral("org.freedesktop.portal.Desktop"), m_pendingPath,
        QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
        this, SLOT(handleResponse(uint,QVariantMap)));
}

void AttachmentPicker::closePendingRequest() {
    if (m_pendingPath.isEmpty())
        return;
    // Send directly rather than through QDBusInterface, whose constructor
    // blocks on synchronous Introspect and could stall shutdown if the portal hung.
    QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"), m_pendingPath,
        QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Close")));
}

void AttachmentPicker::clearPending() {
    // A caller that never gets its reply must not outlive the request it
    // belonged to (repeated stuck requests would otherwise pile them up).
    if (m_pendingWatcher) {
        m_pendingWatcher->deleteLater();
        m_pendingWatcher = nullptr;
    }
    if (!m_pendingPath.isEmpty()) {
        QDBusConnection::sessionBus().disconnect(
            QStringLiteral("org.freedesktop.portal.Desktop"), m_pendingPath,
            QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
            this, SLOT(handleResponse(uint,QVariantMap)));
    }

    m_pendingPath.clear();
}

void AttachmentPicker::handleResponse(uint response, const QVariantMap &results) {
    clearPending();
    if (response != 0) return;
    QList<QUrl> urls;
    for (const auto &uri : results.value("uris").toStringList()) urls.append(QUrl(uri));
    const auto list = files(urls);
    if (list.isEmpty()) emit failed(tr("Choose local pictures or videos."));
    else emit selected(list, uploadSelection);
}

#else
void AttachmentPicker::cancel() { emit nativeCancelled(); }

void AttachmentPicker::open(bool imagesOnly, bool upload) {
    emit nativeRequested(imagesOnly, upload);
}
#endif

// Positions refer to the displayed editor text, before mention serialization.
// Link tiles never enter the list of local files sent to the uploader.
QVariantList AttachmentPicker::links(const QString &text) const {
    if (text.size() > draftLimit) return {};
    static const QSet<QString> pictures{"jpg", "jpeg", "png", "apng", "gif", "webp", "heic", "heif", "avif"};
    static const QSet<QString> movies{"mp4", "m4v", "mov", "webm"};
    QVariantList result;
    QHash<QString, int> indexes;
    for (auto it = LinkLayout::tokens().globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        const auto raw = LinkLayout::tokenText(match.captured());
        if (!raw.startsWith("https://", Qt::CaseInsensitive)) continue;
        const QUrl url(raw, QUrl::StrictMode);
        if (!StreamFormat::mediaUrl(url)) continue;
        const auto extension = url.fileName().section('.', -1).toLower();
        const bool video = movies.contains(extension);
        if (!video && !pictures.contains(extension)) continue;
        if (!indexes.contains(raw)) {
            if (result.size() >= 32) continue;
            indexes.insert(raw, result.size());
            result.append(QVariantMap{{"source", raw}, {"name", url.fileName()}, {"host", url.host()},
                                       {"linked", true}, {"video", video}});
        }
        auto &item = result[indexes.value(raw)];
        auto entry = item.toMap();
        auto positions = entry.value("positions").toList();
        positions.append(int(match.capturedStart()));
        entry.insert("positions", positions);
        item = entry;
    }
    return result;
}

QVariantList AttachmentPicker::files(const QList<QUrl> &urls) const {
    QVariantList result;
    for (const auto &url : urls) {
        if (!url.isLocalFile() || !url.host().isEmpty() || url.hasQuery() || url.hasFragment()) continue;
        const QString path = url.toLocalFile();
        if (!QDir::isAbsolutePath(path) || path.size() > 4096) continue;
        const QFileInfo info(path);
        result.append(QVariantMap{{"source", url.toString(QUrl::FullyEncoded)}, {"name", info.fileName()}});
        if (result.size() > IncomingMedia::queueLimit) break;
    }
    return result;
}

// Use the same signatures as Blossom preparation. A file manager may
// supply a generic name or a suffix that belongs to a different format.
// The upload worker still validates the complete file before signing.
static QByteArray mediaHeader(const QString &path) {
    constexpr qint64 limit = 250 * 1024 * 1024;
    QFile file(path);
#ifdef Q_OS_UNIX
    const int fd = ::open(QFile::encodeName(path), O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return {};
    struct stat status;
    if (::fstat(fd, &status) || !S_ISREG(status.st_mode) || status.st_size <= 0 || status.st_size > limit
        || !file.open(fd, QIODevice::ReadOnly | QIODevice::Unbuffered, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return {};
    }
#else
    const QFileInfo info(path);
    if (!info.isFile() || info.isSymLink() || info.size() > limit
        || !file.open(QIODevice::ReadOnly | QIODevice::Unbuffered)) return {};
#endif
    return file.read(12);
}

void AttachmentPicker::inspectFiles(uint request, const QVariantList &files, bool upload) {
    QMetaObject::invokeMethod(storage, [this, request, files, upload] {
        QVariantList result;
        for (const auto &entry : files) {
            auto item = entry.toMap();
            const auto header = mediaHeader(QUrl(item.value("source").toString()).toLocalFile());
            const bool container = header.mid(4, 4) == "ftyp";
            const auto brand = header.mid(8, 4);
            const bool image = header.startsWith("\xff\xd8\xff") || header.startsWith("\x89PNG\r\n\x1a\n")
                || header.startsWith("GIF87a") || header.startsWith("GIF89a")
                || (header.startsWith("RIFF") && brand == "WEBP")
                || (container && (brand == "avif" || brand == "heic" || brand == "heix" || brand == "mif1"));
            if (header.size() < 12 || (!image && !container && !header.startsWith("\x1a\x45\xdf\xa3"))) {
                emit filesReady(request, files.size(), {}, false);
                return;
            }
            item.insert("video", !image);
            result.append(item);
        }
        emit filesReady(request, files.size(), result, upload);
    });
}

void AttachmentPicker::pasteImage(uint request, const QString &account, const QString &target, bool upload, const QVariantMap &drop) {
    const auto path = draftPath(account, target);
    // Decode on the storage thread so a second image cannot finish first.
    const auto pixels = drop.value("pixels").value<QImage>();
    const auto mime = drop.value("format").toString();
    QByteArray bytes = drop.value("bytes").toByteArray(), format;
    if (mime == "image/apng") format = "png";
    else if (!IncomingMedia::imageMime({mime}).isEmpty()) format = mime.mid(6).toLatin1();
    constexpr qint64 limit = 128 * 1024 * 1024;
    if (bytes.size() > limit) bytes.clear();
    QMetaObject::invokeMethod(storage, [this, pixels, bytes, format, path, request, upload] {
        QImage image = pixels;
        QString original;
        if (!format.isEmpty() && !bytes.isEmpty()) {
            QBuffer buffer;
            buffer.setData(bytes);
            buffer.open(QIODevice::ReadOnly);
            // Keep the original frames in the private draft. The uploader
            // validates the container and strips metadata before sharing.
            if (format == "gif" || format == "webp") original = QString::fromLatin1(format);
            else if (format == "png" && Apng::animated(buffer)) original = "apng";
            QImageReader reader(&buffer, format);
            reader.setAutoDetectImageFormat(false);
            reader.setAutoTransform(true);
            const auto size = reader.size();
            const bool heif = format == "avif" || format == "heic" || format == "heif";
            if (!size.isEmpty() && qint64(size.width()) * size.height() <= limit / 4
                && (!heif || reader.imageCount() == 1))
                image = reader.read();
        }
        if (path.isEmpty() || image.isNull() || image.sizeInBytes() > limit) {
            emit imageReady(request, {}, false);
            return;
        }
        const QString folder = path + ".media";
        QTemporaryFile file(folder + (original.isEmpty() ? "/Screenshot-XXXXXX.png" : "/Image-XXXXXX." + original));
        if (!QDir().mkpath(folder) || QFileInfo(folder).isSymLink()
                || !QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)
                || !file.open()
                || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)) {
            emit imageReady(request, {}, false);
            return;
        }
        QImageWriter writer(&file, "png");
        writer.setCompression(10);
        const bool saved = original.isEmpty() ? writer.write(image) : file.write(bytes) == bytes.size();
        if (!saved || !file.flush()) {
            emit imageReady(request, {}, false);
            return;
        }
        file.setAutoRemove(false);
        file.close();
        emit imageReady(request, QUrl::fromLocalFile(file.fileName()), upload);
    });
}

void AttachmentPicker::cleanImages(const QString &account, const QString &target) {
    QMetaObject::invokeMethod(storage, [path = draftPath(account, target)] { pruneImages(path); });
}

uint AttachmentPicker::load(const QString &account, const QString &target, const QString &selection,
                            const QVariantMap &person, const QString &reference) {
    const uint request = ++draftRequest;
    QMetaObject::invokeMethod(storage, [this, request, account, target, selection, person, reference] {
        QVariantMap draft;
        QFile file(draftPath(account, target));
        pruneImages(file.fileName());
        if (file.fileName().isEmpty() || QFileInfo(file).isSymLink()) {
            emit restored(request, {{"unreadable", true}});
            return;
        }
        if (file.exists()) {
            QJsonDocument document;
            if (file.open(QIODevice::ReadOnly) && file.size() <= maxDraftBytes)
                document = QJsonDocument::fromJson(file.readAll());
            if (!document.isObject()) {
                emit restored(request, {{"unreadable", true}});
                return;
            }
            draft = document.toVariant().toMap();
            // Report missing originals separately. This snapshot belongs to
            // the editor, never to the saved receipt or the upload request.
            QStringList missing;
            for (const auto &entry : draft.value("attachments").toList().mid(0, IncomingMedia::queueLimit)) {
                const auto item = entry.toMap();
                const auto source = item.value("source").toString();
                if (!item.value("upload").toMap().isEmpty() && source.startsWith("file:///")
                    && !QFileInfo(QUrl(source).toLocalFile()).isFile())
                    missing.append(source);
            }
            draft.insert("missingSources", missing);
        }
        prefill(draft, target, selection, person, reference);
        emit restored(request, draft);
    });
    return request;
}

void AttachmentPicker::save(const QString &account, const QString &target, const QVariantMap &draft) {
    QMetaObject::invokeMethod(storage, [this, account, target, draft] {
        const auto path = draftPath(account, target);
        if (path.isEmpty()) return;
        if (draft.isEmpty()) {
            if (QFile::exists(path) && !QFile::remove(path)) emit storageError(tr("Could not clear the saved draft."));
            return;
        }
        if (draft.value("text").toString().size() > draftLimit) {
            emit storageError(tr("Shorten the draft to 8,000 characters to save it."));
            return;
        }
        const auto bytes = QJsonDocument::fromVariant(draft).toJson(QJsonDocument::Compact);
        QDir folder(QFileInfo(path).absolutePath());
        QSaveFile file(path);
        file.setDirectWriteFallback(false);
        if (bytes.size() > maxDraftBytes || !folder.mkpath(".") || !file.open(QIODevice::WriteOnly)
            || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
            || file.write(bytes) != bytes.size() || !file.commit()) {
            emit storageError(tr("Could not save your draft."));
            return;
        }
        // Always retain this reply, even on filesystems with coarse timestamps.
        if (!Nostr::isId(target)) return;
        int count = 1;
        for (const auto &entry : folder.entryInfoList({"*.json"}, QDir::Files | QDir::NoSymLinks, QDir::Time)) {
            const auto id = entry.completeBaseName();
            if (id == target || !Nostr::isId(id)) continue;
            if (++count <= 16) continue;
            if (QFile::remove(entry.absoluteFilePath())) pruneImages(entry.absoluteFilePath());
            else emit storageError(tr("Could not remove an old reply draft."));
        }
    });
}
