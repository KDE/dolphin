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

#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QTest>
#include <QWindow>

/**
 * How wide the columns are, and which of them are in view.
 */
class DolphinColumnsViewLayoutTest : public DolphinColumnsViewTestBase
{
    Q_OBJECT

private Q_SLOTS:
    void testDefaultWidths();
    void testCustomWidthPreserved();
    void testCustomWidthCleanupOnPop();
    void testColumnWidthMode();
    void testAutoAdjustColumns();
    void testDoubleClickOnAHandleFitsTheColumns();
    void testDoubleClickRightOfTheLastColumnFitsIt();
    void testFittingTheColumnsKeepsTheViewWhereItIs();
    void testFittingTheColumnsShowsEveryColumnThatFits();
    void testRenameRefitsColumnWhenAdjustingToContent();
    void testNoJumpWhenSiblingSelectionReplacesWideColumn();
    void testAColumnKeepsItsWidthWhenItIsEntered();
    void testShownHiddenFileWidensColumn();
    void testTheContentWidthFollowsInsertedAndRemovedNames();
    void testColumnIsNeverWiderThanTheViewport();
    void testShiftWheelScrollsTheColumns_data();
    void testShiftWheelScrollsTheColumns();
    void testClosingColumnsLeavesTheScrollPositionAlone();
    void testAColumnWithNoWidthYetTakesUpNothing();
    void testOpeningAColumnLeavesTheOnesBeforeItAlone();
    void testTheFirstVisibleColumnIsShownWhole();
    void testTheActiveColumnStaysInViewWhenTheNextOneOpens();
    void testWideningTheWindowShowsTheParentColumns();
    void testTheLastColumnShowsALongNameInFull();
    void testShortNamesGiveANarrowColumn();
    void testASmallWindowKeepsTheWidthOfAFixedColumnForLongNames();
    void testAColumnShowsItsNamesWhileTheColumnsFit();
    void testANewFirstColumnTakesTheWidthOfItsContent();
    void testAColumnThatWaitedForItsWidthKeepsItsMinimum();
    void testAReplacingColumnKeepsTheWidthWhenItsNamesDoNotFit();
    void testALastColumnAlmostAtTheEdgeReachesIt();
    void testDraggingAHandleResizesOnlyTheColumnOnItsLeft();
    void testResizingKeepsTheWidthOfTheLastColumn();
    void testALastColumnOfACustomWidthKeepsIt();
    void testDoubleClickRightOfTheLastColumnKeepsItInView();
    void testResizingSlidesTheColumnsAPixelAtATime();
    void testANewItemKeepsAColumnCutOnTheLeft();
    void testWideningTheWindowHidesTheScrollbarForGood();
};

void DolphinColumnsViewLayoutTest::testDefaultWidths()
{
    for (int i = 0; i < m_view->columnCount(); ++i) {
        auto *pane = m_view->columnAt(i);
        QVERIFY(pane);
        QVERIFY(pane->width() > 0);
    }
}

void DolphinColumnsViewLayoutTest::testCustomWidthPreserved()
{
    activateColumn(0);
    selectItemInColumn(0, "alpha");
    navigateRight();
    QVERIFY(m_view->columnCount() >= 2);

    auto *splitter = m_view->findChild<QSplitter *>();
    QVERIFY(splitter);

    QVERIFY(splitter->sizes().size() >= 2);
    const int customWidth = 250;
    m_view->resizeColumn(0, customWidth);

    const int widthAfterCustom = splitter->sizes().at(0);
    QVERIFY(qAbs(widthAfterCustom - customWidth) <= 10);
}

void DolphinColumnsViewLayoutTest::testCustomWidthCleanupOnPop()
{
    activateColumn(0);
    selectItemInColumn(0, "alpha");
    navigateRight();

    const int colCount = m_view->columnCount();
    QVERIFY(colCount >= 2);

    auto *splitter = m_view->findChild<QSplitter *>();
    QVERIFY(splitter);

    m_view->resizeColumn(colCount - 2, 300);

    navigateLeft();

    QVERIFY(m_view->columnCount() >= 1);
}

void DolphinColumnsViewLayoutTest::testColumnWidthMode()
{
    // With "adjust to content" a column shrinks to fit its items; with "fixed" it
    // takes an equal share of the viewport. A small minimum keeps the two modes
    // clearly apart regardless of the viewport size.
    auto *settings = ColumnsModeSettings::self();
    settings->setMinColumnWidth(10);
    settings->setMinContentColumnWidth(10);

    activateColumn(0);
    auto *splitter = m_view->findChild<QSplitter *>();
    QVERIFY(splitter);

    // Changing the width mode is one of the few things that may leave a column narrower than
    // it was, so it refits. readSettings() passes the same policy when the dialog applies.
    settings->setDynamicColumnWidth(false);
    m_view->recalculateColumnWidths(DolphinColumnsView::WidthPolicy::Refit);
    const int fixedWidth = splitter->sizes().at(0);

    settings->setDynamicColumnWidth(true);
    m_view->recalculateColumnWidths(DolphinColumnsView::WidthPolicy::Refit);
    const int contentWidth = splitter->sizes().at(0);

    QVERIFY(fixedWidth > 0);
    QVERIFY(contentWidth >= 10); // never below the configured minimum
    QVERIFY2(contentWidth < fixedWidth,
             qPrintable(QStringLiteral("content-sized column (%1) should be narrower than the fixed one (%2)").arg(contentWidth).arg(fixedWidth)));
}

void DolphinColumnsViewLayoutTest::testAutoAdjustColumns()
{
    // A double-click on a splitter handle (which calls autoAdjustColumns) fits
    // every column to its content and drops the widths the user dragged. How the
    // fit is kept afterwards depends on the width mode.
    auto *settings = ColumnsModeSettings::self();
    settings->setMinColumnWidth(10);
    settings->setMinContentColumnWidth(10);

    activateColumn(0);
    auto *splitter = m_view->findChild<QSplitter *>();
    QVERIFY(splitter);

    // Adjust-to-content mode: fitting drops the manual widths so the columns keep
    // tracking their content, and nothing is pinned.
    settings->setDynamicColumnWidth(true);
    const int manualWidth = 600;
    m_view->resizeColumn(0, manualWidth);
    QVERIFY(!m_view->m_customColumnWidths.isEmpty());

    m_view->autoAdjustColumns();
    const int fittedDynamic = splitter->sizes().at(0);
    QVERIFY2(fittedDynamic < manualWidth,
             qPrintable(QStringLiteral("fitted column (%1) should be narrower than the manual width (%2)").arg(fittedDynamic).arg(manualWidth)));
    QVERIFY(m_view->m_customColumnWidths.isEmpty());

    // Fixed-width mode: the fixed layout would otherwise snap columns back to an
    // equal share of the viewport, so the fit is pinned as a custom width and
    // survives a relayout.
    settings->setDynamicColumnWidth(false);
    m_view->recalculateColumnWidths();
    const int fixedWidth = splitter->sizes().at(0);

    m_view->autoAdjustColumns();
    const int fittedFixed = splitter->sizes().at(0);
    QVERIFY2(fittedFixed < fixedWidth,
             qPrintable(QStringLiteral("fitted column (%1) should be narrower than the fixed width (%2)").arg(fittedFixed).arg(fixedWidth)));
    QVERIFY(!m_view->m_customColumnWidths.isEmpty());

    // A later relayout keeps the fitted width instead of restoring the fixed one.
    m_view->recalculateColumnWidths();
    QCOMPARE(splitter->sizes().at(0), fittedFixed);
}

void DolphinColumnsViewLayoutTest::testDoubleClickOnAHandleFitsTheColumns()
{
    // The handle before a column only reacts once the view filters its events.
    auto *settings = ColumnsModeSettings::self();
    settings->setDynamicColumnWidth(true);

    m_view->openChild(0, urlOf(QStringLiteral("alpha")));
    waitForStableState();
    QCOMPARE(m_view->columnCount(), 2);

    auto *splitter = m_view->findChild<QSplitter *>();
    QVERIFY(splitter);
    m_view->resizeColumn(0, 600);
    QVERIFY(!m_view->m_customColumnWidths.isEmpty());

    QTest::mouseDClick(splitter->handle(1), Qt::LeftButton);
    // mouseDClick() leaves the button held, and every later test would navigate with it down.
    QTest::mouseRelease(splitter->handle(1), Qt::LeftButton);
    QCOMPARE(QGuiApplication::mouseButtons(), Qt::NoButton);
    QTRY_VERIFY(m_view->m_customColumnWidths.isEmpty());
}

