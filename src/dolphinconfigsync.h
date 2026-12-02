/*
 * SPDX-FileCopyrightText: 2026 Méven Car <meven@kde.org>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef DOLPHINCONFIGSYNC_H
#define DOLPHINCONFIGSYNC_H

#include <KConfigBase>
#include <kconfig_version.h>

namespace Dolphin
{
// Writes the pending changes of config to disk before returning.
inline bool syncConfig(KConfigBase &config)
{
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
    return config.syncNow();
#else
    return config.sync();
#endif
}
}

#endif
