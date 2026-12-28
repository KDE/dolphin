/*
 * SPDX-FileCopyrightText: 2026 Sebastian Englbrecht
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <QDir>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtGlobal>

namespace TestEnvironment
{

/**
 * Gives the test an empty home and temp folder of its own, removed when the test ends, and the English
 * locale, and runs it on platform. Tests can then run in parallel and leave the user's
 * configuration alone, and no test window takes the focus. To watch a test, pass
 * -platform wayland.
 *
 * Call from the static initMain() of the test class, which runs before the application exists.
 */
inline void isolate(const char *platform = "offscreen")
{
    static QTemporaryDir root;
    const QDir rootDir(root.path());
    if (!root.isValid() || !rootDir.mkdir(QStringLiteral("home")) || !rootDir.mkdir(QStringLiteral("tmp"))) {
        qFatal("No temporary home: %s", qPrintable(root.errorString()));
    }
    qputenv("HOME", rootDir.filePath(QStringLiteral("home")).toUtf8());
    for (const char *variable : {"TMPDIR", "TMP", "TEMP"}) {
        qputenv(variable, QDir::toNativeSeparators(rootDir.filePath(QStringLiteral("tmp"))).toUtf8());
    }
    // These would point next to the user's home again
    for (const char *variable : {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_STATE_HOME", "XDG_CACHE_HOME"}) {
        qunsetenv(variable);
    }
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    // Qt finds the configuration there without HOME
    QStandardPaths::setTestModeEnabled(true);
#endif
    // Tests compare user-visible strings, which must not depend on the machine's language
    qputenv("LANG", "C.UTF-8");
    qputenv("LANGUAGE", "en_US");
    qputenv("LC_ALL", "C.UTF-8");
    qputenv("QT_QPA_PLATFORM", platform);
}

} // namespace TestEnvironment
