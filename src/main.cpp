// Feather Desktop, a keyboard-driven Nostr reader.

#include "platform/displayidle.h"
#include "issuepublisher.h"
#include "postdeletion.h"
#include "deletekey.h"
#include "crashnotice.h"
#include "issues.h"
#include <algorithm>
#include <QByteArrayView>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "delivery.h"
#include "blocktime.h"
#include "emojiindex.h"
#include "media.h"
#include "mpris.h"
#include "accountbridge.h"
#include "heifupload.h"
#include "walletqr.h"
#include "attachmentpicker.h"
#include "gifsearch.h"
#include "incomingmedia.h"
#include "streamcache.h"
#include "mediastorage.h"
#include "theme.h"
#include "translator.h"
#include "translations.h"
#include "identities.h"

// %U may contain file URIs or literal paths. Resolve relative paths before
// forwarding them to a window which may have a different working directory.
static bool launchItems(int argc, char **argv, QStringList &files, QString &link) {
    if (argc <= 1) return true;
    const bool share = QByteArrayView(argv[1]) == "--share";
    const int first = share ? 2 : 1;
    for (int i = first; i < argc; ++i) {
        const auto item = QFile::decodeName(argv[i]);
        if (item.startsWith("nostr:", Qt::CaseInsensitive)) {
            if (argc != first + 1 || item.size() > 8192) return false;
            link = item;
            return true;
        }
        if (!share || item.isEmpty() || item.startsWith('-')) return false;
        QString file = item;
        if (!QDir::isAbsolutePath(item)) {
            const QUrl url(item, QUrl::StrictMode);
            if (item.startsWith("file:", Qt::CaseInsensitive)) {
                if (!url.isValid() || !url.isLocalFile() || !url.authority().isEmpty()
                    || url.hasQuery() || url.hasFragment()) return false;
                file = url.toLocalFile();
                if (!QDir::isAbsolutePath(file)) return false;
            } else if (!url.scheme().isEmpty()) return false;
        }
        if (file.contains(QChar::Null) || file.size() > 4096) return false;
        files.append(QFileInfo(file).absoluteFilePath());
        if (files.size() > IncomingMedia::queueLimit) break; // Let the receiving window report the limit.
    }
    return true;
}

