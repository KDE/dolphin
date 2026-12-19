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

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDir>
#include <QGraphicsView>
#include <QPointer>
#include <QProxyStyle>
#include <QSignalSpy>
#include <QTest>
#include <QWindow>

/**
 * What is selected and marked in the columns.
 */
class DolphinColumnsViewSelectionTest : public DolphinColumnsViewTestBase
{
    Q_OBJECT

private Q_SLOTS:
    void testSelectionMatchesActiveColumn();
    void testSelectionPreservedAcrossNavigation();
    void testLeftKeyClearsChildSelection();
    void testClosingTheActiveColumnReportsTheSelectionLeft();
    void testSeveralSelectedItemsShowNoFolder();
    void testShiftArrowExtendsTheSelection();
    void testACreatedFolderIsSelected();
    void testItemsMarkedToSelectAreSelected();
    void testDeletingSelectsTheNextItem();
    void testAFolderCreatedBeforeAColumnClickIsNotSelectedLater();
    void testEveryFolderOnThePathIsMarkedInItsParent();
    void testAColumnShowsItsOpenFolder_data();
    void testAColumnShowsItsOpenFolder();
    void testAClickedItemTakesTheHighlightFromTheActiveOne();
    void testAClickInSelectionModeOnlySelects();
};

void DolphinColumnsViewSelectionTest::testSelectionMatchesActiveColumn()
{
    auto *pane = m_view->columnAt(m_view->activeColumnIndex());
    QVERIFY(pane);
    auto *selectionManager = pane->controller()->selectionManager();
    QVERIFY(selectionManager);

    selectionManager->clearSelection();
    selectionManager->setCurrentItem(0);
    selectionManager->setSelected(0, 1, KItemListSelectionManager::Select);
    QVERIFY(selectionManager->hasSelection());

    KFileItemList selected = m_view->selectedItems();
    QCOMPARE(selected.count(), 1);
}

void DolphinColumnsViewSelectionTest::testSelectionPreservedAcrossNavigation()
{
    activateColumn(0);
    selectItemInColumn(0, "beta");
    navigateRight();

    const int childIdx = m_view->activeColumnIndex();
    QVERIFY(childIdx >= 1);
    auto *childSelectionManager = m_view->columnAt(childIdx)->controller()->selectionManager();
    childSelectionManager->setSelected(0, 1, KItemListSelectionManager::Select);
    QVERIFY(childSelectionManager->hasSelection());

    navigateLeft();
    QCOMPARE(m_view->activeColumnIndex(), 0);

    // Navigate forward again, child selection should still be intact
    navigateRight();
    QVERIFY(childSelectionManager->hasSelection());
}

void DolphinColumnsViewSelectionTest::testLeftKeyClearsChildSelection()
{
    activateColumn(0);
    selectItemInColumn(0, "alpha");
    navigateRight();

    const int childIdx = m_view->activeColumnIndex();
    QVERIFY(childIdx >= 1);

    auto *childSelectionManager = m_view->columnAt(childIdx)->controller()->selectionManager();
    childSelectionManager->setSelected(0, 1, KItemListSelectionManager::Select);
    QVERIFY(childSelectionManager->hasSelection());

    // Left key moves focus to parent column but preserves child selection
    navigateLeft();
    QCOMPARE(m_view->activeColumnIndex(), 0);
    QVERIFY(childSelectionManager->hasSelection());
}

void DolphinColumnsViewSelectionTest::testEveryFolderOnThePathIsMarkedInItsParent()
{
    // Restoring a session opens the columns for a url that is already several folders deep, so
    // each of them is asked to mark its child before it has listed and the item does not exist
    // yet. The mark has to be put on once the listing arrives.
    m_view->setUrl(urlOf(QStringLiteral("alpha/alpha-child")));
    waitForStableState();
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);

    auto markedNameIn = [this](int column) {
        auto *selectionManager = m_view->columnAt(column)->controller()->selectionManager();
        const int current = selectionManager->currentItem();
        if (current < 0 || !selectionManager->isSelected(current)) {
            return QString();
        }
        return m_view->columnAt(column)->model()->fileItem(current).name();
    };

    QTRY_COMPARE_WITH_TIMEOUT(markedNameIn(0), QStringLiteral("alpha"), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(markedNameIn(1), QStringLiteral("alpha-child"), 5000);
}

