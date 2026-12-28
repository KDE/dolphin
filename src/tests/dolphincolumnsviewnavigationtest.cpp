/*
 * SPDX-FileCopyrightText: 2026 Sebastian Englbrecht
 * SPDX-FileCopyrightText: 2026 Méven Car <meven@kde.org>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "dolphincolumnsviewtestbase.h"

#include "dolphin_columnsmodesettings.h"
#include "dolphin_detailsmodesettings.h"
#include "dolphin_generalsettings.h"
#include "dolphin_iconsmodesettings.h"
#include "kitemviews/kfileitemmodel.h"
#include "kitemviews/kitemlistcontainer.h"
#include "kitemviews/kitemlistcontroller.h"
#include "kitemviews/kitemlistselectionmanager.h"
#include "testdir.h"
#include "views/dolphincolumnpane.h"
#include "views/dolphincolumnsview.h"
#include "views/dolphinitemlistview.h"
#include "views/viewproperties.h"
#include "views/zoomlevelinfo.h"

#include <KProtocolManager>

#include <QCoreApplication>
#include <QCursor>
#include <QDBusConnection>
#include <QDir>
#include <QGraphicsSceneDragDropEvent>
#include <QGraphicsView>
#include <QLineEdit>
#include <QMimeData>
#include <QPointer>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTest>
#include <QVBoxLayout>

/**
 * How the user moves through the columns: keys, clicks, drag and drop, and the url.
 */
class DolphinColumnsViewNavigationTest : public DolphinColumnsViewTestBase
{
    Q_OBJECT

private Q_SLOTS:
    void testInitialState();
    void testColumnCountAfterNavigation();
    void testPopAfterNavigation();
    void testKeyRight_opensChild();
    void testKeyRight_fileDoesNotOpen();
    void testKeyLeft_activatesParent();
    void testEnteringAColumnReportsItsSelection();
    void testKeyLeft_atFirstColumn();
    void testUrlUpdatesOnNavigation();
    void testSetUrl_rebuildsColumns();
    void testKeyReturn_fileEmitsItemActivated();
    void testKeyReturn_directoryOpensChild();
    void testKeyReturn_opensEverySelectedItem();
    void testCtrlOrShiftOpensAFolderElsewhere_data();
    void testCtrlOrShiftOpensAFolderElsewhere();
    void testKeyReturn_doesNotReloadAlreadyOpenChild();
    void testShiftRight_navigatesBetweenColumns();
    void testCtrlRight_navigatesBetweenColumns();
    void testDirectorySelectionOpensChildOnce();
    void testMouseClickOnDirectoryOpensChildOnce();
    void testActivatingADirectoryStaysInItsColumn();
    void testMouseClickOnNotCurrentDirectoryOpensChild();
    void testRightClickKeepsTheChildColumns();
    void testMouseClickOnAFileDropsTheColumnsAfterIt();
    void testDraggingAFileLeavesTheColumnsOpen();
    void testPressingAFolderLeavesTheColumnsOpen();
    void testDroppingAFolderIntoTheNextColumnSelectsIt();
    void testDroppingIntoAnEarlierColumnKeepsTheColumnsOpen();
    void testAFolderOpensUnderADrag();
    void testTheUrlIsTheSelectedFolder();
    void testSetUrlActivatesAnOpenColumn();
    void testSetUrlOpensTheColumnsDownToADescendant();
    void testEnteringAColumnShowsTheFirstFolder();
    void testTheColumnLeftActiveAfterAClosedOneStillWorks();
    void testSpaceIsAShortcutWhenAColumnHasTheFocus();
    void testActivatingAnotherColumnKeepsWhatTheUserWasDoing();
    void testAPlaceIsTheFirstColumn();
    void testTheViewStateReopensTheColumns();
    void testTheViewStateKeepsTheUrlBeforeTheLastColumn();
    void testChangingTheUrlLeavesTheFocusOutsideTheView();
    void testGoingUpKeepsTheFolderLeftCurrent();
    void testGoingUpShowsTheColumnOfTheUrl();
    void testClickingEmptySpaceClosesTheColumnsAfterIt();
    void testAnArchiveOpensAsAFolder();
    void testEscape_clearsSelection();
    void testHomeEnd_withinColumn();
    void testBackButton_emitsGoBack();
    void testForwardButton_emitsGoForward();
};

void DolphinColumnsViewNavigationTest::testInitialState()
{
    QVERIFY(m_view->columnCount() >= 1);
    QVERIFY(m_view->activeColumnIndex() >= 0);
    QVERIFY(m_view->activeColumnIndex() < m_view->columnCount());

    auto *rootPane = m_view->columnAt(0);
    QVERIFY(rootPane);
    QVERIFY(rootPane->model()->count() == 4); // alpha, beta, gamma, single-file.txt
}

void DolphinColumnsViewNavigationTest::testColumnCountAfterNavigation()
{
    activateColumn(0);
    selectItemInColumn(0, "beta");

    navigateRight();

    QVERIFY(m_view->columnCount() > 1);
    QVERIFY(m_view->activeColumnIndex() >= 1);
}

void DolphinColumnsViewNavigationTest::testPopAfterNavigation()
{
    activateColumn(0);
    selectItemInColumn(0, "alpha");
    navigateRight();

    QVERIFY(m_view->columnCount() >= 2);
    QVERIFY(m_view->activeColumnIndex() >= 1);

    navigateLeft();
    QCOMPARE(m_view->activeColumnIndex(), 0);
}

void DolphinColumnsViewNavigationTest::testKeyRight_opensChild()
{
    activateColumn(0);
    selectItemInColumn(0, "beta");
    navigateRight();

    QVERIFY(m_view->activeColumnIndex() >= 1);
    auto *childPane = m_view->columnAt(m_view->activeColumnIndex());
    QVERIFY(childPane);
    QVERIFY(childPane->dirUrl().path().contains("beta"));
}

void DolphinColumnsViewNavigationTest::testKeyRight_fileDoesNotOpen()
{
    activateColumn(0);
    selectItemInColumn(0, "single-file.txt");

    const int before = m_view->columnCount();
    sendKeyToActivePane(Qt::Key_Right);
    // Pressing Right on a file opens no child column. The handler runs
    // synchronously, so flushing pending events is enough to confirm that the
    // column count does not change.
    QCoreApplication::processEvents();

    QCOMPARE(m_view->columnCount(), before);
}

void DolphinColumnsViewNavigationTest::testKeyLeft_activatesParent()
{
    activateColumn(0);
    selectItemInColumn(0, "alpha");
    navigateRight();
    QVERIFY(m_view->activeColumnIndex() >= 1);

    navigateLeft();
    QCOMPARE(m_view->activeColumnIndex(), 0);
}

