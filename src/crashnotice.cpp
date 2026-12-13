#include "crashnotice.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>

#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <unistd.h>

namespace {
// Prepared once before starting workers. Never touch Qt, the allocator, log
// buffers, account keys or the current view from a fatal signal handler.
char marker[PATH_MAX];
char build[96];
size_t length = 0;
void capture(int number) {
    const auto fd = ::open(marker, O_WRONLY | O_CLOEXEC | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (fd >= 0) {
        const unsigned char code = number;
        if (::write(fd, &code, 1) == 1) {
            const auto written = ::write(fd, build, length);
            (void)written;
        }
        ::close(fd);
    }
    // SA_RESETHAND restored the original default disposition. Preserve the
    // normal exit status and the system's own crash reporting.
    ::raise(number);
}
}
#endif

// Two crashes can have the same signal and build. Keep their local drafts
// distinct without including a timestamp in the public report.
static QString recordId(const QFile &file, const QByteArray &record) {
    const auto modified = QFileInfo(file).lastModified().toMSecsSinceEpoch();
    return QString::fromLatin1(QCryptographicHash::hash(
        record + "/" + QByteArray::number(modified), QCryptographicHash::Sha256).toHex());
}

CrashNotice::CrashNotice() {
#ifdef Q_OS_LINUX
    const auto folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (folder.isEmpty() || !QDir().mkpath(folder)) return;
    path = QDir(folder).filePath("previous-crash");
    const auto name = QFile::encodeName(path);
    const auto versions = QCoreApplication::applicationVersion().toLatin1() + " " + qVersion();
    if (size_t(name.size()) >= sizeof marker || size_t(versions.size()) >= sizeof build) return;
    const QFileInfo info(path);
    if (info.exists() && info.isFile() && !info.isSymLink() && info.size() <= 96) {
        QFile file(path);
        const auto record = file.open(QFile::ReadOnly) ? file.read(96) : QByteArray{};
        static const QRegularExpression allowed(R"(\A(\d+\.\d+\.\d+) (\d+\.\d+\.\d+)\z)");
        const auto match = allowed.match(QString::fromLatin1(record.mid(1)));
        if (match.hasMatch()) {
            identity = recordId(file, record);
            previous = QStringLiteral("Signal %1\nFeather Desktop %2\nQt %3 · Linux")
                .arg(int(record.at(0))).arg(match.captured(1), match.captured(2));
        } else if (!qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) file.remove();
    }
    if (qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) return;
    qstrncpy(marker, name.constData(), sizeof marker);
    length = versions.size();
    qstrncpy(build, versions.constData(), sizeof build);
    struct sigaction action{};
    action.sa_handler = capture;
    action.sa_flags = SA_RESETHAND;
    sigemptyset(&action.sa_mask);
    for (const int number : {SIGABRT, SIGSEGV, SIGBUS, SIGILL, SIGFPE}) {
        struct sigaction current{};
        if (::sigaction(number, nullptr, &current) == 0 && current.sa_handler == SIG_DFL)
            ::sigaction(number, &action, nullptr);
    }
#endif
}

void CrashNotice::dismiss() {
    if (previous.isEmpty()) return;
    QFile file(path);
    if (!QFileInfo(path).isSymLink() && file.open(QFile::ReadOnly) && recordId(file, file.read(97)) == identity)
        file.remove();
    identity.clear();
    previous.clear();
    emit changed();
}
