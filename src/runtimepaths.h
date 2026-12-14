#pragma once

#include <QCoreApplication>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>

namespace RuntimePaths {
// Release builds carry private helpers beside the reader. Resolve them by
// absolute path even when a file manager starts us in a different directory.
inline QString executable(const QString &name) {
#ifdef Q_OS_WIN
    const auto local = QCoreApplication::applicationDirPath() + "/" + name + ".exe";
#else
    const auto local = QCoreApplication::applicationDirPath() + "/" + name;
#endif
    if (QFileInfo(local).isExecutable()) return local;
#ifdef Q_OS_MACOS
    // Finder launches do not normally inherit the shell's Homebrew paths.
    const auto brew = QStandardPaths::findExecutable(name, {"/opt/homebrew/bin", "/usr/local/bin"});
    if (!brew.isEmpty()) return brew;
#endif
    const auto system = QStandardPaths::findExecutable(name);
    return system.isEmpty() ? local : system;
}

inline QString resource(const QString &relative) {
    const auto dir = QCoreApplication::applicationDirPath();
#ifdef Q_OS_MACOS
    const auto bundled = dir + "/../Resources/" + relative;
    if (QFileInfo::exists(bundled)) return bundled;
#endif
    const auto local = dir + "/" + relative;
    if (QFileInfo::exists(local)) return local;
    return dir + "/../share/feather-desktop/" + relative;
}

inline QProcessEnvironment environment() {
    auto env = QProcessEnvironment::systemEnvironment();
#ifndef Q_OS_LINUX
    // Helpers append feather-desktop/ to this path, matching Qt's
    // AppLocalDataLocation for the payment journal, settings and models.
    env.insert("XDG_DATA_HOME", QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
#endif
    return env;
}
}