void DolphinColumnsViewNavigationTest::testEnteringAColumnReportsItsSelection()
{
    // Right selects the first item of the next column before it activates that column, and that
    // folder becomes the url. The Information panel clears its selection on urlChanged(), so the
    // selection of the column must be reported after the url of the view changes.
    activateColumn(0);
    selectItemInColumn(0, "alpha");
    QTest::qWait(400); // UNAVOIDABLE: the selection of alpha is reported on a timer, let it go first
    QStringList signalOrder;
    QObject connectionContext;
    connect(m_view, &DolphinView::urlChanged, &connectionContext, [&signalOrder](const QUrl &url) {
        signalOrder << QStringLiteral("url ") + url.fileName();
    });
    connect(m_view, &DolphinView::selectionChanged, &connectionContext, [&signalOrder](const KFileItemList &selection) {
        signalOrder << QStringLiteral("selection ") + (selection.count() == 1 ? selection.first().name() : QString::number(selection.count()));
    });

    navigateRight();
    QCOMPARE(m_view->activeColumnIndex(), 1);
    QTRY_VERIFY(signalOrder.contains(QStringLiteral("url alpha-child")));
    QTRY_COMPARE(signalOrder.last(), QStringLiteral("selection alpha-child"));
    QVERIFY(signalOrder.lastIndexOf(QStringLiteral("url alpha-child")) < signalOrder.lastIndexOf(QStringLiteral("selection alpha-child")));
    disconnect(m_view, nullptr, this, nullptr);
}

void DolphinColumnsViewNavigationTest::testKeyLeft_atFirstColumn()
{
    activateColumn(0);
    navigateLeft();

    QCOMPARE(m_view->activeColumnIndex(), 0);
    QVERIFY(m_view->columnCount() >= 1);
}

void DolphinColumnsViewNavigationTest::testUrlUpdatesOnNavigation()
{
    activateColumn(0);

    selectItemInColumn(0, "beta");
    navigateRight();

    QVERIFY(m_view->url().path().contains("beta"));
}

void DolphinColumnsViewNavigationTest::testSetUrl_rebuildsColumns()
{
    // A url that sits under none of the open columns has no column to keep, so the view starts
    // again from that url. A url under an open column extends the columns instead, which
    // testSetUrlOpensTheColumnsDownToADescendant covers.
    TestDir otherDir;
    otherDir.createDir("other-child");

    m_view->setUrl(otherDir.url());
    waitForStableState();

    QVERIFY(m_view->columnCount() >= 1);
    QCOMPARE(m_view->columnAt(0)->dirUrl().adjusted(QUrl::StripTrailingSlash), otherDir.url().adjusted(QUrl::StripTrailingSlash));
}

void DolphinColumnsViewNavigationTest::testKeyReturn_fileEmitsItemActivated()
{
    activateColumn(0);
    selectItemInColumn(0, "single-file.txt");

    QSignalSpy spy(m_view, &DolphinView::itemActivated);
    sendKeyToActivePane(Qt::Key_Return);

    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).value<KFileItem>().name(), QStringLiteral("single-file.txt"));
}

void DolphinColumnsViewNavigationTest::testKeyReturn_directoryOpensChild()
{
    activateColumn(0);
    selectItemInColumn(0, "beta");

    QSignalSpy spy(m_view, &DolphinView::itemActivated);
    QSignalSpy loadSpy(m_view, &DolphinView::directoryLoadingCompleted);
    sendKeyToActivePane(Qt::Key_Return);
    QTRY_VERIFY_WITH_TIMEOUT(loadSpy.count() > 0 || m_view->activeColumnIndex() >= 1, 5000);

    QCOMPARE(spy.count(), 0);
    QVERIFY(m_view->activeColumnIndex() >= 1);
}

void DolphinColumnsViewNavigationTest::testCtrlOrShiftOpensAFolderElsewhere_data()
{
    QTest::addColumn<Qt::KeyboardModifier>("modifier");
    QTest::newRow("Ctrl, a new tab") << Qt::ControlModifier;
    QTest::newRow("Shift, a new window") << Qt::ShiftModifier;
}

void DolphinColumnsViewNavigationTest::testCtrlOrShiftOpensAFolderElsewhere()
{
    // As in the other view modes, a folder activated with Ctrl or Shift is handed to the view
    // container, which opens it in a new tab or window. The columns stay as they are.
    QFETCH(Qt::KeyboardModifier, modifier);
    selectItemInColumn(0, QStringLiteral("beta"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    auto *pane = m_view->columnAt(0);
    const int betaIndex = indexOfName(pane, QStringLiteral("beta"));

    QSignalSpy spy(m_view, &DolphinView::itemActivated);
    QTest::keyClick(pane->container()->viewport(), Qt::Key_Return, modifier);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 5000);
    QCOMPARE(spy.at(0).at(0).value<KFileItem>().name(), QStringLiteral("beta"));

    // A double click activates the item with the modifier still held.
    QTest::keyPress(pane->container()->viewport(), modifier == Qt::ControlModifier ? Qt::Key_Control : Qt::Key_Shift, modifier);
    QVERIFY(QGuiApplication::keyboardModifiers() & modifier);
    Q_EMIT pane->controller()->itemActivated(betaIndex);
    QTest::keyRelease(pane->container()->viewport(), modifier == Qt::ControlModifier ? Qt::Key_Control : Qt::Key_Shift);
    QCOMPARE(spy.count(), 2);

    QCOMPARE(m_view->activeColumnIndex(), 0);
    QCOMPARE(m_view->columnCount(), 2);
}

void DolphinColumnsViewNavigationTest::testKeyReturn_opensEverySelectedItem()
{
    // As in the other view modes, Return opens the whole selection, not only the current item.
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    activateColumn(1);
    selectItemInColumn(1, QStringLiteral("file1.txt"));
    // Added to the selection without moving the current item, as a Ctrl+click does.
    auto *selectionManager = m_view->columnAt(1)->controller()->selectionManager();
    selectionManager->setSelected(indexOfName(m_view->columnAt(1), QStringLiteral("file2.txt")), 1, KItemListSelectionManager::Select);
    QCOMPARE(selectionManager->selectedItems().count(), 2);

    QSignalSpy itemActivated(m_view, &DolphinView::itemActivated);
    QSignalSpy itemsActivated(m_view, &DolphinView::itemsActivated);
    sendKeyToActivePane(Qt::Key_Return);

    QCOMPARE(itemActivated.count(), 0);
    QCOMPARE(itemsActivated.count(), 1);
    QStringList names;
    const auto activatedItems = itemsActivated.first().first().value<KFileItemList>();
    for (const KFileItem &item : activatedItems) {
        names << item.name();
    }
    names.sort();
    QCOMPARE(names, QStringList({QStringLiteral("file1.txt"), QStringLiteral("file2.txt")}));
}

void DolphinColumnsViewNavigationTest::testKeyReturn_doesNotReloadAlreadyOpenChild()
{
    activateColumn(0);
    selectItemInColumn(0, "beta");

    // First Return opens beta's child column.
    sendKeyToActivePane(Qt::Key_Return);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->activeColumnIndex() >= 1, 5000);

    const int childCol = m_view->activeColumnIndex();
    DolphinColumnPane *childBefore = m_view->columnAt(childCol);
    QVERIFY(childBefore);
    const QUrl childUrl = childBefore->dirUrl();

    // Pressing Return again on the same folder should step into the existing
    // child column, not tear it down and reload it.
    activateColumn(0);
    selectItemInColumn(0, "beta");
    sendKeyToActivePane(Qt::Key_Return);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->activeColumnIndex(), childCol, 5000);

    QCOMPARE(m_view->columnAt(childCol), childBefore);
    QCOMPARE(m_view->columnAt(childCol)->dirUrl(), childUrl);
}

