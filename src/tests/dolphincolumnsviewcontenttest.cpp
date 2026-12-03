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

#include <QDir>
#include <QFile>
#include <QLabel>
#include <QPointer>
#include <QSignalSpy>
#include <QTest>

/**
 * What the columns list: loading, errors, filters, settings, and changes from outside Dolphin.
 */
class DolphinColumnsViewContentTest : public DolphinColumnsViewTestBase
{
    Q_OBJECT

private Q_SLOTS:
    void testIconSizeFollowsSettings();
    void testZoomingLeavesTheOtherViewModesAlone();
    void testTheBaseModelDoesNotListTheFolder();
    void testDeletingTheViewWhileAColumnReportsItems();
    void testModelMatchesActiveColumn();
    void testEmptyDirectory();
    void testAnEmptyFolderSaysSo();
    void testTheShownFolderReportsItsListing();
    void testAStoppedListingSaysSo();
    void testReload();
    void testNameFilterAppliesToEveryColumn();
    void testAColumnOpenedLaterInheritsTheFilter();
    void testFilterCaseSensitivityAppliesToEveryColumn();
    void testFilterModeAppliesToEveryColumn();
    void testAColumnOpenedLaterInheritsTheFilterModeAndCase();
    void testFilteringOutAFolderClosesItsColumn();
    void testAListedColumnOpensNothing();
    void testDeletingAnOpenFolderOpensNoOther();
    void testAFileChangeOutsideDolphinOpensNothing();
    void testOnlyTheShownFolderReportsItsListingDone();
    void testAFolderThatCannotBeListedShowsAnError();
    void testGroupingAndSortingApplyToEveryColumn();
    void testAnotherFolderOpensWithTheSettingsChangedInAColumn();
    void testTheSortSettingsReachEveryColumn();
    void testTheItemCountFollowsTheActiveColumn();
    void testReadingSettingsKeepsTheColumnsMode();
    void testTheDetailsSettingsDoNotReachTheColumns();
    void testAnInvalidUrlKeepsTheColumnsWithAnError();
};

void DolphinColumnsViewContentTest::testIconSizeFollowsSettings()
{
    // With global view properties (the default) the icons are the size that is configured for
    // the columns view mode, so changing that size resizes them.
    auto *settings = ColumnsModeSettings::self();

    const int levelA = ZoomLevelInfo::minimumLevel();
    const int levelB = ZoomLevelInfo::minimumLevel() + 2;
    QVERIFY(levelB <= ZoomLevelInfo::maximumLevel());

    // Set both sizes so the result does not depend on whether previews are shown.
    settings->setIconSize(ZoomLevelInfo::iconSizeForZoomLevel(levelA));
    settings->setPreviewSize(ZoomLevelInfo::iconSizeForZoomLevel(levelA));
    settings->save();
    m_view->readSettings();
    QCOMPARE(m_view->zoomLevel(), levelA);

    settings->setIconSize(ZoomLevelInfo::iconSizeForZoomLevel(levelB));
    settings->setPreviewSize(ZoomLevelInfo::iconSizeForZoomLevel(levelB));
    settings->save();
    m_view->readSettings();
    QCOMPARE(m_view->zoomLevel(), levelB);
}

void DolphinColumnsViewContentTest::testZoomingLeavesTheOtherViewModesAlone()
{
    // Zooming keeps the new icon size for the columns view mode. The other view modes keep the
    // size each of them is configured with.
    auto *columns = ColumnsModeSettings::self();
    auto *icons = IconsModeSettings::self();
    auto *details = DetailsModeSettings::self();

    const int otherModesLevel = ZoomLevelInfo::minimumLevel();
    const int columnsLevel = ZoomLevelInfo::minimumLevel() + 2;
    QVERIFY(columnsLevel <= ZoomLevelInfo::maximumLevel());
    const int otherModesSize = ZoomLevelInfo::iconSizeForZoomLevel(otherModesLevel);
    icons->setIconSize(otherModesSize);
    details->setIconSize(otherModesSize);

    m_view->setZoomLevel(columnsLevel);

    QCOMPARE(m_view->zoomLevel(), columnsLevel);
    const int columnsSize = ZoomLevelInfo::iconSizeForZoomLevel(columnsLevel);
    QCOMPARE(m_view->previewsShown() ? columns->previewSize() : columns->iconSize(), columnsSize);
    QCOMPARE(icons->iconSize(), otherModesSize);
    QCOMPARE(details->iconSize(), otherModesSize);
}