void DolphinColumnsViewSelectionTest::testClosingTheActiveColumnReportsTheSelectionLeft()
{
    // The folder of the active column is deleted, and the column before it becomes active. The
    // Information panel and the status bar follow selectionChanged(), so the selection of that
    // column is reported, not the one of the closed column.
    QStringList reported{QStringLiteral("<none>")};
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
    QTRY_COMPARE(reported, QStringList{QStringLiteral("beta-file.txt")});

    QVERIFY(QDir(m_testDir->path() + QStringLiteral("/beta")).removeRecursively());
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 1, 10000);
    QCOMPARE(m_view->activeColumnIndex(), 0);
    QTRY_COMPARE(reported, QStringList());
    disconnect(m_view, nullptr, this, nullptr);
}

void DolphinColumnsViewSelectionTest::testSeveralSelectedItemsShowNoFolder()
{
    // A column with several selected items shows none of them, so the columns after
    // it close. Going to a folder from outside then leaves only that folder selected.
    ColumnsModeSettings::self()->setMinColumnWidth(150);
    ColumnsModeSettings::self()->setMinContentColumnWidth(150);
    m_view->setUrl(urlOf(QStringLiteral("alpha/alpha-child")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);
    auto *rootPane = m_view->columnAt(0);
    auto *rootSelection = rootPane->controller()->selectionManager();
    auto *graphicsView = qobject_cast<QGraphicsView *>(rootPane->container()->viewport());
    QVERIFY(graphicsView);
    const QPoint gammaPos = graphicsView->mapFromScene(rootPane->itemListView()->itemRect(indexOfName(rootPane, QStringLiteral("gamma"))).center());

    QTest::mouseClick(graphicsView->viewport(), Qt::LeftButton, Qt::ControlModifier, gammaPos);
    QTRY_COMPARE(rootSelection->selectedItems().count(), 2);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 1, 5000);
    QCOMPARE(m_view->activeColumnIndex(), 0);

    m_view->setUrl(urlOf(QStringLiteral("alpha/alpha-child")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);
    QCOMPARE(rootSelection->selectedItems().count(), 1);
    QVERIFY(rootSelection->isSelected(indexOfName(rootPane, QStringLiteral("alpha"))));
}

void DolphinColumnsViewSelectionTest::testShiftArrowExtendsTheSelection()
{
    // Shift+Down selects a range, as in the other view modes, and a range shows no folder.
    // A folder before alpha, for the range that Shift+Up selects.
    m_testDir->createDir("aardvark");
    m_view->setUrl(urlOf(QStringLiteral("alpha/alpha-child")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);
    activateColumn(0);
    auto *rootPane = m_view->columnAt(0);
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(rootPane, QStringLiteral("aardvark")) >= 0, 10000);
    auto *rootSelection = rootPane->controller()->selectionManager();
    const int alphaIndex = indexOfName(rootPane, QStringLiteral("alpha"));
    QVERIFY(alphaIndex > 0 && alphaIndex + 1 < rootPane->model()->count());
    QVERIFY(rootSelection->isSelected(alphaIndex));
    QCOMPARE(rootSelection->currentItem(), alphaIndex);

    // A key sent to the window sets QGuiApplication::keyboardModifiers(), as a real key press does.
    QWindow *window = m_view->window()->windowHandle();
    QTest::keyClick(window, Qt::Key_Down, Qt::ShiftModifier);
    QTRY_COMPARE(rootSelection->selectedItems().count(), 2);
    QVERIFY(rootSelection->isSelected(alphaIndex));
    QVERIFY(rootSelection->isSelected(alphaIndex + 1));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 1, 5000);
    QCOMPARE(m_view->activeColumnIndex(), 0);

    QTest::keyClick(window, Qt::Key_Up, Qt::ShiftModifier);
    QTest::keyClick(window, Qt::Key_Up, Qt::ShiftModifier);
    QTRY_COMPARE(rootSelection->selectedItems().count(), 2);
    QVERIFY(rootSelection->isSelected(alphaIndex - 1));
    QVERIFY(rootSelection->isSelected(alphaIndex));
    QCOMPARE(m_view->columnCount(), 1);

    // Ctrl moves only the current item, so the selection and the columns stay.
    QTest::keyClick(window, Qt::Key_Down, Qt::ControlModifier);
    QCOMPARE(rootSelection->currentItem(), alphaIndex);
    QCOMPARE(rootSelection->selectedItems().count(), 2);
    QCOMPARE(m_view->columnCount(), 1);

    // An arrow key alone selects one item, and a folder shows its content.
    QTest::keyClick(window, Qt::Key_Down);
    QCOMPARE(rootSelection->selectedItems().count(), 1);
    QVERIFY(rootSelection->isSelected(alphaIndex + 1));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QCOMPARE(m_view->columnAt(1)->dirUrl(), urlOf(QStringLiteral("beta")));
    QTest::keyClick(window, Qt::Key_Up);
    QCOMPARE(rootSelection->selectedItems().count(), 1);
    QVERIFY(rootSelection->isSelected(alphaIndex));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QCOMPARE(m_view->columnAt(1)->dirUrl(), urlOf(QStringLiteral("alpha")));
}

