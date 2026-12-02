/*
 * SPDX-FileCopyrightText: 2015 Ashish Bansal <bansal.ashish096@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef GLOBAL_H
#define GLOBAL_H

#include <QList>
#include <QUrl>
#include <QWidget>

#include <utility>

class KConfigGroup;
class OrgKdeDolphinMainWindowInterface;

namespace Dolphin
{
QList<QUrl> validateUris(const QStringList &uriList);

/**
 * Returns the home url which is defined in General Settings
 */
QUrl homeUrl();

enum class OpenNewWindowFlag {
    None = 0,
    Select = 1 << 1
};
Q_DECLARE_FLAGS(OpenNewWindowFlags, OpenNewWindowFlag)

/**
 * Opens a new Dolphin window
 */
void openNewWindow(const QList<QUrl> &urls = {}, QWidget *window = nullptr, const OpenNewWindowFlags &flags = OpenNewWindowFlag::None);

/**
 * Attaches URLs to an existing Dolphin instance if possible.
 * If @p preferredService is a valid dbus service, it will be tried first.
 * @p preferredService needs to support the org.kde.dolphin.MainWindow dbus interface with the /dolphin/Dolphin_1 path.
 * Returns true if the URLs were successfully attached.
 */
bool attachToExistingInstance(const QList<QUrl> &inputUrls, bool openFiles, bool splitView, const QString &preferredService, const QString &activationToken);

/**
 * Returns the number of registered GUI Dolphin instances including this process if registered.
 * Does not call the instances which may not be processing D-Bus requests yet.
 */
qsizetype dolphinGuiInstanceCount();

/**
 * Returns a QVector with all GUI-capable Dolphin instances
 */
QVector<std::pair<QSharedPointer<OrgKdeDolphinMainWindowInterface>, QStringList>> dolphinGuiInstances(const QString &preferredService = QString());

std::pair<QString, Qt::SortOrder> sortOrderForUrl(QUrl &url);

/**
 * TODO: Use global KDE spacings instead of Dolphin-specific ones once we have them.
 */
constexpr int VERTICAL_SPACER_HEIGHT = 12;
constexpr int LAYOUT_SPACING_SMALL = 4;
}

enum Animated {
    WithAnimation,
    WithoutAnimation
};

class GlobalConfig : public QObject
{
    Q_OBJECT

public:
    GlobalConfig() = delete;

    /**
     * @return a value from the global KDE config that should be
     *         multiplied with every animation duration once.
     *         0.0 is returned if animations are globally turned off.
     *         1.0 is the default value.
     */
    static double animationDurationFactor();

private:
    static void updateAnimationDurationFactor(const KConfigGroup &group, const QByteArrayList &names);

private:
    static double s_animationDurationFactor;
};

#endif // GLOBAL_H