/**
 * A column starts a listing and reports items while the view destroys the columns. In a debug
 * build, Qt aborts when the column reaches the view after the members of the view are destroyed.
 */
void DolphinColumnsViewContentTest::testDeletingTheViewWhileAColumnReportsItems()
{
    activateColumn(0);
    selectItemInColumn(0, "alpha");
    navigateRight();
    QVERIFY(m_view->m_columns.size() >= 2);
    // The columns can be destroyed in any order, so each one reports items of the others.
    QList<QPointer<KFileItemModel>> models;
    for (DolphinColumnPane *pane : std::as_const(m_view->m_columns)) {
        models.append(pane->model());
    }
    for (DolphinColumnPane *pane : std::as_const(m_view->m_columns)) {
        connect(pane, &QObject::destroyed, this, [models, ownModel = pane->model()]() {
            for (KFileItemModel *model : models) {
                if (model && model != ownModel) {
                    Q_EMIT model->directoryLoadingStarted();
                    Q_EMIT model->itemsInserted(KItemRangeList());
                }
            }
        });
    }

    delete m_view;
    m_view = nullptr;
}

void DolphinColumnsViewContentTest::testTheBaseModelDoesNotListTheFolder()
{
    // Each column lists its folder in its own model, so the base model lists nothing.
    DolphinColumnsView view(urlOf(QStringLiteral("alpha")), nullptr, DolphinView::ColumnsView);
    QVERIFY(view.m_baseModel->directory().isEmpty());
    QCOMPARE(view.columnCount(), 1);
    QCOMPARE(view.columnAt(0)->model()->directory().adjusted(QUrl::StripTrailingSlash), urlOf(QStringLiteral("alpha")));
}

void DolphinColumnsViewContentTest::testModelMatchesActiveColumn()
{
    auto *pane = m_view->columnAt(0);
    QVERIFY(pane);

    auto *model = pane->model();
    QVERIFY(model);
    QVERIFY(model->count() > 0);

    QStringList names;
    for (int i = 0; i < model->count(); ++i) {
        names.append(model->fileItem(i).name());
    }
    QVERIFY(names.contains("alpha"));
    QVERIFY(names.contains("beta"));
    QVERIFY(names.contains("gamma"));
    QVERIFY(names.contains("single-file.txt"));
}

void DolphinColumnsViewContentTest::testEmptyDirectory()
{
    activateColumn(0);
    selectItemInColumn(0, "gamma");

    const int before = m_view->columnCount();
    navigateRight();

    if (m_view->columnCount() > before) {
        const int afterGamma = m_view->columnCount();
        navigateRight();
        QCOMPARE(m_view->columnCount(), afterGamma);
    }
}

