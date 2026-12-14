#include "mpris.h"

#ifdef Q_OS_LINUX
#include "media.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusReply>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QRegularExpression>
#include <QQmlEngine>
#include <QTimer>
#include <QUuid>
#include <QVideoFrame>
#include <QVideoSink>
#include <QVariantMap>
#include <cmath>

namespace {
constexpr auto instancePrefix = "org.mpris.MediaPlayer2.feather.instance";
constexpr auto controlsInterface = "org.dergigi.Feather.Player";
const QStringList controls{"show", "toggle", "back", "forward", "speed", "stop"};
constexpr auto objectPath = "/org/mpris/MediaPlayer2";
constexpr double minRate = 0.75, maxRate = 3.0;

// QMediaPlayer and QML use milliseconds. MPRIS uses signed microseconds.
qlonglong micros(double ms) {
    return std::isfinite(ms) ? qRound64(qBound(0., ms, 1.e12) * 1000.) : 0;
}

QString label(const QString &raw, const QString &fallback) {
    // These strings can be displayed on the lock screen. Never pass through
    // raw links, keys, connection strings or a local file path as a title.
    static const QRegularExpression sensitive(
        R"((?i)://|\b(?:nostr|lightning|file|data):|\b(?:nsec1|lnurl1|lnbc|lntb)|[0-9a-f]{64}|(?:^|\s)[/~]|\b(?:[a-z0-9-]+\.)+[a-z]{2,}\b)");
    const auto text = raw.simplified();
    if (text.isEmpty() || sensitive.match(text).hasMatch()) return fallback;
    return text.left(200);
}
}

class MprisRoot final : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ unsupported CONSTANT)
    Q_PROPERTY(bool CanRaise READ supported CONSTANT)
    Q_PROPERTY(bool HasTrackList READ unsupported CONSTANT)
    Q_PROPERTY(QString Identity READ identity CONSTANT)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry CONSTANT)
    Q_PROPERTY(QStringList SupportedUriSchemes READ empty CONSTANT)
    Q_PROPERTY(QStringList SupportedMimeTypes READ empty CONSTANT)
public:
    explicit MprisRoot(Mpris *owner) : QDBusAbstractAdaptor(owner), session(owner) {}
    bool supported() const { return true; }
    bool unsupported() const { return false; }
    QString identity() const { return "Feather"; }
    QString desktopEntry() const { return "feather-desktop"; }
    QStringList empty() const { return {}; }

public slots:
    void Quit() {}
    void Raise() { emit session->raiseRequested(); }

private:
    Mpris *session;
};

class MprisPlayer final : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ status)
    Q_PROPERTY(double Rate READ rate WRITE setRate)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(double MinimumRate READ minimumRate CONSTANT)
    Q_PROPERTY(double MaximumRate READ maximumRate CONSTANT)
    Q_PROPERTY(bool CanGoNext READ unsupported CONSTANT)
    Q_PROPERTY(bool CanGoPrevious READ unsupported CONSTANT)
    Q_PROPERTY(bool CanPlay READ supported CONSTANT)
    Q_PROPERTY(bool CanPause READ supported CONSTANT)
    Q_PROPERTY(bool CanSeek READ seekable)
    Q_PROPERTY(bool CanControl READ supported CONSTANT)
public:
    explicit MprisPlayer(Mpris *owner) : QDBusAbstractAdaptor(owner), session(owner) {}
    QString status() const { return playing ? "Playing" : "Paused"; }
    double rate() const { return speed; }
    double volume() const { return level; }
    QVariantMap metadata() const { return fields; }
    qlonglong position() const { return elapsed; }
    double minimumRate() const { return minRate; }
    double maximumRate() const { return maxRate; }
    bool supported() const { return true; }
    bool unsupported() const { return false; }
    bool seekable() const { return canSeek; }
    void setRate(double value) {
        if (value == 0) Pause();
        else if (std::isfinite(value) && value > 0) emit session->rateRequested(qBound(minRate, value, maxRate));
    }
    void setVolume(double value) {
        if (std::isfinite(value)) emit session->volumeRequested(qBound(0., value, 1.));
    }

    Mpris *session;
    QByteArray token;
    QDBusObjectPath track;
    QVariantMap fields;
    bool playing = false, canSeek = false;
    qlonglong elapsed = 0, length = 0;
    double speed = 1, level = 1;