void DolphinColumnsViewNavigationTest::testShiftRight_navigatesBetweenColumns()
{
    activateColumn(0);
    selectItemInColumn(0, "beta");

    QSignalSpy loadSpy(m_view, &DolphinView::directoryLoadingCompleted);
    sendKeyToActivePane(Qt::Key_Right, Qt::ShiftModifier);
    QTRY_VERIFY_WITH_TIMEOUT(loadSpy.count() > 0 || m_view->activeColumnIndex() >= 1, 5000);

    QVERIFY(m_view->activeColumnIndex() >= 1);
}

void DolphinColumnsViewNavigationTest::testCtrlRight_navigatesBetweenColumns()
{
    activateColumn(0);
    selectItemInColumn(0, "beta");

    QSignalSpy loadSpy(m_view, &DolphinView::directoryLoadingCompleted);
    sendKeyToActivePane(Qt::Key_Right, Qt::ControlModifier);
    QTRY_VERIFY_WITH_TIMEOUT(loadSpy.count() > 0 || m_view->activeColumnIndex() >= 1, 5000);

    QVERIFY(m_view->activeColumnIndex() >= 1);
}

void DolphinColumnsViewNavigationTest::testAnArchiveOpensAsAFolder()
{
    // The mime type of a listed item is determined lazily, and an archive whose type is not known
    // yet reads as a plain file.
    if (KProtocolManager::protocolForArchiveMimetype(QStringLiteral("application/zip")).isEmpty()) {
        QSKIP("No KIO worker opens zip archives here");
    }
    GeneralSettings::setBrowseThroughArchives(true);

    // An empty zip archive: the end of central directory record alone.
    QByteArray emptyZip("PK\x05\x06", 4);
    emptyZip.append(18, '\0');
    m_testDir->createFile(QStringLiteral("archive.zip"), emptyZip);

    const KFileItem archive(urlOf(QStringLiteral("archive.zip")));
    QVERIFY(archive.isFile());
    QVERIFY(!archive.isMimeTypeKnown());

    QCOMPARE(DolphinColumnPane::folderUrlFor(archive).scheme(), QStringLiteral("zip"));

    GeneralSettings::setBrowseThroughArchives(false);
    QVERIFY(DolphinColumnPane::folderUrlFor(archive).isEmpty());
}

void DolphinColumnsViewNavigationTest::testEscape_clearsSelection()
{
    auto *pane = m_view->columnAt(m_view->activeColumnIndex());
    auto *selectionManager = pane->controller()->selectionManager();

    selectionManager->setSelected(0, 1, KItemListSelectionManager::Select);
    QVERIFY(selectionManager->hasSelection());

    sendKeyToActivePane(Qt::Key_Escape);
    QVERIFY(!selectionManager->hasSelection());
}

void DolphinColumnsViewNavigationTest::testHomeEnd_withinColumn()
{
    activateColumn(0);

    auto *pane = m_view->columnAt(0);
    auto *selectionManager = pane->controller()->selectionManager();
    QVERIFY(pane->model()->count() >= 3);

    selectionManager->setCurrentItem(2);
    QCOMPARE(selectionManager->currentItem(), 2);

    sendKeyToActivePane(Qt::Key_Home);
    QCOMPARE(selectionManager->currentItem(), 0);

    sendKeyToActivePane(Qt::Key_End);
    QCOMPARE(selectionManager->currentItem(), pane->model()->count() - 1);
}

void DolphinColumnsViewNavigationTest::testBackButton_emitsGoBack()
{
    QSignalSpy spy(m_view, &DolphinView::goBackRequested);

    // Emit mouseButtonPressed directly because QGraphicsView does not
    // forward back/forward mouse buttons to the graphics scene.
    auto *pane = m_view->columnAt(m_view->activeColumnIndex());
    Q_EMIT pane->controller()->mouseButtonPressed(0, Qt::BackButton);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 5000);
}

void DolphinColumnsViewNavigationTest::testForwardButton_emitsGoForward()
{
    QSignalSpy spy(m_view, &DolphinView::goForwardRequested);

    auto *pane = m_view->columnAt(m_view->activeColumnIndex());
    Q_EMIT pane->controller()->mouseButtonPressed(0, Qt::ForwardButton);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 5000);
}

void DolphinColumnsViewNavigationTest::testDirectorySelectionOpensChildOnce()
{
    // Selecting a directory in the active, focused column changes both the
    // current item and the selection. Verify that the child column is opened
    // once, shows the right folder, does not reload, and is not torn down and
    // rebuilt.
    activateColumn(0);
    auto *rootContainer = m_view->columnAt(0)->container();
    rootContainer->setFocus();
    if (!QTest::qWaitFor(
            [&]() {
                return rootContainer->hasFocus();
            },
            1000)) {
        QSKIP("Could not give keyboard focus to the column in this environment");
    }

    // "beta" is a directory and not the auto-selected first item.
    QSignalSpy loadSpy(m_view, &DolphinView::directoryLoadingCompleted);
    selectItemInColumn(0, "beta");

    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QCOMPARE(m_view->columnAt(1)->dirUrl().fileName(), QStringLiteral("beta"));

    // Let any queued re-open/auto-select settle, then confirm the child column
    // is the same object (not rebuilt) and beta was loaded only once.
    auto *childPane = m_view->columnAt(1);
    QTRY_VERIFY_WITH_TIMEOUT(loadSpy.count() >= 1, 5000);
    // Settle briefly to confirm no second reload is queued; there is no signal for an event not happening.
    QTest::qWait(300); // UNAVOIDABLE: no signal for the absence of a reload
    QCOMPARE(m_view->columnCount(), 2);
    QCOMPARE(m_view->columnAt(1), childPane);
    // beta is loaded exactly once: no double pop-and-rebuild of the child column.
    QCOMPARE(loadSpy.count(), 1);
}