void DolphinColumnsViewLayoutTest::testDoubleClickRightOfTheLastColumnFitsIt()
{
    // The border on the right of the last column is the handle of the filler, not of a column.
    auto *settings = ColumnsModeSettings::self();
    settings->setDynamicColumnWidth(true);

    m_view->openChild(0, urlOf(QStringLiteral("alpha")));
    waitForStableState();
    QCOMPARE(m_view->columnCount(), 2);

    auto *splitter = m_view->m_splitter;
    QSplitterHandle *lastBorder = splitter->handle(splitter->indexOf(m_view->m_filler));
    QVERIFY(lastBorder->isVisible());
    m_view->resizeColumn(1, 700);
    QVERIFY(m_view->m_customColumnWidths.contains(1));

    QTest::mouseDClick(lastBorder, Qt::LeftButton);
    // mouseDClick() leaves the button held, and every later test would navigate with it down.
    QTest::mouseRelease(lastBorder, Qt::LeftButton);
    QCOMPARE(QGuiApplication::mouseButtons(), Qt::NoButton);
    QTRY_VERIFY(m_view->m_customColumnWidths.isEmpty());
    QTRY_COMPARE(splitter->sizes().at(1), qMax(settings->minContentColumnWidth(), m_view->columnAt(1)->calculateOptimalWidth()));
}

void DolphinColumnsViewLayoutTest::testFittingTheColumnsKeepsTheViewWhereItIs()
{
    // The user double clicks a handle that they are looking at, which is often far from the
    // active column. The fit used to scroll to the active column, the last one.
    auto *settings = ColumnsModeSettings::self();
    settings->setDynamicColumnWidth(true);
    settings->setMinColumnWidth(10);
    settings->setMinContentColumnWidth(10);
    settings->setMaxVisibleColumns(1);
    m_testDir->createFile(QStringLiteral("alpha/alpha-child/") + QString(200, QLatin1Char('w')) + QStringLiteral(".txt"));

    m_view->resize(350, 400);
    m_view->setUrl(urlOf(QStringLiteral("alpha/alpha-child")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);
    QCOMPARE(m_view->activeColumnIndex(), 2);

    // Until the columns have their widths, the range of the scrollbar still moves.
    auto *scrollBar = m_view->m_scrollArea->horizontalScrollBar();
    QTRY_VERIFY_WITH_TIMEOUT(scrollBar->maximum() > 0, 5000);
    int stableChecks = 0;
    for (int maximum = -1; stableChecks < 3;) {
        stableChecks = scrollBar->maximum() == maximum ? stableChecks + 1 : 0;
        maximum = scrollBar->maximum();
        QTest::qWait(100); // UNAVOIDABLE: no signal marks the last change of the range
    }

    // Back at the first column, away from the active one.
    scrollBar->setValue(0);
    auto *viewport = m_view->m_scrollArea->viewport();
    QCOMPARE(m_view->columnAt(0)->mapTo(viewport, QPoint(0, 0)).x(), 0);

    auto *handle = m_view->m_splitter->handle(1);
    QTest::mouseDClick(handle, Qt::LeftButton);
    // mouseDClick() leaves the button held, and every later test would navigate with it down.
    QTest::mouseRelease(handle, Qt::LeftButton);
    QTRY_VERIFY(m_view->m_customColumnWidths.isEmpty());

    // Also after the layout that the new sizes bring.
    QTest::qWait(200); // UNAVOIDABLE: checks that a later layout does not move the columns
    QCOMPARE(m_view->columnAt(0)->mapTo(viewport, QPoint(0, 0)).x(), 0);
    QCOMPARE(scrollBar->value(), 0);
}

void DolphinColumnsViewLayoutTest::testFittingTheColumnsShowsEveryColumnThatFits()
{
    // After the fit the columns take less room than before. The view used to keep the scroll
    // position, with empty space after the last column and the first one out of view.
    auto *settings = ColumnsModeSettings::self();
    settings->setDynamicColumnWidth(true);
    settings->setMinColumnWidth(10);
    settings->setMinContentColumnWidth(10);

    m_view->setUrl(urlOf(QStringLiteral("alpha/alpha-child")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);
    auto *scrollBar = m_view->m_scrollArea->horizontalScrollBar();
    auto *viewport = m_view->m_scrollArea->viewport();
    // Room for the three columns once fitted, whatever width the font gives the names.
    for (int i = 0; i < 3; ++i) {
        QTRY_VERIFY_WITH_TIMEOUT(m_view->columnAt(i)->model()->count() > 0, 5000);
    }
    int fittedWidth = 0;
    for (int i = 0; i < 3; ++i) {
        fittedWidth += m_view->columnAt(i)->calculateOptimalWidth() + m_view->m_splitter->handleWidth();
    }
    m_view->resize(fittedWidth + m_view->width() - viewport->width() + 50, 400);
    QTRY_COMPARE_WITH_TIMEOUT(scrollBar->maximum(), 0, 5000);

    // The user widened the first column, and scrolled to the last one.
    m_view->m_customColumnWidths[0] = viewport->width() + 200;
    m_view->recalculateColumnWidths();
    QTRY_VERIFY_WITH_TIMEOUT(scrollBar->maximum() > 0, 5000);
    scrollBar->setValue(scrollBar->maximum());
    QTRY_VERIFY(m_view->columnAt(0)->mapTo(viewport, QPoint(0, 0)).x() < 0);

    auto *handle = m_view->m_splitter->handle(1);
    QTest::mouseDClick(handle, Qt::LeftButton);
    QTest::mouseRelease(handle, Qt::LeftButton);
    QTRY_VERIFY(m_view->m_customColumnWidths.isEmpty());

    QTest::qWait(200); // UNAVOIDABLE: checks that a later layout does not move the columns
    QCOMPARE(m_view->columnAt(0)->mapTo(viewport, QPoint(0, 0)).x(), 0);
    auto *last = m_view->columnAt(2);
    QVERIFY(last->mapTo(viewport, QPoint(0, 0)).x() + last->width() <= viewport->width());
    QCOMPARE(scrollBar->value(), 0);
}

void DolphinColumnsViewLayoutTest::testRenameRefitsColumnWhenAdjustingToContent()
{
    auto *settings = ColumnsModeSettings::self();
    // A small minimum keeps the content width from being clamped, so the change is visible.
    settings->setDynamicColumnWidth(true);
    settings->setMinColumnWidth(10);
    settings->setMinContentColumnWidth(10);
    // Up to the whole viewport, the width of the content.
    settings->setMaxVisibleColumns(1);

    activateColumn(0);
    m_view->recalculateColumnWidths();
    auto *splitter = m_view->findChild<QSplitter *>();
    QVERIFY(splitter);
    const int widthBefore = splitter->sizes().at(0);

    // Renaming a file to a much longer name widens the column it lives in.
    const QString dir = m_testDir->url().toLocalFile();
    const QString longName = QStringLiteral("single-file-") + QString(80, QLatin1Char('x')) + QStringLiteral(".txt");
    QVERIFY(QFile::rename(dir + QStringLiteral("/single-file.txt"), dir + QLatin1Char('/') + longName));

    QTRY_VERIFY_WITH_TIMEOUT(splitter->sizes().at(0) > widthBefore, 5000);
}

void DolphinColumnsViewLayoutTest::testShownHiddenFileWidensColumn()
{
    auto *settings = ColumnsModeSettings::self();
    // A small minimum keeps the content width from being clamped, so the change is visible.
    settings->setDynamicColumnWidth(true);
    settings->setMinColumnWidth(10);
    settings->setMinContentColumnWidth(10);
    // Up to the whole viewport, the width of the content.
    settings->setMaxVisibleColumns(1);
    m_view->setHiddenFilesShown(false);

    // A hidden file with a name far longer than any visible one.
    const QString longHiddenName = QStringLiteral(".hidden-") + QString(80, QLatin1Char('x')) + QStringLiteral(".txt");
    m_testDir->createFile(longHiddenName);

    activateColumn(0);
    m_view->recalculateColumnWidths();
    auto *splitter = m_view->findChild<QSplitter *>();
    QVERIFY(splitter);
    const int widthWithoutTheFile = splitter->sizes().at(0);

    // Showing the file makes the column wide enough for its name.
    m_view->setHiddenFilesShown(true);
    QTRY_VERIFY_WITH_TIMEOUT(splitter->sizes().at(0) > widthWithoutTheFile, 5000);
}

void DolphinColumnsViewLayoutTest::testTheContentWidthFollowsInsertedAndRemovedNames()
{
    // The column measures only the names that are inserted, and all of them again after a
    // removal or a zoom change.
    auto *pane = m_view->columnAt(0);
    const int widthBefore = pane->calculateOptimalWidth();

    const QString longName = QStringLiteral("long-") + QString(80, QLatin1Char('x')) + QStringLiteral(".txt");
    m_testDir->createFile(longName);
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(pane, longName) >= 0, 5000);
    const int widthWithTheName = pane->calculateOptimalWidth();
    QVERIFY(widthWithTheName > widthBefore);

    // KDirWatch's QFileSystemWatcher backend (Windows) compares folder times in seconds and misses a removal in the second of the creation.
    const qint64 createdAt = QFileInfo(m_testDir->path()).lastModified().toSecsSinceEpoch();
    QTRY_VERIFY_WITH_TIMEOUT(QDateTime::currentSecsSinceEpoch() > createdAt, 2000);
    QVERIFY(QFile::remove(m_testDir->url().toLocalFile() + QLatin1Char('/') + longName));
    QTRY_COMPARE_WITH_TIMEOUT(indexOfName(pane, longName), -1, 5000);
    QCOMPARE(pane->calculateOptimalWidth(), widthBefore);

    m_testDir->createFile(longName);
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(pane, longName) >= 0, 5000);
    QCOMPARE(pane->calculateOptimalWidth(), widthWithTheName);

    m_view->setZoomLevel(m_view->zoomLevel() + 2);
    QTRY_VERIFY_WITH_TIMEOUT(pane->calculateOptimalWidth() > widthWithTheName, 5000);
}