void DolphinColumnsViewContentTest::testAnEmptyFolderSaysSo()
{
    // As the other view modes do, a column of an empty folder says that it is empty instead of
    // showing nothing at all.
    auto placeholderOf = [](const DolphinColumnPane *pane) -> QLabel * {
        return pane ? pane->findChild<QLabel *>() : nullptr;
    };
    auto placeholderShown = [&](const DolphinColumnPane *pane) {
        const QLabel *label = placeholderOf(pane);
        return label && label->isVisible();
    };
    QVERIFY(placeholderOf(m_view->columnAt(0)));
    QVERIFY(!placeholderShown(m_view->columnAt(0)));

    selectItemInColumn(0, QStringLiteral("gamma"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    const QPointer<DolphinColumnPane> gammaPane = m_view->columnAt(1);
    QTRY_VERIFY_WITH_TIMEOUT(placeholderShown(gammaPane), 5000);
    QCOMPARE(placeholderOf(gammaPane)->text(), QStringLiteral("Folder is empty"));

    // A file created in the folder takes the place of the text.
    m_testDir->createFile(QStringLiteral("gamma/new-file.txt"));
    QTRY_VERIFY_WITH_TIMEOUT(gammaPane && gammaPane->model()->count() > 0, 10000);
    QVERIFY(!placeholderShown(gammaPane));

    // A filter that matches nothing says so.
    m_view->setNameFilter(QStringLiteral("matches-nothing"));
    QTRY_VERIFY_WITH_TIMEOUT(placeholderShown(m_view->columnAt(0)), 5000);
    QCOMPARE(placeholderOf(m_view->columnAt(0))->text(), QStringLiteral("No items matching the filter"));
}

void DolphinColumnsViewContentTest::testTheShownFolderReportsItsListing()
{
    // The status bar says "Searching..." and the Stop action is enabled on the listing of the
    // folder that the view shows, as in the other view modes.
    QSignalSpy startedSpy(m_view, &DolphinView::directoryLoadingStarted);
    QSignalSpy canceledSpy(m_view, &DolphinView::directoryLoadingCanceled);

    const QUrl betaUrl = QUrl::fromLocalFile(m_testDir->path() + QStringLiteral("/beta"));
    m_view->setUrl(betaUrl);
    QTRY_COMPARE_WITH_TIMEOUT(startedSpy.count(), 1, 5000);
    waitForStableState();

    const QUrl gammaUrl = QUrl::fromLocalFile(m_testDir->path() + QStringLiteral("/gamma"));
    m_view->setUrl(gammaUrl);
    QCOMPARE(startedSpy.count(), 2);
    m_view->stopLoading();
    QCOMPARE(canceledSpy.count(), 1);
}

void DolphinColumnsViewContentTest::testAStoppedListingSaysSo()
{
    // As in the other view modes, the column says that its listing was stopped instead of
    // saying that the folder is empty.
    const QUrl gammaUrl = QUrl::fromLocalFile(m_testDir->path() + QStringLiteral("/gamma"));
    m_view->setUrl(gammaUrl);
    m_view->stopLoading();

    auto *placeholder = m_view->columnAt(m_view->activeColumnIndex())->findChild<QLabel *>();
    QVERIFY(placeholder->isVisible());
    QCOMPARE(placeholder->text(), QStringLiteral("Loading canceled"));
}

void DolphinColumnsViewContentTest::testReload()
{
    const QUrl urlBefore = m_view->url();

    m_view->reload();
    waitForStableState();

    QCOMPARE(m_view->url().adjusted(QUrl::StripTrailingSlash), urlBefore.adjusted(QUrl::StripTrailingSlash));
    QVERIFY(m_view->columnAt(0)->model()->count() > 0);
}

void DolphinColumnsViewContentTest::testNameFilterAppliesToEveryColumn()
{
    // The filter belongs to the view, so it reaches every column and not only the active one.
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnAt(1)->model()->count() > 0, 5000);

    const int unfilteredRootCount = m_view->columnAt(0)->model()->count();
    const int unfilteredChildCount = m_view->columnAt(1)->model()->count();

    // "al" matches alpha in the root and alpha-child in alpha. It has to keep alpha itself
    // visible, because filtering the folder a column was opened from closes that column.
    m_view->setNameFilter(QStringLiteral("al"));

    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(0)->model()->count(), 1, 5000);
    QCOMPARE(m_view->columnCount(), 2);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(1)->model()->count(), 1, 5000);
    QCOMPARE(m_view->columnAt(1)->model()->fileItem(0).name(), QStringLiteral("alpha-child"));

    m_view->setNameFilter(QString());
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(0)->model()->count(), unfilteredRootCount, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(1)->model()->count(), unfilteredChildCount, 5000);
}

