#include <QDir>
#include <QPainter>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>
#include <QWebSocketServer>

#include "backend.h"
#include "events.h"
#include "reader.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class FeatherTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void signaturesAndTags() {
        const QString root(64, 'c'), parent(64, 'a'), mention(64, 'b');
        auto note = Fixture::event(1, 123, "Plume 🪶", {QJsonArray{"e", root, "", "root"},
            QJsonArray{"e", parent, "", "reply"}, QJsonArray{"e", mention, "", "mention"}});
        const auto verified = Nostr::verify(note);
        QCOMPARE(verified.parent, parent);
        QCOMPARE(verified.root, root);
        note["content"] = "Changed";
        QVERIFY(Nostr::verify(note).id.isEmpty());
        note["id"] = QString::fromLatin1(Nostr::digest(note).toHex());
        QVERIFY(Nostr::verify(note).id.isEmpty());
        QVERIFY(Nostr::verify(Fixture::event(1, 123, "", {QJsonArray{"expiration", "2"}})).id.isEmpty());
    }

    void pointersRoundTrip() {
        const QString id(64, 'a');
        for (bool profile : {false, true}) {
            auto pointer = Nostr::encode(id, profile);
            QCOMPARE(Nostr::decode("nostr:" + pointer).key, id);
            QCOMPARE(Nostr::decode(pointer).profile, profile);
            pointer[12] = pointer[12] == 's' ? 'r' : 's';
            QVERIFY(Nostr::decode(pointer).key.isEmpty());
        }
    }

    void cacheIsAccountScopedAndVerified() {
        QTemporaryDir dir;
        Reader reader(dir.path(), {});
        QSignalSpy snapshots(&reader, &Reader::snapshot);
        const auto own = Fixture::event(1, 123, "Mine");
        const auto other = Fixture::event(2, 124, "Other");
        const auto key = own["pubkey"].toString();
        auto forged = other;
        forged["content"] = "Forgery";
        const auto follows = Fixture::event(1, 122, "", {QJsonArray{"p", other["pubkey"]}}, 3);
        QVERIFY(write(dir.filePath(key + ".json"), QJsonDocument(QJsonObject{
            {"events", QJsonArray{own, forged, follows, other}}}).toJson()));
        reader.visit(1, {}, "home", {});
        QVERIFY(snapshots.isEmpty());
        reader.visit(2, key, "home", {});
        const auto rows = snapshots.last()[1].toList();
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows.first().toMap()["text"].toString(), "Other");
        reader.visit(3, other["pubkey"].toString(), "home", {});
        QVERIFY(snapshots.last()[1].toList().isEmpty());
        reader.stop();
    }

    void relayStartsAtLoginAndNeverRequestsCachedIds() {
        QTemporaryDir dir;
        QWebSocketServer relay("Feather tests", QWebSocketServer::NonSecureMode);
        QVERIFY(relay.listen(QHostAddress::LocalHost, 0));
        const auto own = Fixture::event(1, 123, "Mine");
        const auto other = Fixture::event(2, 124, "Other");
        const auto key = own["pubkey"].toString();
        const auto follows = Fixture::event(1, 122, "", {QJsonArray{"p", other["pubkey"]}}, 3);
        int connections = 0, explicitRequests = 0, threadRequests = 0;
        connect(&relay, &QWebSocketServer::newConnection, this, [&] {
            auto *socket = relay.nextPendingConnection();
            socket->setParent(&relay);
            ++connections;
            connect(socket, &QWebSocket::textMessageReceived, socket, [&, socket](const QString &wire) {
                const auto request = QJsonDocument::fromJson(wire.toUtf8()).array();
                if (request.at(0) != "REQ") return;
                const auto sub = request.at(1).toString();
                const auto filter = request.at(2).toObject();
                auto deliver = [socket, sub](const QJsonObject &event) {
                    const QJsonArray reply{"EVENT", sub, event};
                    socket->sendTextMessage(QString::fromUtf8(QJsonDocument(reply).toJson(QJsonDocument::Compact)));
                };
                if (filter.contains("ids")) ++explicitRequests;
                if (sub == "children") ++threadRequests;
                if (sub == "contacts") deliver(follows);
                if (sub == "feed") {
                    deliver(own);
                    if (filter["authors"].toArray().contains(other["pubkey"])) deliver(other);
                }
            });
        });
        Backend backend(dir.path(), {relay.serverUrl()});
        backend.visit("home");
        QTest::qWait(100);
        QCOMPARE(connections, 0);
        backend.login(key);
        QTRY_COMPARE(backend.rowCount(), 2);
        QCOMPARE(backend.get(0)["text"].toString(), "Other");
        backend.visit("thread", other["id"].toString());
        QTRY_COMPARE(threadRequests, 1);
        QCOMPARE(connections, 1);
        QCOMPARE(explicitRequests, 0);
        backend.logout();
        QCOMPARE(backend.rowCount(), 0);
        backend.login(key);
        QTRY_COMPARE(backend.rowCount(), 2);
        backend.visit("thread", other["id"].toString());
        QTRY_COMPARE(threadRequests, 2);
        QCOMPARE(explicitRequests, 0);
    }

    void renderQuotedNotesWithoutTreatingThemAsReplies() {
        QTemporaryDir dir;
        Reader reader(dir.path(), {});
        QSignalSpy snapshots(&reader, &Reader::snapshot);
        const auto quoted = Fixture::event(2, 100, "Hello");
        const auto author = quoted["pubkey"].toString();
        const auto name = Fixture::event(2, 101, R"({"name":"Alex"})", {}, 0);
        const auto mention = "nostr:" + Nostr::encode(author, true);
        const auto pointer = "nostr:" + Nostr::encode(quoted["id"].toString(), false);
        const auto own = Fixture::event(1, 120, mention + " " + pointer);
        const auto key = own["pubkey"].toString();
        QVERIFY(write(dir.filePath(key + ".json"), QJsonDocument(QJsonObject{
            {"events", QJsonArray{own, quoted, name}}}).toJson()));
        reader.visit(1, key, "home", {});
        const auto rows = snapshots.last()[1].toList();
        QCOMPARE(rows.size(), 1);
        const auto data = rows.first().toMap();
        QCOMPARE(data["mentions"].toMap()[mention].toString(), "Alex");
        QCOMPARE(data["quotes"].toList().size(), 1);
        QCOMPARE(data["quotes"].toList().first().toMap()["text"].toString(), "Hello");
        QCOMPARE(data["replies"].toInt(), 0);
    }

    void repostMustContainAnIndependentlyVerifiedOriginal() {
        QTemporaryDir dir;
        Reader reader(dir.path(), {});
        QSignalSpy snapshots(&reader, &Reader::snapshot);
        const auto original = Fixture::event(2, 100, "Hello");
        auto forged = Fixture::event(2, 101, "Original");
        forged["content"] = "Forgery";
        const auto share = [](const QJsonObject &note) {
            return Fixture::event(1, 120, QString::fromUtf8(QJsonDocument(note).toJson(QJsonDocument::Compact)),
                                  {QJsonArray{"e", note["id"]}, QJsonArray{"p", note["pubkey"]}}, 6);
        };
        const auto key = share(original)["pubkey"].toString();
        QVERIFY(write(dir.filePath(key + ".json"), QJsonDocument(QJsonObject{
            {"events", QJsonArray{share(original), share(forged)}}}).toJson()));
        reader.visit(1, key, "home", {});
        const auto rows = snapshots.last()[1].toList();
        QCOMPARE(rows.size(), 1);
        const auto item = rows.first().toMap();
        QCOMPARE(item["author"].toString(), original["pubkey"].toString());
        QCOMPARE(item["reposterKey"].toString(), key);
        QCOMPARE(item["time"].toInt(), 120);
    }

    void onlyAuthorsCanHideTheirOwnNotes() {
        QTemporaryDir dir;
        Reader reader(dir.path(), {});
        QSignalSpy snapshots(&reader, &Reader::snapshot);
        const auto photo = Fixture::event(1, 123, "Sea", {}, 20);
        const auto gone = Fixture::event(1, 124, "Old");
        const auto key = photo["pubkey"].toString();
        const auto comment = Fixture::event(2, 125, "Where?", {QJsonArray{"E", photo["id"]},
            QJsonArray{"K", "20"}, QJsonArray{"P", key}, QJsonArray{"e", photo["id"], "", key}}, 1111);
        const auto reaction = Fixture::event(2, 126, "+", {QJsonArray{"e", photo["id"]}}, 7);
        const auto wrong = Fixture::event(2, 127, "", {QJsonArray{"e", photo["id"]}}, 5);
        const auto valid = Fixture::event(1, 128, "", {QJsonArray{"e", gone["id"]}}, 5);
        QVERIFY(write(dir.filePath(key + ".json"), QJsonDocument(QJsonObject{
            {"events", QJsonArray{photo, gone, reaction, comment, wrong, valid}}}).toJson()));
        reader.visit(1, key, "home", {});
        const auto rows = snapshots.last()[1].toList();
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().toMap()["reactions"].toInt(), 1);
        reader.visit(2, key, "thread", photo["id"].toString());
        const auto thread = snapshots.last()[1].toList();
        QCOMPARE(thread.size(), 2);
        QCOMPARE(thread.last().toMap()["rootAuthor"].toString(), key);
        reader.visit(3, key, "thread", gone["id"].toString());
        QVERIFY(snapshots.last()[1].toList().isEmpty());
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void escapeUntrustedMarkup() {
        QTemporaryDir dir;
        Backend backend(dir.path(), {});
        const auto text = backend.format("<img src=\"file:///tmp/x\"> #sunrise", QColor("blue"));
        QVERIFY(!text.contains("<img"));
        QVERIFY(text.contains("href=\"#sunrise\""));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.path(), {});
        const auto now = QDateTime::currentSecsSinceEpoch();
        auto a = Fixture::event(1, now - 240, "The first block went out over the radio at sunrise.\n\nWe got the second one with a coat hanger for an antenna.");
        auto b = Fixture::event(2, now - 780, "Last light on the ridge. I took the long way home. #Madeira\nhttps://media.example/ridge.png");
        auto c = Fixture::event(3, now - 3700, "A little thing I love about Nostr: my public key works everywhere. I moved my notes to another relay over breakfast and kept every conversation.");
        auto d = Fixture::event(1, now - 4500, "Anyone around for the Sunday ride?");
        auto reply = Fixture::event(3, now - 120, "What frequency did you use?", {QJsonArray{"e", a["id"], "", "root"}});
        const auto key = a["pubkey"].toString();
        QJsonArray events{a, b, c, d, reply,
            Fixture::event(1, now - 5000, R"({"name":"Maya","about":"Building radios by the sea."})", {}, 0),
            Fixture::event(2, now - 5000, R"({"name":"Theo"})", {}, 0),
            Fixture::event(3, now - 5000, R"({"name":"Jun"})", {}, 0),
            Fixture::event(1, now - 5000, "", {QJsonArray{"p", b["pubkey"]}, QJsonArray{"p", c["pubkey"]}}, 3)};
        QVERIFY(write(dir.filePath(key + ".json"), QJsonDocument(QJsonObject{{"events", events}}).toJson()));

        // Warm the same image cache the reader uses, without DNS or a remote host.
        QVERIFY(QDir(dir.path()).mkdir(key));
        const auto hash = QCryptographicHash::hash("https://media.example/ridge.png", QCryptographicHash::Sha256);
        QImage photo(1280, 480, QImage::Format_RGB32);
        QPainter pen(&photo);
        pen.setRenderHint(QPainter::Antialiasing);
        QLinearGradient dusk(0, 0, 0, 390);
        dusk.setColorAt(0, QColor("#5e78a5"));
        dusk.setColorAt(.46, QColor("#ecaaa3"));
        dusk.setColorAt(.68, QColor("#ffcf99"));
        dusk.setColorAt(1, QColor("#ca6b72"));
        pen.fillRect(photo.rect(), dusk);
        pen.setPen(Qt::NoPen);
        pen.setBrush(QColor("#fff6d8"));
        pen.drawEllipse(QPoint(843, 211), 58, 58);
        for (int layer = 0; layer < 5; ++layer) {
            pen.setBrush(QColor(QStringList{"#b47486", "#845a77", "#533f60", "#292d4b", "#142238"}[layer]));
            QPolygonF ridge;
            ridge << QPointF(0, 480);
            for (int x = 0; x <= 1280; x += 2) {
                const auto t = x / 110.0 + layer * 4.1;
                ridge << QPointF(x, 210 + layer * 46 + 33 * sin(t) + 18 * cos(2.4*t)
                    + 7 * sin(7*t) + 2 * cos(19*t) + sin(66*t));
            }
            ridge << QPointF(1280, 480);
            pen.drawPolygon(ridge);
        }
        pen.end();
        QVERIFY(photo.save(dir.filePath(key + "/" + QString::fromLatin1(hash.toHex())), "PNG"));

        QQmlApplicationEngine engine;
        backend.setupMedia(engine, dir.path());
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *feed = item(window->contentItem(), "feed");
        QVERIFY(feed);
        QCOMPARE(backend.rowCount(), 0);
        backend.visit("home");
        QVERIFY(!backend.loggedIn());
        QTest::keyClick(window, Qt::Key_Return);
        auto *account = window->findChild<QObject *>("account");
        QVERIFY(account);
        QTRY_VERIFY(account->property("active").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!account->property("active").toBool());
        account->setProperty("pubkey", key);
        QTRY_COMPARE(backend.rowCount(), 4);
        QTRY_COMPARE(feed->property("currentIndex").toInt(), 0);
        QTest::keyClick(window, Qt::Key_J);
        QCOMPARE(feed->property("currentIndex").toInt(), 1);
        if (const auto path = qEnvironmentVariable("FEATHER_TEST_SHOT"); !path.isEmpty()) {
            QTest::qWait(250);
            QVERIFY(window->grabWindow().save(path));
        }
        QTest::keyClick(window, Qt::Key_M);
        QTRY_VERIFY(!window->property("quiet").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(window->property("quiet").toBool());
        QTest::keyClick(window, Qt::Key_P);
        QTRY_COMPARE(backend.mode(), "profile");
        QTRY_COMPARE(backend.rowCount(), 1);
        QTest::keyClick(window, Qt::Key_H);
        QTRY_COMPARE(backend.rowCount(), 4);
        QTRY_COMPARE(feed->property("currentIndex").toInt(), 1);
        QTest::keyClick(window, Qt::Key_K);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(backend.mode(), "thread");
        QTRY_COMPARE(backend.rowCount(), 2);
        QTest::keyClick(window, Qt::Key_B);
        QTRY_VERIFY(backend.get(0)["saved"].toBool());
        QTest::keyClick(window, Qt::Key_4);
        QTRY_COMPARE(backend.rowCount(), 1);
        QTest::keyClick(window, Qt::Key_Slash);
        auto *input = item(window->contentItem(), "query");
        QTRY_VERIFY(input && input->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_J);
        QCOMPARE(input->property("text").toString(), "j");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!input->hasActiveFocus());
        QTRY_VERIFY(window->property("quiet").toBool());

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        account->setProperty("pubkey", "");
        QVERIFY(!backend.loggedIn());
        QCOMPARE(backend.rowCount(), 0);
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(FeatherTests)
#include "feather-desktop_tests.moc"
