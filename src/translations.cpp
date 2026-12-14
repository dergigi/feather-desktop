#include "translations.h"
#include "nostr.h"
#include "runtimepaths.h"
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#ifdef FEATHER_HAS_ICU
#include <unicode/uloc.h>
#endif

namespace {
constexpr int maxCharacters = 200000;
constexpr int maxResult = 80000;
constexpr int maxBytes = maxResult * 6 + 1024; // JSON can escape each UTF-16 unit.

QString enginePython() {
    const auto venv = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
        + "/translation/venv/";
#ifdef Q_OS_WIN
    return venv + "Scripts/python.exe";
#else
    return venv + "bin/python";
#endif
}

QString languageName(const QString &code) {
    if (code.isEmpty()) return {};
#ifdef FEATHER_HAS_ICU
    UErrorCode status = U_ZERO_ERROR;
    UChar name[256];
    const int size = uloc_getDisplayLanguage(code.toLatin1().constData(), QLocale().name().toLatin1().constData(),
                                             name, 256, &status);
    if (U_SUCCESS(status) && size > 0) return QString::fromUtf16(name, size);
#endif
    const auto language = QLocale::codeToLanguage(code);
    return language == QLocale::AnyLanguage ? code : QLocale::languageToString(language);
}
}

Translations::Translations(QObject *parent) : QObject(parent) {
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, this, [this] { fail("failed"); });
}

Translations::~Translations() { stop(); }

qsizetype Translations::index(const QString &id) const {
    for (qsizetype i = 0; i < cache.size(); ++i)
        if (cache[i].id == id && cache[i].target == target) return i;
    return -1;
}

bool Translations::has(const QString &id) const { return index(id) >= 0; }

QString Translations::text(const QString &id) const {
    const auto i = index(id);
    return i >= 0 && cache[i].showing ? cache[i].text : QString();
}

void Translations::changed() {
    ++generation;
    emit revisionChanged();
}

void Translations::setLanguage(const QString &language) {
    const auto code = language.section('-', 0, 0).section('_', 0, 0).toLower();
    if (code == target || code.isEmpty()) return;
    target = code;
    offerSetup = false;
    unavailable.clear();
    cancel();
    changed();
}

void Translations::reset() {
    cache.clear();
    offerSetup = false;
    unavailable.clear();
    cancel();
    changed();
}

void Translations::stop() {
    request = {};
    timeout.stop();
    eventId.clear();
    buffer.clear();
    if (!worker) return;
    worker->disconnect(this);
    if (worker->state() != QProcess::NotRunning) {
        connect(worker, &QProcess::finished, worker, &QObject::deleteLater);
        worker->kill();
    } else worker->deleteLater();
    worker = nullptr;
}

void Translations::cancel() {
    request = {};
    offerSetup = false;
    if (!worker) return;
    stop();
    emit pendingChanged();
}

void Translations::fail(const QString &reason, const QString &code) {
    static const QRegularExpression language("\\A[a-z]{2,3}\\z");
    unavailable = reason == "unavailable" && code != "und" && language.match(code).hasMatch() ? code : QString();
    const bool setup = reason == "setup" || !unavailable.isEmpty();
    const auto retry = setup ? request : Request{};
    cancel();
    request = retry;
    offerSetup = setup;
    changed();
    emit failure(reason, languageName(unavailable));
}

void Translations::resume() {
    if (!offerSetup || request.id.isEmpty() || installer) return;
    const auto retry = request;
    translate(retry.id, retry.source, retry.selection);
}

