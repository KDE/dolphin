/*
 * SPDX-FileCopyrightText: 2026 Méven Car <meven@kde.org>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "../itemactions/movetonewfolderitemaction.h"
#include "testenvironment.h"

#include <KFileItem>
#include <KFileItemListProperties>
#include <KIO/FileUndoManager>
#include <KIO/JobUiDelegateFactory>
#include <KJobUiDelegate>
#include <KNewFileMenu>
#include <KProtocolInfo>

#include <QAction>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QPointer>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace
{
class SilentJobUiDelegateFactory : public KIO::JobUiDelegateFactory
{
public:
    KJobUiDelegate *createDelegate() const override
    {
        return new KJobUiDelegate;
    }

    KJobUiDelegate *createDelegate(KJobUiDelegate::Flags flags, QWidget * /*window*/) const override
    {
        return new KJobUiDelegate(flags);
    }
};
}

class MoveToNewFolderItemActionTest : public QObject
{
    Q_OBJECT

public:
    static void initMain()
    {
        TestEnvironment::isolate();
    }

private Q_SLOTS:
    void offeredForFilesInAWritableFolder();
    void notOfferedInAReadOnlyFolder();
    void notOfferedForRecentlyUsedItems();
    void menuDeletedWhenDialogCanceled();
    void menuDeletedWhenFolderCreationFails();
    void menuDeletedWhenFolderCreated();

private:
    static KFileItemList createFiles(const QString &folder);
    static int actionCount(const KFileItemList &items);
};

KFileItemList MoveToNewFolderItemActionTest::createFiles(const QString &folder)
{
    KFileItemList items;
    for (const QString &name : {QStringLiteral("a.txt"), QStringLiteral("b.txt")}) {
        QFile file(folder + QLatin1Char('/') + name);
        if (!file.open(QIODevice::WriteOnly)) {
            QTest::qFail(qPrintable(QStringLiteral("Cannot create %1").arg(file.fileName())), __FILE__, __LINE__);
            return {};
        }
        items << KFileItem(QUrl::fromLocalFile(file.fileName()));
    }
    return items;
}

int MoveToNewFolderItemActionTest::actionCount(const KFileItemList &items)
{
    MoveToNewFolderItemAction plugin(nullptr);
    QWidget parentWidget;
    const QList<QAction *> actions = plugin.actions(KFileItemListProperties(items), &parentWidget);
    return actions.count();
}

void MoveToNewFolderItemActionTest::offeredForFilesInAWritableFolder()
{
    QTemporaryDir dir;
    QCOMPARE(actionCount(createFiles(dir.path())), 1);
}

void MoveToNewFolderItemActionTest::notOfferedInAReadOnlyFolder()
{
#ifdef Q_OS_WIN
    QSKIP("The permissions of a folder do not make it read-only on Windows.");
#endif
    QTemporaryDir dir;
    const KFileItemList items = createFiles(dir.path());
    QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner);
    auto restore = qScopeGuard([&dir]() {
        QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    });

    QCOMPARE(actionCount(items), 0);
}

void MoveToNewFolderItemActionTest::notOfferedForRecentlyUsedItems()
{
    if (!KProtocolInfo::isKnownProtocol(QStringLiteral("recentlyused"))) {
        QSKIP("The recentlyused worker is not installed.");
    }
    // Recently used items keep a recentlyused:/ url, with the file as their target.
    QTemporaryDir dir;
    KFileItemList items;
    const auto files = createFiles(dir.path());
    for (const KFileItem &file : files) {
        KIO::UDSEntry entry;
        entry.fastInsert(KIO::UDSEntry::UDS_NAME, file.name() + QStringLiteral("-1"));
        entry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, S_IFREG);
        entry.fastInsert(KIO::UDSEntry::UDS_TARGET_URL, file.url().toString());
        entry.fastInsert(KIO::UDSEntry::UDS_LOCAL_PATH, file.localPath());
        items << KFileItem(entry, QUrl(QStringLiteral("recentlyused:/")), false, true);
    }

    QCOMPARE(actionCount(items), 0);
}