void DolphinColumnsViewNavigationTest::testMouseClickOnDirectoryOpensChildOnce()
{
    // A left-click opens the child of the *current* item (handleMouseButtonPressed).
    // openChild() then calls setActiveChildUrl() on the parent, which changes the
    // parent's selection and re-emits selectionChanged. Without the m_blockNavigation
    // guard on that handler this re-enters openChild() before the first call has
    // appended its column, so both calls see no child and build one each - two
    // columns for the same folder. Verify exactly one child column is created.
    activateColumn(0);
    auto *pane = m_view->columnAt(0);
    auto *selectionManager = pane->controller()->selectionManager();

    const int betaIndex = indexOfName(pane, QStringLiteral("beta"));
    QVERIFY(betaIndex >= 0);

    // Make "beta" the current item without opening its child yet. During a real
    // click the mouse button is held, so slotActiveSelectionChanged()'s
    // "mouseButtons() == NoButton" guard suppresses it and only
    // handleMouseButtonPressed() opens the child. Offscreen there is no held
    // button, so block signals while seeding the current item to reproduce that
    // precondition (current == beta, no child column, selection differs from it).
    selectionManager->blockSignals(true);
    selectionManager->clearSelection();
    selectionManager->setCurrentItem(betaIndex);
    selectionManager->blockSignals(false);

    // Simulate a left-click on the already-current "beta". This opens exactly one
    // child column showing "beta"; the re-entrancy bug would open a second.
    clickItem(pane, betaIndex);

    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QCOMPARE(m_view->columnAt(1)->dirUrl().fileName(), QStringLiteral("beta"));

    // Let any queued re-entrant open settle, then confirm still exactly one child.
    QTest::qWait(100); // UNAVOIDABLE: no signal for the absence of a re-entrant open
    QCOMPARE(m_view->columnCount(), 2);
    QCOMPARE(m_view->columnAt(1)->dirUrl().fileName(), QStringLiteral("beta"));
}

// Activating a folder shows it in the next column but leaves the selection on the folder itself.
// Moving into that column is the Right arrow's job, see
// testKeyRight_opensChild().
void DolphinColumnsViewNavigationTest::testActivatingADirectoryStaysInItsColumn()
{
    activateColumn(0);
    selectItemInColumn(0, "beta");

    // Selecting the folder already opens the column that previews it.
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QCOMPARE(m_view->columnAt(1)->dirUrl().fileName(), QStringLiteral("beta"));
    QTRY_VERIFY(m_view->columnAt(1)->model()->count() > 0);

    auto *pane = m_view->columnAt(0);
    const int betaIndex = indexOfName(pane, QStringLiteral("beta"));
    QVERIFY(betaIndex >= 0);

    // What a click or a double click reaches, depending on the single click setting.
    QVERIFY(QMetaObject::invokeMethod(pane, "slotItemActivated", Qt::DirectConnection, Q_ARG(int, betaIndex)));
    QCoreApplication::processEvents();

    QCOMPARE(m_view->activeColumnIndex(), 0);
    QVERIFY(!m_view->columnAt(1)->controller()->selectionManager()->hasSelection());

    // The column the selection opened is reused rather than torn down and built again.
    QCOMPARE(m_view->columnCount(), 2);
    QCOMPARE(m_view->columnAt(1)->dirUrl().fileName(), QStringLiteral("beta"));
}

void DolphinColumnsViewNavigationTest::testMouseClickOnNotCurrentDirectoryOpensChild()
{
    // The first click on an item that is not the current one has to open its child column.
    // KItemListController::onPress() emits mouseButtonPressed before it moves the current item,
    // so handleMouseButtonPressed() sees a clicked index that differs from the current one, and
    // slotActiveSelectionChanged() is suppressed while the button is held.
    activateColumn(0);
    auto *pane = m_view->columnAt(0);
    auto *selectionManager = pane->controller()->selectionManager();

    int betaIndex = -1;
    int otherIndex = -1;
    for (int i = 0; i < pane->model()->count(); ++i) {
        const QString name = pane->model()->fileItem(i).name();
        if (name == QStringLiteral("beta")) {
            betaIndex = i;
        } else if (otherIndex < 0) {
            otherIndex = i;
        }
    }
    QVERIFY(betaIndex >= 0);
    QVERIFY(otherIndex >= 0);

    // Current is some other item, which is what a first click on "beta" starts from.
    selectionManager->blockSignals(true);
    selectionManager->clearSelection();
    selectionManager->setCurrentItem(otherIndex);
    selectionManager->blockSignals(false);
    QVERIFY(selectionManager->currentItem() != betaIndex);

    clickItem(pane, betaIndex);

    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QCOMPARE(m_view->columnAt(1)->dirUrl().fileName(), QStringLiteral("beta"));
}

void DolphinColumnsViewNavigationTest::testRightClickKeepsTheChildColumns()
{
    // A right click opens the context menu, whose actions act on the folder of the column that
    // was clicked. Opening the child of the item under the cursor would take that folder away
    // before the menu is even shown.
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    activateColumn(1);

    auto *pane = m_view->columnAt(0);
    const int betaIndex = indexOfName(pane, QStringLiteral("beta"));
    QVERIFY(betaIndex >= 0);

    m_view->handleMouseButtonPressed(pane, betaIndex, Qt::RightButton);

    // The column that was clicked becomes the active one, so the menu acts on the right folder.
    QCOMPARE(m_view->activeColumnIndex(), 0);
    QCOMPARE(m_view->columnCount(), 2);
    QCOMPARE(m_view->columnAt(1)->dirUrl().adjusted(QUrl::StripTrailingSlash).fileName(), QStringLiteral("alpha"));
}

void DolphinColumnsViewNavigationTest::testMouseClickOnAFileDropsTheColumnsAfterIt()
{
    // The columns to the right of a click belong to a folder that is no longer the selected item,
    // so clicking a file closes them and the url goes back to the folder holding the file.
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);

    auto *pane = m_view->columnAt(0);
    const int fileIndex = indexOfName(pane, QStringLiteral("single-file.txt"));
    QVERIFY(fileIndex >= 0);

    QSignalSpy urlSpy(m_view, &DolphinView::urlChanged);
    clickItem(pane, fileIndex);

    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 1, 5000);
    QCOMPARE(m_view->url().adjusted(QUrl::StripTrailingSlash), m_testDir->url().adjusted(QUrl::StripTrailingSlash));
    QCOMPARE(urlSpy.count(), 1);
}

void DolphinColumnsViewNavigationTest::testDraggingAFileLeavesTheColumnsOpen()
{
    // Dragging a file to a folder shown further right needs that column to still be there when
    // the drag arrives, so a press that becomes a drag closes nothing.
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);

    auto *pane = m_view->columnAt(0);
    const int fileIndex = indexOfName(pane, QStringLiteral("single-file.txt"));
    QVERIFY(fileIndex >= 0);

    QSignalSpy urlSpy(m_view, &DolphinView::urlChanged);
    m_view->handleMouseButtonPressed(pane, fileIndex, Qt::LeftButton);
    QCOMPARE(m_view->columnCount(), 2);

    Q_EMIT pane->controller()->draggingStarted();
    QTest::qWait(100); // UNAVOIDABLE: proving that nothing closes needs time for it to happen
    QCOMPARE(m_view->columnCount(), 2);

    // The release that ends the drag is not a click on the file either.
    m_view->handleMouseButtonReleased(pane, fileIndex);
    QTest::qWait(100); // UNAVOIDABLE: see above
    QCOMPARE(m_view->columnCount(), 2);
    QCOMPARE(urlSpy.count(), 0);
}