void Translations::translate(const QString &id, const QString &source, bool selection) {
    if (worker || installer || !Nostr::isId(id)) return;
    offerSetup = false;
    request = {};
    const auto i = index(id);
    if (!selection && i >= 0) {
        cache[i].showing = !cache[i].showing;
        return changed();
    }
    if (source.size() > 20000) return fail("shorter");
    const auto input = source.trimmed();
    if (input.isEmpty()) return fail("failed");

    request = {id, input, selection};
    const auto python = enginePython();
    const auto script = RuntimePaths::resource("bridge/translate.py");
    if (!QFileInfo(python).isExecutable() || !QFileInfo::exists(script)) return fail("setup");

    // One private, short-lived process per explicit request. No text in
    // arguments, environment variables, logs or persistent caches.
    auto *process = new QProcess(this);
    worker = process;
    process->setProcessEnvironment(RuntimePaths::environment());
    process->setStandardErrorFile(QProcess::nullDevice());
#ifdef Q_OS_UNIX
    QProcess::UnixProcessFlags flags = QProcess::UnixProcessFlag::CloseFileDescriptors;
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    flags |= QProcess::UnixProcessFlag::DisableCoreDumps;
#endif
    process->setUnixProcessParameters(flags);
#endif
    connect(process, &QProcess::started, this, [this] { timeout.start(90000); });
    connect(process, &QProcess::readyReadStandardOutput, this, [this] {
        buffer.append(worker->readAllStandardOutput());
        if (buffer.size() > maxBytes) fail("failed");
    });
    connect(process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        fail(error == QProcess::FailedToStart ? "setup" : "failed");
    });
    connect(process, &QProcess::finished, this, [this, selection](int code, QProcess::ExitStatus status) {
        if (code || status != QProcess::NormalExit) return fail("failed");
        complete(selection);
    });
    eventId = id;
    emit pendingChanged();
    if (worker != process) return;
    timeout.start(10000);
    process->start(python, {"-I", "-B", script});
    if (worker != process) return;
    const QJsonObject data{{"text", input}, {"target", target}};
    process->write(QJsonDocument(data).toJson(QJsonDocument::Compact));
    process->closeWriteChannel();
}

void Translations::complete(bool selection) {
    buffer.append(worker->readAllStandardOutput());
    if (buffer.size() > maxBytes) return fail("failed");
    const auto result = QJsonDocument::fromJson(buffer).object();
    const auto error = result["error"].toString();
    if (error == "setup" || error == "unavailable") return fail(error, result["language"].toString());
    const auto output = result["text"].toString();
    if (!error.isEmpty() || output.size() > maxResult || output.trimmed().isEmpty()) return fail("failed");
    if (selection) {
        cancel();
        return emit passage(output);
    }
    auto total = output.size();
    for (const auto &entry : std::as_const(cache)) total += entry.text.size();
    while (!cache.isEmpty() && (cache.size() >= 32 || total > maxCharacters))
        total -= cache.takeFirst().text.size();
    cache.append({eventId, target, output});
    cancel();
    changed();
}

QString Translations::targetName() const { return languageName(target); }

void Translations::install() {
    // This is the only network-capable translation operation. It runs only
    // after a separate Download click, with language codes and no note data.
    if (!offerSetup || worker || installer) return;
    auto python = enginePython();
    if (unavailable.isEmpty()) {
#ifdef Q_OS_WIN
        python = RuntimePaths::executable("python");
        if (!QFileInfo(python).isExecutable()) python = RuntimePaths::executable("python3");
#else
        python = RuntimePaths::executable("python3");
#endif
    }
    if (python.isEmpty() || !QFileInfo(python).isExecutable())
        return emit setupFinished(tr("Install Python 3 and try again."), false);
    const auto script = RuntimePaths::resource("feather-setup-translation");
    QStringList args{"-I", "-B", script};
    if (!unavailable.isEmpty()) args << "--models-only" << unavailable << target;
    const auto from = languageName(unavailable), to = targetName();
    installer = new QProcess(this);
    installer->setProcessEnvironment(RuntimePaths::environment());
    installer->setStandardInputFile(QProcess::nullDevice());
    installer->setStandardOutputFile(QProcess::nullDevice());
    installer->setStandardErrorFile(QProcess::nullDevice());
    auto finish = [this](const QString &message, bool success = false) {
        installer->disconnect(this);
        installer->deleteLater();
        installer = nullptr;
        emit installingChanged();
        emit setupFinished(message, success);
    };
    connect(installer, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) finish(tr("Couldn’t start the translation installer."));
    });
    connect(installer, &QProcess::finished, this, [finish, from, to](int code, QProcess::ExitStatus status) {
        if (status == QProcess::NormalExit && !code)
            finish(tr("Download complete. Press Ctrl+T to try again."), true);
        else if (status == QProcess::NormalExit && code == 2)
            finish(tr("No offline model is available for %1 to %2.").arg(from, to));
        else if (status == QProcess::NormalExit && code == 3)
            finish(tr("Install Python 3 with venv and pip, or install uv."));
        else finish(tr("Download failed. Check your connection and free space, then try again."));
    });
    emit installingChanged();
    installer->start(python, args);
}