void DolphinColumnsViewLayoutTest::testNoJumpWhenSiblingSelectionReplacesWideColumn()
{
    auto *settings = ColumnsModeSettings::self();
    settings->setDynamicColumnWidth(true);
    settings->setMinColumnWidth(10);
    settings->setMinContentColumnWidth(10);
    // Up to the whole viewport, the width of the content.
    settings->setMaxVisibleColumns(1);

    // alpha/alpha-child holds a name far wider than the window, and alpha has a second folder
    // to move to.
    m_testDir->createFile(QStringLiteral("alpha/alpha-child/") + QString(200, QLatin1Char('w')) + QStringLiteral(".txt"));
    m_testDir->createDir(QStringLiteral("alpha/alpha-child2"));

    // A window too narrow to hold every column at once.
    m_view->resize(350, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);

    auto activeScreenX = [this]() {
        const int index = m_view->activeColumnIndex();
        return m_view->columnAt(index)->mapTo(m_view->m_scrollArea->viewport(), QPoint(0, 0)).x();
    };

    // root -> alpha -> alpha-child, so the wide column is the third one.
    activateColumn(0);
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnCount() > 1, 5000);
    navigateRight();
    selectItemInColumn(1, QStringLiteral("alpha-child"));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnCount() > 2, 5000);
    navigateRight();

    // The folder is listed after its column was added, so the column only takes its full width
    // then. The view has to follow it, rather than being pulled there by a later keystroke.
    QTRY_COMPARE_WITH_TIMEOUT(activeScreenX(), 0, 5000);

    navigateLeft();
    QTRY_COMPARE_WITH_TIMEOUT(activeScreenX(), 0, 5000);
    const int screenXBefore = activeScreenX();
    const int scrollBefore = m_view->m_scrollArea->horizontalScrollBar()->value();

    const int childWidthBefore = m_view->m_splitter->sizes().at(2);

    // Moving to the sibling folder replaces the wide column with one holding shorter names.
    // The replacement keeps the width, so nothing shifts under the folder being looked at.
    // alpha was listed before this test added the second folder, so wait for the watcher.
    auto *alphaPane = m_view->columnAt(1);
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(alphaPane, QStringLiteral("alpha-child2")) >= 0, 10000);

    selectItemInColumn(1, QStringLiteral("alpha-child2"));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnCount() > 2
                                 && m_view->columnAt(2)->dirUrl().adjusted(QUrl::StripTrailingSlash).fileName() == QStringLiteral("alpha-child2"),
                             5000);
    // UNAVOIDABLE: the relayout is posted with a zero timer and emits no signal, and the checks below are that nothing moved
    QTest::qWait(200); // UNAVOIDABLE: see above

    QCOMPARE(m_view->m_splitter->sizes().at(2), childWidthBefore);
    QCOMPARE(activeScreenX(), screenXBefore);
    QCOMPARE(m_view->m_scrollArea->horizontalScrollBar()->value(), scrollBefore);
}

void DolphinColumnsViewLayoutTest::testAColumnKeepsItsWidthWhenItIsEntered()
{
    auto *settings = ColumnsModeSettings::self();
    settings->setDynamicColumnWidth(true);
    settings->setMinColumnWidth(10);
    settings->setMinContentColumnWidth(10);
    // Up to the whole viewport, the width of the content.
    settings->setMaxVisibleColumns(1);

    // One folder holds a name far wider than the other, so the width of the column to the right
    // differs a great deal between the two.
    m_testDir->createFile(QStringLiteral("wide-names/") + QString(120, QLatin1Char('w')) + QStringLiteral(".txt"));
    m_testDir->createFile(QStringLiteral("short-names/s.txt"));

    activateColumn(0);

    // The root was listed before this test created the two folders, so wait for the watcher.
    auto *rootPane = m_view->columnAt(0);
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(rootPane, QStringLiteral("wide-names")) >= 0 && indexOfName(rootPane, QStringLiteral("short-names")) >= 0, 10000);

    selectItemInColumn(0, QStringLiteral("wide-names"));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnCount() > 1 && m_view->columnAt(1)->model()->count() > 0, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 200, 5000);
    const int wideWidth = m_view->m_splitter->sizes().at(1);

    // The folder with the shorter name needs less room, and the column keeps the width it has.
    selectItemInColumn(0, QStringLiteral("short-names"));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnCount() > 1
                                 && m_view->columnAt(1)->dirUrl().adjusted(QUrl::StripTrailingSlash).fileName() == QStringLiteral("short-names"),
                             5000);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnAt(1)->model()->count() > 0, 5000);
    QTest::qWait(200); // UNAVOIDABLE: the relayout is posted with a zero timer and emits no signal
    QCOMPARE(m_view->m_splitter->sizes().at(1), wideWidth);

    // Entering the column is not the user asking for a narrower one either.
    navigateRight();
    QCOMPARE(m_view->activeColumnIndex(), 1);
    QTest::qWait(200); // UNAVOIDABLE: see above
    QCOMPARE(m_view->m_splitter->sizes().at(1), wideWidth);
}

void DolphinColumnsViewLayoutTest::testShiftWheelScrollsTheColumns_data()
{
    QTest::addColumn<int>("extraFiles");

    QTest::newRow("short column") << 0;
    QTest::newRow("column that scrolls vertically") << 200;
}

