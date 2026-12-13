// Feather Desktop, a keyboard-driven Nostr reader.

#include "issuepublisher.h"
#include "postdeletion.h"
#include "deletekey.h"
#include "crashnotice.h"
#include "issues.h"
#include <algorithm>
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
#include "blocktime.h"
#include "emojiindex.h"
#include "media.h"
#include "mentions.h"
#include "mpris.h"
#include "accountbridge.h"
#include "attachmentpicker.h"
#include "gifsearch.h"
#include "incomingmedia.h"
#include <QFileInfo>
#include "streamcache.h"
#include "mediastorage.h"
#include "theme.h"
#include "translator.h"
#include "translations.h"
#include "identities.h"

int main(int argc, char *argv[]) {
    // Only the GIF provider needs this key. Keep it out of child processes.
    const auto gifKey = qgetenv("GIFS_NOSTR_BUILD_API_KEY");
    qunsetenv("GIFS_NOSTR_BUILD_API_KEY");
    QGuiApplication app(argc, argv);
    app.setApplicationName("feather-desktop");
    app.setApplicationVersion("0.32.0");

    // Matches the window to feather-desktop.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("feather-desktop");
    app.setWindowIcon(QIcon::fromTheme("feather-desktop", QIcon(":/feather-desktop.svg")));

    QStringList shared;
    const auto arguments = app.arguments();
    if (arguments.value(1) == "--share") {
        for (const auto &file : arguments.sliced(2)) {
            shared.append(QFileInfo(file).absoluteFilePath());
            if (shared.size() > 32) break;
        }
    }
    IncomingMedia incoming;
    if (incoming.forward(shared)) return 0;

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
    Mentions draftMentions;
    const auto foreground = [&blockTime](Qt::ApplicationState state) {
        blockTime.setActive(state == Qt::ApplicationActive);
    };
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &blockTime, foreground);
    foreground(app.applicationState());
    Mpris mediaSession;
    AccountBridge accountBridge;
    PostDeletion postDeletion(&accountBridge);
    DeleteKey deleteKey;
    IssuePublisher issuePublisher(&accountBridge);
    AttachmentPicker attachmentPicker;
    GifSearch gifSearch(gifKey);
    StreamCache streamCache(backend.blossomDirectory());

    QQmlApplicationEngine engine;
    backend.setupMedia(engine);
    mediaSession.setupMedia(engine);
    engine.rootContext()->setContextProperty("imageMedia", qobject_cast<MediaProvider *>(engine.imageProvider("media")));
    engine.rootContext()->setContextProperty("blockTime", &blockTime);
    engine.rootContext()->setContextProperty("emojiIndex", &emojiIndex);
    engine.rootContext()->setContextProperty("draftMentions", &draftMentions);
    MediaStorage mediaStorage(engine, streamCache);
    engine.rootContext()->setContextProperty("mediaStorage", &mediaStorage);
    engine.rootContext()->setContextProperty("mediaSession", &mediaSession);
    engine.rootContext()->setContextProperty("profileSearch", backend.profileSearch());
    engine.rootContext()->setContextProperty("deleteKey", &deleteKey);
    engine.rootContext()->setContextProperty("postDeletion", &postDeletion);
    engine.rootContext()->setContextProperty("accountBridge", &accountBridge);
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

    incoming.start(shared);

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

    return app.exec();
}