void DolphinColumnsViewNavigationTest::testPressingAFolderLeavesTheColumnsOpen()
{
    // A folder dragged to a folder in the next column needs that column to still be there, so a
    // press on a folder opens nothing until its release. The press goes through the controller,
    // which selects the pressed item.
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QCOMPARE(m_view->activeColumnIndex(), 0);

    auto *pane = m_view->columnAt(0);
    const int betaIndex = indexOfName(pane, QStringLiteral("beta"));
    QVERIFY(betaIndex >= 0);
    auto *graphicsView = qobject_cast<QGraphicsView *>(pane->container()->viewport());
    QVERIFY(graphicsView);
    const QPoint betaPos = graphicsView->mapFromScene(pane->itemListView()->itemRect(betaIndex).center());

    QTest::mousePress(graphicsView->viewport(), Qt::LeftButton, Qt::NoModifier, betaPos);
    QVERIFY(pane->controller()->selectionManager()->isSelected(betaIndex));
    QTest::qWait(100); // UNAVOIDABLE: proving that nothing opens needs time for it to happen
    QCOMPARE(m_view->columnCount(), 2);
    QCOMPARE(m_view->columnAt(1)->dirUrl(), urlOf(QStringLiteral("alpha")));

    QTest::mouseRelease(graphicsView->viewport(), Qt::LeftButton, Qt::NoModifier, betaPos);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(1)->dirUrl(), urlOf(QStringLiteral("beta")), 5000);
    QCOMPARE(m_view->columnCount(), 2);
}

void DolphinColumnsViewNavigationTest::testDroppingAFolderIntoTheNextColumnSelectsIt()
{
    // beta is pressed, which selects it, and dragged into the column of alpha. Moving it away
    // leaves nothing selected in the first column, and alpha must stay shown.
    if (!QDBusConnection::sessionBus().isConnected()) {
        QSKIP("The first column only sees beta leave through KDirNotify, which needs a D-Bus session");
    }
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);

    auto *rootPane = m_view->columnAt(0);
    const int betaIndex = indexOfName(rootPane, QStringLiteral("beta"));
    auto *graphicsView = qobject_cast<QGraphicsView *>(rootPane->container()->viewport());
    QVERIFY(graphicsView);
    const QPoint betaPos = graphicsView->mapFromScene(rootPane->itemListView()->itemRect(betaIndex).center());
    QTest::mousePress(graphicsView->viewport(), Qt::LeftButton, Qt::NoModifier, betaPos);
    QVERIFY(rootPane->controller()->selectionManager()->isSelected(betaIndex));
    Q_EMIT rootPane->controller()->draggingStarted();
    QTest::mouseRelease(graphicsView->viewport(), Qt::LeftButton, Qt::NoModifier, betaPos);

    // Shift moves without asking.
    QMimeData mimeData;
    mimeData.setUrls({urlOf(QStringLiteral("beta"))});
    QGraphicsSceneDragDropEvent dropEvent(QEvent::GraphicsSceneDrop);
    dropEvent.setMimeData(&mimeData);
    dropEvent.setModifiers(Qt::ShiftModifier);
    dropEvent.setPossibleActions(Qt::CopyAction | Qt::MoveAction);
    dropEvent.setDropAction(Qt::MoveAction);
    QPointer<DolphinColumnPane> alphaPane = m_view->columnAt(1);
    Q_EMIT alphaPane->controller()->itemDropEvent(-1, &dropEvent);

    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(rootPane, QStringLiteral("beta")) < 0, 10000);
    QTest::qWait(100); // UNAVOIDABLE: proving that the column does not close needs time for it to happen
    QVERIFY(alphaPane);
    QCOMPARE(m_view->columnAt(1), alphaPane.data());
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(alphaPane, QStringLiteral("beta")) >= 0, 10000);
    const int alphaIndex = indexOfName(rootPane, QStringLiteral("alpha"));
    QVERIFY(rootPane->controller()->selectionManager()->isSelected(alphaIndex));

    // The column that received beta is active, with beta selected in it.
    QCOMPARE(m_view->activeColumnIndex(), 1);
    QTRY_VERIFY_WITH_TIMEOUT(alphaPane->controller()->selectionManager()->isSelected(indexOfName(alphaPane, QStringLiteral("beta"))), 5000);
}

void DolphinColumnsViewNavigationTest::testAFolderOpensUnderADrag()
{
    // With "Open folders during drag operations", a folder that a drag stays over opens in the
    // next column, as it opens in the other view modes. The setting applies to the open columns.
    GeneralSettings::setAutoExpandFolders(true);
    GeneralSettings::self()->save();
    m_view->readSettings();
    QCOMPARE(m_view->columnCount(), 1);

    DolphinColumnPane *rootPane = m_view->columnAt(0);
    const int alphaIndex = indexOfName(rootPane, QStringLiteral("alpha"));
    QVERIFY(alphaIndex >= 0);
    KItemListView *itemView = rootPane->itemListView();
    // A drag only reaches the icon and the name, which can end before the middle of the row.
    QPointF alphaCenter;
    const auto childItems = itemView->childItems();
    for (QGraphicsItem *child : childItems) {
        const auto *widget = qobject_cast<KItemListWidget *>(child->toGraphicsObject());
        if (widget && widget->index() == alphaIndex) {
            alphaCenter = widget->mapToItem(itemView, widget->selectionRectCore().center());
        }
    }
    QVERIFY(!alphaCenter.isNull());

    // The folder opens only while the mouse is still over the column.
    auto *graphicsView = rootPane->findChild<QGraphicsView *>();
    QVERIFY(graphicsView);
    const QPoint alphaPos = graphicsView->mapFromScene(itemView->mapToScene(alphaCenter));
    QCursor::setPos(graphicsView->viewport()->mapToGlobal(alphaPos));
    QTest::mouseMove(graphicsView->viewport(), alphaPos);

    QMimeData mimeData;
    mimeData.setUrls({urlOf(QStringLiteral("single-file.txt"))});
    for (const QEvent::Type type : {QEvent::GraphicsSceneDragEnter, QEvent::GraphicsSceneDragMove}) {
        QGraphicsSceneDragDropEvent event(type);
        event.setPos(alphaCenter);
        event.setMimeData(&mimeData);
        event.setPossibleActions(Qt::CopyAction | Qt::MoveAction);
        event.setProposedAction(Qt::MoveAction);
        QCoreApplication::sendEvent(itemView, &event);
    }

    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QCOMPARE(m_view->url().adjusted(QUrl::StripTrailingSlash), urlOf(QStringLiteral("alpha")));

    QGraphicsSceneDragDropEvent leave(QEvent::GraphicsSceneDragLeave);
    leave.setMimeData(&mimeData);
    QCoreApplication::sendEvent(itemView, &leave);
}