void DolphinColumnsViewContentTest::testAColumnOpenedLaterInheritsTheFilter()
{
    // A column opened while a filter is set is filtered as well.
    m_view->setNameFilter(QStringLiteral("a"));
    // alpha, beta and gamma carry an "a", single-file.txt does not.
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(0)->model()->count(), 3, 5000);

    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);

    // alpha holds alpha-child, file1.txt and file2.txt, and only the first carries an "a".
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(1)->model()->count(), 1, 5000);
    QCOMPARE(m_view->columnAt(1)->model()->fileItem(0).name(), QStringLiteral("alpha-child"));

    m_view->setNameFilter(QString());
}

void DolphinColumnsViewContentTest::testFilterCaseSensitivityAppliesToEveryColumn()
{
    // Case sensitivity belongs to the view, so it reaches the columns that are already open.
    m_testDir->createFile("alpha/ALPHA-UPPER.txt");

    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(1)->model()->count(), 4, 5000);

    m_view->setFilterCaseSensitive(false);
    m_view->setNameFilter(QStringLiteral("alpha"));

    // alpha in the root, and alpha-child plus ALPHA-UPPER.txt in alpha.
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(0)->model()->count(), 1, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(1)->model()->count(), 2, 5000);

    m_view->setFilterCaseSensitive(true);

    QCOMPARE(m_view->columnAt(0)->model()->isFilterCaseSensitive(), true);
    QCOMPARE(m_view->columnAt(1)->model()->isFilterCaseSensitive(), true);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(1)->model()->count(), 1, 5000);
    QCOMPARE(m_view->columnAt(1)->model()->fileItem(0).name(), QStringLiteral("alpha-child"));
}

void DolphinColumnsViewContentTest::testFilterModeAppliesToEveryColumn()
{
    // The filter mode reaches the columns that are already open. "^alpha" matches as a regular
    // expression and matches nothing as a glob, where both characters are literal.
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);

    m_view->setFilterMode(KFileItemModelFilter::Regex);
    m_view->setNameFilter(QStringLiteral("^alpha"));

    QCOMPARE(m_view->columnAt(0)->model()->filterMode(), KFileItemModelFilter::Regex);
    QCOMPARE(m_view->columnAt(1)->model()->filterMode(), KFileItemModelFilter::Regex);

    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(0)->model()->count(), 1, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(1)->model()->count(), 1, 5000);
    QCOMPARE(m_view->columnAt(1)->model()->fileItem(0).name(), QStringLiteral("alpha-child"));
}