public slots:
    void Next() {}
    void Previous() {}
    void Pause() { if (playing) emit session->pauseRequested(); }
    void PlayPause() { emit session->toggleRequested(); }
    void Stop() { emit session->stopRequested(); }
    void Play() { if (!playing) emit session->playRequested(); }
    void Seek(qlonglong offset) {
        if (!canSeek) return;
        // Clamp the offset before addition to avoid signed overflow.
        emit session->seekRequested((elapsed + qBound(-elapsed, offset, length - elapsed)) / 1000.);
    }
    void SetPosition(const QDBusObjectPath &id, qlonglong value) {
        if (canSeek && track == id && value >= 0 && value <= length)
            emit session->seekRequested(value / 1000.);
    }
    void OpenUri(const QString &) {}

signals:
    void Seeked(qlonglong position);
};

// Android exposes timed seeks separately from previous/next track.
// Keep MPRIS playlist semantics intact and accept transport commands only.
class PlayerControls final : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.dergigi.Feather.Player")
public:
    explicit PlayerControls(MprisPlayer *target) : QDBusAbstractAdaptor(target->session), player(target) {}
public slots:
    bool Control(const QString &action) {
        if (player->token.isEmpty() || !controls.contains(action)) return false;
        if (action == "show") emit player->session->controlsRequested();
        else if (action == "toggle") player->PlayPause();
        else if (action == "stop") player->Stop();
        else if (action == "speed") emit player->session->cycleSpeedRequested();
        else {
            if (!player->seekable()) return false;
            emit player->session->skipRequested(action == "forward");
        }
        return true;
    }
private:
    MprisPlayer *player;
};

int Mpris::command(const QString &action) {
    if (!controls.contains(action)) {
        qWarning("Usage: feather-desktop --player [show|toggle|back|forward|speed|stop]");
        return 2;
    }
    const auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qWarning("The desktop session bus is unavailable.");
        return 1;
    }
    const auto services = bus.interface()->registeredServiceNames();
    QString name;
    for (const auto &candidate : services.value()) {
        if (!candidate.startsWith(instancePrefix)) continue;
        if (!name.isEmpty()) {
            qWarning("More than one Feather player is active. Use Ctrl+Shift+M in the window you want.");
            return 1;
        }
        name = candidate;
    }
    if (name.isEmpty()) {
        qWarning("Start audio or fullscreen video in Feather first.");
        return 1;
    }
    auto message = QDBusMessage::createMethodCall(name, objectPath, controlsInterface, "Control");
    message.setAutoStartService(false);
    message << action;
    const QDBusReply<bool> reply = bus.call(message, QDBus::Block, 3000);
    if (!reply.isValid() || !reply.value()) {
        qWarning("That playback command is unavailable.");
        return 1;
    }
    return 0;
}

Mpris::Mpris(QObject *parent) : QObject(parent), player(new MprisPlayer(this)) {
    new MprisRoot(this);
    new PlayerControls(player);
}

Mpris::~Mpris() { clear(); }

void Mpris::setupMedia(QQmlEngine &engine) {
    media = qobject_cast<MediaProvider *>(engine.imageProvider("media"));
    if (!media) return;
    connect(media, &MediaProvider::artworkReady, this, [this](quint64 token, const QString &url) {
        if (token != generation || service.isEmpty()) return;
        if (url.isEmpty()) {
            if (attempts < 8) QTimer::singleShot(250, this, [this, token] {
                if (token == generation) captureArtwork();
            });
            return;
        }
        cover = url;
        emit coverChanged();
        player->fields.insert("mpris:artUrl", url);
        notify({{"Metadata", player->fields}});
    });
}

void Mpris::artwork(const QString &trackId, const QString &account, const QString &sourceUrl,
                    const QString &poster, QObject *videoSink, const QString &avatar, bool light) {
    if (!media || service.isEmpty() || sourceUrl.isEmpty()
        || QCryptographicHash::hash(trackId.toUtf8(), QCryptographicHash::Sha256) != player->token) return;
    auto *output = qobject_cast<QVideoSink *>(videoSink);
    if (source == sourceUrl && owner == account && thumbnail == poster && portrait == avatar
        && sink == output && lightTheme == light) return;
    ++generation;
    source = sourceUrl;
    owner = account;
    thumbnail = poster;
    portrait = avatar;
    lightTheme = light;
    sink = output;
    attempts = 0;
    captureArtwork();
}

void Mpris::captureArtwork() {
    // One shallow reference to an already decoded frame. Retry briefly while
    // the player attaches. No video decoder or network request is created.
    if (!media) return;
    const auto frame = sink ? sink->videoFrame() : QVideoFrame{};
    media->requestArtwork(generation, owner, source, thumbnail, portrait, lightTheme, frame, ++attempts >= 8);
}