int main(int argc, char *argv[]) {
    // Only the GIF provider needs this key. Keep it out of child processes.
    const auto gifKey = qgetenv("GIFS_NOSTR_BUILD_API_KEY");
    qunsetenv("GIFS_NOSTR_BUILD_API_KEY");
    // Keep all external activation arguments out of Qt's option parser.
    int qtArgc = 1;
    char *qtArgv[] = {argv[0], nullptr};
    if (argc == 4 && QByteArrayView(argv[1]) == "--prepare-heif") {
        QCoreApplication worker(qtArgc, qtArgv);
        return decodeHeifUpload(QFile::decodeName(argv[2]), QFile::decodeName(argv[3])) ? 0 : 1;
    }
    if (argc == 4 && QByteArrayView(argv[1]) == "--deliver") {
        QCoreApplication worker(qtArgc, qtArgv);
        worker.setApplicationName("feather-desktop");
        return Delivery::runWorker(QString::fromLatin1(argv[2]), QString::fromLatin1(argv[3]));
    }
    // A media shortcut never opens a reader or starts the signer bridge.
    if (argc >= 2 && QByteArrayView(argv[1]) == "--player") {
        QCoreApplication command(qtArgc, qtArgv);
        return Mpris::command(argc == 2 ? QStringLiteral("show") : argc == 3 ? QString::fromLatin1(argv[2]) : QString());
    }
    QGuiApplication app(qtArgc, qtArgv);
    app.setApplicationName("feather-desktop");
    app.setApplicationVersion("0.170.0");

    // Matches the window to feather-desktop.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("feather-desktop");
    app.setWindowIcon(QIcon::fromTheme("feather-desktop", QIcon(":/feather-desktop.svg")));

    QStringList shared;
    QString link;
    if (!launchItems(argc, argv, shared, link)) {
        qWarning("Feather expects a Nostr link or --share followed by local media.");
        return 1;
    }
    IncomingMedia incoming;
    if (incoming.forward(shared, link)) return 0;

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);
    Identities identities;
    Translations translations;
    translations.setLanguage(translator.language());
    QObject::connect(&translator, &Translator::changed, &translations, [&] {
        translations.setLanguage(translator.language());
    });

    CrashNotice crashNotice;
    Theme theme;
    Backend backend;
    BlockTime blockTime;
    EmojiIndex emojiIndex;
    const auto foreground = [&blockTime](Qt::ApplicationState state) {
        blockTime.setActive(state == Qt::ApplicationActive);
    };
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &blockTime, foreground);
    foreground(app.applicationState());
    DisplayIdle displayIdle;
    Mpris mediaSession;
    AccountBridge accountBridge;
    WalletQr walletQr(&accountBridge);
    PostDeletion postDeletion(&accountBridge);
    DeleteKey deleteKey;
    IssuePublisher issuePublisher(&accountBridge, crashNotice.draftId());
    AttachmentPicker attachmentPicker;
    GifSearch gifSearch(gifKey);
    StreamCache streamCache(backend.blossomDirectory());
    QObject::connect(&backend, &Backend::photoPrepared, &incoming, &IncomingMedia::offerFile);
    QObject::connect(&streamCache, &StreamCache::videoPrepared, &incoming, &IncomingMedia::offerFile);

    QQmlApplicationEngine engine;
    backend.setupMedia(engine);
    mediaSession.setupMedia(engine);
    engine.rootContext()->setContextProperty("imageMedia", qobject_cast<MediaProvider *>(engine.imageProvider("media")));
    engine.rootContext()->setContextProperty("blockTime", &blockTime);
    engine.rootContext()->setContextProperty("emojiIndex", &emojiIndex);
    engine.rootContext()->setContextProperty("draftMentions", backend.draftMentions());
    MediaStorage mediaStorage(engine, streamCache);
    engine.rootContext()->setContextProperty("mediaStorage", &mediaStorage);
    engine.rootContext()->setContextProperty("displayIdle", &displayIdle);
    engine.rootContext()->setContextProperty("mediaSession", &mediaSession);
    engine.rootContext()->setContextProperty("profileSearch", backend.profileSearch());
    engine.rootContext()->setContextProperty("deleteKey", &deleteKey);
    engine.rootContext()->setContextProperty("postDeletion", &postDeletion);
    engine.rootContext()->setContextProperty("accountBridge", &accountBridge);
    engine.rootContext()->setContextProperty("walletQr", &walletQr);
    engine.rootContext()->setContextProperty("crashNotice", &crashNotice);
    engine.rootContext()->setContextProperty("issuePublisher", &issuePublisher);
    engine.rootContext()->setContextProperty("featherRepository", Issues::feather());
    engine.rootContext()->setContextProperty("incomingMedia", &incoming);
    engine.rootContext()->setContextProperty("gifSearch", &gifSearch);
    engine.rootContext()->setContextProperty("attachmentPicker", &attachmentPicker);
    engine.rootContext()->setContextProperty("streamCache", &streamCache);
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("identities", &identities);
    engine.rootContext()->setContextProperty("translations", &translations);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    engine.rootObjects().constFirst()->installEventFilter(&deleteKey);

    engine.rootObjects().constFirst()->installEventFilter(&incoming);
    incoming.start(shared, link);

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (!shortcut->inherits("QQuickShortcut") || !shortcut->property("enabled").toBool()) continue;
                    auto sequences = shortcut->property("sequences").toList();
                    sequences.append(shortcut->property("sequence"));
                    if (!key.isEmpty() && std::any_of(sequences.cbegin(), sequences.cend(), [&key](const auto &value) {
                        return QKeySequence(value.toString()) == key;
                    })) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    const int result = app.exec();
    // Backend outlives the QML engine and AccountBridge. Only a normal
    // window exit can grant its reader thread a final delivery window.
    if (!result && !qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) backend.windowClosed();
    return result;
}