void DolphinColumnsViewContentTest::testAColumnOpenedLaterInheritsTheFilterModeAndCase()
{
    // appendPane() gives a new column the whole filter, and not only the name.
    m_view->setFilterMode(KFileItemModelFilter::Regex);
    m_view->setFilterCaseSensitive(true);
    m_view->setNameFilter(QStringLiteral("^alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(0)->model()->count(), 1, 5000);

    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);

    QCOMPARE(m_view->columnAt(1)->model()->filterMode(), KFileItemModelFilter::Regex);
    QCOMPARE(m_view->columnAt(1)->model()->isFilterCaseSensitive(), true);
    QCOMPARE(m_view->columnAt(1)->model()->nameFilter(), QStringLiteral("^alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(1)->model()->count(), 1, 5000);
}

void DolphinColumnsViewContentTest::testFilteringOutAFolderClosesItsColumn()
{
    // A column stands for an item of the column to its left. Filtering that item away leaves the
    // column with nothing to stand for, so it closes.
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    waitForStableState();

    // "file" matches single-file.txt in the root and leaves out alpha.
    m_view->setNameFilter(QStringLiteral("file"));

    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 1, 5000);
    QCOMPARE(m_view->columnAt(0)->model()->count(), 1);
}

void DolphinColumnsViewContentTest::testReadingSettingsKeepsTheColumnsMode()
{
    // Applying anything in the settings dialog has every view re-read the view properties of its
    // folder. Those hold the mode the folder was last shown in, which is not the columns mode,
    // and taking it left the view reporting that mode while it still drew columns.
    // Written out, because readSettings() loads GeneralSettings from disk again.
    GeneralSettings::setGlobalViewProps(false);
    QVERIFY(GeneralSettings::self()->save());
    {
        ViewProperties props(m_testDir->url());
        props.setViewMode(DolphinView::DetailsView);
        props.save();
    }
    QCOMPARE(ViewProperties(m_testDir->url()).viewMode(), DolphinView::DetailsView);

    m_view->readSettings();

    QCOMPARE(m_view->viewMode(), DolphinView::ColumnsView);
    QVERIFY(m_view->columnCount() >= 1);
}

void DolphinColumnsViewContentTest::testTheDetailsSettingsDoNotReachTheColumns()
{
    // Each column draws with the details layout, and DolphinItemListView::readSettings() reads
    // the settings that go with the layout it finds. The details view's own settings would then
    // decide how a column looks, so a change made for the details view showed up here.
    DetailsModeSettings::setHighlightEntireRow(false);
    DetailsModeSettings::setExpandableFolders(true);
    QVERIFY(DetailsModeSettings::self()->save());

    m_view->readSettings();

    auto *paneView = m_view->columnAt(0)->itemListView();
    QVERIFY(paneView);
    // A column is one row wide, and it never expands a folder in place.
    QCOMPARE(paneView->highlightEntireRow(), true);
    QCOMPARE(paneView->supportsItemExpanding(), false);
}

void DolphinColumnsViewContentTest::testAListedColumnOpensNothing()
{
    // A column that lists its folder makes its first item current. Nobody chose that item, so
    // nothing opens and nothing is selected, even with the focus in that column. A reload lists
    // the folder again.
    activateColumn(0);
    m_view->columnAt(0)->container()->setFocus();
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnAt(0)->container()->hasFocus(), 5000);
    QCOMPARE(m_view->columnCount(), 1);

    m_view->reload();
    waitForStableState();
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnAt(0)->model()->count() > 0, 5000);
    QTest::qWait(200); // UNAVOIDABLE: the check below is that nothing opens afterwards

    QCOMPARE(m_view->columnCount(), 1);
    QVERIFY(!m_view->columnAt(0)->controller()->selectionManager()->hasSelection());
}

void DolphinColumnsViewContentTest::testDeletingAnOpenFolderOpensNoOther()
{
    // The folder after the deleted one becomes the current item of the column. Nobody chose it,
    // so the column of the deleted folder closes and no other column opens.
    m_view->columnAt(0)->container()->setFocus();
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnAt(0)->container()->hasFocus(), 5000);
    selectItemInColumn(0, QStringLiteral("alpha"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);

    QVERIFY(QDir(m_testDir->path() + QStringLiteral("/alpha")).removeRecursively());

    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 1, 10000);
    QTest::qWait(200); // UNAVOIDABLE: the check below is that no other column opens afterwards
    QCOMPARE(m_view->columnCount(), 1);
}

void DolphinColumnsViewContentTest::testAFileChangeOutsideDolphinOpensNothing()
{
    // An item created before the current one moves the current item to another index. Nobody
    // moved there, so nothing is selected and no column opens.
    m_view->setUrl(urlOf(QStringLiteral("alpha")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    const QPointer<DolphinColumnPane> alphaPane = m_view->columnAt(1);
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(alphaPane, QStringLiteral("alpha-child")) >= 0, 5000);
    alphaPane->container()->setFocus();
    QTRY_VERIFY(alphaPane->container()->hasFocus());
    QVERIFY(!alphaPane->controller()->selectionManager()->hasSelection());

    m_testDir->createDir("alpha/aaa");
    QTRY_VERIFY_WITH_TIMEOUT(alphaPane && indexOfName(alphaPane, QStringLiteral("aaa")) >= 0, 10000);
    QTest::qWait(200); // UNAVOIDABLE: proving that nothing opens needs time for it to happen
    QVERIFY(!alphaPane->controller()->selectionManager()->hasSelection());
    QCOMPARE(m_view->columnCount(), 2);

    // Renaming the shown folder removes it from the listing, and the item after it becomes
    // current. That item is neither selected nor shown.
    activateColumn(0);
    auto *rootPane = m_view->columnAt(0);
    rootPane->container()->setFocus();
    QTRY_VERIFY(rootPane->container()->hasFocus());
    selectItemInColumn(0, QStringLiteral("beta"));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnAt(1)->dirUrl(), urlOf(QStringLiteral("beta")), 5000);

    QVERIFY(QFile::rename(m_testDir->path() + QStringLiteral("/beta"), m_testDir->path() + QStringLiteral("/beta-renamed")));
    QTRY_VERIFY_WITH_TIMEOUT(indexOfName(rootPane, QStringLiteral("beta-renamed")) >= 0, 10000);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 1, 5000);
    QTest::qWait(200); // UNAVOIDABLE: see above
    QVERIFY(!rootPane->controller()->selectionManager()->hasSelection());
    QCOMPARE(m_view->columnCount(), 1);
}

