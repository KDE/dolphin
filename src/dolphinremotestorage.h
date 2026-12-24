/*
 * SPDX-FileCopyrightText: 2026 Sebastian Englbrecht
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef DOLPHINREMOTESTORAGE_H
#define DOLPHINREMOTESTORAGE_H

#include <KFileItem>
#include <kio_version.h>

namespace Dolphin
{
inline bool isOnRemoteStorage(const KFileItem &item)
{
#if KIO_VERSION >= QT_VERSION_CHECK(6, 32, 0)
    return item.isOnRemoteStorage();
#else
    return item.isSlow();
#endif
}
}

#endif