void Mpris::resetArtwork() {
    ++generation;
    if (media && !source.isEmpty()) media->clearArtwork();
    source.clear();
    owner.clear();
    thumbnail.clear();
    portrait.clear();
    if (!cover.isEmpty()) { cover.clear(); emit coverChanged(); }
    sink.clear();
}

void Mpris::update(const QString &trackId, const QString &title, const QString &artist,
                   double durationMs, double positionMs, bool playing, bool canSeek,
                   double rate, double volume) {
    if (trackId.isEmpty()) return clear();
    const auto token = QCryptographicHash::hash(trackId.toUtf8(), QCryptographicHash::Sha256);
    const bool first = player->token.isEmpty();
    const bool trackChanged = player->token != token;
    if (trackChanged) {
        resetArtwork();
        player->token = token;
        // A temporary object path cannot be correlated with the media URL.
        player->track = QDBusObjectPath("/org/mpris/MediaPlayer2/track/t" + QUuid::createUuid().toString(QUuid::Id128));
    }

    QVariantMap changed;
    auto assign = [&changed](auto &current, const auto &next, const QString &name) {
        if (current != next) {
            current = next;
            changed.insert(name, next);
        }
    };
    player->length = micros(durationMs);
    player->elapsed = micros(positionMs);
    if (player->length) player->elapsed = qMin(player->elapsed, player->length);
    if (playing != player->playing) {
        player->playing = playing;
        changed.insert("PlaybackStatus", player->status());
    }
    assign(player->canSeek, canSeek && player->length > 0, "CanSeek");
    assign(player->speed, std::isfinite(rate) ? qBound(minRate, rate, maxRate) : 1., "Rate");
    assign(player->level, std::isfinite(volume) ? qBound(0., volume, 1.) : 1., "Volume");
    QVariantMap fields{{"mpris:trackid", QVariant::fromValue(player->track)},
                       {"xesam:title", label(title, tr("Audio"))},
                       {"xesam:artist", QStringList{label(artist, "Feather")}}};
    if (player->length > 0) fields.insert("mpris:length", player->length);
    if (!cover.isEmpty()) fields.insert("mpris:artUrl", cover);
    assign(player->fields, fields, "Metadata");

    if (first) {
        auto bus = QDBusConnection::sessionBus();
        if (!bus.isConnected() || !bus.registerObject(objectPath, this, QDBusConnection::ExportAdaptors)) return;
        const auto name = QString::fromLatin1(instancePrefix) + QString::number(QCoreApplication::applicationPid());
        if (bus.registerService(name)) service = name;
        else bus.unregisterObject(objectPath);
    } else notify(changed);
}

void Mpris::notify(const QVariantMap &changed) {
    if (service.isEmpty() || changed.isEmpty()) return;
    auto message = QDBusMessage::createSignal(objectPath, "org.freedesktop.DBus.Properties", "PropertiesChanged");
    message << QStringLiteral("org.mpris.MediaPlayer2.Player") << changed << QStringList{};
    QDBusConnection::sessionBus().send(message);
}

void Mpris::seeked(double positionMs) {
    if (service.isEmpty() || !player->canSeek) return;
    player->elapsed = qMin(micros(positionMs), player->length);
    emit player->Seeked(player->elapsed);
}

void Mpris::clear() {
    resetArtwork();
    if (!service.isEmpty()) {
        auto bus = QDBusConnection::sessionBus();
        bus.unregisterService(service);
        bus.unregisterObject(objectPath);
        service.clear();
    }
    player->token.clear();
    player->fields.clear();
    player->track = {};
    player->playing = player->canSeek = false;
    player->length = player->elapsed = 0;
}

#include "mpris.moc"

#else
// The player itself is in QML. Only Linux exports it to a session bus.
Mpris::Mpris(QObject *parent) : QObject(parent), player(nullptr) {}
Mpris::~Mpris() = default;
int Mpris::command(const QString &) {
    qWarning("The --player command requires a Linux desktop session.");
    return 1;
}
void Mpris::setupMedia(QQmlEngine &) {}
void Mpris::artwork(const QString &, const QString &, const QString &, const QString &, QObject *, const QString &, bool) {}
void Mpris::update(const QString &, const QString &, const QString &, double, double, bool, bool, double, double) {}
void Mpris::seeked(double) {}
void Mpris::clear() {}
#endif