void DolphinColumnsViewContentTest::testOnlyTheShownFolderReportsItsListingDone()
{
    // The status bar and the Stop action follow the listing of the folder that the view shows. A
    // parent column that finishes listing first does not end the progress of that folder.
    QSignalSpy viewDone(m_view, &DolphinView::directoryLoadingCompleted);
    m_view->setUrl(urlOf(QStringLiteral("alpha/alpha-child")));
    QCOMPARE(m_view->columnCount(), 3);
    QSignalSpy parentDone(m_view->columnAt(1), &DolphinColumnPane::directoryLoadingCompleted);
    QSignalSpy shownDone(m_view->columnAt(2), &DolphinColumnPane::directoryLoadingCompleted);

    QTRY_VERIFY_WITH_TIMEOUT(parentDone.count() >= 1 && shownDone.count() >= 1, 5000);
    QCOMPARE(viewDone.count(), 1);
}

void DolphinColumnsViewContentTest::testAFolderThatCannotBeListedShowsAnError()
{
    // Like the other view modes, the view reports the error of the folder it shows, for the
    // container to explain it, and only that one.
    QSignalSpy errorSpy(m_view, &DolphinView::errorMessage);
    m_view->setUrl(urlOf(QStringLiteral("gone/missing")));

    QTRY_COMPARE_WITH_TIMEOUT(errorSpy.count(), 1, 5000);
    QCOMPARE(errorSpy.constFirst().at(1).toInt(), static_cast<int>(KIO::ERR_DOES_NOT_EXIST));
    QTest::qWait(200); // UNAVOIDABLE: checks that no second error arrives
    QCOMPARE(errorSpy.count(), 1);
}