void DolphinColumnsViewNavigationTest::testDroppingIntoAnEarlierColumnKeepsTheColumnsOpen()
{
    // Moving an item back to the folder of an earlier column keeps the folder that the column
    // shows, so the user can move or copy the next item between the same folders.
    if (!QDBusConnection::sessionBus().isConnected()) {
        QSKIP("A column only sees an item leave through KDirNotify, which needs a D-Bus session");
    }
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    activateColumn(1);
    selectItemInColumn(1, QStringLiteral("alpha-child"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);

    auto *rootPane = m_view->columnAt(0);
    QPointer<DolphinColumnPane> alphaPane = m_view->columnAt(1);
    auto dropOnRootColumn = [rootPane](const QUrl &url, QMimeData &mimeData, QGraphicsSceneDragDropEvent &dropEvent) {
        mimeData.setUrls({url});
        dropEvent.setMimeData(&mimeData);
        // Shift moves without asking.
        dropEvent.setModifiers(Qt::ShiftModifier);
        dropEvent.setPossibleActions(Qt::CopyAction | Qt::MoveAction);
        dropEvent.setDropAction(Qt::MoveAction);
        Q_EMIT rootPane->controller()->itemDropEvent(-1, &dropEvent);
    };

    // From the active column, which shows alpha-child in the next one.
    QMimeData childMimeData;
    QGraphicsSceneDragDropEvent childDrop(QEvent::GraphicsSceneDrop);
    dropOnRootColumn(urlOf(QStringLiteral("alpha/alpha-child")), childMimeData, childDrop);
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(rootPane, QStringLiteral("alpha-child")) >= 0, 10000);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 10000);
    QTest::qWait(100); // UNAVOIDABLE: proving that the column does not close needs time for it to happen
    QCOMPARE(m_view->columnAt(1), alphaPane.data());
    QCOMPARE(m_view->activeColumnIndex(), 1);
    QCOMPARE(rootPane->controller()->selectionManager()->selectedItems().count(), 1);
    QVERIFY(rootPane->controller()->selectionManager()->isSelected(indexOfName(rootPane, QStringLiteral("alpha"))));

    // From the next column into the active one, which shows alpha.
    activateColumn(0);
    QMimeData fileMimeData;
    QGraphicsSceneDragDropEvent fileDrop(QEvent::GraphicsSceneDrop);
    dropOnRootColumn(urlOf(QStringLiteral("alpha/file1.txt")), fileMimeData, fileDrop);
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(rootPane, QStringLiteral("file1.txt")) >= 0, 10000);
    QTest::qWait(100); // UNAVOIDABLE: as above
    QCOMPARE(m_view->columnCount(), 2);
    QCOMPARE(m_view->columnAt(1), alphaPane.data());
    QCOMPARE(rootPane->controller()->selectionManager()->selectedItems().count(), 1);
    QVERIFY(rootPane->controller()->selectionManager()->isSelected(indexOfName(rootPane, QStringLiteral("alpha"))));
}

void DolphinColumnsViewNavigationTest::testTheUrlIsTheSelectedFolder()
{
    // The url names the folder that the last column shows: the selected folder, not
    // the column with the focus. The url bar, New Folder, Paste and the terminal follow it.
    QSignalSpy urlSpy(m_view, &DolphinView::urlChanged);
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QCOMPARE(m_view->activeColumnIndex(), 0);
    QCOMPARE(m_view->url().adjusted(QUrl::StripTrailingSlash), urlOf(QStringLiteral("alpha")));
    QCOMPARE(urlSpy.count(), 1);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->rootItem().url().adjusted(QUrl::StripTrailingSlash), urlOf(QStringLiteral("alpha")), 5000);

    // Entering the column keeps the url, and a selected file leaves it on its column.
    activateColumn(1);
    QCOMPARE(m_view->url().adjusted(QUrl::StripTrailingSlash), urlOf(QStringLiteral("alpha")));
    selectItemInColumn(1, QStringLiteral("file1.txt"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QCOMPARE(m_view->url().adjusted(QUrl::StripTrailingSlash), urlOf(QStringLiteral("alpha")));

    // Left moves the focus only. alpha stays selected and shown, so the url stays.
    navigateLeft();
    QCOMPARE(m_view->activeColumnIndex(), 0);
    QCOMPARE(m_view->url().adjusted(QUrl::StripTrailingSlash), urlOf(QStringLiteral("alpha")));

    // A file selected in the first column closes the others, and the url is that column.
    selectItemInColumn(0, QStringLiteral("single-file.txt"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 1, 5000);
    QCOMPARE(m_view->url().adjusted(QUrl::StripTrailingSlash), m_testDir->url().adjusted(QUrl::StripTrailingSlash));
}

void DolphinColumnsViewNavigationTest::testSetUrlActivatesAnOpenColumn()
{
    // Going back to a folder that one of the columns already shows activates that column, which
    // is what Back does. The url is the folder of the last column, so the columns after it close.
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    activateColumn(1);
    selectItemInColumn(1, QStringLiteral("alpha-child"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);

    QPointer<DolphinColumnPane> alphaPane = m_view->columnAt(1);
    m_view->setUrl(urlOf(QStringLiteral("alpha")));
    waitForStableState();

    QCOMPARE(m_view->columnCount(), 2);
    QCOMPARE(m_view->activeColumnIndex(), 1);
    QCOMPARE(m_view->columnAt(1), alphaPane.data());
}

void DolphinColumnsViewNavigationTest::testSetUrlOpensTheColumnsDownToADescendant()
{
    // A url below the column that is open opens the folders in between rather than becoming the
    // only column, so the breadcrumb and the Places panel land where the columns already are.
    // The fixture auto-selects the first item, so a preview column may be open already.
    QVERIFY(m_view->columnCount() >= 1);
    QCOMPARE(m_view->columnAt(0)->dirUrl().adjusted(QUrl::StripTrailingSlash), m_testDir->url().adjusted(QUrl::StripTrailingSlash));

    m_view->setUrl(urlOf(QStringLiteral("alpha/alpha-child")));
    waitForStableState();

    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);
    QCOMPARE(m_view->columnAt(1)->dirUrl().adjusted(QUrl::StripTrailingSlash).fileName(), QStringLiteral("alpha"));
    QCOMPARE(m_view->columnAt(2)->dirUrl().adjusted(QUrl::StripTrailingSlash).fileName(), QStringLiteral("alpha-child"));
}

void DolphinColumnsViewNavigationTest::testEnteringAColumnShowsTheFirstFolder()
{
    // alpha holds alpha-child, a folder, as its first item. Entering alpha selects alpha-child,
    // which shows its content in the next column, as Down to another folder does.
    activateColumn(0);
    selectItemInColumn(0, QStringLiteral("alpha"));
    navigateRight();
    QTRY_COMPARE_WITH_TIMEOUT(m_view->activeColumnIndex(), 1, 5000);

    auto *selectionManager = m_view->columnAt(1)->controller()->selectionManager();
    QTRY_VERIFY_WITH_TIMEOUT(selectionManager->selectedItems().count() == 1, 5000);
    QCOMPARE(m_view->columnAt(1)->model()->fileItem(selectionManager->currentItem()).name(), QStringLiteral("alpha-child"));

    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);
    QCOMPARE(m_view->columnAt(2)->dirUrl().adjusted(QUrl::StripTrailingSlash), urlOf(QStringLiteral("alpha/alpha-child")));
    // The column entered stays the active one.
    QCOMPARE(m_view->activeColumnIndex(), 1);
}

void DolphinColumnsViewNavigationTest::testSpaceIsAShortcutWhenAColumnHasTheFocus()
{
    // DolphinMainWindow asks this before letting Space through as a shortcut, and the answer has
    // to be about the column that holds the focus. The base view asks its own container, which
    // no column ever is, so Space always arrived as a normal key and selection mode never came on.
    activateColumn(0);
    m_view->columnAt(0)->container()->setFocus();
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnAt(0)->container()->hasFocus(), 5000);

    QCOMPARE(m_view->handleSpaceAsNormalKey(), false);
}