void DolphinColumnsViewLayoutTest::testShiftWheelScrollsTheColumns()
{
    QFETCH(int, extraFiles);
    for (int i = 0; i < extraFiles; ++i) {
        m_testDir->createFile(QStringLiteral("alpha/alpha-child/file%1.txt").arg(i, 3, 10, QLatin1Char('0')));
    }

    m_view->resize(350, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);

    activateColumn(0);
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnCount() > 1, 5000);
    navigateRight();
    selectItemInColumn(1, QStringLiteral("alpha-child"));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnCount() > 2, 5000);
    waitForStableState();

    auto *container = m_view->columnAt(m_view->columnCount() - 1)->container();
    if (extraFiles > 0) {
        // Halfway down, so that the wheel could scroll the column either way.
        QTRY_VERIFY_WITH_TIMEOUT(container->verticalScrollBar()->maximum() > 0, 5000);
        container->verticalScrollBar()->setValue(container->verticalScrollBar()->maximum() / 2);
    }
    const int columnScrollBefore = container->verticalScrollBar()->value();

    // Until the columns have their widths, the range of the scrollbar still moves.
    auto *scrollBar = m_view->m_scrollArea->horizontalScrollBar();
    QTRY_VERIFY_WITH_TIMEOUT(scrollBar->maximum() > 0, 5000);
    int stableChecks = 0;
    for (int maximum = -1; stableChecks < 3;) {
        stableChecks = scrollBar->maximum() == maximum ? stableChecks + 1 : 0;
        maximum = scrollBar->maximum();
        QTest::qWait(100); // UNAVOIDABLE: no signal marks the last change of the range
    }
    scrollBar->setValue(scrollBar->maximum());
    const int scrollBefore = scrollBar->value();

    // Shift and the wheel turned up, over the last column, scroll towards the first column.
    auto *target = container->viewport();
    const QPointF position(target->width() / 2, target->height() / 2);
    QWheelEvent event(position, target->mapToGlobal(position), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::ShiftModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(target, &event);

    QTRY_VERIFY_WITH_TIMEOUT(scrollBar->value() < scrollBefore, 2000);
    // Less than a page: the scrollbar did not take Shift for a page step.
    QVERIFY(scrollBefore - scrollBar->value() < scrollBar->pageStep());
    // The column does not scroll, also not once a smooth scroll would have ended.
    QTest::qWait(300); // UNAVOIDABLE: checks that the column does not scroll
    QCOMPARE(container->verticalScrollBar()->value(), columnScrollBefore);
}

void DolphinColumnsViewLayoutTest::testClosingColumnsLeavesTheScrollPositionAlone()
{
    // Clicking a file closes the columns that stood for a folder, and the content is then
    // narrower than where the view is scrolled to. Pulling the scroll position back slides
    // everything sideways under the user, so the filler takes up what the position needs.
    auto *settings = ColumnsModeSettings::self();
    settings->setDynamicColumnWidth(true);
    settings->setMinColumnWidth(10);
    settings->setMinContentColumnWidth(10);
    // Up to the whole viewport, the width of the content.
    settings->setMaxVisibleColumns(1);

    // A name far wider than the window, so the columns do not fit and the view has somewhere to
    // scroll to.
    m_testDir->createFile(QStringLiteral("alpha/alpha-child/") + QString(200, QLatin1Char('w')) + QStringLiteral(".txt"));
    m_testDir->createDir(QStringLiteral("alpha/alpha-child2"));

    m_view->resize(350, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);

    activateColumn(0);
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnCount() > 1, 5000);
    navigateRight();
    selectItemInColumn(1, QStringLiteral("alpha-child"));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnCount() > 2, 5000);
    navigateRight();

    auto *scrollBar = m_view->m_scrollArea->horizontalScrollBar();
    QTRY_VERIFY_WITH_TIMEOUT(scrollBar->maximum() > 0, 5000);

    // Put alpha at the left edge: the user is looking at it, which is why they can click in it.
    auto *viewport = m_view->m_scrollArea->viewport();
    scrollBar->setValue(scrollBar->value() + m_view->columnAt(1)->mapTo(viewport, QPoint(0, 0)).x());
    QVERIFY(scrollBar->value() > 0);
    const int scrollBefore = scrollBar->value();

    // A file in alpha, the column the user is looking at, closes the one to its right.
    auto *pane = m_view->columnAt(1);
    const int fileIndex = indexOfName(pane, QStringLiteral("file1.txt"));
    QVERIFY(fileIndex >= 0);
    clickItem(pane, fileIndex);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);

    QCOMPARE(scrollBar->value(), scrollBefore);
    // The filler holds the width open, so the position is not merely set back and then clamped
    // away once the layout settles.
    const int neededWidth = scrollBefore + viewport->width();
    QVERIFY2(
        m_view->m_splitter->minimumWidth() >= neededWidth,
        qPrintable(QStringLiteral("splitter keeps %1, which is below the %2 the position needs").arg(m_view->m_splitter->minimumWidth()).arg(neededWidth)));
}

void DolphinColumnsViewLayoutTest::testAColumnWithNoWidthYetTakesUpNothing()
{
    // A column sized before its folder has listed takes the width of an empty model and then
    // resizes to the width of its content, which the user sees as the column jumping as it
    // opens. A column whose width is still pending takes up nothing at all, handle included.
    auto *settings = ColumnsModeSettings::self();
    settings->setDynamicColumnWidth(true);
    settings->setMinColumnWidth(10);
    settings->setMinContentColumnWidth(10);

    m_view->resize(900, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);

    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);
    const int rootWidth = m_view->m_splitter->sizes().at(0);

    m_view->columnAt(1)->setWidthPending(true);
    m_view->recalculateColumnWidths();

    QTRY_COMPARE_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1), 0, 5000);
    QVERIFY(!m_view->m_splitter->handle(1)->isVisible());
    // The column it was opened from keeps its place.
    QCOMPARE(m_view->m_splitter->sizes().at(0), rootWidth);

    m_view->columnAt(1)->setWidthPending(false);
    m_view->recalculateColumnWidths();
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);
    QVERIFY(m_view->m_splitter->handle(1)->isVisible());
}

void DolphinColumnsViewLayoutTest::testAColumnThatWaitedForItsWidthKeepsItsMinimum()
{
    // A column has no width while its folder lists, and takes back the minimum of every column
    // after that, so a drag cannot make it narrower than the others.
    ColumnsModeSettings::self()->setDynamicColumnWidth(true);

    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    auto *child = m_view->columnAt(1);
    QTRY_VERIFY_WITH_TIMEOUT(!child->isWidthPending(), 5000);

    QCOMPARE(child->minimumWidth(), m_view->columnAt(0)->minimumWidth());
    QVERIFY(child->minimumWidth() > 0);
}