void DolphinColumnsViewContentTest::testGroupingAndSortingApplyToEveryColumn()
{
    // The columns share the sorting and grouping of the view, whichever column is active.
    m_view->setUrl(urlOf(QStringLiteral("alpha/alpha-child")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);

    auto everyColumn = [this](auto check) {
        for (int i = 0; i < m_view->columnCount(); ++i) {
            if (!check(m_view->columnAt(i)->model())) {
                return false;
            }
        }
        return true;
    };

    m_view->setGroupedSorting(true);
    QVERIFY(everyColumn([](KFileItemModel *model) {
        return model->groupedSorting();
    }));

    m_view->setGroupRole("size");
    QCOMPARE(m_view->rawGroupRole(), QByteArray("size"));
    QVERIFY(everyColumn([](KFileItemModel *model) {
        return model->rawGroupRole() == "size";
    }));

    // From another column, and back to a role that an earlier change already set.
    m_view->setActiveColumn(0);
    m_view->setGroupRole("type");
    m_view->setGroupRole("size");
    QCOMPARE(m_view->rawGroupRole(), QByteArray("size"));
    QVERIFY(everyColumn([](KFileItemModel *model) {
        return model->rawGroupRole() == "size";
    }));

    m_view->setSortRole("modificationtime");
    QCOMPARE(m_view->sortRole(), QByteArray("modificationtime"));
    QVERIFY(everyColumn([](KFileItemModel *model) {
        return model->sortRole() == "modificationtime";
    }));
}

void DolphinColumnsViewContentTest::testAnotherFolderOpensWithTheSettingsChangedInAColumn()
{
    // The settings changed while a column is active apply to a folder outside the open columns
    // opened after, which replaces every column.
    m_view->setUrl(urlOf(QStringLiteral("alpha")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    activateColumn(1);
    m_view->setHiddenFilesShown(true);
    m_view->setSortOrder(Qt::DescendingOrder);
    m_view->setGroupedSorting(true);

    TestDir otherDir;
    otherDir.createFile("other-file.txt");
    m_view->setUrl(otherDir.url());
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 1, 5000);
    QCOMPARE(m_view->columnAt(0)->dirUrl().adjusted(QUrl::StripTrailingSlash), otherDir.url().adjusted(QUrl::StripTrailingSlash));

    KFileItemModel *model = m_view->columnAt(0)->model();
    QVERIFY(model->showHiddenFiles());
    QCOMPARE(model->sortOrder(), Qt::DescendingOrder);
    QVERIFY(model->groupedSorting());
    QVERIFY(m_view->hiddenFilesShown());
    QCOMPARE(m_view->sortOrder(), Qt::DescendingOrder);
    QVERIFY(m_view->groupedSorting());
}

void DolphinColumnsViewContentTest::testTheSortSettingsReachEveryColumn()
{
    // Folders first and hidden files last sort every column the same way, the columns open and
    // the columns opened after the change.
    m_view->setUrl(urlOf(QStringLiteral("alpha")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    activateColumn(1);
    QVERIFY(m_view->sortFoldersFirst());
    QVERIFY(!m_view->sortHiddenLast());

    m_view->setSortFoldersFirst(false);
    m_view->setSortHiddenLast(true);
    for (int i = 0; i < m_view->columnCount(); ++i) {
        QVERIFY2(!m_view->columnAt(i)->model()->sortDirectoriesFirst(), qPrintable(QString::number(i)));
        QVERIFY2(m_view->columnAt(i)->model()->sortHiddenLast(), qPrintable(QString::number(i)));
    }

    m_view->setUrl(urlOf(QStringLiteral("alpha/alpha-child")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 3, 5000);
    QVERIFY(!m_view->columnAt(2)->model()->sortDirectoriesFirst());
    QVERIFY(m_view->columnAt(2)->model()->sortHiddenLast());
}

void DolphinColumnsViewContentTest::testTheItemCountFollowsTheActiveColumn()
{
    // The status bar counts the items of the active column. A file that appears in its folder, or
    // leaves it, updates the count. A change in another column does not.
    m_view->setUrl(urlOf(QStringLiteral("alpha")));
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    activateColumn(1);
    QSignalSpy itemCountChanged(m_view, &DolphinView::itemCountChanged);

    m_testDir->createFile("alpha/new-file.txt");
    QTRY_VERIFY_WITH_TIMEOUT(itemCountChanged.count() > 0, 5000);

    itemCountChanged.clear();
    m_testDir->removeFile(QStringLiteral("alpha/new-file.txt"));
    QTRY_VERIFY_WITH_TIMEOUT(itemCountChanged.count() > 0, 5000);

    itemCountChanged.clear();
    m_testDir->createFile("beta/another-file.txt");
    QTest::qWait(500); // UNAVOIDABLE: nothing is expected to happen
    QCOMPARE(itemCountChanged.count(), 0);
}

void DolphinColumnsViewContentTest::testAnInvalidUrlKeepsTheColumnsWithAnError()
{
    // An empty location reports the error of the other view modes, and the columns stay.
    const QUrl alpha = QUrl::fromLocalFile(m_testDir->path() + QStringLiteral("/alpha"));
    m_view->setUrl(alpha);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->columnCount(), 2, 5000);
    QSignalSpy errorMessage(m_view, &DolphinView::errorMessage);

    m_view->setUrl(QUrl());

    QCOMPARE(errorMessage.count(), 1);
    QCOMPARE(errorMessage.first().first().toString(), QStringLiteral("The location is empty."));
    QCOMPARE(m_view->columnCount(), 2);
    QCOMPARE(m_view->url(), alpha);
}

QTEST_MAIN(DolphinColumnsViewContentTest)

#include "dolphincolumnsviewcontenttest.moc"
