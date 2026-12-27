/*
 * SPDX-FileCopyrightText: 2024 Ahmet Hakan Çelik <mail@ahakan.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "movetonewfolderitemaction.h"

#include <KFileItem>
#include <KIO/CopyJob>
#include <KIO/FileUndoManager>
#include <KIO/JobUiDelegate>
#include <KJobWidgets>
#include <KLocalizedString>
#include <KNewFileMenu>
#include <KPluginFactory>
#include <KProtocolManager>

#include <QUrl>

K_PLUGIN_CLASS_WITH_JSON(MoveToNewFolderItemAction, "movetonewfolderitemaction.json")

namespace
{
/** Deletes itself once the folder was created, could not be created, or the dialog was canceled. */
class MoveToNewFolderMenu : public KNewFileMenu
{
public:
    explicit MoveToNewFolderMenu(QObject *parent)
        : KNewFileMenu(parent)
    {
        connect(this, &KNewFileMenu::directoryCreationRejected, this, &QObject::deleteLater);
    }

protected:
    void slotResult(KJob *job) override
    {
        KNewFileMenu::slotResult(job);
        deleteLater();
    }
};
}

MoveToNewFolderItemAction::MoveToNewFolderItemAction(QObject *parent)
    : KAbstractFileItemActionPlugin(parent)
{
}

QList<QAction *> MoveToNewFolderItemAction::actions(const KFileItemListProperties &fileItemInfos, QWidget *parentWidget)
{
    const KFileItemList &selectedItems = fileItemInfos.items();

    if (selectedItems.isEmpty()) {
        return {};
    }

    if (selectedItems.size() == 1 && selectedItems[0].isDir()) {
        // skip single directory like the current working directory
        return {};
    }

    // Not for the items of recentlyused:/, or of a folder that is not writable.
    if (!fileItemInfos.supportsMoving()) {
        return {};
    }

    const QUrl selectedFileDirPath = selectedItems.at(0).url().adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
    if (!KProtocolManager::supportsMakeDir(selectedFileDirPath)) {
        return {};
    }

    QAction *createFolderFromSelected = new QAction(i18nc("@action:inmenu", "Move to New Folder…"), parentWidget);
    createFolderFromSelected->setIcon(QIcon::fromTheme(QStringLiteral("folder-new")));
    connect(createFolderFromSelected, &QAction::triggered, this, [=, this]() {
        auto newFileMenu = new MoveToNewFolderMenu(parentWidget);
        newFileMenu->setWorkingDirectory(selectedFileDirPath);

        connect(newFileMenu, &KNewFileMenu::directoryCreated, this, [=](const QUrl &createdUrl) {
            KIO::CopyJob *job = KIO::move(selectedItems.urlList(), createdUrl);
            KJobWidgets::setWindow(job, parentWidget);
            KIO::FileUndoManager::self()->recordCopyJob(job);
        });
        newFileMenu->createDirectory();
    });

    return {createFolderFromSelected};
}

#include "movetonewfolderitemaction.moc"

#include "moc_movetonewfolderitemaction.cpp"