void DolphinColumnsViewLayoutTest::testOpeningAColumnLeavesTheOnesBeforeItAlone()
{
    // The width the splitter is held at has to cover every column, the filler and every handle
    // that is drawn. One pixel short and the splitter takes that pixel out of one of the columns,
    // which moves every column after it as the new one opens.
    auto *settings = ColumnsModeSettings::self();
    settings->setDynamicColumnWidth(true);
    settings->setMinColumnWidth(200);
    settings->setMinContentColumnWidth(200);

    m_testDir->createDir("alpha/alpha-child/deep");
    m_testDir->createFile("alpha/alpha-child/deep/deep-file.txt");

    // Narrow enough that the columns overflow it, so the splitter is held at the width they take.
    m_view->resize(420, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);

    m_view->openChild(0, urlOf(QStringLiteral("alpha")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);
    m_view->openChild(1, urlOf(QStringLiteral("alpha/alpha-child")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(2) > 0, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->minimumWidth() > 0, 5000);

    const QList<int> before = m_view->m_splitter->sizes().mid(0, 3);

    m_view->openChild(2, urlOf(QStringLiteral("alpha/alpha-child/deep")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(3) > 0, 5000);

    QCOMPARE(m_view->m_splitter->sizes().mid(0, 3), before);

    // What the splitter is held at has to cover every column, the filler and every handle it
    // draws. A pixel short and it takes that pixel back out of a column, so no column ends up
    // with less than the width it asked for.
    auto *splitter = m_view->m_splitter;
    QVERIFY(splitter->minimumWidth() > 0); // The columns overflow, so it is held open.
    const int viewportWidth = m_view->m_scrollArea->viewport()->width();
    const QList<int> applied = splitter->sizes();
    for (int i = 0; i < m_view->columnCount(); ++i) {
        const int asked = qMin(viewportWidth, qMax(settings->minContentColumnWidth(), m_view->columnAt(i)->calculateOptimalWidth()));
        QVERIFY2(applied.at(i) == asked, qPrintable(QStringLiteral("column %1 asked for %2 and was given %3").arg(i).arg(asked).arg(applied.at(i))));
    }
}

void DolphinColumnsViewLayoutTest::testTheFirstVisibleColumnIsShownWhole()
{
    // When the columns do not fit, the view scrolls to the left edge of a column. A column cut on
    // its left shows its selection without the name of the folder it leads to.
    auto *settings = ColumnsModeSettings::self();
    settings->setDynamicColumnWidth(true);
    settings->setMinColumnWidth(200);
    settings->setMinContentColumnWidth(200);
    m_testDir->createDir("alpha/alpha-child/deep");

    m_view->resize(500, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);

    auto noColumnIsCut = [this]() {
        for (int i = 0; i < m_view->columnCount(); ++i) {
            const int left = m_view->columnAt(i)->mapTo(m_view->m_scrollArea->viewport(), QPoint(0, 0)).x();
            if (left < 0 && left + m_view->columnAt(i)->width() > 0) {
                return false;
            }
        }
        return true;
    };

    m_view->openChild(0, urlOf(QStringLiteral("alpha")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);
    m_view->openChild(1, urlOf(QStringLiteral("alpha/alpha-child")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(2) > 0, 5000);
    m_view->openChild(2, urlOf(QStringLiteral("alpha/alpha-child/deep")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(3) > 0, 5000);
    m_view->setActiveColumn(3);

    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->horizontalScrollBar()->value() > 0, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(noColumnIsCut(), 5000);
}

void DolphinColumnsViewLayoutTest::testTheActiveColumnStaysInViewWhenTheNextOneOpens()
{
    // In a split view one column can be all that fits, and showing the column that a click opened
    // moved the column with the focus out of view.
    auto *settings = ColumnsModeSettings::self();
    settings->setDynamicColumnWidth(false);
    settings->setMinColumnWidth(300);
    settings->setMinContentColumnWidth(300);

    m_view->resize(350, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);

    auto activeColumnIsInView = [this]() {
        const int left = m_view->columnAt(m_view->activeColumnIndex())->mapTo(m_view->m_scrollArea->viewport(), QPoint(0, 0)).x();
        return left >= 0 && left < m_view->m_scrollArea->viewport()->width();
    };

    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(m_view->columnAt(0), QStringLiteral("alpha")) >= 0, 5000);
    clickItem(m_view->columnAt(0), indexOfName(m_view->columnAt(0), QStringLiteral("alpha")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(m_view->columnAt(1), QStringLiteral("alpha-child")) >= 0, 5000);
    QTest::qWait(50); // UNAVOIDABLE: checks that the active column does not change
    QCOMPARE(m_view->activeColumnIndex(), 0);
    QVERIFY(activeColumnIsInView());

    clickItem(m_view->columnAt(1), indexOfName(m_view->columnAt(1), QStringLiteral("alpha-child")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);
    QTest::qWait(50); // UNAVOIDABLE: checks that the active column does not change
    QCOMPARE(m_view->activeColumnIndex(), 1);
    QVERIFY(activeColumnIsInView());
}

void DolphinColumnsViewLayoutTest::testWideningTheWindowShowsTheParentColumns()
{
    // A wider window shows the parent columns again instead of empty room after the last column.
    auto *settings = ColumnsModeSettings::self();
    settings->setDynamicColumnWidth(true);
    settings->setMinColumnWidth(200);
    settings->setMinContentColumnWidth(200);
    m_testDir->createDir("alpha/alpha-child/deep");

    m_view->resize(500, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);

    m_view->openChild(0, urlOf(QStringLiteral("alpha")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);
    m_view->openChild(1, urlOf(QStringLiteral("alpha/alpha-child")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(2) > 0, 5000);
    m_view->openChild(2, urlOf(QStringLiteral("alpha/alpha-child/deep")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(3) > 0, 5000);
    m_view->setActiveColumn(3);

    QScrollBar *scrollBar = m_view->m_scrollArea->horizontalScrollBar();
    QTRY_VERIFY_WITH_TIMEOUT(scrollBar->value() > 0, 5000);
    const int narrowScrollValue = scrollBar->value();

    // Dragging the window edge widens it a few pixels at a time.
    for (int width = 510; width <= 750; width += 10) {
        m_view->resize(width, 400);
        QCoreApplication::processEvents();
    }

    QWidget *viewport = m_view->m_scrollArea->viewport();
    auto lastRight = [this, viewport]() {
        QWidget *last = m_view->columnAt(m_view->columnCount() - 1);
        return last->mapTo(viewport, QPoint(last->width(), 0)).x();
    };
    QTRY_VERIFY_WITH_TIMEOUT(scrollBar->value() < narrowScrollValue, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(lastRight() <= viewport->width(), 5000);
    // No room is left after the last column while columns are scrolled out on the left.
    QTRY_VERIFY_WITH_TIMEOUT(scrollBar->value() == 0 || viewport->width() - lastRight() <= m_view->m_splitter->handleWidth(), 5000);
}

void DolphinColumnsViewLayoutTest::testTheLastColumnShowsALongNameInFull()
{
    // The last column shows a long name in full, within the view.
    auto *settings = ColumnsModeSettings::self();
    settings->setDynamicColumnWidth(true);
    settings->setMinColumnWidth(100);
    settings->setMinContentColumnWidth(100);
    settings->setMaxVisibleColumns(4);
    m_testDir->createFile(QStringLiteral("alpha/alpha-child/deep/") + QString(80, QLatin1Char('x')) + QStringLiteral(".txt"));

    m_view->resize(1000, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);

    m_view->openChild(0, urlOf(QStringLiteral("alpha")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);
    m_view->openChild(1, urlOf(QStringLiteral("alpha/alpha-child")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(2) > 0, 5000);
    m_view->openChild(2, urlOf(QStringLiteral("alpha/alpha-child/deep")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(3) > 0, 5000);

    const int viewportWidth = m_view->m_scrollArea->viewport()->width();
    QWidget *last = m_view->columnAt(3);
    QTRY_COMPARE_WITH_TIMEOUT(last->width(), qMin(viewportWidth, m_view->columnAt(3)->calculateOptimalWidth()), 5000);
    // The view scrolls to a new column once it is active.
    m_view->setActiveColumn(3);
    QTRY_VERIFY_WITH_TIMEOUT(last->mapTo(m_view->m_scrollArea->viewport(), QPoint(last->width(), 0)).x() <= viewportWidth, 5000);
}

void DolphinColumnsViewLayoutTest::testShortNamesGiveANarrowColumn()
{
    // With the default settings, a column adjusted to its content is narrower than a fixed one
    // when its names are short.
    auto *settings = ColumnsModeSettings::self();
    QVERIFY(settings->dynamicColumnWidth());

    m_view->resize(1600, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);

    m_view->openChild(0, urlOf(QStringLiteral("alpha")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);

    DolphinColumnPane *column = m_view->columnAt(1);
    QVERIFY(column->calculateOptimalWidth() < settings->minColumnWidth());
    QTRY_COMPARE_WITH_TIMEOUT(column->width(), qMax(settings->minContentColumnWidth(), column->calculateOptimalWidth()), 5000);
    QVERIFY(column->width() < settings->minColumnWidth());

    settings->setDynamicColumnWidth(false);
    m_view->recalculateColumnWidths(DolphinColumnsView::WidthPolicy::Refit);
    QTRY_VERIFY_WITH_TIMEOUT(column->width() >= settings->minColumnWidth(), 5000);
}

void DolphinColumnsViewLayoutTest::testANewFirstColumnTakesTheWidthOfItsContent()
{
    // A column that is inserted in a shown splitter has a size before the view gives it one. The
    // first column of a new place took that size as the width it could not go below.
    m_testDir->createFile(QStringLiteral("downloads/a-download-with-a-really-really-long-file-name-v2.tar.gz"));
    m_testDir->createDir("home/Desktop");
    const QUrl downloads = urlOf(QStringLiteral("downloads"));
    const QUrl home = urlOf(QStringLiteral("home"));
    DolphinColumnsView view(downloads, nullptr, DolphinView::ColumnsView);
    view.resize(1600, 400);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    DolphinColumnPane *column = view.columnAt(0);
    QTRY_COMPARE_WITH_TIMEOUT(view.m_splitter->sizes().at(0), qBound(150, column->calculateOptimalWidth(), view.m_scrollArea->viewport()->width() / 4), 5000);

    view.setUrl(home);
    QTRY_COMPARE_WITH_TIMEOUT(view.columnAt(0)->dirUrl(), home, 5000);
    column = view.columnAt(0);
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(column, QStringLiteral("Desktop")) >= 0, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(view.m_splitter->sizes().at(0), qMax(150, column->calculateOptimalWidth()), 5000);
}

void DolphinColumnsViewLayoutTest::testASmallWindowKeepsTheWidthOfAFixedColumnForLongNames()
{
    // When the columns do not fit, a new column adjusted to its content stops at a quarter of the
    // view, but not below the width of a fixed column. Below that, names that a fixed column shows in
    // full were elided. The columns that had room for their names when they opened keep it, and the
    // last column shows its names in full.
    auto *settings = ColumnsModeSettings::self();
    QVERIFY(settings->dynamicColumnWidth());
    const QString longName = QStringLiteral("a-fairly-long-document-name-with-a-version-v3-final.odt");
    m_testDir->createFile(QStringLiteral("names/") + longName);
    m_testDir->createFile(QStringLiteral("names/more/") + longName);
    m_testDir->createFile(QStringLiteral("names/more/deeper/") + longName);

    m_view->resize(1000, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);

    m_view->openChild(0, urlOf(QStringLiteral("names")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);

    // The width of the long name depends on the font. The view holds the first column and two
    // columns of the long name, and not a third.
    const int nameWidth = m_view->columnAt(1)->calculateOptimalWidth();
    const int viewportWidth = m_view->m_splitter->sizes().at(0) + 2 * nameWidth + nameWidth / 2;
    m_view->resize(m_view->width() - m_view->m_scrollArea->viewport()->width() + viewportWidth, 400);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width(), viewportWidth, 5000);
    // So the cap is the fixed width with any font.
    settings->setMinColumnWidth(qMax(settings->minColumnWidth(), viewportWidth / settings->maxVisibleColumns() + 1));
    QVERIFY(nameWidth > settings->minColumnWidth());

    m_view->openChild(1, urlOf(QStringLiteral("names/more")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(2) > 0, 5000);
    m_view->openChild(2, urlOf(QStringLiteral("names/more/deeper")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(3) > 0, 5000);

    for (int i = 1; i < 3; ++i) {
        QTRY_COMPARE_WITH_TIMEOUT(m_view->m_splitter->sizes().at(i), m_view->columnAt(i)->calculateOptimalWidth(), 5000);
    }
    DolphinColumnPane *last = m_view->columnAt(3);
    QVERIFY(last->calculateOptimalWidth() > settings->minColumnWidth());
    QTRY_COMPARE_WITH_TIMEOUT(m_view->m_splitter->sizes().at(3), last->calculateOptimalWidth(), 5000);
}

void DolphinColumnsViewLayoutTest::testAColumnShowsItsNamesWhileTheColumnsFit()
{
    // A column takes the width of its longest name while there is room for it in the view, and keeps
    // it when more columns open. A new column that finds no room stops at the cap, or at the room
    // left after the columns before it.
    auto *settings = ColumnsModeSettings::self();
    QVERIFY(settings->dynamicColumnWidth());
    const QString longName = QStringLiteral("A Material Analysis of Earthbag Housing - Nikul Vadgama - revised edition.pdf");
    m_testDir->createFile(QStringLiteral("books/") + longName);
    m_testDir->createFile(QStringLiteral("books/sub/") + longName);
    m_testDir->createFile(QStringLiteral("books/sub/deep/") + longName);

    m_view->resize(1600, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);
    const int viewportWidth = m_view->m_scrollArea->viewport()->width();
    const int maxVisible = settings->maxVisibleColumns();
    const int cap = qMax(settings->minColumnWidth(), (viewportWidth - (maxVisible - 1) * m_view->m_splitter->handleWidth()) / maxVisible);

    m_view->openChild(0, urlOf(QStringLiteral("books")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);
    DolphinColumnPane *books = m_view->columnAt(1);
    QVERIFY(books->calculateOptimalWidth() > cap);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1), books->calculateOptimalWidth(), 5000);

    m_view->openChild(1, urlOf(QStringLiteral("books/sub")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(2) > 0, 5000);
    m_view->openChild(2, urlOf(QStringLiteral("books/sub/deep")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(3) > 0, 5000);
    QTest::qWait(200); // UNAVOIDABLE: the relayout is posted with a zero timer and emits no signal
    QCOMPARE(m_view->m_splitter->sizes().at(1), books->calculateOptimalWidth());
    DolphinColumnPane *deep = m_view->columnAt(3);
    QWidget *viewport = m_view->m_scrollArea->viewport();
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(3) == deep->calculateOptimalWidth()
                                 || deep->mapTo(viewport, QPoint(deep->width(), 0)).x() == viewport->width(),
                             5000);
    QVERIFY(m_view->m_splitter->sizes().at(3) >= cap);
}

void DolphinColumnsViewLayoutTest::testColumnIsNeverWiderThanTheViewport()
{
    // A column that fits its content stops at the width of the viewport, so scrolling to it always
    // reaches its right edge, where its vertical scrollbar is.
    auto *settings = ColumnsModeSettings::self();
    settings->setDynamicColumnWidth(true);
    settings->setMinColumnWidth(10);
    settings->setMinContentColumnWidth(10);

    // A name far longer than the window is wide.
    m_testDir->createFile(QString(200, QLatin1Char('x')) + QStringLiteral(".txt"));
    m_view->resize(400, 400);

    auto *scrollArea = m_view->findChild<QScrollArea *>();
    QVERIFY(scrollArea);
    auto *splitter = m_view->findChild<QSplitter *>();
    QVERIFY(splitter);

    activateColumn(0);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnAt(0)->calculateOptimalWidth() > scrollArea->viewport()->width(), 5000);
    m_view->recalculateColumnWidths();

    const int columnWidth = splitter->sizes().at(0);
    const int viewportWidth = scrollArea->viewport()->width();
    QVERIFY2(columnWidth <= viewportWidth, qPrintable(QStringLiteral("column (%1) should fit the viewport (%2)").arg(columnWidth).arg(viewportWidth)));
}

// A column that replaces another keeps its width, also when the names of its folder need more room
// than the view has: they elide, rather than the column dropping to the cap.
void DolphinColumnsViewLayoutTest::testAReplacingColumnKeepsTheWidthWhenItsNamesDoNotFit()
{
    auto *settings = ColumnsModeSettings::self();
    QVERIFY(settings->dynamicColumnWidth());
    m_testDir->createFile(QStringLiteral("fits/") + QString(70, QLatin1Char('f')) + QStringLiteral(".epub"));
    m_testDir->createFile(QStringLiteral("too-wide/") + QString(150, QLatin1Char('w')) + QStringLiteral(".epub"));

    m_view->resize(966, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);
    activateColumn(0);
    auto *rootPane = m_view->columnAt(0);
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(rootPane, QStringLiteral("fits")) >= 0 && indexOfName(rootPane, QStringLiteral("too-wide")) >= 0, 10000);

    selectItemInColumn(0, QStringLiteral("fits"));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnCount() > 1 && m_view->columnAt(1)->model()->count() == 1, 5000);
    // Room for the name that fits, whatever width the font gives it.
    const int frame = m_view->width() - m_view->m_scrollArea->viewport()->width();
    m_view->resize(qMax(m_view->width(), frame + m_view->columnAt(1)->calculateOptimalWidth() + 100), 400);
    const int cap = qMax(settings->minColumnWidth(),
                         (m_view->m_scrollArea->viewport()->width() - (settings->maxVisibleColumns() - 1) * m_view->m_splitter->handleWidth())
                             / settings->maxVisibleColumns());
    QTRY_COMPARE_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1), m_view->columnAt(1)->calculateOptimalWidth(), 5000);
    const int fitsWidth = m_view->m_splitter->sizes().at(1);
    QVERIFY(fitsWidth > cap);

    selectItemInColumn(0, QStringLiteral("too-wide"));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnCount() > 1
                                 && m_view->columnAt(1)->dirUrl().adjusted(QUrl::StripTrailingSlash).fileName() == QStringLiteral("too-wide")
                                 && m_view->columnAt(1)->model()->count() == 1,
                             5000);
    QTest::qWait(200); // UNAVOIDABLE: the relayout is posted with a zero timer and emits no signal
    QVERIFY(m_view->columnAt(1)->calculateOptimalWidth() > m_view->m_scrollArea->viewport()->width());
    // As the last column, it does not narrow and shows as much of its names as the view can.
    QVERIFY(fitsWidth < m_view->m_scrollArea->viewport()->width());
    QTRY_COMPARE_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1), m_view->m_scrollArea->viewport()->width(), 5000);
}

// A gap after the last column that is too narrow to show anything is taken by the last column, rather
// than showing a sliver of the window background next to it.
void DolphinColumnsViewLayoutTest::testALastColumnAlmostAtTheEdgeReachesIt()
{
    m_view->resize(1000, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);
    m_view->openChild(0, urlOf(QStringLiteral("alpha")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);

    const int viewportWidth = m_view->m_scrollArea->viewport()->width();
    const int handles = 2 * m_view->m_splitter->handleWidth();
    // As after dragging the handle on the right of the last column nearly to the edge.
    const int almostAll = viewportWidth - m_view->m_splitter->sizes().at(0) - handles - 3;
    m_view->m_customColumnWidths[1] = almostAll;
    m_view->recalculateColumnWidths();
    QCOMPARE(m_view->m_splitter->sizes().at(2), 0);
    QCOMPARE(m_view->m_splitter->sizes().at(1), almostAll + 3);

    // A gap a column could use stays.
    m_view->m_customColumnWidths[1] = almostAll - 200;
    m_view->recalculateColumnWidths();
    QCOMPARE(m_view->m_splitter->sizes().at(1), almostAll - 200);
    QCOMPARE(m_view->m_splitter->sizes().at(2), 203);
}

// A handle belongs to the column on its left. The columns after it move, and the total width follows.
void DolphinColumnsViewLayoutTest::testDraggingAHandleResizesOnlyTheColumnOnItsLeft()
{
    m_view->resize(1000, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);
    m_view->setUrl(urlOf(QStringLiteral("alpha/alpha-child")));
    waitForStableState();
    QCOMPARE(m_view->columnCount(), 3);

    auto *splitter = m_view->m_splitter;
    QTRY_VERIFY_WITH_TIMEOUT(splitter->sizes().at(2) > 0, 5000);
    const QList<int> before = splitter->sizes();
    QSplitterHandle *handle = splitter->handle(1);
    // Through the QWindow, so the press reaches the handle under it and the handle keeps the moves.
    QWindow *window = m_view->window()->windowHandle();
    QVERIFY(window);
    const QPoint pressPos = handle->mapTo(m_view->window(), QPoint(handle->width() / 2, handle->height() / 2));

    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, pressPos);
    QTest::mouseMove(window, pressPos + QPoint(-40, 0));
    QCOMPARE(splitter->sizes().at(0), before.at(0) - 40);
    QCOMPARE(splitter->sizes().at(1), before.at(1));
    QCOMPARE(splitter->sizes().at(2), before.at(2));

    QTest::mouseMove(window, pressPos + QPoint(60, 0));
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, pressPos + QPoint(60, 0));
    QCOMPARE(QGuiApplication::mouseButtons(), Qt::NoButton);
    QCOMPARE(splitter->sizes().at(0), before.at(0) + 60);
    QCOMPARE(splitter->sizes().at(1), before.at(1));
    QCOMPARE(splitter->sizes().at(2), before.at(2));
    QCOMPARE(m_view->m_customColumnWidths.keys(), QList<int>{0});
}

void DolphinColumnsViewLayoutTest::testResizingKeepsTheWidthOfTheLastColumn()
{
    // While the window shrinks and grows, the last column keeps the width of its names, and the same
    // width of the window gives the same columns in both directions.
    const QString longName = QStringLiteral("A Material Analysis of Earthbag Housing - Nikul Vadgama - revised edition.pdf");
    m_testDir->createFile(QStringLiteral("books/") + longName);
    m_testDir->createFile(QStringLiteral("books/sub/") + longName);

    m_view->resize(1400, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);
    m_view->openChild(0, urlOf(QStringLiteral("books")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);
    m_view->openChild(1, urlOf(QStringLiteral("books/sub")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(2) > 0, 5000);
    m_view->setActiveColumn(2);
    DolphinColumnPane *last = m_view->columnAt(2);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->m_splitter->sizes().at(2), last->calculateOptimalWidth(), 5000);

    QWidget *viewport = m_view->m_scrollArea->viewport();
    // The narrowest window still shows the names of the last column, whatever width the font gives them.
    const int narrowest = qMax(700, m_view->width() - viewport->width() + last->calculateOptimalWidth() + 100);
    const int widest = narrowest + 700;
    QScrollBar *scrollBar = m_view->m_scrollArea->horizontalScrollBar();
    const int sliver = m_view->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, m_view);
    QHash<int, std::pair<QList<int>, int>> layouts;
    auto step = [&](int width) {
        m_view->resize(width, 400);
        QCoreApplication::processEvents();
        const int lastWidth = m_view->m_splitter->sizes().at(2);
        QVERIFY2(lastWidth >= last->calculateOptimalWidth() && lastWidth < last->calculateOptimalWidth() + sliver, qPrintable(QString::number(width)));
        QVERIFY(last->mapTo(viewport, QPoint(last->width(), 0)).x() <= viewport->width());
        const auto layout = std::make_pair(m_view->m_splitter->sizes(), scrollBar->value());
        if (layouts.contains(width)) {
            QCOMPARE(layout, layouts.value(width));
        }
        layouts.insert(width, layout);
    };
    for (int width = widest; width >= narrowest; width -= 25) {
        step(width);
    }
    for (int width = narrowest; width <= widest; width += 25) {
        step(width);
    }
}

void DolphinColumnsViewLayoutTest::testALastColumnOfACustomWidthKeepsIt()
{
    // A width that the user gave to the last column stays through a resize of the window.
    const QString longName = QStringLiteral("A Material Analysis of Earthbag Housing - Nikul Vadgama - revised edition.pdf");
    m_testDir->createFile(QStringLiteral("books/") + longName);

    m_view->resize(1400, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);
    m_view->openChild(0, urlOf(QStringLiteral("books")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);
    m_view->resizeColumn(1, 250);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1), 250, 5000);

    for (int width : {900, 600, 1200}) {
        m_view->resize(width, 400);
        QCoreApplication::processEvents();
        QCOMPARE(m_view->m_splitter->sizes().at(1), 250);
    }
}

void DolphinColumnsViewLayoutTest::testDoubleClickRightOfTheLastColumnKeepsItInView()
{
    // Fitting the last column to its names keeps its right edge in the view, without empty room after it.
    const QString longName = QStringLiteral("A Material Analysis of Earthbag Housing - Nikul Vadgama - revised edition.pdf");
    m_testDir->createFile(QStringLiteral("books/") + longName);
    m_testDir->createFile(QStringLiteral("books/sub/") + longName);

    m_view->resize(900, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);
    m_view->openChild(0, urlOf(QStringLiteral("books")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);
    m_view->openChild(1, urlOf(QStringLiteral("books/sub")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(2) > 0, 5000);
    DolphinColumnPane *last = m_view->columnAt(2);
    // Room for the names of the last column, whatever width the font gives them.
    QTRY_VERIFY_WITH_TIMEOUT(last->model()->count() > 0, 5000);
    const int frame = m_view->width() - m_view->m_scrollArea->viewport()->width();
    m_view->resize(qMax(m_view->width(), frame + last->calculateOptimalWidth() + 100), 400);
    m_view->resizeColumn(2, 200);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(2) < last->calculateOptimalWidth(), 5000);

    auto *splitter = m_view->m_splitter;
    QSplitterHandle *lastBorder = splitter->handle(splitter->indexOf(m_view->m_filler));
    QTest::mouseDClick(lastBorder, Qt::LeftButton);
    // mouseDClick() leaves the button held, and every later test would navigate with it down.
    QTest::mouseRelease(lastBorder, Qt::LeftButton);

    QWidget *viewport = m_view->m_scrollArea->viewport();
    QTRY_COMPARE_WITH_TIMEOUT(splitter->sizes().at(2), last->calculateOptimalWidth(), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(last->mapTo(viewport, QPoint(last->width(), 0)).x(), viewport->width(), 5000);
}

void DolphinColumnsViewLayoutTest::testResizingSlidesTheColumnsAPixelAtATime()
{
    // A pixel of width moves the columns by about a pixel, so a drag of the window edge never
    // makes a whole column appear or disappear at once. The last column stays at the right edge.
    m_testDir->createDir(QStringLiteral("boot/efi/EFI/opensuse"));
    m_testDir->createDir(QStringLiteral("boot/grub2"));
    m_testDir->createFile(QStringLiteral("boot/System.map-6.18.54-1-longterm"));

    m_view->resize(1000, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);
    m_view->openChild(0, urlOf(QStringLiteral("boot")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);
    m_view->openChild(1, urlOf(QStringLiteral("boot/efi")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(2) > 0, 5000);
    m_view->openChild(2, urlOf(QStringLiteral("boot/efi/EFI")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(3) > 0, 5000);
    m_view->setActiveColumn(2);

    QWidget *viewport = m_view->m_scrollArea->viewport();
    // Start from a width where all columns fit. A resize narrows a column that grew past the cap,
    // so the sweep starts from the layout a resize gives.
    DolphinColumnPane *last = m_view->columnAt(3);
    const int columnsWidth = last->mapTo(m_view->m_splitter, QPoint(last->width(), 0)).x();
    const int widest = qMax(1000, m_view->width() - viewport->width() + columnsWidth + 100);
    m_view->resize(widest, 400);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->width(), widest, 5000);
    QCoreApplication::processEvents();

    auto lefts = [this, viewport]() {
        QList<int> result;
        for (int i = 0; i < m_view->columnCount(); ++i) {
            result.append(m_view->columnAt(i)->mapTo(viewport, QPoint(0, 0)).x());
        }
        return result;
    };
    DolphinColumnPane *active = m_view->columnAt(2);
    QList<int> previous = lefts();
    auto step = [&](int width) {
        m_view->resize(width, 400);
        QCoreApplication::processEvents();
        const QList<int> current = lefts();
        for (int i = 0; i < current.size(); ++i) {
            QVERIFY2(qAbs(current.at(i) - previous.at(i)) <= 2,
                     qPrintable(QStringLiteral("width %1 column %2: %3 -> %4").arg(width).arg(i).arg(previous.at(i)).arg(current.at(i))));
        }
        previous = current;
        // While the active column fits, the columns end at the right edge, before the handle of the
        // filler, without a gap.
        if (active->width() + last->width() < viewport->width() && current.first() < 0) {
            const int gap = viewport->width() - last->mapTo(viewport, QPoint(last->width(), 0)).x();
            QVERIFY2(gap >= 0 && gap <= m_view->m_splitter->handleWidth(), qPrintable(QStringLiteral("width %1: gap %2").arg(width).arg(gap)));
        }
    };
    for (int width = widest; width >= 300 && !QTest::currentTestFailed(); --width) {
        step(width);
    }
    for (int width = 300; width <= widest && !QTest::currentTestFailed(); ++width) {
        step(width);
    }
}

void DolphinColumnsViewLayoutTest::testWideningTheWindowHidesTheScrollbarForGood()
{
    // Once the window is wide enough for the columns, a wider window keeps the horizontal
    // scrollbar hidden, also while the names are longer than the widest a column gets.
    const QString first = QStringLiteral("a-first-folder-with-a-name-longer-than-a-column-can-show");
    const QString second = first + QStringLiteral("/a-second-folder-with-a-name-longer-than-a-column-can-show");
    const QString third = second + QStringLiteral("/a-third-folder-with-a-name-longer-than-a-column-can-show");
    m_testDir->createDir(third);
    m_testDir->createFile(third + QStringLiteral("/a-file.txt"));

    m_view->resize(400, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);
    m_view->openChild(0, urlOf(first));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);
    m_view->openChild(1, urlOf(second));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(2) > 0, 5000);
    m_view->openChild(2, urlOf(third));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(3) > 0, 5000);
    QScrollBar *scrollBar = m_view->m_scrollArea->horizontalScrollBar();
    QTRY_VERIFY_WITH_TIMEOUT(scrollBar->isVisible(), 5000);

    int hiddenAt = 0;
    for (int width = 400; width <= 1600 && !QTest::currentTestFailed(); ++width) {
        m_view->resize(width, 400);
        QCoreApplication::processEvents();
        if (!scrollBar->isVisible() && hiddenAt == 0) {
            hiddenAt = width;
        }
        QVERIFY2(hiddenAt == 0 || !scrollBar->isVisible(),
                 qPrintable(QStringLiteral("width %1: the scrollbar shows again after hiding at %2").arg(width).arg(hiddenAt)));
    }
    QVERIFY(hiddenAt > 0);
}

void DolphinColumnsViewLayoutTest::testANewItemKeepsAColumnCutOnTheLeft()
{
    // A column that gets a new item and keeps its width leaves the columns where they are, also
    // while the first one is cut on the left.
    m_testDir->createDir(QStringLiteral("boot/efi/EFI/opensuse"));
    m_testDir->createDir(QStringLiteral("boot/grub2"));

    m_view->resize(1000, 400);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_scrollArea->viewport()->width() > 0, 5000);
    m_view->openChild(0, urlOf(QStringLiteral("boot")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(1) > 0, 5000);
    m_view->openChild(1, urlOf(QStringLiteral("boot/efi")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(2) > 0, 5000);
    m_view->openChild(2, urlOf(QStringLiteral("boot/efi/EFI")));
    QTRY_VERIFY_WITH_TIMEOUT(m_view->m_splitter->sizes().at(3) > 0, 5000);
    m_view->setActiveColumn(2);
    QCoreApplication::processEvents();

    QWidget *viewport = m_view->m_scrollArea->viewport();
    DolphinColumnPane *first = m_view->columnAt(0);
    DolphinColumnPane *last = m_view->columnAt(3);
    const int columnsWidth = last->mapTo(m_view->m_splitter, QPoint(last->width(), 0)).x();
    m_view->resize(m_view->width() - viewport->width() + columnsWidth - 20, 400);
    QTRY_VERIFY_WITH_TIMEOUT(first->mapTo(viewport, QPoint(0, 0)).x() < 0, 5000);
    const int firstLeft = first->mapTo(viewport, QPoint(0, 0)).x();
    QVERIFY(firstLeft + first->width() > 0);
    const int lastWidth = last->width();
    const int count = last->model()->count();

    m_testDir->createFile(QStringLiteral("boot/efi/EFI/x"));
    QTRY_COMPARE_WITH_TIMEOUT(last->model()->count(), count + 1, 5000);
    QCoreApplication::processEvents();

    QCOMPARE(last->width(), lastWidth);
    QCOMPARE(first->mapTo(viewport, QPoint(0, 0)).x(), firstLeft);
}

QTEST_MAIN(DolphinColumnsViewLayoutTest)

#include "dolphincolumnsviewlayouttest.moc"