void DolphinColumnsViewSelectionTest::testACreatedFolderIsSelected()
{
    // "Create New" creates in the url, the folder of the last column, and selects the folder it
    // created there, as in the other view modes. That column becomes the active one.
    m_view->setUrl(urlOf(QStringLiteral("alpha")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    selectItemInColumn(1, QStringLiteral("alpha-child"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);
    QCOMPARE(m_view->activeColumnIndex(), 1);
    QCOMPARE(m_view->url().adjusted(QUrl::StripTrailingSlash), urlOf(QStringLiteral("alpha/alpha-child")));

    const QUrl createdUrl = urlOf(QStringLiteral("alpha/alpha-child/created"));
    m_testDir->createDir("alpha/alpha-child/created");
    QMetaObject::invokeMethod(m_view, "observeCreatedDirectory", Q_ARG(QUrl, createdUrl));
    QCOMPARE(m_view->activeColumnIndex(), 2);

    const QPointer<DolphinColumnPane> childPane = m_view->columnAt(2);
    QVERIFY(childPane);
    QTRY_VERIFY_WITH_TIMEOUT(childPane && indexOfName(childPane, QStringLiteral("created")) >= 0, 10000);
    const int createdIndex = indexOfName(childPane, QStringLiteral("created"));
    QTRY_VERIFY_WITH_TIMEOUT(childPane && childPane->controller()->selectionManager()->isSelected(createdIndex), 5000);
    QCOMPARE(childPane->controller()->selectionManager()->selectedItems().count(), 1);
    QCOMPARE(childPane->controller()->selectionManager()->currentItem(), createdIndex);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(m_view->columnCount() - 1)->dirUrl(), createdUrl, 5000);
}

void DolphinColumnsViewSelectionTest::testItemsMarkedToSelectAreSelected()
{
    // "Show in folder" and dolphin --select mark the item before they set the url.
    m_view->markUrlsAsSelected({urlOf(QStringLiteral("alpha/file2.txt"))});
    m_view->markUrlAsCurrent(urlOf(QStringLiteral("alpha/file2.txt")));
    m_view->setUrl(urlOf(QStringLiteral("alpha")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    auto *alphaPane = m_view->columnAt(1);
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(alphaPane, QStringLiteral("file2.txt")) >= 0, 5000);
    const int fileIndex = indexOfName(alphaPane, QStringLiteral("file2.txt"));
    QTRY_VERIFY_WITH_TIMEOUT(alphaPane->controller()->selectionManager()->isSelected(fileIndex), 5000);
    QCOMPARE(alphaPane->controller()->selectionManager()->currentItem(), fileIndex);
    QCOMPARE(m_view->activeColumnIndex(), 1);
}

void DolphinColumnsViewSelectionTest::testDeletingSelectsTheNextItem()
{
    // After Delete, the item after the deleted one is selected, as in the other view modes (bug 419914).
    KConfigGroup confirmations = KSharedConfig::openConfig(QStringLiteral("kiorc"), KConfig::NoGlobals)->group(QStringLiteral("Confirmations"));
    confirmations.writeEntry("ConfirmDelete", false);
    m_view->setUrl(urlOf(QStringLiteral("alpha")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    const QPointer<DolphinColumnPane> alphaPane = m_view->columnAt(1);
    QTRY_COMPARE_WITH_TIMEOUT(alphaPane->model()->count(), 3, 5000);
    // The first file, whichever the sorting puts first, so that another item follows it.
    int deletedIndex = 0;
    while (alphaPane->model()->fileItem(deletedIndex).isDir()) {
        ++deletedIndex;
    }
    QVERIFY(deletedIndex + 1 < alphaPane->model()->count());
    const QString deletedName = alphaPane->model()->fileItem(deletedIndex).name();
    const QString nextName = alphaPane->model()->fileItem(deletedIndex + 1).name();
    selectItemInColumn(1, deletedName);
    QCOMPARE(m_view->activeColumnIndex(), 1);

    m_view->deleteSelectedItems();
    QTRY_VERIFY_WITH_TIMEOUT(alphaPane && indexOfName(alphaPane, deletedName) < 0, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(alphaPane && alphaPane->controller()->selectionManager()->isSelected(indexOfName(alphaPane, nextName)), 5000);
    confirmations.deleteEntry("ConfirmDelete");
}

void DolphinColumnsViewSelectionTest::testAFolderCreatedBeforeAColumnClickIsNotSelectedLater()
{
    // A click in another column before the created folder is listed: the folder is not selected,
    // neither then nor when an item of the same name appears in that column later.
    m_view->setUrl(urlOf(QStringLiteral("alpha")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    selectItemInColumn(1, QStringLiteral("alpha-child"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);

    const QUrl createdUrl = urlOf(QStringLiteral("alpha/alpha-child/created"));
    m_testDir->createDir("alpha/alpha-child/created");
    QMetaObject::invokeMethod(m_view, "observeCreatedDirectory", Q_ARG(QUrl, createdUrl));
    QCOMPARE(m_view->activeColumnIndex(), 2);
    activateColumn(1);

    const QPointer<DolphinColumnPane> childPane = m_view->columnAt(2);
    QVERIFY(childPane);
    QTRY_VERIFY_WITH_TIMEOUT(childPane && indexOfName(childPane, QStringLiteral("created")) >= 0, 10000);
    QVERIFY(childPane->controller()->selectionManager()->selectedItems().isEmpty());

    QVERIFY(QDir(createdUrl.toLocalFile()).removeRecursively());
    QTRY_VERIFY_WITH_TIMEOUT(childPane && indexOfName(childPane, QStringLiteral("created")) == -1, 10000);
    activateColumn(2);
    m_testDir->createDir("alpha/alpha-child/created");
    QTRY_VERIFY_WITH_TIMEOUT(childPane && indexOfName(childPane, QStringLiteral("created")) >= 0, 10000);
    QTest::qWait(100); // UNAVOIDABLE: checks that no selection is made after the insertion
    QVERIFY(childPane);
    QVERIFY(childPane->controller()->selectionManager()->selectedItems().isEmpty());
}

void DolphinColumnsViewSelectionTest::testAColumnShowsItsOpenFolder_data()
{
    QTest::addColumn<bool>("goingUp");

    QTest::newRow("url of a deeper folder") << false;
    QTest::newRow("going up from a folder") << true;
}

void DolphinColumnsViewSelectionTest::testAColumnShowsItsOpenFolder()
{
    // A column that opens with a folder of its own already open is scrolled to that folder, which
    // otherwise can be below the part of the column in view.
    QFETCH(bool, goingUp);
    for (int i = 0; i < 100; ++i) {
        m_testDir->createDir(QStringLiteral("beta/d%1").arg(i, 3, 10, QLatin1Char('0')));
    }
    m_testDir->createDir(QStringLiteral("beta/d090/inner"));

    int betaColumn = 1;
    if (goingUp) {
        m_view->rebuildColumnsForUrl(urlOf(QStringLiteral("beta/d090")));
        QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 1, 5000);
        m_view->prependColumnsUpTo(urlOf(QStringLiteral("beta")));
        QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
        betaColumn = 0;
    } else {
        m_view->setUrl(urlOf(QStringLiteral("beta/d090/inner")));
        QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 4, 5000);
    }

    DolphinColumnPane *betaPane = m_view->columnAt(betaColumn);
    QCOMPARE(betaPane->dirUrl().adjusted(QUrl::StripTrailingSlash), urlOf(QStringLiteral("beta")));
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(betaPane, QStringLiteral("d090")) >= 0, 5000);
    const int index = indexOfName(betaPane, QStringLiteral("d090"));
    // The folder is out of view unless the column scrolls to it.
    QVERIFY(index > 40);
    KItemListView *view = betaPane->itemListView();
    QTRY_VERIFY_WITH_TIMEOUT(view->firstVisibleIndex() <= index && index <= view->lastVisibleIndex(), 5000);
}

void DolphinColumnsViewSelectionTest::testAClickedItemTakesTheHighlightFromTheActiveOne()
{
    // A clicked item becomes the active one. The item that was active before stays selected, in
    // the colour of an inactive column, only as an ancestor of the clicked item.
    // Narrow columns, so all three are in view to be clicked.
    ColumnsModeSettings::self()->setMinColumnWidth(150);
    ColumnsModeSettings::self()->setMinContentColumnWidth(150);
    m_view->setUrl(urlOf(QStringLiteral("alpha/alpha-child")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);
    auto *rootPane = m_view->columnAt(0);
    auto *alphaPane = m_view->columnAt(1);
    auto *childPane = m_view->columnAt(2);
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(childPane, QStringLiteral("deep-file.txt")) >= 0, 5000);
    auto mouseClick = [](DolphinColumnPane *pane, const QString &name) {
        auto *graphicsView = qobject_cast<QGraphicsView *>(pane->container()->viewport());
        const QPoint pos = graphicsView->mapFromScene(pane->itemListView()->itemRect(indexOfName(pane, name)).center());
        QTest::mouseClick(graphicsView->viewport(), Qt::LeftButton, Qt::NoModifier, pos);
    };

    // Further right: the items that lead to it stay selected.
    m_view->setActiveColumn(0);
    mouseClick(childPane, QStringLiteral("deep-file.txt"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->activeColumnIndex(), 2, 5000);
    QVERIFY(childPane->controller()->selectionManager()->isSelected(indexOfName(childPane, QStringLiteral("deep-file.txt"))));
    QVERIFY(rootPane->controller()->selectionManager()->isSelected(indexOfName(rootPane, QStringLiteral("alpha"))));
    QVERIFY(alphaPane->controller()->selectionManager()->isSelected(indexOfName(alphaPane, QStringLiteral("alpha-child"))));

    // Further left: the item that was active is not an ancestor, so it loses its selection.
    mouseClick(rootPane, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->activeColumnIndex(), 0, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!childPane->controller()->selectionManager()->hasSelection(), 5000);
    QVERIFY(rootPane->controller()->selectionManager()->isSelected(indexOfName(rootPane, QStringLiteral("alpha"))));
    QVERIFY(alphaPane->controller()->selectionManager()->isSelected(indexOfName(alphaPane, QStringLiteral("alpha-child"))));
    QCOMPARE(m_view->columnCount(), 3);
}

void DolphinColumnsViewSelectionTest::testAClickInSelectionModeOnlySelects()
{
    // The style of a desktop that opens items with a single click.
    class SingleClickStyle : public QProxyStyle
    {
    public:
        int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *returnData) const override
        {
            if (hint == QStyle::SH_ItemView_ActivateItemOnSingleClick) {
                return 1;
            }
            return QProxyStyle::styleHint(hint, option, widget, returnData);
        }
    } singleClickStyle;

    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    auto *rootPane = m_view->columnAt(0);
    auto *alphaPane = m_view->columnAt(1);
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(alphaPane, QStringLiteral("file2.txt")) >= 0, 5000);
    alphaPane->itemListView()->setStyle(&singleClickStyle);
    m_view->setSelectionModeEnabled(true);

    QSignalSpy activatedSpy(m_view, &DolphinView::itemActivated);
    auto mouseClick = [](DolphinColumnPane *pane, const QString &name) {
        auto *graphicsView = qobject_cast<QGraphicsView *>(pane->container()->viewport());
        const QPoint pos = graphicsView->mapFromScene(pane->itemListView()->itemRect(indexOfName(pane, name)).center());
        QTest::mouseClick(graphicsView->viewport(), Qt::LeftButton, Qt::NoModifier, pos);
    };

    // Clicked files are added to the selection, and none of them opens.
    mouseClick(alphaPane, QStringLiteral("file1.txt"));
    mouseClick(alphaPane, QStringLiteral("file2.txt"));
    auto *alphaSelection = alphaPane->controller()->selectionManager();
    QVERIFY(alphaSelection->isSelected(indexOfName(alphaPane, QStringLiteral("file1.txt"))));
    QVERIFY(alphaSelection->isSelected(indexOfName(alphaPane, QStringLiteral("file2.txt"))));
    QCOMPARE(activatedSpy.count(), 0);

    // Clicked folders are added to the selection, and no column opens for them.
    m_view->setActiveColumn(0);
    mouseClick(rootPane, QStringLiteral("beta"));
    mouseClick(rootPane, QStringLiteral("gamma"));
    QTest::qWait(100); // UNAVOIDABLE: proving that no column opens needs time for it to happen
    for (int i = 0; i < m_view->columnCount(); ++i) {
        QVERIFY(m_view->columnAt(i)->dirUrl() != urlOf(QStringLiteral("beta")));
        QVERIFY(m_view->columnAt(i)->dirUrl() != urlOf(QStringLiteral("gamma")));
    }
    auto *rootSelection = rootPane->controller()->selectionManager();
    QVERIFY(rootSelection->isSelected(indexOfName(rootPane, QStringLiteral("beta"))));
    QVERIFY(rootSelection->isSelected(indexOfName(rootPane, QStringLiteral("gamma"))));

    // A column opened in selection mode is in selection mode too.
    m_view->setUrl(urlOf(QStringLiteral("beta")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(m_view->columnCount() - 1)->dirUrl(), urlOf(QStringLiteral("beta")), 5000);
    auto *betaPane = m_view->columnAt(m_view->columnCount() - 1);
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(betaPane, QStringLiteral("beta-file.txt")) >= 0, 5000);
    QVERIFY(betaPane->controller()->selectionMode());

    m_view->setSelectionModeEnabled(false);
}

QTEST_MAIN(DolphinColumnsViewSelectionTest)

#include "dolphincolumnsviewselectiontest.moc"