void DolphinColumnsViewNavigationTest::testActivatingAnotherColumnKeepsWhatTheUserWasDoing()
{
    // DolphinViewContainer leaves selection mode when the url changes, because what the user had
    // selected is gone. Selecting a folder in a column changes the url too, and closing selection
    // mode then took it away from under them. The view answers for the url change it is emitting.
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);

    bool leavesBehindOnColumnSwitch = true;
    QObject columnSwitchContext;
    auto columnSwitch = connect(m_view, &DolphinView::urlChanged, &columnSwitchContext, [this, &leavesBehindOnColumnSwitch]() {
        leavesBehindOnColumnSwitch = m_view->urlChangeLeavesTheSelectionBehind();
    });
    selectItemInColumn(0, QStringLiteral("beta"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->url().adjusted(QUrl::StripTrailingSlash), urlOf(QStringLiteral("beta")), 5000);
    disconnect(columnSwitch);
    QCOMPARE(leavesBehindOnColumnSwitch, false);

    // A url that none of the columns shows is somewhere else, and there selection mode goes.
    TestDir otherDir;
    bool leavesBehindOnNavigation = false;
    QObject navigationContext;
    auto navigation = connect(m_view, &DolphinView::urlChanged, &navigationContext, [this, &leavesBehindOnNavigation]() {
        leavesBehindOnNavigation = m_view->urlChangeLeavesTheSelectionBehind();
    });
    m_view->setUrl(otherDir.url());
    disconnect(navigation);
    QCOMPARE(leavesBehindOnNavigation, true);
}

void DolphinColumnsViewNavigationTest::testTheColumnLeftActiveAfterAClosedOneStillWorks()
{
    // The folder of the active column is deleted, and the column before it becomes active. A
    // selection in that column is reported and opens the folder it selects, as in any active column.
    QStringList reported;
    QObject connectionContext;
    connect(m_view, &DolphinView::selectionChanged, &connectionContext, [&reported](const KFileItemList &selection) {
        reported.clear();
        for (const KFileItem &item : selection) {
            reported << item.name();
        }
    });
    activateColumn(0);
    selectItemInColumn(0, QStringLiteral("beta"));
    navigateRight();
    QCOMPARE(m_view->activeColumnIndex(), 1);

    QVERIFY(QDir(m_testDir->path() + QStringLiteral("/beta")).removeRecursively());
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 1, 10000);
    QCOMPARE(m_view->activeColumnIndex(), 0);

    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE(reported, QStringList{QStringLiteral("alpha")});
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QCOMPARE(m_view->columnAt(1)->dirUrl(), urlOf(QStringLiteral("alpha")));
    disconnect(m_view, nullptr, this, nullptr);
}

void DolphinColumnsViewNavigationTest::testTheViewStateReopensTheColumns()
{
    // As the details view does with its expanded folders, a saved view state brings back the
    // columns that were open.
    const QUrl root = m_testDir->url();
    const QUrl alpha = urlOf(QStringLiteral("alpha"));
    const QUrl alphaChild = urlOf(QStringLiteral("alpha/alpha-child"));
    m_view->setUrl(alpha);
    m_view->setUrl(alphaChild);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);

    QByteArray state;
    {
        QDataStream out(&state, QIODevice::WriteOnly);
        m_view->saveState(out);
    }

    DolphinColumnsView view(alphaChild, nullptr, DolphinView::ColumnsView);
    view.resize(800, 400);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    QCOMPARE(view.columnCount(), 1);

    QDataStream in(&state, QIODevice::ReadOnly);
    view.restoreState(in);
    QCOMPARE(view.columnCount(), 3);
    QCOMPARE(view.columnAt(0)->dirUrl().adjusted(QUrl::StripTrailingSlash), root.adjusted(QUrl::StripTrailingSlash));
    QCOMPARE(view.columnAt(1)->dirUrl(), alpha);
    QCOMPARE(view.columnAt(2)->dirUrl(), alphaChild);
    QCOMPARE(view.url(), alphaChild);
}

void DolphinColumnsViewNavigationTest::testTheViewStateKeepsTheUrlBeforeTheLastColumn()
{
    // Going up to a folder that is not open adds it in front and keeps the columns after it. The
    // view state brings back those columns, and the url stays on the parent.
    const QUrl alpha = urlOf(QStringLiteral("alpha"));
    const QUrl alphaChild = urlOf(QStringLiteral("alpha/alpha-child"));
    DolphinColumnsView source(alphaChild, nullptr, DolphinView::ColumnsView);
    source.resize(800, 400);
    source.show();
    QVERIFY(QTest::qWaitForWindowExposed(&source));
    source.setUrl(alpha);
    QTRY_COMPARE_WITH_TIMEOUT(source.columnCount(), 2, 5000);
    QCOMPARE(source.url(), alpha);

    QByteArray state;
    {
        QDataStream out(&state, QIODevice::WriteOnly);
        source.saveState(out);
    }

    DolphinColumnsView view(alpha, nullptr, DolphinView::ColumnsView);
    view.resize(800, 400);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    QDataStream in(&state, QIODevice::ReadOnly);
    view.restoreState(in);
    QCOMPARE(view.columnCount(), 2);
    QCOMPARE(view.columnAt(0)->dirUrl(), alpha);
    QCOMPARE(view.columnAt(1)->dirUrl(), alphaChild);
    QCOMPARE(view.url(), alpha);
}