void MoveToNewFolderItemActionTest::menuDeletedWhenDialogCanceled()
{
    QTemporaryDir dir;
    MoveToNewFolderItemAction plugin(nullptr);
    QWidget parentWidget;
    const QList<QAction *> actions = plugin.actions(KFileItemListProperties(createFiles(dir.path())), &parentWidget);
    QCOMPARE(actions.count(), 1);

    actions.first()->trigger();

    QPointer<KNewFileMenu> menu;
    QPointer<QDialog> dialog;
    QTRY_VERIFY((menu = parentWidget.findChild<KNewFileMenu *>()) != nullptr);
    QTRY_VERIFY((dialog = parentWidget.findChild<QDialog *>()) != nullptr);

    dialog->reject();

    QTRY_VERIFY(menu.isNull());
}

void MoveToNewFolderItemActionTest::menuDeletedWhenFolderCreationFails()
{
    SilentJobUiDelegateFactory silentFactory;
    KIO::JobUiDelegateFactory *previousFactory = KIO::defaultJobUiDelegateFactory();
    KIO::setDefaultJobUiDelegateFactory(&silentFactory);
    auto restoreFactory = qScopeGuard([previousFactory]() {
        KIO::setDefaultJobUiDelegateFactory(previousFactory);
    });

    QTemporaryDir dir;
    MoveToNewFolderItemAction plugin(nullptr);
    QWidget parentWidget;
    const QList<QAction *> actions = plugin.actions(KFileItemListProperties(createFiles(dir.path())), &parentWidget);
    QCOMPARE(actions.count(), 1);

    actions.first()->trigger();

    QPointer<KNewFileMenu> menu;
    QPointer<QDialog> dialog;
    QTRY_VERIFY((menu = parentWidget.findChild<KNewFileMenu *>()) != nullptr);
    QTRY_VERIFY((dialog = parentWidget.findChild<QDialog *>()) != nullptr);

    auto *lineEdit = dialog->findChild<QLineEdit *>();
    QVERIFY(lineEdit);
    // Create the folder behind the dialog's back so KIO::mkdir fails with ERR_DIR_ALREADY_EXIST.
    QVERIFY(QDir(dir.path()).mkdir(lineEdit->text()));

    dialog->accept();

    QTRY_VERIFY(menu.isNull());
    QVERIFY(QFile::exists(dir.path() + QStringLiteral("/a.txt")));
    QVERIFY(QFile::exists(dir.path() + QStringLiteral("/b.txt")));
}

void MoveToNewFolderItemActionTest::menuDeletedWhenFolderCreated()
{
    QTemporaryDir dir;
    MoveToNewFolderItemAction plugin(nullptr);
    QWidget parentWidget;
    const QList<QAction *> actions = plugin.actions(KFileItemListProperties(createFiles(dir.path())), &parentWidget);
    QCOMPARE(actions.count(), 1);

    actions.first()->trigger();

    QPointer<KNewFileMenu> menu;
    QPointer<QDialog> dialog;
    QTRY_VERIFY((menu = parentWidget.findChild<KNewFileMenu *>()) != nullptr);
    QTRY_VERIFY((dialog = parentWidget.findChild<QDialog *>()) != nullptr);

    auto *lineEdit = dialog->findChild<QLineEdit *>();
    QVERIFY(lineEdit);
    const QString createdFolderPath = dir.path() + QLatin1Char('/') + lineEdit->text();

    QSignalSpy recordingFinishedSpy(KIO::FileUndoManager::self(), &KIO::FileUndoManager::jobRecordingFinished);
    dialog->accept();

    QTRY_VERIFY(menu.isNull());
    // The move job must not outlive the test.
    QTRY_VERIFY(!recordingFinishedSpy.isEmpty()
                && recordingFinishedSpy.last().first().value<KIO::FileUndoManager::CommandType>() == KIO::FileUndoManager::Move);
    QVERIFY(QFile::exists(createdFolderPath + QStringLiteral("/a.txt")));
    QVERIFY(QFile::exists(createdFolderPath + QStringLiteral("/b.txt")));
}

QTEST_MAIN(MoveToNewFolderItemActionTest)

#include "movetonewfolderitemactiontest.moc"
