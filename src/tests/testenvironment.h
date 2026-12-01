/*
 * SPDX-FileCopyrightText: 2026 Sebastian Englbrecht
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtGlobal>

namespace TestEnvironment
{

/**
 * Gives the test an empty home of its own, removed when the test ends, and the English
 * locale, and runs it on platform. Tests can then run in parallel and leave the user's
 * configuration alone, and no test window takes the focus. To watch a test, pass
 * -platform wayland.
 *
 * Call from the static initMain() of the test class, which runs before the application exists.
 */
inline void isolate(const char *platform = "offscreen")
{
    static QTemporaryDir home;
    if (!home.isValid()) {
        qFatal("No temporary home: %s", qPrintable(home.errorString()));
    }
    qputenv("HOME", home.path().toUtf8());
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