void DolphinColumnsViewNavigationTest::testAPlaceIsTheFirstColumn()
{
    // A place opens as the first column, as on a new start, also below a column already open.
    const QUrl root = m_testDir->url();
    const QUrl alpha = urlOf(QStringLiteral("alpha"));
    const QUrl alphaChild = urlOf(QStringLiteral("alpha/alpha-child"));
    m_view->setUrl(alpha);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);

    m_view->markNextUrlAsPlace(alphaChild);
    m_view->setUrl(alphaChild);
    QCOMPARE(m_view->columnCount(), 1);
    QCOMPARE(m_view->columnAt(0)->dirUrl(), alphaChild);
    QCOMPARE(m_view->url(), alphaChild);

    // Other urls follow the open columns again.
    m_view->setUrl(root);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(0)->dirUrl(), root, 5000);
    m_view->setUrl(alphaChild);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);

    // The place that the view already shows, deeper than the first column.
    m_view->markNextUrlAsPlace(alphaChild);
    QCOMPARE(m_view->columnCount(), 1);
    QCOMPARE(m_view->columnAt(0)->dirUrl(), alphaChild);
    QCOMPARE(m_view->url(), alphaChild);
}

void DolphinColumnsViewNavigationTest::testChangingTheUrlLeavesTheFocusOutsideTheView()
{
    // A cd in the terminal panel sets the url of the view, and the terminal keeps the focus.
    QWidget host;
    auto *layout = new QVBoxLayout(&host);
    auto *terminal = new QLineEdit(&host);
    layout->addWidget(terminal);
    layout->addWidget(m_view);
    host.resize(800, 500);
    host.show();
    QVERIFY(QTest::qWaitForWindowActive(&host));
    terminal->setFocus();
    QTRY_VERIFY_WITH_TIMEOUT(terminal->hasFocus(), 5000);

    // A folder below the open columns.
    m_view->setUrl(urlOf(QStringLiteral("alpha/alpha-child")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->activePane()->dirUrl().adjusted(QUrl::StripTrailingSlash), urlOf(QStringLiteral("alpha/alpha-child")), 5000);
    QVERIFY(terminal->hasFocus());

    // A folder in no open column, for which the columns are rebuilt.
    TestDir otherDir;
    m_view->setUrl(otherDir.url());
    QTRY_COMPARE_WITH_TIMEOUT(m_view->activePane()->dirUrl().adjusted(QUrl::StripTrailingSlash), otherDir.url().adjusted(QUrl::StripTrailingSlash), 5000);
    QVERIFY(terminal->hasFocus());

    // With the focus in a column, the new active column takes it.
    m_view->activePane()->container()->setFocus();
    m_view->setUrl(urlOf(QStringLiteral("alpha")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->activePane()->dirUrl().adjusted(QUrl::StripTrailingSlash), urlOf(QStringLiteral("alpha")), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->activePane()->container()->hasFocus(), 5000);

    m_view->setParent(nullptr);
}

void DolphinColumnsViewNavigationTest::testGoingUpKeepsTheFolderLeftCurrent()
{
    // A cd .. in the terminal panel sets the url to the folder of an open column. The url is the
    // folder of the last column, so the columns after it close. The folder that was left stays
    // the current item, without the selection that would show its content again.
    m_testDir->createDir("alpha/alpha-child/deep");
    m_view->setUrl(urlOf(QStringLiteral("alpha/alpha-child")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);
    selectItemInColumn(2, QStringLiteral("deep"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 4, 5000);

    QSignalSpy urlSpy(m_view, &DolphinView::urlChanged);
    m_view->setUrl(urlOf(QStringLiteral("alpha")));

    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QCOMPARE(m_view->activeColumnIndex(), 1);
    QCOMPARE(m_view->url().adjusted(QUrl::StripTrailingSlash), urlOf(QStringLiteral("alpha")));
    auto *alphaPane = m_view->columnAt(1);
    QVERIFY(!alphaPane->controller()->selectionManager()->hasSelection());
    QCOMPARE(alphaPane->controller()->selectionManager()->currentItem(), indexOfName(alphaPane, QStringLiteral("alpha-child")));
    // The location goes to alpha only, never through a column that closes.
    for (const QList<QVariant> &arguments : std::as_const(urlSpy)) {
        QCOMPARE(arguments.constFirst().toUrl().adjusted(QUrl::StripTrailingSlash), urlOf(QStringLiteral("alpha")));
    }
}

void DolphinColumnsViewNavigationTest::testClickingEmptySpaceClosesTheColumnsAfterIt()
{
    // A column shows the folder selected in the column before it. A click on empty space clears
    // that selection, and the column closes.
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);

    auto *pane = m_view->columnAt(0);
    auto *graphicsView = qobject_cast<QGraphicsView *>(pane->container()->viewport());
    QVERIFY(graphicsView);
    const QPoint emptyPos(graphicsView->viewport()->width() / 2, graphicsView->viewport()->height() - 10);
    QVERIFY(!pane->itemListView()->itemAt(graphicsView->mapToScene(emptyPos)).has_value());

    QTest::mouseClick(graphicsView->viewport(), Qt::LeftButton, Qt::NoModifier, emptyPos);

    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 1, 5000);
    QVERIFY(!pane->controller()->selectionManager()->hasSelection());
    QCOMPARE(m_view->url().adjusted(QUrl::StripTrailingSlash), m_testDir->url().adjusted(QUrl::StripTrailingSlash));
}

void DolphinColumnsViewNavigationTest::testGoingUpShowsTheColumnOfTheUrl()
{
    // After a cd .., the column of the url is in view, scrolled back from the columns that closed.
    auto *settings = ColumnsModeSettings::self();
    settings->setDynamicColumnWidth(true);
    settings->setMinColumnWidth(200);
    settings->setMinContentColumnWidth(200);
    m_testDir->createDir("alpha/alpha-child/deep/deeper");
    m_view->resize(500, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);

    m_view->setUrl(urlOf(QStringLiteral("alpha/alpha-child/deep/deeper")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 5, 5000);
    QScrollBar *scrollBar = m_view->m_scrollArea->horizontalScrollBar();
    QTRY_VERIFY_WITH_TIMEOUT(scrollBar->value() > 0, 5000);

    m_view->setUrl(urlOf(QStringLiteral("alpha")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);

    QWidget *viewport = m_view->m_scrollArea->viewport();
    auto isShownWhole = [viewport](QWidget *column) {
        const int left = column->mapTo(viewport, QPoint(0, 0)).x();
        return left >= 0 && left + column->width() <= viewport->width();
    };
    QTRY_VERIFY_WITH_TIMEOUT(isShownWhole(m_view->columnAt(1)), 5000);
}

QTEST_MAIN(DolphinColumnsViewNavigationTest)

#include "dolphincolumnsviewnavigationtest.moc"
