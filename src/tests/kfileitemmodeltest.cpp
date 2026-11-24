/*
 * SPDX-FileCopyrightText: 2011 Peter Penz <peter.penz19@gmail.com>
 * SPDX-FileCopyrightText: 2011 Frank Reininghaus <frank78ac@googlemail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <QFile>
#include <QMimeData>
#include <QRandomGenerator>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>
#include <QTimeZone>
#include <QTimer>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <limits>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <KConfig>
#include <KConfigGroup>
#include <KDirLister>
#include <KIO/ListJob>
#include <KIO/SimpleJob>
#include <KIO/UDSEntry>

#include <KFileMetaData/UserMetaData>

#include <memory>

#include "config-dolphin.h"
#include "dolphin_contentdisplaysettings.h"
#include "dolphinconfigsync.h"
#include "kitemviews/kfileitemmodel.h"
#include "kitemviews/kfileitemmodelrolesupdater.h"
#include "testdir.h"
#include "testenvironment.h"

void myMessageOutput(QtMsgType type, const QMessageLogContext &context, const QString &msg)
{
    Q_UNUSED(context)

    switch (type) {
    case QtCriticalMsg:
        fprintf(stderr, "Critical: %s\n", msg.toLocal8Bit().data());
        break;
    case QtFatalMsg:
        fprintf(stderr, "Fatal: %s\n", msg.toLocal8Bit().data());
        abort();
    case QtDebugMsg:
    case QtWarningMsg:
    default:
        break;
    }
}

Q_DECLARE_METATYPE(KItemRange)
Q_DECLARE_METATYPE(KItemRangeList)
Q_DECLARE_METATYPE(QList<int>)

struct GroupingItem {
    QString name;
    qint64 size = 0;
    QDate date = QDate(2020, 3, 20);
    bool isDir = false;
};

using GroupingItems = QList<GroupingItem>;
using ItemGroups = QList<std::pair<int, QVariant>>;

enum class GroupingUpdate {
    Refresh,
    Insert,
    RefreshAndRemove,
};

enum class GroupingConfigurationChange {
    GroupRole,
    SortRoleDeferred,
    EnableGrouping,
};

Q_DECLARE_METATYPE(GroupingItem)
Q_DECLARE_METATYPE(GroupingItems)
Q_DECLARE_METATYPE(ItemGroups)
Q_DECLARE_METATYPE(GroupingUpdate)
Q_DECLARE_METATYPE(GroupingConfigurationChange)

namespace
{
KFileItem groupingItem(const GroupingItem &item, const QUrl &parent = QUrl(QStringLiteral("file:///grouping/")))
{
    KIO::UDSEntry entry;
    entry.fastInsert(KIO::UDSEntry::UDS_NAME, item.name);
    entry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, item.isDir ? 0040000 : 0100000);
    entry.fastInsert(KIO::UDSEntry::UDS_ACCESS, 0644);
    entry.fastInsert(KIO::UDSEntry::UDS_SIZE, item.size);
    const QDateTime time(item.date, QTime(12, 0));
    if (time.isValid()) {
        for (const uint field : {KIO::UDSEntry::UDS_MODIFICATION_TIME, KIO::UDSEntry::UDS_CREATION_TIME, KIO::UDSEntry::UDS_ACCESS_TIME}) {
            entry.fastInsert(field, time.toSecsSinceEpoch());
        }
    }
    entry.fastInsert(KIO::UDSEntry::UDS_EXTRA, QStringLiteral("/grouping/") + item.name);
    if (time.isValid()) {
        entry.fastInsert(KIO::UDSEntry::UDS_EXTRA + 1, time.toString(Qt::ISODate));
    }
    return KFileItem(entry, parent, false, true);
}

QString monthGroupName(const QDate &date)
{
    return QLocale().toString(date, QStringLiteral("MMMM, yyyy"));
}
}

class KFileItemModelTest : public QObject
{
    Q_OBJECT

public:
    static void initMain()
    {
        TestEnvironment::isolate();
    }

private Q_SLOTS:
    void init();
    void cleanup();

    void testDefaultRoles();
    void testIndexerUnavailableReason();
    void testBackupFilesAreHidden();
    void testDefaultSortRole();
    void testDefaultGroupedSorting();
    void testNewItems();
    void testRemoveItems();
    void testDirLoadingCompleted();
    void testSetData();
    void testSetDataWithModifiedSortRole_data();
    void testSetDataWithModifiedSortRole();
    void testChangeSortRole();
    void testOffscreenChangeWhileSortingByType();
    void testOffscreenChangeUpdatesGroupRole();
    void testRefreshMimeType_data();
    void testRefreshMimeType();
    void testGroupedFolderChangeCountsContentsOnce();
    void testResortAfterChangingName();
    void testRefreshAfterSetDataRename();
    void testDerivedRolesAfterRename_data();
    void testDerivedRolesAfterRename();
    void testRenameWithLocalPath();
    void testResortAfterChangingExtension();
    void testModelConsistencyWhenInsertingItems();
    void testItemRangeConsistencyWhenInsertingItems();
    void testExpandItems();
    void testExpandParentItems();
    void testExpandParentItemsOfAFolderThatNeverArrives();
    void testMakeExpandedItemHidden();
    void testRemoveFilteredExpandedItems();
    void testSorting();
    void testNaturalSorting();
    void testExtensionUsesKio_data();
    void testExtensionUsesKio();
    void testExtensionAfterRename_data();
    void testExtensionAfterRename();
    void testExtensionAfterFileBecomesFolder();
    void testNaturalSortingOfNamesWithDots_data();
    void testNaturalSortingOfNamesWithDots();
    void testStringCompare_data();
    void testStringCompare();
    void testIndexForKeyboardSearch();
    void testIndexForKeyboardSearchWithNonNameSort();
    void testNameFilter();
    void testEmptyPath();
    void testPathOfANameWithASlash();
    void testRefreshExpandedItem();
    void testAddItemToFilteredExpandedFolder();
    void testDeleteItemsWithExpandedFolderWithFilter();
    void testRefreshItemsWithFilter();
    void testRefreshExpandedFolderWithFilter();
    void testRemoveHiddenItems();
    void collapseParentOfHiddenItems();
    void removeParentOfHiddenItems();
    void testGeneralParentChildRelationships();
    void testNameRoleGroups();
    void testNameRoleGroupsWithExpandedItems();
    void testRatingRoleGroups();
    void testLoadingDirectoryWithRatings();
    void testGroupRoleChangeDuringItemsChanged_data();
    void testGroupRoleChangeDuringItemsChanged();
    void testGroupRoleFallsBackToSortRole();
    void testGroupRoleIndependentFromSortRole();
    void testGroupRoleNotResetBySortRoleChange();
    void testGroupRoleChangedSignal();
    void testResortAfterChangingGroupedSorting();
    void testNameGroups_data();
    void testNameGroups();
    void testNameGroupOrdering_data();
    void testNameGroupOrdering();
    void testLocalizedNameGroupOrdering_data();
    void testLocalizedNameGroupOrdering();
    void testEquivalentNameGroups_data();
    void testEquivalentNameGroups();
    void testSupplementaryNameGroupsSameAsSort_data();
    void testSupplementaryNameGroupsSameAsSort();
    void testSizeGroups_data();
    void testSizeGroups();
    void testTimeGroups_data();
    void testTimeGroups();
    void testMissingTimeGroupedSorting_data();
    void testMissingTimeGroupedSorting();
    void testFutureTimeGroups_data();
    void testFutureTimeGroups();
    void testFutureGroupedSorting_data();
    void testFutureGroupedSorting();
    void testTimeGroupConsistency_data();
    void testTimeGroupConsistency();
    void testGroupedSorting_data();
    void testGroupedSorting();
    void testPermissionGroups_data();
    void testPermissionGroups();
    void testGroupMembershipChanges_data();
    void testGroupMembershipChanges();
    void testGroupingConfigurationChanges_data();
    void testGroupingConfigurationChanges();
    void testDeferredGroupingChanges();
    void testGroupDataPreparedWhenEnabled_data();
    void testGroupDataPreparedWhenEnabled();
    void testNameGroupRanksAfterUpdates_data();
    void testNameGroupRanksAfterUpdates();
    void testGroupDateTimerLifecycle();
    void testGroupDateTimerTimeout_data();
    void testGroupDateTimerTimeout();
    void testDateGroupsAtMidnight_data();
    void testDateGroupsAtMidnight();
    void testDateGroupsMergeAtMidnight();
    void testDateGroupsDuringUpdates_data();
    void testDateGroupsDuringUpdates();
    void testSortingCompletion_data();
    void testSortingCompletion();
    void testInconsistentModel();
    void testChangeRolesForFilteredItems();
    void testChangeSortRoleWhileFiltering();
    void testRefreshFilteredItems();
    void testCollapseFolderWhileLoading();
    void testCreateMimeData();
    void testDeleteFileMoreThanOnce();
    void testInsertAfterExpand();
    void testCurrentDirRemoved();
    void testSizeSortingAfterRefresh();
    void testFilterModesAndCaseSensitivity();

private:
    [[nodiscard]] QStringList itemsInModel() const;
    [[nodiscard]] static QUrl subDir(QUrl parent, const QString &relativePath);
    void insertGroupingItems(const GroupingItems &items);
    void setGroupingSnapshot(const QDate &date, bool cacheHeaders = true);

private:
    KFileItemModel *m_model;
    TestDir *m_testDir;
};

void KFileItemModelTest::init()
{
    // The item-model tests result in a huge number of debugging
    // output from kdelibs. Only show critical and fatal messages.
    qInstallMessageHandler(myMessageOutput);

    qRegisterMetaType<KItemRange>("KItemRange");
    qRegisterMetaType<KItemRangeList>("KItemRangeList");
    qRegisterMetaType<KFileItemList>("KFileItemList");

    m_testDir = new TestDir();
    m_model = new KFileItemModel();
    m_model->m_dirLister->setAutoUpdate(false);

    // Reduce the timer interval to make the test run faster.
    m_model->m_resortAllItemsTimer->setInterval(0);
}

void KFileItemModelTest::cleanup()
{
    delete m_model;
    m_model = nullptr;

    delete m_testDir;
    m_testDir = nullptr;
}

void KFileItemModelTest::testIndexerUnavailableReason()
{
    const QUrl folder = QUrl::fromLocalFile(m_testDir->path());
#if HAVE_BALOO
    KConfig config(QStringLiteral("baloofilerc"));
    const auto writeConfig = [&config](bool indexingEnabled, bool onlyBasicIndexing, const QString &indexedFolder) {
        config.group(QStringLiteral("Basic Settings")).writeEntry("Indexing-Enabled", indexingEnabled);
        KConfigGroup general = config.group(QStringLiteral("General"));
        general.writeEntry("only basic indexing", onlyBasicIndexing);
        general.writePathEntry("folders", QStringList{indexedFolder});
        Dolphin::syncConfig(config);
    };

    writeConfig(true, false, m_testDir->path());
    QCOMPARE(KFileItemModel::indexerUnavailableReason(folder), QString());

    writeConfig(false, false, m_testDir->path());
    const QString disabled = KFileItemModel::indexerUnavailableReason(folder);

    writeConfig(true, true, m_testDir->path());
    const QString onlyNames = KFileItemModel::indexerUnavailableReason(folder);

    writeConfig(true, false, m_testDir->path() + QStringLiteral("/other"));
    const QString notIndexed = KFileItemModel::indexerUnavailableReason(folder);

    QVERIFY(!disabled.isEmpty());
    QVERIFY(!onlyNames.isEmpty());
    QVERIFY(!notIndexed.isEmpty());
    QCOMPARE(QSet<QString>({disabled, onlyNames, notIndexed}).size(), 3);

    // A folder that is not local, such as search results, is not compared with the indexed folders.
    QCOMPARE(KFileItemModel::indexerUnavailableReason(QUrl(QStringLiteral("baloosearch:/documents"))), QString());

    QFile::remove(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/baloofilerc"));
#else
    QVERIFY(!KFileItemModel::indexerUnavailableReason(folder).isEmpty());
#endif
}

void KFileItemModelTest::testDefaultRoles()
{
    const QSet<QByteArray> roles = m_model->roles();
    QCOMPARE(roles.count(), 4);
    QVERIFY(roles.contains("text"));
    QVERIFY(roles.contains("isDir"));
    QVERIFY(roles.contains("isLink"));
    QVERIFY(roles.contains("isHidden"));
}

void KFileItemModelTest::testBackupFilesAreHidden()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QVERIFY(itemsInsertedSpy.isValid());

    m_model->setRoles({"text", "isHidden"});
    m_model->setShowHiddenFiles(true);
    m_testDir->createFiles({"a.txt", "b.txt~", "c.bak"});
    m_testDir->createDir("d~");

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    QCOMPARE(m_model->count(), 4);
    // A folder is not a backup file, whatever its name ends with.
    QCOMPARE(m_model->data(m_model->index(QUrl(m_testDir->url().url() + "/d~"))).value("isHidden").toBool(), false);
    QCOMPARE(m_model->data(m_model->index(QUrl(m_testDir->url().url() + "/a.txt"))).value("isHidden").toBool(), false);
    QCOMPARE(m_model->data(m_model->index(QUrl(m_testDir->url().url() + "/b.txt~"))).value("isHidden").toBool(), true);
    QCOMPARE(m_model->data(m_model->index(QUrl(m_testDir->url().url() + "/c.bak"))).value("isHidden").toBool(), true);
}

void KFileItemModelTest::testDefaultSortRole()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QVERIFY(itemsInsertedSpy.isValid());

    QCOMPARE(m_model->sortRole(), QByteArray("text"));

    m_testDir->createFiles({"c.txt", "a.txt", "b.txt"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    QCOMPARE(m_model->count(), 3);
    QCOMPARE(m_model->data(0).value("text").toString(), QStringLiteral("a.txt"));
    QCOMPARE(m_model->data(1).value("text").toString(), QStringLiteral("b.txt"));
    QCOMPARE(m_model->data(2).value("text").toString(), QStringLiteral("c.txt"));
}

void KFileItemModelTest::testDefaultGroupedSorting()
{
    QCOMPARE(m_model->groupedSorting(), false);
}

void KFileItemModelTest::testNewItems()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    m_testDir->createFiles({"a.txt", "b.txt", "c.txt"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    QCOMPARE(m_model->count(), 3);

    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testRemoveItems()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsRemovedSpy(m_model, &KFileItemModel::itemsRemoved);

    m_testDir->createFiles({"a.txt", "b.txt"});
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 2);
    QVERIFY(m_model->isConsistent());

    m_testDir->removeFile("a.txt");
    m_model->m_dirLister->updateDirectory(m_testDir->url());
    QVERIFY(itemsRemovedSpy.wait());
    QCOMPARE(m_model->count(), 1);
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testDirLoadingCompleted()
{
    QSignalSpy loadingCompletedSpy(m_model, &KFileItemModel::directoryLoadingCompleted);
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsRemovedSpy(m_model, &KFileItemModel::itemsRemoved);

    m_testDir->createFiles({"a.txt", "b.txt", "c.txt"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(loadingCompletedSpy.wait());
    QCOMPARE(loadingCompletedSpy.count(), 1);
    QCOMPARE(itemsInsertedSpy.count(), 1);
    QCOMPARE(itemsRemovedSpy.count(), 0);
    QCOMPARE(m_model->count(), 3);

    m_testDir->createFiles({"d.txt", "e.txt"});
    m_model->m_dirLister->updateDirectory(m_testDir->url());
    QVERIFY(loadingCompletedSpy.wait());
    QCOMPARE(loadingCompletedSpy.count(), 2);
    QCOMPARE(itemsInsertedSpy.count(), 2);
    QCOMPARE(itemsRemovedSpy.count(), 0);
    QCOMPARE(m_model->count(), 5);

    m_testDir->removeFile("a.txt");
    m_testDir->createFile("f.txt");
    m_model->m_dirLister->updateDirectory(m_testDir->url());
    QVERIFY(loadingCompletedSpy.wait());
    QCOMPARE(loadingCompletedSpy.count(), 3);
    QCOMPARE(itemsInsertedSpy.count(), 3);
    QCOMPARE(itemsRemovedSpy.count(), 1);
    QCOMPARE(m_model->count(), 5);

    m_testDir->removeFile("b.txt");
    m_model->m_dirLister->updateDirectory(m_testDir->url());
    QVERIFY(itemsRemovedSpy.wait());
    QCOMPARE(loadingCompletedSpy.count(), 4);
    QCOMPARE(itemsInsertedSpy.count(), 3);
    QCOMPARE(itemsRemovedSpy.count(), 2);
    QCOMPARE(m_model->count(), 4);

    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testSetData()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QVERIFY(itemsInsertedSpy.isValid());
    QSignalSpy itemsChangedSpy(m_model, &KFileItemModel::itemsChanged);
    QVERIFY(itemsChangedSpy.isValid());

    m_testDir->createFile("a.txt");

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    SmallHash values;
    values.insert("customRole1", "Test1");
    values.insert("customRole2", "Test2");

    m_model->setData(0, values);
    QCOMPARE(itemsChangedSpy.count(), 1);

    values = m_model->data(0);
    QCOMPARE(values.value("customRole1").toString(), QStringLiteral("Test1"));
    QCOMPARE(values.value("customRole2").toString(), QStringLiteral("Test2"));
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testSetDataWithModifiedSortRole_data()
{
    QTest::addColumn<int>("changedIndex");
    QTest::addColumn<int>("changedRating");
    QTest::addColumn<bool>("expectMoveSignal");
    QTest::addColumn<int>("ratingIndex0");
    QTest::addColumn<int>("ratingIndex1");
    QTest::addColumn<int>("ratingIndex2");

    // Default setup:
    // Index 0 = rating 2
    // Index 1 = rating 4
    // Index 2 = rating 6

    QTest::newRow("Index 0: Rating 3") << 0 << 3 << false << 3 << 4 << 6;
    QTest::newRow("Index 0: Rating 5") << 0 << 5 << true << 4 << 5 << 6;
    QTest::newRow("Index 0: Rating 8") << 0 << 8 << true << 4 << 6 << 8;

    QTest::newRow("Index 2: Rating 1") << 2 << 1 << true << 1 << 2 << 4;
    QTest::newRow("Index 2: Rating 3") << 2 << 3 << true << 2 << 3 << 4;
    QTest::newRow("Index 2: Rating 5") << 2 << 5 << false << 2 << 4 << 5;
}

void KFileItemModelTest::testSetDataWithModifiedSortRole()
{
    QFETCH(int, changedIndex);
    QFETCH(int, changedRating);
    QFETCH(bool, expectMoveSignal);
    QFETCH(int, ratingIndex0);
    QFETCH(int, ratingIndex1);
    QFETCH(int, ratingIndex2);

    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QVERIFY(itemsInsertedSpy.isValid());
    QSignalSpy itemsMovedSpy(m_model, &KFileItemModel::itemsMoved);
    QVERIFY(itemsMovedSpy.isValid());

    // Changing the value of a sort-role must result in
    // a reordering of the items.
    QCOMPARE(m_model->sortRole(), QByteArray("text"));
    m_model->setSortRole("rating");
    QCOMPARE(m_model->sortRole(), QByteArray("rating"));

    m_testDir->createFiles({"a.txt", "b.txt", "c.txt"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    // Fill the "rating" role of each file:
    // a.txt -> 2
    // b.txt -> 4
    // c.txt -> 6

    SmallHash ratingA;
    ratingA.insert("rating", 2);
    m_model->setData(0, ratingA);

    SmallHash ratingB;
    ratingB.insert("rating", 4);
    m_model->setData(1, ratingB);

    SmallHash ratingC;
    ratingC.insert("rating", 6);
    m_model->setData(2, ratingC);

    QCOMPARE(m_model->data(0).value("rating").toInt(), 2);
    QCOMPARE(m_model->data(1).value("rating").toInt(), 4);
    QCOMPARE(m_model->data(2).value("rating").toInt(), 6);

    // Now change the rating from a.txt. This usually results
    // in reordering of the items.
    SmallHash rating;
    rating.insert("rating", changedRating);
    m_model->setData(changedIndex, rating);

    if (expectMoveSignal) {
        QVERIFY(itemsMovedSpy.wait());
    }

    QCOMPARE(m_model->data(0).value("rating").toInt(), ratingIndex0);
    QCOMPARE(m_model->data(1).value("rating").toInt(), ratingIndex1);
    QCOMPARE(m_model->data(2).value("rating").toInt(), ratingIndex2);
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testChangeSortRole()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsMovedSpy(m_model, &KFileItemModel::itemsMoved);
    QVERIFY(itemsMovedSpy.isValid());

    QCOMPARE(m_model->sortRole(), QByteArray("text"));

    m_testDir->createFiles({"a.txt", "b.jpg", "c.txt"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a.txt"
                           << "b.jpg"
                           << "c.txt");

    // Simulate that KFileItemModelRolesUpdater determines the mime type.
    // Resorting the files by 'type' will only work immediately if their
    // mime types are known.
    for (int index = 0; index < m_model->count(); ++index) {
        m_model->fileItem(index).determineMimeType();
    }

    // Now: sort by type.
    m_model->setSortRole("type");
    QCOMPARE(m_model->sortRole(), QByteArray("type"));
    QVERIFY(!itemsMovedSpy.isEmpty());

    // The actual order of the files might depend on the translation of the
    // result of KFileItem::mimeComment() in the user's language.
    QStringList version1;
    version1 << "b.jpg"
             << "a.txt"
             << "c.txt";

    QStringList version2;
    version2 << "a.txt"
             << "c.txt"
             << "b.jpg";

    const bool ok1 = (itemsInModel() == version1);
    const bool ok2 = (itemsInModel() == version2);

    QVERIFY(ok1 || ok2);
}

void KFileItemModelTest::testOffscreenChangeWhileSortingByType()
{
    KFileItemList items;
    for (int i = 0; i < 1000; ++i) {
        items.append(KFileItem(subDir(m_testDir->url(), QStringLiteral("%1.txt").arg(i)), QStringLiteral("text/plain")));
    }
    m_model->slotItemsAdded(m_testDir->url(), items);
    m_model->slotCompleted();
    m_model->setSortRole("type");

    KFileItemModelRolesUpdater updater(m_model);
    updater.setRoles({"iconName"});
    const QString iconName = m_model->fileItem(750).iconName();
    QVERIFY(!iconName.isEmpty());
    updater.setVisibleIndexRange(750, 10);
    QTRY_COMPARE(m_model->data(750).value("iconName").toString(), iconName);

    // Move the item outside the range loaded for icons and previews.
    updater.setVisibleIndexRange(0, 10);
    QSignalSpy progress(m_model, &KFileItemModel::directorySortingProgress);
    SmallHash data;
    data.insert("type", QStringLiteral("stale"));
    data.insert("iconName", QStringLiteral("stale"));
    QVERIFY(m_model->setData(750, data));
    QVERIFY(progress.wait());
    QCOMPARE(m_model->data(750).value("type").toString(), m_model->fileItem(750).mimeComment());
    QVERIFY(!progress.wait(250));

    // The other roles are only updated once the item comes into view.
    QCOMPARE(m_model->data(750).value("iconName").toString(), QStringLiteral("stale"));
    updater.setVisibleIndexRange(750, 10);
    QTRY_COMPARE(m_model->data(750).value("iconName").toString(), iconName);
}

void KFileItemModelTest::testOffscreenChangeUpdatesGroupRole()
{
    // Sorting a folder by size does not resolve its type, which is the group role here.
    const auto previousMode = ContentDisplaySettings::directorySizeMode();
    ContentDisplaySettings::setDirectorySizeMode(ContentDisplaySettings::EnumDirectorySizeMode::None);
    const auto restoreMode = qScopeGuard([previousMode] {
        ContentDisplaySettings::setDirectorySizeMode(previousMode);
    });

    // The files after the folders keep the end of the folders away from the last page,
    // which is always resolved.
    KFileItemList items;
    for (int i = 0; i < 800; ++i) {
        items.append(KFileItem(subDir(m_testDir->url(), QStringLiteral("folder%1").arg(i)), QStringLiteral("inode/directory"), S_IFDIR));
        items.append(KFileItem(subDir(m_testDir->url(), QStringLiteral("%1.txt").arg(i)), QStringLiteral("text/plain"), S_IFREG));
    }
    m_model->setSortRole("size");
    m_model->setGroupRole("type");
    m_model->setGroupedSorting(true);
    m_model->slotItemsAdded(m_testDir->url(), items);
    m_model->slotCompleted();
    QCOMPARE(m_model->count(), 1600);

    const QUrl url = subDir(m_testDir->url(), QStringLiteral("folder750"));
    QCOMPARE(m_model->index(url), 750);

    KFileItemModelRolesUpdater updater(m_model);
    updater.setRoles({"size", "type"});
    updater.setVisibleIndexRange(0, 10);

    QSignalSpy progress(m_model, &KFileItemModel::directorySortingProgress);
    SmallHash data;
    data.insert("type", QStringLiteral("zzz stale"));
    QVERIFY(m_model->setData(750, data));

    // The item is offscreen all the time, and still returns to the group it belongs to.
    QTRY_COMPARE(m_model->data(m_model->index(url)).value("type").toString(), m_model->fileItem(url).mimeComment());
    QTRY_COMPARE(m_model->index(url), 750);
    progress.clear();
    QVERIFY(!progress.wait(250));
}

void KFileItemModelTest::testRefreshMimeType_data()
{
    QTest::addColumn<QByteArray>("sortRole");
    QTest::addColumn<QByteArray>("groupRole");

    QTest::newRow("sort by type, ungrouped") << QByteArrayLiteral("type") << QByteArray();
    QTest::newRow("sort by size, group by type") << QByteArrayLiteral("size") << QByteArrayLiteral("type");
    QTest::newRow("sort by type, group by size") << QByteArrayLiteral("type") << QByteArrayLiteral("size");
#if HAVE_BALOO
    QTest::newRow("sort by size, group by rating") << QByteArrayLiteral("size") << QByteArrayLiteral("rating");
#endif
}

void KFileItemModelTest::testRefreshMimeType()
{
    QFETCH(QByteArray, sortRole);
    QFETCH(QByteArray, groupRole);

    const QString name = QStringLiteral("file");
    m_testDir->createFile(name, "plain readable text\n");
    const QUrl url = subDir(m_testDir->url(), name);
    const KFileItem oldItem(url, QStringLiteral("application/zip"), S_IFREG);
    m_model->setSortRole(sortRole);
    m_model->setGroupRole(groupRole);
    m_model->setGroupedSorting(!groupRole.isEmpty());
    m_model->slotItemsAdded(m_testDir->url(), {oldItem});
    m_model->slotCompleted();

    KFileItemModelRolesUpdater updater(m_model);
    updater.setRoles({sortRole, m_model->groupRole()});

    // Capture the sort result before the icon pass can determine the MIME type.
    bool mimeKnown = false;
    QSignalSpy progress(m_model, &KFileItemModel::directorySortingProgress);
    connect(m_model, &KFileItemModel::directorySortingProgress, &updater, [&] {
        mimeKnown = m_model->fileItem(0).isMimeTypeKnown();
    });

    KIO::UDSEntry entry;
    entry.fastInsert(KIO::UDSEntry::UDS_NAME, name);
    entry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, S_IFREG);
    const KFileItem refreshedItem(entry, url, true);
    m_model->slotRefreshItems({{oldItem, refreshedItem}});
    QVERIFY(!m_model->fileItem(0).isMimeTypeKnown());
    QVERIFY(progress.wait());
    if (sortRole == "type" || groupRole == "type") {
        // The content type can arrive from a thread after the sort pass
        QTRY_VERIFY(m_model->fileItem(0).isMimeTypeKnown());
        QTRY_COMPARE(m_model->data(0).value("type").toString(), KFileItem(url, QStringLiteral("text/plain"), S_IFREG).mimeComment());
    } else {
        QVERIFY(!mimeKnown);
    }
}

void KFileItemModelTest::testGroupedFolderChangeCountsContentsOnce()
{
#if !HAVE_BALOO
    QSKIP("The rating can only be resolved with Baloo");
#endif

    const auto previousMode = ContentDisplaySettings::directorySizeMode();
    ContentDisplaySettings::setDirectorySizeMode(ContentDisplaySettings::EnumDirectorySizeMode::ContentCount);
    const auto restoreMode = qScopeGuard([previousMode] {
        ContentDisplaySettings::setDirectorySizeMode(previousMode);
    });

    m_testDir->createDir(QStringLiteral("folder"));
    m_model->setSortRole("size");
    m_model->setGroupRole("rating");
    m_model->setGroupedSorting(true);
    QSignalSpy loaded(m_model, &KFileItemModel::directoryLoadingCompleted);
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(loaded.wait());
    QCOMPARE(m_model->count(), 1);

    KFileItemModelRolesUpdater updater(m_model);
    updater.setRoles({"size", "rating"});
    // Count jobs at the end of sorting, before the visible item pass.
    int listings = 0;
    connect(m_model, &KFileItemModel::directorySortingProgress, &updater, [&] {
        listings = updater.findChildren<KIO::ListJob *>(Qt::FindDirectChildrenOnly).size();
    });
    QSignalSpy progress(m_model, &KFileItemModel::directorySortingProgress);
    SmallHash data;
    data.insert("rating", 3);
    QVERIFY(m_model->setData(0, data));
    QVERIFY(progress.wait());
    QCOMPARE(listings, 1);
}

void KFileItemModelTest::testResortAfterChangingName()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsMovedSpy(m_model, &KFileItemModel::itemsMoved);
    QVERIFY(itemsMovedSpy.isValid());

    // We sort by size in a directory where all files have the same size.
    // Therefore, the files are sorted by their names.
    m_model->setSortRole("size");

    m_testDir->createFiles({"a.txt", "b.txt", "c.txt"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a.txt"
                           << "b.txt"
                           << "c.txt");

    // We rename a.txt to d.txt. Even though the size has not changed at all,
    // the model must re-sort the items.
    SmallHash data;
    data.insert("text", "d.txt");
    m_model->setData(0, data);

    QVERIFY(itemsMovedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "b.txt"
                           << "c.txt"
                           << "d.txt");

    // We rename d.txt back to a.txt using the dir lister's refreshItems() signal.
    const KFileItem fileItemD = m_model->fileItem(2);
    KFileItem fileItemA = fileItemD;
    QUrl urlA = fileItemA.url().adjusted(QUrl::RemoveFilename);
    urlA.setPath(urlA.path() + "a.txt");
    fileItemA.setUrl(urlA);

    m_model->slotRefreshItems({std::make_pair(fileItemD, fileItemA)});

    QVERIFY(itemsMovedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a.txt"
                           << "b.txt"
                           << "c.txt");
}

void KFileItemModelTest::testRefreshAfterSetDataRename()
{
    // The rename dialog renames the item with setData() before the dir lister reports the
    // rename, so the refresh names an old url that the model no longer has. See bug 527059.
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsChangedSpy(m_model, &KFileItemModel::itemsChanged);

    m_testDir->createFile("test.txt");
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(), QStringList() << "test.txt");

    const KFileItem oldItem = m_model->fileItem(0);
    QCOMPARE(oldItem.mimetype(), QStringLiteral("text/plain"));

    const QString newPath = m_testDir->path() + QStringLiteral("/test.py");
    QVERIFY(QFile::rename(m_testDir->path() + QStringLiteral("/test.txt"), newPath));

    SmallHash data;
    data.insert("text", "test.py");
    m_model->setData(0, data);
    QCOMPARE(itemsInModel(), QStringList() << "test.py");
    QVERIFY(!m_model->fileItem(0).isMimeTypeKnown());
    QCOMPARE(m_model->fileItem(0).mimetype(), KFileItem(QUrl::fromLocalFile(newPath)).mimetype());

    itemsChangedSpy.clear();
    // Use a MIME type that the model could not determine from the renamed file itself.
    const KFileItem newItem(QUrl::fromLocalFile(newPath), QStringLiteral("image/png"));
    m_model->slotRefreshItems({std::make_pair(oldItem, newItem)});

    QCOMPARE(itemsInModel(), QStringList() << "test.py");
    QCOMPARE(m_model->fileItem(0).mimetype(), QStringLiteral("image/png"));
    QVERIFY(!itemsChangedSpy.isEmpty());
}

void KFileItemModelTest::testDerivedRolesAfterRename_data()
{
    QTest::addColumn<QString>("oldName");
    QTest::addColumn<QString>("newName");
    QTest::addColumn<QString>("mimeType");
    QTest::addColumn<bool>("expectedHidden");

    QTest::newRow("hide") << "a" << ".a" << QString() << true;
    QTest::newRow("unhide") << ".a" << "a" << QString() << false;
    QTest::newRow("backup-name-without-known-mime-type") << "a" << "a~" << QString() << true;
    QTest::newRow("remove-backup-name-without-known-mime-type") << "a~" << "a" << QString() << false;
    QTest::newRow("backup-name-with-known-mime-type") << "a.txt" << "a~" << "text/plain" << true;
    QTest::newRow("remove-backup-name-with-known-mime-type") << "foo~" << "foo" << "application/x-trash" << false;
    QTest::newRow("hide-folder") << "folder" << ".folder" << "inode/directory" << true;
    QTest::newRow("folder-with-backup-name") << "folder" << "folder~" << "inode/directory" << false;
}

void KFileItemModelTest::testDerivedRolesAfterRename()
{
    QFETCH(QString, oldName);
    QFETCH(QString, newName);
    QFETCH(QString, mimeType);
    QFETCH(bool, expectedHidden);

    const QUrl parentUrl(QStringLiteral("sftp://example.invalid/items/"));
    KIO::UDSEntry entry;
    entry.fastInsert(KIO::UDSEntry::UDS_NAME, oldName);
    entry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, mimeType == QLatin1String("inode/directory") ? S_IFDIR : S_IFREG);
    if (!mimeType.isEmpty()) {
        entry.fastInsert(KIO::UDSEntry::UDS_MIME_TYPE, mimeType);
    }
    m_model->setShowHiddenFiles(true);
    m_model->setRoles({"text", "isHidden"});
    m_model->slotItemsAdded(parentUrl, {KFileItem(entry, parentUrl, true, true)});
    m_model->slotCompleted();
    QCOMPARE(m_model->count(), 1);
    QCOMPARE(m_model->fileItem(0).isMimeTypeKnown(), !mimeType.isEmpty());
    const bool wasHidden = m_model->data(0).value("isHidden").toBool();

    // Roles not provided by retrieveData() must be kept.
    const QStringList overlays{QStringLiteral("emblem-favorite")};
    SmallHash cachedData;
    cachedData.insert("iconOverlays", overlays);
    QVERIFY(m_model->setData(0, cachedData));

    SmallHash renamedData;
    renamedData.insert("text", newName);
    QSignalSpy itemsChangedSpy(m_model, &KFileItemModel::itemsChanged);
    QVERIFY(m_model->setData(0, renamedData));
    QCOMPARE(m_model->data(0).value("isHidden").toBool(), expectedHidden);
    QVERIFY(!m_model->fileItem(0).isMimeTypeKnown());
    QCOMPARE(m_model->data(0).value("text").toString(), newName);
    QCOMPARE(m_model->data(0).value("iconOverlays").toStringList(), overlays);
    QVERIFY(!itemsChangedSpy.isEmpty());
    const auto changedRoles = itemsChangedSpy.first().at(1).value<QSet<QByteArray>>();
    QCOMPARE(changedRoles.contains("isHidden"), wasHidden != expectedHidden);
}

void KFileItemModelTest::testRenameWithLocalPath()
{
    const QString oldName = QStringLiteral("report.txt");
    const QString newName = QStringLiteral("renamed.md");
    m_testDir->createFile(oldName);
    const QString oldPath = m_testDir->filePath(oldName);
    const QString newPath = m_testDir->filePath(newName);
    const QUrl parentUrl(QStringLiteral("recentlyused:/files/"));
    KIO::UDSEntry entry;
    entry.fastInsert(KIO::UDSEntry::UDS_NAME, oldName);
    entry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, S_IFREG);
    entry.fastInsert(KIO::UDSEntry::UDS_LOCAL_PATH, oldPath);
    entry.fastInsert(KIO::UDSEntry::UDS_MIME_TYPE, QStringLiteral("text/plain"));
    const KFileItem oldItem(entry, parentUrl, true, true);
    QVERIFY(!oldItem.isLocalFile());
    QCOMPARE(oldItem.localPath(), oldPath);

    m_model->setRoles({"text", "extension", "path", "type"});
    m_model->slotItemsAdded(parentUrl, {oldItem});
    m_model->slotCompleted();
    QCOMPARE(m_model->count(), 1);
    // The home folder is shown as "~".
    const QString path = m_model->data(0).value("path").toString();
    QVERIFY(path.endsWith(QFileInfo(m_testDir->path()).fileName()));

    // The new local path is unknown until the dir lister refreshes the item.
    QVERIFY(QFile::rename(oldPath, newPath));
    SmallHash renamedData;
    renamedData.insert("text", newName);
    QVERIFY(m_model->setData(0, renamedData));
    QCOMPARE(m_model->data(0).value("text").toString(), newName);
    QCOMPARE(m_model->data(0).value("path").toString(), path);

    entry.replace(KIO::UDSEntry::UDS_NAME, newName);
    entry.replace(KIO::UDSEntry::UDS_LOCAL_PATH, newPath);
    entry.replace(KIO::UDSEntry::UDS_MIME_TYPE, QStringLiteral("text/markdown"));
    const KFileItem newItem(entry, parentUrl, true, true);
    m_model->slotRefreshItems({std::make_pair(oldItem, newItem)});
    QCOMPARE(m_model->fileItem(0).localPath(), newPath);
    QCOMPARE(m_model->data(0).value("path").toString(), path);
    QCOMPARE(m_model->data(0).value("extension").toString(), QStringLiteral("md"));
    QCOMPARE(m_model->data(0).value("type").toString(), newItem.mimeComment());
}

void KFileItemModelTest::testResortAfterChangingExtension()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsMovedSpy(m_model, &KFileItemModel::itemsMoved);

    m_model->setSortRole("extension");
    m_testDir->createFiles({"a.md", "b.pdf", "c.txt"});
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(), QStringList({"a.md", "b.pdf", "c.txt"}));

    SmallHash data;
    data.insert("text", "a.zip");
    QVERIFY(m_model->setData(0, data));

    QVERIFY(itemsMovedSpy.wait());
    QCOMPARE(itemsInModel(), QStringList({"b.pdf", "c.txt", "a.zip"}));
}

void KFileItemModelTest::testModelConsistencyWhenInsertingItems()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    // KFileItemModel prevents that inserting a punch of items sequentially
    // results in an itemsInserted()-signal for each item. Instead internally
    // a timeout is given that collects such operations and results in only
    // one itemsInserted()-signal. However in this test we want to stress
    // KFileItemModel to do a lot of insert operation and hence decrease
    // the timeout to 1 millisecond.
    m_testDir->createFile("1");
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 1);

    // Insert 10 items for 20 times. After each insert operation the model consistency
    // is checked.
    QSet<int> insertedItems;
    for (int i = 0; i < 20; ++i) {
        itemsInsertedSpy.clear();

        for (int j = 0; j < 10; ++j) {
            int itemName = QRandomGenerator::global()->generate();
            while (insertedItems.contains(itemName)) {
                itemName = QRandomGenerator::global()->generate();
            }
            insertedItems.insert(itemName);

            m_testDir->createFile(QString::number(itemName));
        }

        m_model->m_dirLister->updateDirectory(m_testDir->url());
        if (itemsInsertedSpy.isEmpty()) {
            QVERIFY(itemsInsertedSpy.wait());
        }

        QVERIFY(m_model->isConsistent());
    }

    QCOMPARE(m_model->count(), 201);
}

void KFileItemModelTest::testItemRangeConsistencyWhenInsertingItems()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    m_testDir->createFiles({"B", "E", "G"});

    // Due to inserting the 3 items one item-range with index == 0 and
    // count == 3 must be given
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    QCOMPARE(itemsInsertedSpy.count(), 1);
    QList<QVariant> arguments = itemsInsertedSpy.takeFirst();
    KItemRangeList itemRangeList = arguments.at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(0, 3));

    // The indexes of the item-ranges must always be related to the model before
    // the items have been inserted. Having:
    //   0 1 2
    //   B E G
    // and inserting A, C, D, F the resulting model will be:
    //   0 1 2 3 4 5 6
    //   A B C D E F G
    // and the item-ranges must be:
    //   index: 0, count: 1 for A
    //   index: 1, count: 2 for B, C
    //   index: 2, count: 1 for G

    m_testDir->createFiles({"A", "C", "D", "F"});

    m_model->m_dirLister->updateDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    QCOMPARE(itemsInsertedSpy.count(), 1);
    arguments = itemsInsertedSpy.takeFirst();
    itemRangeList = arguments.at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(0, 1) << KItemRange(1, 2) << KItemRange(2, 1));
}

void KFileItemModelTest::testExpandItems()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QVERIFY(itemsInsertedSpy.isValid());
    QSignalSpy itemsRemovedSpy(m_model, &KFileItemModel::itemsRemoved);
    QVERIFY(itemsRemovedSpy.isValid());
    QSignalSpy loadingCompletedSpy(m_model, &KFileItemModel::directoryLoadingCompleted);
    QVERIFY(loadingCompletedSpy.isValid());

    // Test expanding subfolders in a folder with the items "a/", "a/a/", "a/a/1", "a/a-1/", "a/a-1/1".
    // Besides testing the basic item expansion functionality, the test makes sure that
    // KFileItemModel::expansionLevelsCompare(const KFileItem& a, const KFileItem& b)
    // yields the correct result for "a/a/1" and "a/a-1/", which is non-trivial because they share the
    // first three characters.
    QSet<QByteArray> originalModelRoles = m_model->roles();
    QSet<QByteArray> modelRoles = originalModelRoles;
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFiles({"a/a/1", "a/a-1/1"});

    // Store the URLs of all folders in a set.
    QSet<QUrl> allFolders;
    allFolders << QUrl::fromLocalFile(m_testDir->path() + "/a") << QUrl::fromLocalFile(m_testDir->path() + "/a/a")
               << QUrl::fromLocalFile(m_testDir->path() + "/a/a-1");

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    // So far, the model contains only "a/"
    QCOMPARE(m_model->count(), 1);
    QVERIFY(m_model->isExpandable(0));
    QVERIFY(!m_model->isExpanded(0));
    QVERIFY(m_model->expandedDirectories().empty());

    QCOMPARE(itemsInsertedSpy.count(), 1);
    KItemRangeList itemRangeList = itemsInsertedSpy.takeFirst().at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(0, 1)); // 1 new item "a/" with index 0

    // Expand the folder "a/" -> "a/a/" and "a/a-1/" become visible
    m_model->setExpanded(0, true);
    QVERIFY(m_model->isExpanded(0));
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 3); // 3 items: "a/", "a/a/", "a/a-1/"
    QCOMPARE(m_model->expandedDirectories(), QSet<QUrl>() << QUrl::fromLocalFile(m_testDir->path() + "/a"));

    QCOMPARE(itemsInsertedSpy.count(), 1);
    itemRangeList = itemsInsertedSpy.takeFirst().at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(1, 2)); // 2 new items "a/a/" and "a/a-1/" with indices 1 and 2

    QVERIFY(m_model->isExpandable(1));
    QVERIFY(!m_model->isExpanded(1));
    QVERIFY(m_model->isExpandable(2));
    QVERIFY(!m_model->isExpanded(2));

    // Expand the folder "a/a/" -> "a/a/1" becomes visible
    m_model->setExpanded(1, true);
    QVERIFY(m_model->isExpanded(1));
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 4); // 4 items: "a/", "a/a/", "a/a/1", "a/a-1/"
    QCOMPARE(m_model->expandedDirectories(), QSet<QUrl>() << QUrl::fromLocalFile(m_testDir->path() + "/a") << QUrl::fromLocalFile(m_testDir->path() + "/a/a"));

    QCOMPARE(itemsInsertedSpy.count(), 1);
    itemRangeList = itemsInsertedSpy.takeFirst().at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(2, 1)); // 1 new item "a/a/1" with index 2

    QVERIFY(!m_model->isExpandable(2));
    QVERIFY(!m_model->isExpanded(2));

    // Expand the folder "a/a-1/" -> "a/a-1/1" becomes visible
    m_model->setExpanded(3, true);
    QVERIFY(m_model->isExpanded(3));
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 5); // 5 items: "a/", "a/a/", "a/a/1", "a/a-1/", "a/a-1/1"
    QCOMPARE(m_model->expandedDirectories(), allFolders);

    QCOMPARE(itemsInsertedSpy.count(), 1);
    itemRangeList = itemsInsertedSpy.takeFirst().at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(4, 1)); // 1 new item "a/a-1/1" with index 4

    QVERIFY(!m_model->isExpandable(4));
    QVERIFY(!m_model->isExpanded(4));

    // Collapse the top-level folder -> all other items should disappear
    m_model->setExpanded(0, false);
    QVERIFY(!m_model->isExpanded(0));
    QCOMPARE(m_model->count(), 1);
    QVERIFY(m_model->expandedDirectories().isEmpty());

    QCOMPARE(itemsRemovedSpy.count(), 1);
    itemRangeList = itemsRemovedSpy.takeFirst().at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(1, 4)); // 4 items removed
    QVERIFY(m_model->isConsistent());

    // Clear the model, reload the folder and try to restore the expanded folders.
    m_model->clear();
    QCOMPARE(m_model->count(), 0);
    QVERIFY(m_model->expandedDirectories().empty());

    m_model->loadDirectory(m_testDir->url());
    m_model->restoreExpandedDirectories(allFolders);
    QVERIFY(loadingCompletedSpy.wait());
    QCOMPARE(m_model->count(), 5); // 5 items: "a/", "a/a/", "a/a/1", "a/a-1/", "a/a-1/1"
    QVERIFY(m_model->isExpanded(0));
    QVERIFY(m_model->isExpanded(1));
    QVERIFY(!m_model->isExpanded(2));
    QVERIFY(m_model->isExpanded(3));
    QVERIFY(!m_model->isExpanded(4));
    QCOMPARE(m_model->expandedDirectories(), allFolders);
    QVERIFY(m_model->isConsistent());

    // Move to a sub folder, then call restoreExpandedFolders() *before* going back.
    // This is how DolphinView restores the expanded folders when navigating in history.
    m_model->loadDirectory(QUrl::fromLocalFile(m_testDir->path() + "/a/a/"));
    QVERIFY(loadingCompletedSpy.wait());
    QCOMPARE(m_model->count(), 1); // 1 item: "1"
    m_model->restoreExpandedDirectories(allFolders);
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(loadingCompletedSpy.wait());
    QCOMPARE(m_model->count(), 5); // 5 items: "a/", "a/a/", "a/a/1", "a/a-1/", "a/a-1/1"
    QCOMPARE(m_model->expandedDirectories(), allFolders);

    // Remove all expanded items by changing the roles
    itemsRemovedSpy.clear();
    m_model->setRoles(originalModelRoles);
    QVERIFY(!m_model->isExpanded(0));
    QCOMPARE(m_model->count(), 1);
    QVERIFY(!m_model->expandedDirectories().contains(QUrl::fromLocalFile(m_testDir->path() + "/a")));

    QCOMPARE(itemsRemovedSpy.count(), 1);
    itemRangeList = itemsRemovedSpy.takeFirst().at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(1, 4)); // 4 items removed
    QVERIFY(m_model->isConsistent());
}

// expandParentDirectories() waits for an item to be inserted before it expands it. A folder that
// is not there is never inserted, so that wait never ends. The connection and the object that
// holds it have to go away with the model regardless, which a leak checker is what catches.
void KFileItemModelTest::testExpandParentItemsOfAFolderThatNeverArrives()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QVERIFY(itemsInsertedSpy.isValid());

    QSet<QByteArray> modelRoles = m_model->roles();
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFiles({"a/file.txt"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 1);

    // "a/" is there and is expanded at once. Nothing will ever insert "a/missing", so the model
    // keeps waiting for it until it is destroyed.
    m_model->expandParentDirectories(QUrl::fromLocalFile(m_testDir->path() + "a/missing/deeper"));
    QVERIFY(itemsInsertedSpy.wait());

    QVERIFY(m_model->isExpanded(0));
    QCOMPARE(m_model->index(QUrl::fromLocalFile(m_testDir->path() + "a/missing")), -1);
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testExpandParentItems()
{
#ifdef Q_OS_WIN
    QSKIP("QFileSystemWatcher cannot watch temp directories on Windows CI (access denied).");
#endif
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy loadingCompletedSpy(m_model, &KFileItemModel::directoryLoadingCompleted);
    QVERIFY(loadingCompletedSpy.isValid());

    // Create a tree structure of folders:
    // a 1/
    // a 1/b1/
    // a 1/b1/c1/
    // a2/
    // a2/b2/
    // a2/b2/c2/
    // a2/b2/c2/d2/
    QSet<QByteArray> modelRoles = m_model->roles();
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFiles({"a 1/b1/c1/file.txt", "a2/b2/c2/d2/file.txt"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    // So far, the model contains only "a 1/" and "a2/".
    QCOMPARE(m_model->count(), 2);
    QVERIFY(m_model->expandedDirectories().empty());

    // Expand the parents of "a2/b2/c2".
    m_model->expandParentDirectories(QUrl::fromLocalFile(m_testDir->path() + "a2/b2/c2"));
    // a first load is occurring for a2/b2/
    QVERIFY(loadingCompletedSpy.wait());
    // a second load for a2/b2/c2/ expansion
    QVERIFY(loadingCompletedSpy.wait());

    // The model should now contain "a 1/", "a2/", "a2/b2/", and "a2/b2/c2/".
    // It's important that only the parents of "a1/b1/c1" are expanded.
    QCOMPARE(m_model->count(), 4);
    QVERIFY(!m_model->isExpanded(0));
    QVERIFY(m_model->isExpanded(1));
    QVERIFY(m_model->isExpanded(2));
    QVERIFY(!m_model->isExpanded(3));

    // Expand the parents of "a 1/b1".
    m_model->expandParentDirectories(QUrl::fromLocalFile(m_testDir->path() + "a 1/b1"));
    QVERIFY(loadingCompletedSpy.wait());

    // The model should now contain "a 1/", "a 1/b1/", "a2/", "a2/b2", and "a2/b2/c2/".
    // It's important that only the parents of "a 1/b1/" and "a2/b2/c2/" are expanded.
    QCOMPARE(m_model->count(), 5);
    QVERIFY(m_model->isExpanded(0));
    QVERIFY(!m_model->isExpanded(1));
    QVERIFY(m_model->isExpanded(2));
    QVERIFY(m_model->isExpanded(3));
    QVERIFY(!m_model->isExpanded(4));
    QVERIFY(m_model->isConsistent());

    // Expand "a 1/b1/".
    m_model->setExpanded(1, true);
    QVERIFY(loadingCompletedSpy.wait());
    QCOMPARE(m_model->count(), 6);
    QVERIFY(m_model->isExpanded(0));
    QVERIFY(m_model->isExpanded(1));
    QVERIFY(!m_model->isExpanded(2));
    QVERIFY(m_model->isExpanded(3));
    QVERIFY(m_model->isExpanded(4));
    QVERIFY(!m_model->isExpanded(5));
    QVERIFY(m_model->isConsistent());

    // Collapse "a 1/b1/" again, and verify that the previous state is restored.
    m_model->setExpanded(1, false);
    QCOMPARE(m_model->count(), 5);
    QVERIFY(m_model->isExpanded(0));
    QVERIFY(!m_model->isExpanded(1));
    QVERIFY(m_model->isExpanded(2));
    QVERIFY(m_model->isExpanded(3));
    QVERIFY(!m_model->isExpanded(4));
    QVERIFY(m_model->isConsistent());
}

/**
 * Renaming an expanded folder by prepending its name with a dot makes it
 * hidden. Verify that this does not cause an inconsistent model state and
 * a crash later on, see https://bugs.kde.org/show_bug.cgi?id=311947
 */
void KFileItemModelTest::testMakeExpandedItemHidden()
{
#ifdef Q_OS_WIN
    QSKIP("QFileSystemWatcher cannot watch temp directories on Windows CI (access denied).");
#endif
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsRemovedSpy(m_model, &KFileItemModel::itemsRemoved);

    QSet<QByteArray> modelRoles = m_model->roles();
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFiles({"1a/2a/3a", "1a/2a/3b", "1a/2b", "1b"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    // So far, the model contains only "1a/" and "1b".
    QCOMPARE(m_model->count(), 2);
    m_model->setExpanded(0, true);
    QVERIFY(itemsInsertedSpy.wait());

    // Now "1a/2a" and "1a/2b" have appeared.
    QCOMPARE(m_model->count(), 4);
    m_model->setExpanded(1, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 6);

    // Rename "1a/2" and make it hidden.
    const QUrl oldUrl = QUrl::fromLocalFile(m_model->fileItem(0).url().path() + "/2a");
    const QUrl newUrl = QUrl::fromLocalFile(m_model->fileItem(0).url().path() + "/.2a");

    KIO::SimpleJob *job = KIO::rename(oldUrl, newUrl, KIO::HideProgressInfo);
    bool ok = job->exec();
    QVERIFY(ok);
    QVERIFY(itemsRemovedSpy.wait());

    // "1a/2" and its subfolders have disappeared now.
    QVERIFY(m_model->isConsistent());
    QCOMPARE(m_model->count(), 3);

    m_model->setExpanded(0, false);
    QCOMPARE(m_model->count(), 2);
}

void KFileItemModelTest::testRemoveFilteredExpandedItems()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    QSet<QByteArray> originalModelRoles = m_model->roles();
    QSet<QByteArray> modelRoles = originalModelRoles;
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFiles({"folder/child", "file"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    // So far, the model contains only "folder/" and "file".
    QCOMPARE(m_model->count(), 2);
    QVERIFY(m_model->isExpandable(0));
    QVERIFY(!m_model->isExpandable(1));
    QVERIFY(!m_model->isExpanded(0));
    QVERIFY(!m_model->isExpanded(1));
    QCOMPARE(itemsInModel(),
             QStringList() << "folder"
                           << "file");

    // Expand "folder" -> "folder/child" becomes visible.
    m_model->setExpanded(0, true);
    QVERIFY(m_model->isExpanded(0));
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "folder"
                           << "child"
                           << "file");

    // Add a name filter.
    m_model->setNameFilter("f");
    QCOMPARE(itemsInModel(),
             QStringList() << "folder"
                           << "file");

    m_model->setNameFilter("folder");
    QCOMPARE(itemsInModel(), QStringList() << "folder");

    // Remove all expanded items by changing the roles
    m_model->setRoles(originalModelRoles);
    QVERIFY(!m_model->isExpanded(0));
    QCOMPARE(itemsInModel(), QStringList() << "folder");

    // Remove the name filter and verify that "folder/child" does not reappear.
    m_model->setNameFilter(QString());
    QCOMPARE(itemsInModel(),
             QStringList() << "folder"
                           << "file");
}

void KFileItemModelTest::testSizeSortingAfterRefresh()
{
    // testDir structure is as follows
    // ./
    // ├─ a
    // ├─ b
    // ├─ c/
    // │  ├─ c-2/
    // │  │  ├─ c-3
    // │  ├─ c-1
    // ├─ d
    // ├─ e

    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsMovedSpy(m_model, &KFileItemModel::itemsMoved);
    QVERIFY(itemsMovedSpy.isValid());

    // Create some files with different sizes and modification times to check the different sorting options
    QDateTime now = QDateTime::currentDateTime();

    QSet<QByteArray> roles;
    roles.insert("text");
    roles.insert("isExpanded");
    roles.insert("isExpandable");
    roles.insert("expandedParentsCount");
    m_model->setRoles(roles);

    m_testDir->createDir("c/c-2");
    m_testDir->createFile("c/c-2/c-3");
    m_testDir->createFile("c/c-1");

    m_testDir->createFile("a", "A file", now.addDays(-3));
    m_testDir->createFile("b", "A larger file", now.addDays(0));
    m_testDir->createDir("c", now.addDays(-2));
    m_testDir->createFile("d", "The largest file in this directory", now.addDays(-1));
    m_testDir->createFile("e", "An even larger file", now.addDays(-4));

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    int index = m_model->index(QUrl(m_testDir->url().url() + "/c"));
    m_model->setExpanded(index, true);
    QVERIFY(itemsInsertedSpy.wait());

    index = m_model->index(QUrl(m_testDir->url().url() + "/c/c-2"));
    m_model->setExpanded(index, true);
    QVERIFY(itemsInsertedSpy.wait());

    // Default: Sort by Name, ascending
    QCOMPARE(m_model->sortRole(), QByteArray("text"));
    QCOMPARE(m_model->sortOrder(), Qt::AscendingOrder);
    QCOMPARE(itemsInModel(),
             QStringList() << "c"
                           << "c-2"
                           << "c-3"
                           << "c-1"
                           << "a"
                           << "b"
                           << "d"
                           << "e");

    // Sort by Size, ascending, before refresh
    m_model->setSortRole("size");
    QCOMPARE(m_model->sortRole(), QByteArray("size"));
    QCOMPARE(m_model->sortOrder(), Qt::AscendingOrder);
    QCOMPARE(itemsInModel(),
             QStringList() << "c"
                           << "c-2"
                           << "c-3"
                           << "c-1"
                           << "a"
                           << "b"
                           << "e"
                           << "d");

    // Refresh directory
    m_model->refreshDirectory(m_model->directory());
    QVERIFY(itemsInsertedSpy.wait());

    // Expand folders again
    index = m_model->index(QUrl(m_testDir->url().url() + "/c"));
    m_model->setExpanded(index, true);
    QVERIFY(itemsInsertedSpy.wait());

    index = m_model->index(QUrl(m_testDir->url().url() + "/c/c-2"));
    m_model->setExpanded(index, true);
    QVERIFY(itemsInsertedSpy.wait());

    // Sort by Size, ascending, after refresh
    QCOMPARE(m_model->sortRole(), QByteArray("size"));
    QCOMPARE(m_model->sortOrder(), Qt::AscendingOrder);
    QCOMPARE(itemsInModel(),
             QStringList() << "c"
                           << "c-2"
                           << "c-3"
                           << "c-1"
                           << "a"
                           << "b"
                           << "e"
                           << "d");
}

void KFileItemModelTest::testSorting()
{
    // testDir structure is as follows
    // ./
    // ├─ .g/
    // ├─ a
    // ├─ b
    // ├─ c/
    // │  ├─ c-2/
    // │  │  ├─ c-3
    // │  ├─ c-1
    // ├─ .f
    // ├─ d
    // ├─ e

    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsMovedSpy(m_model, &KFileItemModel::itemsMoved);
    QVERIFY(itemsMovedSpy.isValid());

    // Create some files with different sizes and modification times to check the different sorting options
    QDateTime now = QDateTime::currentDateTime();

    QSet<QByteArray> roles;
    roles.insert("text");
    roles.insert("isExpanded");
    roles.insert("isExpandable");
    roles.insert("expandedParentsCount");
    m_model->setRoles(roles);

    m_testDir->createDir("c/c-2");
    m_testDir->createFile("c/c-2/c-3");
    m_testDir->createFile("c/c-1");

    m_testDir->createFile("a", "A file", now.addDays(-3));
    m_testDir->createFile("b", "A larger file", now.addDays(0));
    m_testDir->createDir("c", now.addDays(-2));
    m_testDir->createFile("d", "The largest file in this directory", now.addDays(-1));
    m_testDir->createFile("e", "An even larger file", now.addDays(-4));
    m_testDir->createFile(".f");
    m_testDir->createDir(".g");

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInsertedSpy.count(), 1);
    KItemRangeList itemRangeList = itemsInsertedSpy.takeFirst().at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(0, 5));

    int index = m_model->index(QUrl(m_testDir->url().url() + "/c"));
    m_model->setExpanded(index, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInsertedSpy.count(), 1);
    itemRangeList = itemsInsertedSpy.takeFirst().at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(1, 2));

    index = m_model->index(QUrl(m_testDir->url().url() + "/c/c-2"));
    m_model->setExpanded(index, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInsertedSpy.count(), 1);
    itemRangeList = itemsInsertedSpy.takeFirst().at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(2, 1));

    // Default: Sort by Name, ascending
    QCOMPARE(m_model->sortRole(), QByteArray("text"));
    QCOMPARE(m_model->sortOrder(), Qt::AscendingOrder);
    QVERIFY(m_model->sortDirectoriesFirst());
    QVERIFY(!m_model->showHiddenFiles());
    QCOMPARE(itemsInModel(),
             QStringList() << "c"
                           << "c-2"
                           << "c-3"
                           << "c-1"
                           << "a"
                           << "b"
                           << "d"
                           << "e");

    // Sort by Name, ascending, 'Sort Folders First' disabled
    m_model->setSortDirectoriesFirst(false);
    QCOMPARE(m_model->sortRole(), QByteArray("text"));
    QCOMPARE(m_model->sortOrder(), Qt::AscendingOrder);
    QCOMPARE(itemsInModel(),
             QStringList() << "a"
                           << "b"
                           << "c"
                           << "c-1"
                           << "c-2"
                           << "c-3"
                           << "d"
                           << "e");
    QCOMPARE(itemsMovedSpy.count(), 1);
    QCOMPARE(itemsMovedSpy.first().at(0).value<KItemRange>(), KItemRange(0, 6));
    QCOMPARE(itemsMovedSpy.takeFirst().at(1).value<QList<int>>(), QList<int>() << 2 << 4 << 5 << 3 << 0 << 1);

    // Sort by Name, descending
    m_model->setSortDirectoriesFirst(true);
    m_model->setSortOrder(Qt::DescendingOrder);
    QCOMPARE(m_model->sortRole(), QByteArray("text"));
    QCOMPARE(m_model->sortOrder(), Qt::DescendingOrder);
    QCOMPARE(itemsInModel(),
             QStringList() << "c"
                           << "c-2"
                           << "c-3"
                           << "c-1"
                           << "e"
                           << "d"
                           << "b"
                           << "a");
    QCOMPARE(itemsMovedSpy.count(), 2);
    QCOMPARE(itemsMovedSpy.first().at(0).value<KItemRange>(), KItemRange(0, 6));
    QCOMPARE(itemsMovedSpy.takeFirst().at(1).value<QList<int>>(), QList<int>() << 4 << 5 << 0 << 3 << 1 << 2);
    QCOMPARE(itemsMovedSpy.first().at(0).value<KItemRange>(), KItemRange(4, 4));
    QCOMPARE(itemsMovedSpy.takeFirst().at(1).value<QList<int>>(), QList<int>() << 7 << 6 << 5 << 4);

    // Sort by Date, descending
    m_model->setSortDirectoriesFirst(true);
    m_model->setSortRole("modificationtime");
    QCOMPARE(m_model->sortRole(), QByteArray("modificationtime"));
    QCOMPARE(m_model->sortOrder(), Qt::DescendingOrder);
    QCOMPARE(itemsInModel(),
             QStringList() << "c"
                           << "c-2"
                           << "c-3"
                           << "c-1"
                           << "b"
                           << "d"
                           << "a"
                           << "e");
    QCOMPARE(itemsMovedSpy.count(), 1);
    QCOMPARE(itemsMovedSpy.first().at(0).value<KItemRange>(), KItemRange(4, 4));
    QCOMPARE(itemsMovedSpy.takeFirst().at(1).value<QList<int>>(), QList<int>() << 7 << 5 << 4 << 6);

    // Sort by Date, ascending
    m_model->setSortOrder(Qt::AscendingOrder);
    QCOMPARE(m_model->sortRole(), QByteArray("modificationtime"));
    QCOMPARE(m_model->sortOrder(), Qt::AscendingOrder);
    QCOMPARE(itemsInModel(),
             QStringList() << "c"
                           << "c-2"
                           << "c-3"
                           << "c-1"
                           << "e"
                           << "a"
                           << "d"
                           << "b");
    QCOMPARE(itemsMovedSpy.count(), 1);
    QCOMPARE(itemsMovedSpy.first().at(0).value<KItemRange>(), KItemRange(4, 4));
    QCOMPARE(itemsMovedSpy.takeFirst().at(1).value<QList<int>>(), QList<int>() << 7 << 6 << 5 << 4);

    // Sort by Date, ascending, 'Sort Folders First' disabled
    m_model->setSortDirectoriesFirst(false);
    QCOMPARE(m_model->sortRole(), QByteArray("modificationtime"));
    QCOMPARE(m_model->sortOrder(), Qt::AscendingOrder);
    QVERIFY(!m_model->sortDirectoriesFirst());
    QCOMPARE(itemsInModel(),
             QStringList() << "e"
                           << "a"
                           << "c"
                           << "c-1"
                           << "c-2"
                           << "c-3"
                           << "d"
                           << "b");
    QCOMPARE(itemsMovedSpy.count(), 1);
    QCOMPARE(itemsMovedSpy.first().at(0).value<KItemRange>(), KItemRange(0, 6));
    QCOMPARE(itemsMovedSpy.takeFirst().at(1).value<QList<int>>(), QList<int>() << 2 << 4 << 5 << 3 << 0 << 1);

    // Sort by Name, ascending, 'Sort Folders First' disabled
    m_model->setSortRole("text");
    QCOMPARE(m_model->sortOrder(), Qt::AscendingOrder);
    QVERIFY(!m_model->sortDirectoriesFirst());
    QCOMPARE(itemsInModel(),
             QStringList() << "a"
                           << "b"
                           << "c"
                           << "c-1"
                           << "c-2"
                           << "c-3"
                           << "d"
                           << "e");
    QCOMPARE(itemsMovedSpy.count(), 1);
    QCOMPARE(itemsMovedSpy.first().at(0).value<KItemRange>(), KItemRange(0, 8));
    QCOMPARE(itemsMovedSpy.takeFirst().at(1).value<QList<int>>(), QList<int>() << 7 << 0 << 2 << 3 << 4 << 5 << 6 << 1);

    // Sort by Size, ascending, 'Sort Folders First' disabled
    m_model->setSortRole("size");
    QCOMPARE(m_model->sortRole(), QByteArray("size"));
    QCOMPARE(m_model->sortOrder(), Qt::AscendingOrder);
    QVERIFY(!m_model->sortDirectoriesFirst());
    QCOMPARE(itemsInModel(),
             QStringList() << "c"
                           << "c-2"
                           << "c-3"
                           << "c-1"
                           << "a"
                           << "b"
                           << "e"
                           << "d");
    QCOMPARE(itemsMovedSpy.count(), 1);
    QCOMPARE(itemsMovedSpy.first().at(0).value<KItemRange>(), KItemRange(0, 8));
    QCOMPARE(itemsMovedSpy.takeFirst().at(1).value<QList<int>>(), QList<int>() << 4 << 5 << 0 << 3 << 1 << 2 << 7 << 6);

    // In 'Sort by Size' mode, folders are always first -> changing 'Sort Folders First' does not resort the model
    m_model->setSortDirectoriesFirst(true);
    QCOMPARE(m_model->sortRole(), QByteArray("size"));
    QCOMPARE(m_model->sortOrder(), Qt::AscendingOrder);
    QVERIFY(m_model->sortDirectoriesFirst());
    QCOMPARE(itemsInModel(),
             QStringList() << "c"
                           << "c-2"
                           << "c-3"
                           << "c-1"
                           << "a"
                           << "b"
                           << "e"
                           << "d");
    QCOMPARE(itemsMovedSpy.count(), 0);

    // Sort by Size, descending, 'Sort Folders First' enabled
    m_model->setSortOrder(Qt::DescendingOrder);
    QCOMPARE(m_model->sortRole(), QByteArray("size"));
    QCOMPARE(m_model->sortOrder(), Qt::DescendingOrder);
    QVERIFY(m_model->sortDirectoriesFirst());
    QCOMPARE(itemsInModel(),
             QStringList() << "c"
                           << "c-2"
                           << "c-3"
                           << "c-1"
                           << "d"
                           << "e"
                           << "b"
                           << "a");
    QCOMPARE(itemsMovedSpy.count(), 1);
    QCOMPARE(itemsMovedSpy.first().at(0).value<KItemRange>(), KItemRange(4, 4));
    QCOMPARE(itemsMovedSpy.takeFirst().at(1).value<QList<int>>(), QList<int>() << 7 << 6 << 5 << 4);

    // 'Show Hidden Files' enabled
    m_model->setShowHiddenFiles(true);
    QVERIFY(m_model->showHiddenFiles());
    QVERIFY(!m_model->sortHiddenLast());
    QCOMPARE(itemsInModel(),
             QStringList() << "c"
                           << "c-2"
                           << "c-3"
                           << "c-1"
                           << ".g"
                           << "d"
                           << "e"
                           << "b"
                           << "a"
                           << ".f");
    QCOMPARE(itemsMovedSpy.count(), 0);
    QCOMPARE(itemsInsertedSpy.count(), 1);
    QCOMPARE(itemsInsertedSpy.takeFirst().at(0).value<KItemRangeList>(), KItemRangeList() << KItemRange(4, 1) << KItemRange(8, 1));

    // 'Sort Hidden Files Last' enabled
    m_model->setSortHiddenLast(true);
    QVERIFY(m_model->sortHiddenLast());
    QCOMPARE(itemsInModel(),
             QStringList() << "c"
                           << "c-2"
                           << "c-3"
                           << "c-1"
                           << "d"
                           << "e"
                           << "b"
                           << "a"
                           << ".g"
                           << ".f");
    QCOMPARE(itemsMovedSpy.count(), 1);
    QCOMPARE(itemsInsertedSpy.count(), 0);
    QCOMPARE(itemsMovedSpy.first().at(0).value<KItemRange>(), KItemRange(4, 5));
    QCOMPARE(itemsMovedSpy.takeFirst().at(1).value<QList<int>>(), QList<int>() << 8 << 4 << 5 << 6 << 7);

    // Sort by Name
    m_model->setSortRole("text");
    QCOMPARE(itemsInModel(),
             QStringList() << "c"
                           << "c-2"
                           << "c-3"
                           << "c-1"
                           << "e"
                           << "d"
                           << "b"
                           << "a"
                           << ".g"
                           << ".f");
    QCOMPARE(itemsMovedSpy.count(), 1);
    QCOMPARE(itemsMovedSpy.first().at(0).value<KItemRange>(), KItemRange(4, 2));
    QCOMPARE(itemsMovedSpy.takeFirst().at(1).value<QList<int>>(), QList<int>() << 5 << 4);

    // Sort ascending
    m_model->setSortOrder(Qt::AscendingOrder);
    QCOMPARE(itemsInModel(),
             QStringList() << "c"
                           << "c-2"
                           << "c-3"
                           << "c-1"
                           << "a"
                           << "b"
                           << "d"
                           << "e"
                           << ".g"
                           << ".f");
    QCOMPARE(itemsMovedSpy.count(), 1);
    QCOMPARE(itemsMovedSpy.first().at(0).value<KItemRange>(), KItemRange(4, 4));
    QCOMPARE(itemsMovedSpy.takeFirst().at(1).value<QList<int>>(), QList<int>() << 7 << 6 << 5 << 4);

    // 'Sort Folders First' disabled
    m_model->setSortDirectoriesFirst(false);
    QVERIFY(!m_model->sortDirectoriesFirst());
    QCOMPARE(itemsInModel(),
             QStringList() << "a"
                           << "b"
                           << "c"
                           << "c-1"
                           << "c-2"
                           << "c-3"
                           << "d"
                           << "e"
                           << ".f"
                           << ".g");
    QCOMPARE(itemsMovedSpy.count(), 1);
    QCOMPARE(itemsMovedSpy.first().at(0).value<KItemRange>(), KItemRange(0, 10));
    QCOMPARE(itemsMovedSpy.takeFirst().at(1).value<QList<int>>(), QList<int>() << 2 << 4 << 5 << 3 << 0 << 1 << 6 << 7 << 9 << 8);
}

void KFileItemModelTest::testNaturalSorting()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsMovedSpy(m_model, &KFileItemModel::itemsMoved);
    QVERIFY(itemsMovedSpy.isValid());

    m_model->setSortRole("text");
    m_model->setShowHiddenFiles(true);

    m_testDir->createFiles({".a", "a.txt", "b.txt", "a 1.txt", "a 2.txt", "a 10.txt", "a.tar", "b.tar"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    // Sort by Name, ascending, natural sorting enabled
    QCOMPARE(m_model->sortRole(), QByteArray("text"));
    QCOMPARE(m_model->sortOrder(), Qt::AscendingOrder);
    QCOMPARE(itemsInModel(),
             QStringList() << ".a"
                           << "a.tar"
                           << "a.txt"
                           << "a 1.txt"
                           << "a 2.txt"
                           << "a 10.txt"
                           << "b.tar"
                           << "b.txt");

    // Sort by Extension
    m_model->setSortRole("extension");
    QCOMPARE(m_model->sortRole(), QByteArray("extension"));
    // ".a" has no extension and is sorted last.
    QCOMPARE(m_model->data(m_model->index(QUrl::fromLocalFile(m_testDir->filePath(QStringLiteral(".a"))))).value("extension").toString(), QString());
    QCOMPARE(itemsInModel(),
             QStringList() << "a.tar"
                           << "b.tar"
                           << "a.txt"
                           << "a 1.txt"
                           << "a 2.txt"
                           << "a 10.txt"
                           << "b.txt"
                           << ".a");
    QCOMPARE(itemsMovedSpy.count(), 1);
    QCOMPARE(itemsMovedSpy.first().at(0).value<KItemRange>(), KItemRange(0, 8));
    QCOMPARE(itemsMovedSpy.takeFirst().at(1).value<QList<int>>(), QList<int>() << 7 << 0 << 2 << 3 << 4 << 5 << 1 << 6);

    // Disable natural sorting, refresh directory for the change to take effect
    m_model->m_naturalSorting = false;
    m_model->refreshDirectory(m_model->directory());
    QVERIFY(itemsInsertedSpy.wait());

    // Sort by Extension, ascending, natural sorting disabled
    QCOMPARE(m_model->sortRole(), QByteArray("extension"));
    QCOMPARE(itemsInModel(),
             QStringList() << "a.tar"
                           << "b.tar"
                           << "a 1.txt"
                           << "a 10.txt"
                           << "a 2.txt"
                           << "a.txt"
                           << "b.txt"
                           << ".a");

    // Sort by Name
    m_model->setSortRole("text");
    QCOMPARE(m_model->sortRole(), QByteArray("text"));
    QCOMPARE(itemsInModel(),
             QStringList() << ".a"
                           << "a 1.txt"
                           << "a 10.txt"
                           << "a 2.txt"
                           << "a.tar"
                           << "a.txt"
                           << "b.tar"
                           << "b.txt");
    QCOMPARE(itemsMovedSpy.count(), 1);
    QCOMPARE(itemsMovedSpy.first().at(0).value<KItemRange>(), KItemRange(0, 8));
    QCOMPARE(itemsMovedSpy.takeFirst().at(1).value<QList<int>>(), QList<int>() << 4 << 6 << 1 << 2 << 3 << 5 << 7 << 0);
}

void KFileItemModelTest::testExtensionUsesKio_data()
{
    QTest::addColumn<bool>("resolveWithUpdater");
    QTest::newRow("model") << false;
    QTest::newRow("roles-updater") << true;
}

void KFileItemModelTest::testExtensionUsesKio()
{
    QFETCH(bool, resolveWithUpdater);

    const QUrl parentUrl(QStringLiteral("sftp://example.invalid/items/"));
    KIO::UDSEntry fileEntry;
    fileEntry.fastInsert(KIO::UDSEntry::UDS_NAME, QStringLiteral("internal.bin"));
    fileEntry.fastInsert(KIO::UDSEntry::UDS_DISPLAY_NAME, QStringLiteral("Report.pdf"));
    fileEntry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, S_IFREG);
    fileEntry.fastInsert(KIO::UDSEntry::UDS_MIME_TYPE, QStringLiteral("application/pdf"));
    const KFileItem file(fileEntry, parentUrl, true, true);

    KIO::UDSEntry directoryEntry;
    directoryEntry.fastInsert(KIO::UDSEntry::UDS_NAME, QStringLiteral("folder.ext"));
    directoryEntry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, S_IFDIR);
    directoryEntry.fastInsert(KIO::UDSEntry::UDS_MIME_TYPE, QStringLiteral("inode/directory"));
    const KFileItem directory(directoryEntry, parentUrl, true, true);

    m_model->setRoles({"text", "extension"});
    m_model->slotItemsAdded(parentUrl, {file, directory});
    m_model->slotCompleted();
    QCOMPARE(m_model->count(), 2);

    const int fileIndex = m_model->index(file);
    const int directoryIndex = m_model->index(directory);
    QVERIFY(fileIndex >= 0);
    QVERIFY(directoryIndex >= 0);

    std::unique_ptr<KFileItemModelRolesUpdater> updater;
    if (resolveWithUpdater) {
        updater = std::make_unique<KFileItemModelRolesUpdater>(m_model);
        updater->setRoles({"text", "extension", "type"});
        updater->setVisibleIndexRange(0, m_model->count());
        // "type" is only set once the updater has run.
        QTRY_VERIFY(m_model->data(fileIndex).contains("type"));
        QTRY_VERIFY(m_model->data(directoryIndex).contains("type"));
    }

    QCOMPARE(m_model->data(fileIndex).value("extension").toString(), QStringLiteral("pdf"));
    // Bug 464722: folders have no extension.
    QCOMPARE(m_model->data(directoryIndex).value("extension").toString(), QString());
}

void KFileItemModelTest::testExtensionAfterRename_data()
{
    QTest::addColumn<QString>("oldName");
    QTest::addColumn<QString>("oldDisplayName");
    QTest::addColumn<bool>("isDir");
    QTest::addColumn<QString>("newName");
    QTest::addColumn<QString>("oldExtension");
    QTest::addColumn<QString>("newExtension");

    QTest::newRow("change") << "a.txt" << QString() << false << "a.md" << "txt" << "md";
    QTest::newRow("remove") << "a.txt" << QString() << false << "a" << "txt" << "";
    QTest::newRow("keep") << "a.txt" << QString() << false << "b.txt" << "txt" << "txt";
    QTest::newRow("dotfile") << "a.txt" << QString() << false << ".txt" << "txt" << "";
    QTest::newRow("display-name") << "internal.bin" << "Report.pdf" << false << "Renamed.md" << "pdf" << "md";
    QTest::newRow("folder") << "folder" << QString() << true << "folder.ext" << "" << "";
}

void KFileItemModelTest::testExtensionAfterRename()
{
    QFETCH(QString, oldName);
    QFETCH(QString, oldDisplayName);
    QFETCH(bool, isDir);
    QFETCH(QString, newName);
    QFETCH(QString, oldExtension);
    QFETCH(QString, newExtension);

    const QUrl parentUrl(QStringLiteral("sftp://example.invalid/items/"));
    KIO::UDSEntry entry;
    entry.fastInsert(KIO::UDSEntry::UDS_NAME, oldName);
    entry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, isDir ? S_IFDIR : S_IFREG);
    if (!oldDisplayName.isEmpty()) {
        entry.fastInsert(KIO::UDSEntry::UDS_DISPLAY_NAME, oldDisplayName);
    }

    m_model->setRoles({"text", "extension"});
    m_model->slotItemsAdded(parentUrl, {KFileItem(entry, parentUrl, true, true)});
    m_model->slotCompleted();
    QCOMPARE(m_model->count(), 1);
    QCOMPARE(m_model->data(0).value("extension").toString(), oldExtension);

    SmallHash data;
    data.insert("text", newName);
    QSignalSpy itemsChangedSpy(m_model, &KFileItemModel::itemsChanged);
    QVERIFY(m_model->setData(0, data));

    QCOMPARE(m_model->data(0).value("extension").toString(), newExtension);
    QCOMPARE(itemsChangedSpy.count(), 1);
    QCOMPARE(itemsChangedSpy.first().at(1).value<QSet<QByteArray>>().contains("extension"), oldExtension != newExtension);
}

void KFileItemModelTest::testExtensionAfterFileBecomesFolder()
{
    const QUrl parentUrl(QStringLiteral("sftp://example.invalid/items/"));
    KIO::UDSEntry entry;
    entry.fastInsert(KIO::UDSEntry::UDS_NAME, QStringLiteral("item.ext"));
    entry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, S_IFREG);
    const KFileItem file(entry, parentUrl, true, true);
    entry.replace(KIO::UDSEntry::UDS_FILE_TYPE, S_IFDIR);
    const KFileItem folder(entry, parentUrl, true, true);

    m_model->setRoles({"text", "extension"});
    m_model->slotItemsAdded(parentUrl, {file});
    m_model->slotCompleted();
    QCOMPARE(m_model->data(0).value("extension").toString(), QStringLiteral("ext"));

    m_model->slotRefreshItems({std::make_pair(file, folder)});
    QCOMPARE(m_model->data(0).value("extension").toString(), QString());
}

void KFileItemModelTest::testNaturalSortingOfNamesWithDots_data()
{
    QTest::addColumn<bool>("asDirectories");
    QTest::newRow("directories") << true;
    QTest::newRow("extensionless-files") << false;
}

void KFileItemModelTest::testNaturalSortingOfNamesWithDots()
{
    QFETCH(bool, asDirectories);
    const QStringList names{"Ch. 9 - Nine", "Ch. 10 - Ten", "Ch. 11 - Mr. Eleven", "Ch. 12 - Twelve"};
    const QString notes = QStringLiteral("Ch. 11 - Notes.txt");
    const QString archive = QStringLiteral("Ch. 12 - Twelve.zip");
    m_testDir->createFiles({archive});
    if (asDirectories) {
        for (const auto &name : names) {
            m_testDir->createDir(name);
        }
        m_testDir->createFiles({notes});
    } else {
        m_testDir->createFiles(names);
    }

    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    QStringList expected = names;
    expected.append(archive);
    if (asDirectories) {
        QCOMPARE(itemsInModel(), (names + QStringList{notes, archive}));
        m_model->setSortDirectoriesFirst(false);
        expected.insert(3, notes);
    }

    QCOMPARE(itemsInModel(), expected);
}

void KFileItemModelTest::testStringCompare_data()
{
    QTest::addColumn<QString>("left");
    QTest::addColumn<QString>("right");
    QTest::addColumn<bool>("naturalSorting");
    QTest::addColumn<int>("expectedResult");

    QTest::newRow("decimal") << QStringLiteral("0.09") << QStringLiteral("0.1") << true << -1;
    QTest::newRow("version-patch") << QStringLiteral("v1.2.3") << QStringLiteral("v1.2.10") << true << -1;
    QTest::newRow("version-patch-reversed") << QStringLiteral("v1.2.10") << QStringLiteral("v1.2.3") << true << 1;
    QTest::newRow("version-minor") << QStringLiteral("v1.2.10") << QStringLiteral("v1.10.1") << true << -1;
    QTest::newRow("numeric-basename-before-extension") << QStringLiteral("1.09.txt") << QStringLiteral("1.1.txt") << true << -1;
    QTest::newRow("long-extension") << QStringLiteral("a.appimage") << QStringLiteral("a 1.txt") << true << -1;
    QTest::newRow("dot-followed-by-space") << QStringLiteral("Ch. 11 - Mr. Eleven") << QStringLiteral("Ch. 12 - Twelve") << true << -1;
    QTest::newRow("leading-dot-is-not-decimal") << QStringLiteral(".1") << QStringLiteral(".09") << true << -1;
    QTest::newRow("natural-sorting-disabled") << QStringLiteral("v1.2.10") << QStringLiteral("v1.2.3") << false << -1;
}

void KFileItemModelTest::testStringCompare()
{
    QFETCH(QString, left);
    QFETCH(QString, right);
    QFETCH(bool, naturalSorting);
    QFETCH(int, expectedResult);

    QCollator collator;
    collator.setNumericMode(true);

    m_model->m_naturalSorting = naturalSorting;

    const int result = m_model->stringCompare(left, right, collator);
    QCOMPARE(result < 0 ? -1 : result > 0 ? 1 : 0, expectedResult);

    const int reverseResult = m_model->stringCompare(right, left, collator);
    QCOMPARE(reverseResult < 0 ? -1 : reverseResult > 0 ? 1 : 0, -expectedResult);
}

void KFileItemModelTest::testIndexForKeyboardSearch()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    m_testDir->createFiles({"a", "aa", "Image.jpg", "Image.png", "Text", "Text1", "Text2", "Text11", "U", "Ü", "Üu", "Ž"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    // Search from index 0
    QCOMPARE(m_model->indexForKeyboardSearch("a", 0), 0);
    QCOMPARE(m_model->indexForKeyboardSearch("aa", 0), 1);
    QCOMPARE(m_model->indexForKeyboardSearch("i", 0), 2);
    QCOMPARE(m_model->indexForKeyboardSearch("image", 0), 2);
    QCOMPARE(m_model->indexForKeyboardSearch("image.jpg", 0), 2);
    QCOMPARE(m_model->indexForKeyboardSearch("image.png", 0), 3);
    QCOMPARE(m_model->indexForKeyboardSearch("t", 0), 4);
    QCOMPARE(m_model->indexForKeyboardSearch("text", 0), 4);
    QCOMPARE(m_model->indexForKeyboardSearch("text1", 0), 5);
    QCOMPARE(m_model->indexForKeyboardSearch("text2", 0), 6);
    QCOMPARE(m_model->indexForKeyboardSearch("text11", 0), 7);
    QCOMPARE(m_model->indexForKeyboardSearch("u", 0), 8);
    QCOMPARE(m_model->indexForKeyboardSearch("üu", 0), 10);
    QCOMPARE(m_model->indexForKeyboardSearch("ž", 0), 11);

    // Start a search somewhere in the middle
    QCOMPARE(m_model->indexForKeyboardSearch("a", 1), 1);
    QCOMPARE(m_model->indexForKeyboardSearch("i", 3), 3);
    QCOMPARE(m_model->indexForKeyboardSearch("t", 5), 5);
    QCOMPARE(m_model->indexForKeyboardSearch("text1", 6), 7);

    // Test searches that go past the last item back to index 0
    QCOMPARE(m_model->indexForKeyboardSearch("a", 2), 0);
    QCOMPARE(m_model->indexForKeyboardSearch("i", 7), 2);
    QCOMPARE(m_model->indexForKeyboardSearch("image.jpg", 3), 2);
    QCOMPARE(m_model->indexForKeyboardSearch("text2", 7), 6);

    // Test searches that yield no result
    QCOMPARE(m_model->indexForKeyboardSearch("aaa", 0), -1);
    QCOMPARE(m_model->indexForKeyboardSearch("b", 0), -1);
    QCOMPARE(m_model->indexForKeyboardSearch("image.svg", 0), -1);
    QCOMPARE(m_model->indexForKeyboardSearch("text3", 0), -1);
    QCOMPARE(m_model->indexForKeyboardSearch("text3", 5), -1);

    // Test upper case searches (note that search is case insensitive)
    QCOMPARE(m_model->indexForKeyboardSearch("A", 0), 0);
    QCOMPARE(m_model->indexForKeyboardSearch("aA", 0), 1);
    QCOMPARE(m_model->indexForKeyboardSearch("TexT", 5), 5);
    QCOMPARE(m_model->indexForKeyboardSearch("IMAGE", 4), 2);

    // Test searches that match items with marks
    QCOMPARE(m_model->indexForKeyboardSearch("u", 9), 9);
    QCOMPARE(m_model->indexForKeyboardSearch("u", 10), 10);
    QCOMPARE(m_model->indexForKeyboardSearch("uu", 0), 10);
    QCOMPARE(m_model->indexForKeyboardSearch("z", 0), 11);

    // Backwards searches (towards the beginning of the list, wrapping around)
    QCOMPARE(m_model->indexForKeyboardSearch("t", 5, true), 5); // The start index itself matches (Text1)
    QCOMPARE(m_model->indexForKeyboardSearch("t", 4, true), 4); // Text
    QCOMPARE(m_model->indexForKeyboardSearch("text1", 6, true), 5); // Skips Text2, finds Text1
    QCOMPARE(m_model->indexForKeyboardSearch("a", 11, true), 1); // Nearest "a" at or before 11 is aa
    QCOMPARE(m_model->indexForKeyboardSearch("a", 0, true), 0); // a
    QCOMPARE(m_model->indexForKeyboardSearch("ž", 0, true), 11); // Wraps past the beginning to Ž
    QCOMPARE(m_model->indexForKeyboardSearch("a", -1, true), 1); // A negative start wraps to the end
    QCOMPARE(m_model->indexForKeyboardSearch("b", 5, true), -1); // No match
}

void KFileItemModelTest::testIndexForKeyboardSearchWithNonNameSort()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    m_testDir->createFile("a-last.txt", QByteArray(1, 'x'));
    m_testDir->createFile("b.txt", QByteArray(2, 'x'));
    m_testDir->createFile("a-first.txt", QByteArray(3, 'x'));

    m_model->setSortRole("size");
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(), QStringList({"a-last.txt", "b.txt", "a-first.txt"}));

    // Matches are found in the order of the model, not in the order of their names.
    QCOMPARE(m_model->indexForKeyboardSearch("a", 0), 0);
    QCOMPARE(m_model->indexForKeyboardSearch("a", 1), 2);
    QCOMPARE(m_model->indexForKeyboardSearch("b", 2), 1); // Wraps past the end
    QCOMPARE(m_model->indexForKeyboardSearch("a", 2, true), 2);
    QCOMPARE(m_model->indexForKeyboardSearch("a", 1, true), 0);
    QCOMPARE(m_model->indexForKeyboardSearch("b", 0, true), 1); // Wraps past the beginning
}

void KFileItemModelTest::testNameFilter()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    m_testDir->createFiles({"A1", "A2", "Abc", "Bcd", "Cde"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    m_model->setNameFilter("A"); // Shows A1, A2 and Abc
    QCOMPARE(m_model->count(), 3);

    m_model->setNameFilter("A2"); // Shows only A2
    QCOMPARE(m_model->count(), 1);

    m_model->setNameFilter("A2"); // Shows only A1
    QCOMPARE(m_model->count(), 1);

    m_model->setNameFilter("Bc"); // Shows "Abc" and "Bcd"
    QCOMPARE(m_model->count(), 2);

    m_model->setNameFilter("bC"); // Shows "Abc" and "Bcd"
    QCOMPARE(m_model->count(), 2);

    m_model->setNameFilter(QString()); // Shows again all items
    QCOMPARE(m_model->count(), 5);
}

/**
 * Verifies that we do not crash when adding a KFileItem with an empty path.
 * Before this issue was fixed, KFileItemModel::expandedParentsCountCompare()
 * tried to always read the first character of the path, even if the path is empty.
 */
void KFileItemModelTest::testEmptyPath()
{
    QSet<QByteArray> roles;
    roles.insert("text");
    roles.insert("isExpanded");
    roles.insert("isExpandable");
    roles.insert("expandedParentsCount");
    m_model->setRoles(roles);

    const QUrl emptyUrl;
    QVERIFY(emptyUrl.path().isEmpty());

    const QUrl url("file:///test/");

    KFileItemList items;
    items << KFileItem(emptyUrl, QString(), KFileItem::Unknown) << KFileItem(url, QString(), KFileItem::Unknown);
    m_model->slotItemsAdded(emptyUrl, items);
    m_model->slotCompleted();
}

void KFileItemModelTest::testPathOfANameWithASlash()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    m_model->setRoles({"text", "path"});
    // A slash typed in a name is stored as a fraction slash.
    m_testDir->createFile(QStringLiteral("a") + QChar(0x2044) + QStringLiteral("b"));
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 1);

    QString expectedPath = m_testDir->url().toLocalFile();
    if (expectedPath.startsWith(QDir::homePath())) {
        expectedPath.replace(0, QDir::homePath().length(), QLatin1Char('~'));
    }
    QCOMPARE(m_model->data(0).value("path").toString(), expectedPath);
}

/**
 * Verifies that the 'isExpanded' state of folders does not change when the
 * 'refreshItems' signal is received, see https://bugs.kde.org/show_bug.cgi?id=299675.
 */
void KFileItemModelTest::testRefreshExpandedItem()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsChangedSpy(m_model, &KFileItemModel::itemsChanged);
    QVERIFY(itemsChangedSpy.isValid());

    QSet<QByteArray> modelRoles = m_model->roles();
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFiles({"a/1", "a/2", "3", "4"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 3); // "a/", "3", "4"

    m_model->setExpanded(0, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 5); // "a/", "a/1", "a/2", "3", "4"
    QVERIFY(m_model->isExpanded(0));

    const KFileItem item = m_model->fileItem(0);
    m_model->slotRefreshItems({std::make_pair(item, item)});
    QVERIFY(!itemsChangedSpy.isEmpty());

    QCOMPARE(m_model->count(), 5); // "a/", "a/1", "a/2", "3", "4"
    QVERIFY(m_model->isExpanded(0));
}

/**
 * Verifies that adding an item to an expanded folder that's filtered makes the parental chain visible.
 */
void KFileItemModelTest::testAddItemToFilteredExpandedFolder()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy fileItemsChangedSpy(m_model, &KFileItemModel::fileItemsChanged);

    QSet<QByteArray> modelRoles = m_model->roles();
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFile("a/b/file");

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 1); // "a

    // Expand "a/".
    m_model->setExpanded(0, true);
    QVERIFY(itemsInsertedSpy.wait());

    // Expand "a/b/".
    m_model->setExpanded(1, true);
    QVERIFY(itemsInsertedSpy.wait());

    QCOMPARE(m_model->count(), 3); // 3 items: "a/", "a/b/", "a/b/file"

    const QUrl urlB = m_model->fileItem(1).url();

    // Set a filter that matches ".txt" extension
    m_model->setNameFilter("*.txt");
    QCOMPARE(m_model->count(), 0); // Everything got hidden since we don't have a .txt file yet

    m_model->slotItemsAdded(urlB, KFileItemList() << KFileItem(subDir(m_testDir->url(), "a/b/newItem.txt")));
    m_model->slotCompleted();

    // Entire parental chain should now be shown
    QCOMPARE(m_model->count(), 3); // 3 items: "a/", "a/b/", "a/b/newItem.txt"
    QCOMPARE(itemsInModel(),
             QStringList() << "a"
                           << "b"
                           << "newItem.txt");

    // Items should be indented in hierarchy
    QCOMPARE(m_model->expandedParentsCount(0), 0);
    QCOMPARE(m_model->expandedParentsCount(1), 1);
    QCOMPARE(m_model->expandedParentsCount(2), 2);
}

/**
 * Verifies that deleting the last filter-passing child from expanded folders
 * makes the parental chain hidden.
 */
void KFileItemModelTest::testDeleteItemsWithExpandedFolderWithFilter()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsRemovedSpy(m_model, &KFileItemModel::itemsRemoved);

    QSet<QByteArray> modelRoles = m_model->roles();
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFile("a/b/file");

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 1); // "a

    // Expand "a/".
    m_model->setExpanded(0, true);
    QVERIFY(itemsInsertedSpy.wait());

    // Expand "a/b/".
    m_model->setExpanded(1, true);
    QVERIFY(itemsInsertedSpy.wait());

    QCOMPARE(m_model->count(), 3); // 3 items: "a/", "a/b/", "a/b/file"

    // Set a filter that matches "file" extension
    m_model->setNameFilter("file");
    QCOMPARE(m_model->count(), 3); // Everything is still shown

    // Delete "file"
    QCOMPARE(itemsRemovedSpy.count(), 0);
    m_model->slotItemsDeleted(KFileItemList() << m_model->fileItem(2));
    QCOMPARE(itemsRemovedSpy.count(), 1);

    // Entire parental chain should now be filtered
    QCOMPARE(m_model->count(), 0);
    QCOMPARE(m_model->m_filteredItems.size(), 2);
}

/**
 * Verifies that the fileItemsChanged signal is raised with the correct index after renaming files with filter set.
 * The rename operation will cause one item to be filtered out and another item to be reordered.
 */
void KFileItemModelTest::testRefreshItemsWithFilter()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsRemovedSpy(m_model, &KFileItemModel::itemsRemoved);
    QSignalSpy itemsChangedSpy(m_model, &KFileItemModel::itemsChanged);
    QSignalSpy itemsMovedSpy(m_model, &KFileItemModel::itemsMoved);

    // Creates three .txt files
    m_testDir->createFiles({"b.txt", "c.txt", "d.txt"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    QCOMPARE(m_model->count(), 3); // "b.txt", "c.txt", "d.txt"

    // Set a filter that matches ".txt" extension
    m_model->setNameFilter("*.txt");
    QCOMPARE(m_model->count(), 3); // Still all items are shown
    QCOMPARE(itemsInModel(),
             QStringList() << "b.txt"
                           << "c.txt"
                           << "d.txt");

    // Objects used to rename
    const KFileItem fileItemC_txt = m_model->fileItem(1);
    KFileItem fileItemC_cfg = fileItemC_txt;
    fileItemC_cfg.setUrl(QUrl("c.cfg"));

    const KFileItem fileItemD_txt = m_model->fileItem(2);
    KFileItem fileItemA_txt = fileItemD_txt;
    fileItemA_txt.setUrl(QUrl("a.txt"));

    // Rename "c.txt" to "c.cfg"; and rename "d.txt" to "a.txt"
    QCOMPARE(itemsRemovedSpy.count(), 0);
    QCOMPARE(itemsChangedSpy.count(), 0);
    m_model->slotRefreshItems({std::make_pair(fileItemC_txt, fileItemC_cfg), std::make_pair(fileItemD_txt, fileItemA_txt)});
    QCOMPARE(itemsRemovedSpy.count(), 1);
    QCOMPARE(itemsChangedSpy.count(), 1);
    QCOMPARE(m_model->count(), 2); // Only "a.txt" and "b.txt". "c.cfg" got filtered out

    QList<QVariant> arguments = itemsChangedSpy.takeLast();
    KItemRangeList itemRangeList = arguments.at(0).value<KItemRangeList>();

    // We started with the order "b.txt", "c.txt", "d.txt"
    // "d.txt" started with index "2"
    // "c.txt" got renamed and got filtered out
    // "d.txt" index shifted from index "2" to "1"
    // So we expect index "1" in this argument, meaning "d.txt" was renamed
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(1, 1));

    // Re-sorting is done asynchronously:
    QCOMPARE(itemsInModel(),
             QStringList() << "b.txt"
                           << "a.txt"); // Files should still be in the incorrect order
    QVERIFY(itemsMovedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a.txt"
                           << "b.txt"); // Files were re-sorted and should now be in the correct order
}

/**
 * Verifies that parental chains are hidden and shown as needed while their children get filtered/unfiltered due to renaming.
 * Also verifies that the "isExpanded" and "expandedParentsCount" values are kept for expanded folders that get refreshed.
 */
void KFileItemModelTest::testRefreshExpandedFolderWithFilter()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsRemovedSpy(m_model, &KFileItemModel::itemsRemoved);

    QSet<QByteArray> modelRoles = m_model->roles();
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFile("a/b/someFolder/someFile");

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    QCOMPARE(m_model->count(), 1); // Only "a/"

    // Expand "a/".
    m_model->setExpanded(0, true);
    QVERIFY(itemsInsertedSpy.wait());

    // Expand "a/b/".
    m_model->setExpanded(1, true);
    QVERIFY(itemsInsertedSpy.wait());

    // Expand "a/b/someFolder/".
    m_model->setExpanded(2, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 4); // 4 items: "a/", "a/b/", "a/b/someFolder", "a/b/someFolder/someFile"

    // Set a filter that matches the expanded folder "someFolder"
    m_model->setNameFilter("someFolder");
    QCOMPARE(m_model->count(), 3); // 3 items: "a/", "a/b/", "a/b/someFolder"

    // Objects used to rename
    const KFileItem fileItemA = m_model->fileItem(0);
    KFileItem fileItemARenamed = fileItemA;
    fileItemARenamed.setUrl(QUrl("a_renamed"));

    const KFileItem fileItemSomeFolder = m_model->fileItem(2);
    KFileItem fileItemRenamedFolder = fileItemSomeFolder;
    fileItemRenamedFolder.setUrl(QUrl("/a_renamed/b/renamedFolder"));

    // Rename "a" to "a_renamed"
    // This way we test if the algorithm is sane as to NOT hide "a_renamed" since it will have visible children
    m_model->slotRefreshItems({std::make_pair(fileItemA, fileItemARenamed)});
    QCOMPARE(m_model->count(), 3); // Entire parental chain must still be shown
    QCOMPARE(itemsInModel(),
             QStringList() << "a_renamed"
                           << "b"
                           << "someFolder");

    // Rename "a_renamed" back to "a"; and "someFolder" to "renamedFolder"
    m_model->slotRefreshItems({std::make_pair(fileItemARenamed, fileItemA), std::make_pair(fileItemSomeFolder, fileItemRenamedFolder)});
    QCOMPARE(m_model->count(), 0); // Entire parental chain became hidden

    // Rename "renamedFolder" back to "someFolder". Filter is passing again
    m_model->slotRefreshItems({std::make_pair(fileItemRenamedFolder, fileItemSomeFolder)});
    QCOMPARE(m_model->count(), 3); // Entire parental chain is shown again
    QCOMPARE(itemsInModel(),
             QStringList() << "a"
                           << "b"
                           << "someFolder");

    // slotRefreshItems() should preserve "isExpanded" and "expandedParentsCount" values explicitly in this case
    QCOMPARE(m_model->m_itemData.at(2)->values.value("isExpanded").toBool(), true);
    QCOMPARE(m_model->m_itemData.at(2)->values.value("expandedParentsCount"), 2);
}

/**
 * Verify that removing hidden files and folders from the model does not
 * result in a crash, see https://bugs.kde.org/show_bug.cgi?id=314046
 */
void KFileItemModelTest::testRemoveHiddenItems()
{
    m_testDir->createDir(".a");
    m_testDir->createDir(".b");
    m_testDir->createDir("c");
    m_testDir->createDir("d");
    m_testDir->createFiles({".f", ".g", "h", "i"});

    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsRemovedSpy(m_model, &KFileItemModel::itemsRemoved);

    m_model->setShowHiddenFiles(true);
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << ".a"
                           << ".b"
                           << "c"
                           << "d"
                           << ".f"
                           << ".g"
                           << "h"
                           << "i");
    QCOMPARE(itemsInsertedSpy.count(), 1);
    QCOMPARE(itemsRemovedSpy.count(), 0);
    KItemRangeList itemRangeList = itemsInsertedSpy.takeFirst().at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(0, 8));

    m_model->setShowHiddenFiles(false);
    QCOMPARE(itemsInModel(),
             QStringList() << "c"
                           << "d"
                           << "h"
                           << "i");
    QCOMPARE(itemsInsertedSpy.count(), 0);
    QCOMPARE(itemsRemovedSpy.count(), 1);
    itemRangeList = itemsRemovedSpy.takeFirst().at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(0, 2) << KItemRange(4, 2));

    m_model->setShowHiddenFiles(true);
    QCOMPARE(itemsInModel(),
             QStringList() << ".a"
                           << ".b"
                           << "c"
                           << "d"
                           << ".f"
                           << ".g"
                           << "h"
                           << "i");
    QCOMPARE(itemsInsertedSpy.count(), 1);
    QCOMPARE(itemsRemovedSpy.count(), 0);
    itemRangeList = itemsInsertedSpy.takeFirst().at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(0, 2) << KItemRange(2, 2));

    m_model->clear();
    QCOMPARE(itemsInModel(), QStringList());
    QCOMPARE(itemsInsertedSpy.count(), 0);
    QCOMPARE(itemsRemovedSpy.count(), 1);
    itemRangeList = itemsRemovedSpy.takeFirst().at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(0, 8));

    // Hiding hidden files makes the dir lister emit its itemsDeleted signal.
    // Verify that this does not make the model crash.
    m_model->setShowHiddenFiles(false);
}

/**
 * Verify that filtered items are removed when their parent is collapsed.
 */
void KFileItemModelTest::collapseParentOfHiddenItems()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsRemovedSpy(m_model, &KFileItemModel::itemsRemoved);

    QSet<QByteArray> modelRoles = m_model->roles();
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFiles({"a/1", "a/b/1", "a/b/c/1", "a/b/c/d/1"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 1); // Only "a/"

    // Expand "a/".
    m_model->setExpanded(0, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 3); // 3 items: "a/", "a/b/", "a/1"

    // Expand "a/b/".
    m_model->setExpanded(1, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 5); // 5 items: "a/", "a/b/", "a/b/c", "a/b/1", "a/1"

    // Expand "a/b/c/".
    m_model->setExpanded(2, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 7); // 7 items: "a/", "a/b/", "a/b/c", "a/b/c/d/", "a/b/c/1", "a/b/1", "a/1"

    // Set a name filter that matches nothing -> nothing should remain.
    m_model->setNameFilter("xyz");
    QCOMPARE(itemsRemovedSpy.count(), 1);
    QCOMPARE(m_model->count(), 0); // Everything is hidden
    QCOMPARE(itemsInModel(), QStringList());

    // Filter by the file names. Folder "d" will be hidden since it was collapsed
    m_model->setNameFilter("1");
    QCOMPARE(itemsRemovedSpy.count(), 1); // nothing was removed, itemsRemovedSpy count will remain the same:
    QCOMPARE(m_model->count(), 6); // 6 items: "a/", "a/b/", "a/b/c", "a/b/c/1", "a/b/1", "a/1"

    // Collapse the folder "a/".
    m_model->setExpanded(0, false);
    QCOMPARE(itemsRemovedSpy.count(), 2);
    QCOMPARE(m_model->count(), 1);
    QCOMPARE(itemsInModel(), QStringList() << "a");

    // Remove the filter -> "a" should still appear (and we should not get a crash).
    m_model->setNameFilter(QString());
    QCOMPARE(itemsRemovedSpy.count(), 2); // nothing was removed, itemsRemovedSpy count will remain the same:
    QCOMPARE(m_model->count(), 1);
    QCOMPARE(itemsInModel(), QStringList() << "a");
}

/**
 * Verify that filtered items are removed when their parent is deleted.
 */
void KFileItemModelTest::removeParentOfHiddenItems()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsRemovedSpy(m_model, &KFileItemModel::itemsRemoved);

    QSet<QByteArray> modelRoles = m_model->roles();
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFiles({"a/1", "a/b/1", "a/b/c/1", "a/b/c/d/1"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 1); // Only "a/"

    // Expand "a/".
    m_model->setExpanded(0, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 3); // 3 items: "a/", "a/b/", "a/1"

    // Expand "a/b/".
    m_model->setExpanded(1, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 5); // 5 items: "a/", "a/b/", "a/b/c", "a/b/1", "a/1"

    // Expand "a/b/c/".
    m_model->setExpanded(2, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 7); // 7 items: "a/", "a/b/", "a/b/c", "a/b/c/d/", "a/b/c/1", "a/b/1", "a/1"

    // Set a name filter that matches nothing -> nothing should remain.
    m_model->setNameFilter("xyz");
    QCOMPARE(itemsRemovedSpy.count(), 1);
    QCOMPARE(m_model->count(), 0);
    QCOMPARE(itemsInModel(), QStringList());

    // Filter by "c". Folder "b" will also be shown because it is its parent.
    m_model->setNameFilter("c");
    QCOMPARE(itemsRemovedSpy.count(), 1); // nothing was removed, itemsRemovedSpy count will remain the same:
    QCOMPARE(m_model->count(), 3);
    QCOMPARE(itemsInModel(),
             QStringList() << "a"
                           << "b"
                           << "c");

    // Simulate the deletion of the directory "a/b/".
    m_model->slotItemsDeleted(KFileItemList() << m_model->fileItem(1));
    QCOMPARE(itemsRemovedSpy.count(), 2);
    QCOMPARE(m_model->count(), 0); // "a" will be filtered out since it doesn't pass the filter and doesn't have visible children

    // Remove the filter -> only the file "a/1" should appear.
    m_model->setNameFilter(QString());
    QCOMPARE(m_model->count(), 2);
    QCOMPARE(itemsInModel(),
             QStringList() << "a"
                           << "1");
}

/**
 * Create a tree structure where parent-child relationships can not be
 * determined by parsing the URLs, and verify that KFileItemModel
 * handles them correctly.
 */
void KFileItemModelTest::testGeneralParentChildRelationships()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsRemovedSpy(m_model, &KFileItemModel::itemsRemoved);

    QSet<QByteArray> modelRoles = m_model->roles();
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFiles({"parent1/realChild1/realGrandChild1", "parent2/realChild2/realGrandChild2"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "parent1"
                           << "parent2");

    // Expand all folders.
    m_model->setExpanded(0, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "parent1"
                           << "realChild1"
                           << "parent2");

    m_model->setExpanded(1, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "parent1"
                           << "realChild1"
                           << "realGrandChild1"
                           << "parent2");

    m_model->setExpanded(3, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "parent1"
                           << "realChild1"
                           << "realGrandChild1"
                           << "parent2"
                           << "realChild2");

    m_model->setExpanded(4, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "parent1"
                           << "realChild1"
                           << "realGrandChild1"
                           << "parent2"
                           << "realChild2"
                           << "realGrandChild2");

    // Add some more children and grand-children.
    const QUrl parent1 = m_model->fileItem(0).url();
    const QUrl parent2 = m_model->fileItem(3).url();
    const QUrl realChild1 = m_model->fileItem(1).url();
    const QUrl realChild2 = m_model->fileItem(4).url();

    m_model->slotItemsAdded(parent1, KFileItemList() << KFileItem(subDir(parent1, "child1"), QString(), KFileItem::Unknown));
    m_model->slotCompleted();
    QCOMPARE(itemsInModel(),
             QStringList() << "parent1"
                           << "realChild1"
                           << "realGrandChild1"
                           << "child1"
                           << "parent2"
                           << "realChild2"
                           << "realGrandChild2");

    m_model->slotItemsAdded(parent2, KFileItemList() << KFileItem(subDir(parent2, "child2"), QString(), KFileItem::Unknown));
    m_model->slotCompleted();
    QCOMPARE(itemsInModel(),
             QStringList() << "parent1"
                           << "realChild1"
                           << "realGrandChild1"
                           << "child1"
                           << "parent2"
                           << "realChild2"
                           << "realGrandChild2"
                           << "child2");

    m_model->slotItemsAdded(realChild1, KFileItemList() << KFileItem(subDir(realChild1, "grandChild1"), QString(), KFileItem::Unknown));
    m_model->slotCompleted();
    QCOMPARE(itemsInModel(),
             QStringList() << "parent1"
                           << "realChild1"
                           << "grandChild1"
                           << "realGrandChild1"
                           << "child1"
                           << "parent2"
                           << "realChild2"
                           << "realGrandChild2"
                           << "child2");

    m_model->slotItemsAdded(realChild2, KFileItemList() << KFileItem(subDir(realChild2, "grandChild2"), QString(), KFileItem::Unknown));
    m_model->slotCompleted();
    QCOMPARE(itemsInModel(),
             QStringList() << "parent1"
                           << "realChild1"
                           << "grandChild1"
                           << "realGrandChild1"
                           << "child1"
                           << "parent2"
                           << "realChild2"
                           << "grandChild2"
                           << "realGrandChild2"
                           << "child2");

    // Set a name filter that matches nothing -> nothing will remain.
    m_model->setNameFilter("xyz");
    QCOMPARE(itemsInModel(), QStringList());
    QCOMPARE(itemsRemovedSpy.count(), 1);
    QList<QVariant> arguments = itemsRemovedSpy.takeFirst();
    KItemRangeList itemRangeList = arguments.at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(0, 10));

    // Set a name filter that matches only "realChild". Their prarents should still show.
    m_model->setNameFilter("realChild");
    QCOMPARE(itemsInModel(),
             QStringList() << "parent1"
                           << "realChild1"
                           << "parent2"
                           << "realChild2");
    QCOMPARE(itemsRemovedSpy.count(), 0); // nothing was removed, itemsRemovedSpy will not be called this time

    // Collapse "parent1".
    m_model->setExpanded(0, false);
    QCOMPARE(itemsInModel(),
             QStringList() << "parent1"
                           << "parent2"
                           << "realChild2");
    QCOMPARE(itemsRemovedSpy.count(), 1);
    arguments = itemsRemovedSpy.takeFirst();
    itemRangeList = arguments.at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(1, 1));

    // Remove "parent2".
    m_model->slotItemsDeleted(KFileItemList() << m_model->fileItem(1));
    QCOMPARE(itemsInModel(), QStringList() << "parent1");
    QCOMPARE(itemsRemovedSpy.count(), 1);
    arguments = itemsRemovedSpy.takeFirst();
    itemRangeList = arguments.at(0).value<KItemRangeList>();
    QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(1, 2));

    // Clear filter, verify that no items reappear.
    m_model->setNameFilter(QString());
    QCOMPARE(itemsInModel(), QStringList() << "parent1");
}

void KFileItemModelTest::testNameRoleGroups()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsMovedSpy(m_model, &KFileItemModel::itemsMoved);
    QVERIFY(itemsMovedSpy.isValid());
    QSignalSpy groupsChangedSpy(m_model, &KFileItemModel::groupsChanged);
    QVERIFY(groupsChangedSpy.isValid());

    m_testDir->createFiles({"b.txt", "c.txt", "d.txt", "e.txt"});

    m_model->setGroupedSorting(true);
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "b.txt"
                           << "c.txt"
                           << "d.txt"
                           << "e.txt");

    QList<std::pair<int, QVariant>> expectedGroups;
    expectedGroups << std::pair<int, QVariant>(0, QLatin1String("B"));
    expectedGroups << std::pair<int, QVariant>(1, QLatin1String("C"));
    expectedGroups << std::pair<int, QVariant>(2, QLatin1String("D"));
    expectedGroups << std::pair<int, QVariant>(3, QLatin1String("E"));
    QCOMPARE(m_model->groups(), expectedGroups);

    // Rename d.txt to a.txt.
    SmallHash data;
    data.insert("text", "a.txt");
    m_model->setData(2, data);
    QVERIFY(itemsMovedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a.txt"
                           << "b.txt"
                           << "c.txt"
                           << "e.txt");

    expectedGroups.clear();
    expectedGroups << std::pair<int, QVariant>(0, QLatin1String("A"));
    expectedGroups << std::pair<int, QVariant>(1, QLatin1String("B"));
    expectedGroups << std::pair<int, QVariant>(2, QLatin1String("C"));
    expectedGroups << std::pair<int, QVariant>(3, QLatin1String("E"));
    QCOMPARE(m_model->groups(), expectedGroups);

    // Rename c.txt to d.txt.
    data.insert("text", "d.txt");
    m_model->setData(2, data);
    QVERIFY(groupsChangedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a.txt"
                           << "b.txt"
                           << "d.txt"
                           << "e.txt");

    expectedGroups.clear();
    expectedGroups << std::pair<int, QVariant>(0, QLatin1String("A"));
    expectedGroups << std::pair<int, QVariant>(1, QLatin1String("B"));
    expectedGroups << std::pair<int, QVariant>(2, QLatin1String("D"));
    expectedGroups << std::pair<int, QVariant>(3, QLatin1String("E"));
    QCOMPARE(m_model->groups(), expectedGroups);

    // Change d.txt back to c.txt, but this time using the dir lister's refreshItems() signal.
    const KFileItem fileItemD = m_model->fileItem(2);
    KFileItem fileItemC = fileItemD;
    QUrl urlC = fileItemC.url().adjusted(QUrl::RemoveFilename);
    urlC.setPath(urlC.path() + "c.txt");
    fileItemC.setUrl(urlC);

    m_model->slotRefreshItems({std::make_pair(fileItemD, fileItemC)});
    QVERIFY(groupsChangedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a.txt"
                           << "b.txt"
                           << "c.txt"
                           << "e.txt");

    expectedGroups.clear();
    expectedGroups << std::pair<int, QVariant>(0, QLatin1String("A"));
    expectedGroups << std::pair<int, QVariant>(1, QLatin1String("B"));
    expectedGroups << std::pair<int, QVariant>(2, QLatin1String("C"));
    expectedGroups << std::pair<int, QVariant>(3, QLatin1String("E"));
    QCOMPARE(m_model->groups(), expectedGroups);
}

void KFileItemModelTest::testNameRoleGroupsWithExpandedItems()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    QSet<QByteArray> modelRoles = m_model->roles();
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFiles({"a/b.txt", "a/c.txt", "d/e.txt", "d/f.txt"});

    m_model->setGroupedSorting(true);
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a"
                           << "d");

    QList<std::pair<int, QVariant>> expectedGroups;
    expectedGroups << std::pair<int, QVariant>(0, QLatin1String("A"));
    expectedGroups << std::pair<int, QVariant>(1, QLatin1String("D"));
    QCOMPARE(m_model->groups(), expectedGroups);

    // Verify that expanding "a" and "d" will not change the groups (except for the index of "D").
    expectedGroups.clear();
    expectedGroups << std::pair<int, QVariant>(0, QLatin1String("A"));
    expectedGroups << std::pair<int, QVariant>(3, QLatin1String("D"));

    m_model->setExpanded(0, true);
    QVERIFY(m_model->isExpanded(0));
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a"
                           << "b.txt"
                           << "c.txt"
                           << "d");
    QCOMPARE(m_model->groups(), expectedGroups);

    m_model->setExpanded(3, true);
    QVERIFY(m_model->isExpanded(3));
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a"
                           << "b.txt"
                           << "c.txt"
                           << "d"
                           << "e.txt"
                           << "f.txt");
    QCOMPARE(m_model->groups(), expectedGroups);
}

void KFileItemModelTest::testRatingRoleGroups()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsMovedSpy(m_model, &KFileItemModel::itemsMoved);
    QVERIFY(itemsMovedSpy.isValid());

    m_testDir->createFiles({"a.txt", "b.txt", "c.txt", "d.txt", "e.txt", "f.txt"});

    m_model->setGroupedSorting(true);
    m_model->setGroupRole("rating");
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    QList<std::pair<int, QVariant>> expectedGroups;
    expectedGroups << std::pair<int, QVariant>(0, 0);
    QCOMPARE(m_model->groups(), expectedGroups);

    // Assign ratings:
    // a.txt -> 2 (1 star)
    // b.txt -> 8 (4 stars)
    // c.txt -> 2 (1 star)
    // d.txt -> 0 (unrated)
    // e.txt -> 8 (4 stars)
    // f.txt -> 2 (1 star)
    SmallHash r2;
    r2.insert("rating", 2);
    SmallHash r8;
    r8.insert("rating", 8);
    SmallHash r0;
    r0.insert("rating", 0);

    m_model->setData(m_model->index(QUrl::fromLocalFile(m_testDir->url().path() + "/a.txt")), r2);
    m_model->setData(m_model->index(QUrl::fromLocalFile(m_testDir->url().path() + "/b.txt")), r8);
    m_model->setData(m_model->index(QUrl::fromLocalFile(m_testDir->url().path() + "/c.txt")), r2);
    m_model->setData(m_model->index(QUrl::fromLocalFile(m_testDir->url().path() + "/d.txt")), r0);
    m_model->setData(m_model->index(QUrl::fromLocalFile(m_testDir->url().path() + "/e.txt")), r8);
    m_model->setData(m_model->index(QUrl::fromLocalFile(m_testDir->url().path() + "/f.txt")), r2);

    auto getGroupRatings = [this]() {
        QList<int> ratings;
        const auto groups = m_model->groups();
        for (const auto &group : groups) {
            ratings.append(group.second.toInt());
        }
        return ratings;
    };

    QTRY_COMPARE(getGroupRatings(), (QList<int>() << 0 << 2 << 8));

    // Test Case 2: Sort by Rating (sortRole == "rating", rawGroupRole == "")
    m_model->setGroupRole(QByteArray());
    m_model->setSortRole("rating");
    QCOMPARE(m_model->groupRole(), QByteArray("rating"));
    QCOMPARE(m_model->rawGroupRole(), QByteArray());
    QTRY_COMPARE(getGroupRatings(), (QList<int>() << 0 << 2 << 8));

    // Test Case 3: Descending sort order
    m_model->setSortOrder(Qt::DescendingOrder);
    QTRY_COMPARE(getGroupRatings(), (QList<int>() << 8 << 2 << 0));

    // Test Case 4: Baloo data types (QString strings from KBalooRolesProvider)
    SmallHash balooR10;
    balooR10.insert("rating", QStringLiteral("10"));
    SmallHash balooR2;
    balooR2.insert("rating", QStringLiteral("2"));
    m_model->setData(m_model->index(QUrl::fromLocalFile(m_testDir->url().path() + "/a.txt")), balooR10);
    m_model->setData(m_model->index(QUrl::fromLocalFile(m_testDir->url().path() + "/b.txt")), balooR2);
    QTRY_COMPARE(getGroupRatings(), (QList<int>() << 10 << 8 << 2 << 0));

    // Test Case 5: sortRole == "text" (Name), groupRole == "rating"
    m_model->setSortRole("text");
    m_model->setGroupRole("rating");
    m_model->setSortOrder(Qt::AscendingOrder);
    QTRY_COMPARE(getGroupRatings(), (QList<int>() << 0 << 2 << 8 << 10));
}

void KFileItemModelTest::testLoadingDirectoryWithRatings()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QVERIFY(itemsInsertedSpy.isValid());

    m_testDir->createFiles({"a.txt", "b.txt", "c.txt", "d.txt", "e.txt", "f.txt"});

    // Set ratings via UserMetaData directly on files:
    KFileMetaData::UserMetaData(m_testDir->path() + "/a.txt").setRating(2);
    KFileMetaData::UserMetaData(m_testDir->path() + "/b.txt").setRating(8);
    KFileMetaData::UserMetaData(m_testDir->path() + "/c.txt").setRating(2);
    KFileMetaData::UserMetaData(m_testDir->path() + "/d.txt").setRating(0);
    KFileMetaData::UserMetaData(m_testDir->path() + "/e.txt").setRating(8);
    KFileMetaData::UserMetaData(m_testDir->path() + "/f.txt").setRating(2);

    m_model->setGroupedSorting(true);
    m_model->setSortRole("rating");
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    const auto groups = m_model->groups();
    QList<int> groupRatings;
    for (const auto &group : groups) {
        groupRatings.append(group.second.toInt());
    }
    QCOMPARE(groupRatings, (QList<int>() << 0 << 2 << 8));
    // Within each rating group, files should be sorted alphabetically:
    // rating 0: d.txt
    // rating 2: a.txt, c.txt, f.txt
    // rating 8: b.txt, e.txt
    QCOMPARE(itemsInModel(), (QStringList() << "d.txt" << "a.txt" << "c.txt" << "f.txt" << "b.txt" << "e.txt"));

    // Case 2: Sort by Name ("text"), group by Rating ("rating")
    m_model->clear();
    m_model->setSortRole("text");
    m_model->setGroupRole("rating");
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    const auto groupsNameSort = m_model->groups();
    QList<int> groupRatingsNameSort;
    for (const auto &group : groupsNameSort) {
        groupRatingsNameSort.append(group.second.toInt());
    }
    QCOMPARE(groupRatingsNameSort, (QList<int>() << 0 << 2 << 8));
    QCOMPARE(itemsInModel(), (QStringList() << "d.txt" << "a.txt" << "c.txt" << "f.txt" << "b.txt" << "e.txt"));

    // Case 3: Descending sort order by rating
    m_model->clear();
    m_model->setSortRole("rating");
    m_model->setGroupRole(QByteArray());
    m_model->setSortOrder(Qt::DescendingOrder);
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    const auto groupsDesc = m_model->groups();
    QList<int> groupRatingsDesc;
    for (const auto &group : groupsDesc) {
        groupRatingsDesc.append(group.second.toInt());
    }
    QCOMPARE(groupRatingsDesc, (QList<int>() << 8 << 2 << 0));
    // Within descending groups:
    // rating 8: b.txt, e.txt (or e.txt, b.txt depending on text sort)
    QCOMPARE(itemsInModel().mid(0, 2), (QStringList() << "e.txt" << "b.txt"));
}

void KFileItemModelTest::testGroupRoleChangeDuringItemsChanged_data()
{
    QTest::addColumn<QByteArray>("role");
    QTest::addColumn<bool>("previousIndependentGroup");
    QTest::addColumn<Qt::SortOrder>("order");
    for (const QByteArray &role : {QByteArray("rating"), QByteArray("deletiontime")}) {
        for (const bool independent : {false, true}) {
            for (const auto order : {Qt::AscendingOrder, Qt::DescendingOrder}) {
                const QString previous = independent ? QStringLiteral("/from-size/") : QStringLiteral("/from-same-as-sort/");
                const QString direction = order == Qt::AscendingOrder ? QStringLiteral("ascending") : QStringLiteral("descending");
                QTest::newRow(qPrintable(QString::fromLatin1(role) + previous + direction)) << role << independent << order;
            }
        }
    }
}

void KFileItemModelTest::testGroupRoleChangeDuringItemsChanged()
{
    QFETCH(QByteArray, role);
    QFETCH(bool, previousIndependentGroup);
    QFETCH(Qt::SortOrder, order);
    const bool rating = role == "rating";
    if (rating) {
        m_testDir->createFiles({"a.txt", "b.txt"});
        KFileMetaData::UserMetaData highRating(m_testDir->path() + "/a.txt");
        KFileMetaData::UserMetaData lowRating(m_testDir->path() + "/b.txt");
        if (!highRating.isSupported() || !lowRating.isSupported()) {
            QSKIP("The test filesystem does not support user metadata.");
        }
        if (highRating.setRating(8) != KFileMetaData::UserMetaData::NoError || lowRating.setRating(2) != KFileMetaData::UserMetaData::NoError) {
            QSKIP("Ratings cannot be stored on the test filesystem.");
        }
        if (highRating.rating() != 8 || lowRating.rating() != 2) {
            QSKIP("Stored ratings cannot be read back on the test filesystem.");
        }
    }

    m_model->setSortOrder(order);
    if (previousIndependentGroup) {
        m_model->setGroupRole("size");
    }
    m_model->setGroupedSorting(true);
    const QUrl parent = rating ? m_testDir->url() : QUrl(QStringLiteral("trash:/"));
    const QDate newerDate(2020, 3, 20);
    const QDate olderDate(2019, 1, 10);
    const KFileItemList items{groupingItem({QStringLiteral("a.txt"), 20, newerDate}, parent), groupingItem({QStringLiteral("b.txt"), 10, olderDate}, parent)};
    m_model->slotItemsAdded(m_model->directory(), items);
    m_model->slotCompleted();
    QVERIFY(!m_model->roles().contains(role));
    QCOMPARE(m_model->count(), 2);
    for (int i = 0; i < m_model->count(); ++i) {
        QVERIFY(!m_model->data(i).contains(role));
    }
    // Cache the old headers as well as the old role data before switching groups.
    QVERIFY(!m_model->groups().isEmpty());
    const QStringList previousItems = itemsInModel();
    const QVariant newerValue = rating ? QVariant(8) : QVariant(QDateTime(newerDate, QTime(12, 0)));
    const QVariant olderValue = rating ? QVariant(2) : QVariant(QDateTime(olderDate, QTime(12, 0)));
    const QVariant newerHeader = rating ? QVariant(8) : QVariant(monthGroupName(newerDate));
    const QVariant olderHeader = rating ? QVariant(2) : QVariant(monthGroupName(olderDate));
    const bool ascending = order == Qt::AscendingOrder;
    const QVariantList expectedValues = ascending ? QVariantList{newerValue, olderValue} : QVariantList{olderValue, newerValue};
    const ItemGroups expectedDuringChange = ascending ? ItemGroups{{0, newerHeader}, {1, olderHeader}} : ItemGroups{{0, olderHeader}, {1, newerHeader}};
    QList<ItemGroups> observedGroups;
    QList<QVariantList> observedValues;
    QList<QStringList> observedItems;
    const auto connection = connect(m_model, &KFileItemModel::itemsChanged, this, [&](const KItemRangeList &, const QSet<QByteArray> &roles) {
        if (roles.contains(role)) {
            observedValues.append({m_model->data(0).value(role), m_model->data(1).value(role)});
            observedGroups.append(m_model->groups());
            observedItems.append(itemsInModel());
        }
    });
    const auto disconnectObserver = qScopeGuard([connection]() {
        disconnect(connection);
    });
    m_model->setGroupRole(role);
    // Check the synchronous callback, not just the state after setGroupRole() returns.
    QCOMPARE(observedGroups.count(), 1);
    QCOMPARE(observedValues.first(), expectedValues);
    QCOMPARE(observedItems.first(), previousItems);
    QCOMPARE(observedGroups.first(), expectedDuringChange);
    QCOMPARE(itemsInModel(), (QStringList{"b.txt", "a.txt"}));
    QCOMPARE(m_model->groups(), (ItemGroups{{0, olderHeader}, {1, newerHeader}}));
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testInconsistentModel()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    QSet<QByteArray> modelRoles = m_model->roles();
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFiles({"a/b/c1.txt", "a/b/c2.txt"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(), QStringList() << "a");

    // Expand "a/" and "a/b/".
    m_model->setExpanded(0, true);
    QVERIFY(m_model->isExpanded(0));
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a"
                           << "b");

    m_model->setExpanded(1, true);
    QVERIFY(m_model->isExpanded(1));
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a"
                           << "b"
                           << "c1.txt"
                           << "c2.txt");

    // Add the files "c1.txt" and "c2.txt" to the model also as top-level items.
    // Such a thing can in principle happen when performing a search, and there
    // are files which
    // (a) match the search string, and
    // (b) are children of a folder that matches the search string and is expanded.
    //
    // Note that the first item in the list of added items must be new (i.e., not
    // in the model yet). Otherwise, KFileItemModel::slotItemsAdded() will see that
    // it receives items that are in the model already and ignore them.
    QUrl url(m_model->directory().url() + "/a2");
    KFileItem newItem(url);

    KFileItemList items;
    items << newItem << m_model->fileItem(2) << m_model->fileItem(3);
    m_model->slotItemsAdded(m_model->directory(), items);
    m_model->slotCompleted();
    QCOMPARE(itemsInModel(),
             QStringList() << "a"
                           << "b"
                           << "c1.txt"
                           << "c2.txt"
                           << "a2"
                           << "c1.txt"
                           << "c2.txt");

    m_model->setExpanded(0, false);

    // Test that the right items have been removed, see
    // https://bugs.kde.org/show_bug.cgi?id=324371
    QCOMPARE(itemsInModel(),
             QStringList() << "a"
                           << "a2"
                           << "c1.txt"
                           << "c2.txt");

    // Test that resorting does not cause a crash, see
    // https://bugs.kde.org/show_bug.cgi?id=325359
    // The crash is not 100% reproducible, but Valgrind will report an invalid memory access.
    m_model->resortAllItems();
}

void KFileItemModelTest::testChangeRolesForFilteredItems()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    QSet<QByteArray> modelRoles = m_model->roles();
    modelRoles << "owner";
    m_model->setRoles(modelRoles);

    m_testDir->createFiles({"a.txt", "aa.txt", "aaa.txt"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a.txt"
                           << "aa.txt"
                           << "aaa.txt");

    for (int index = 0; index < m_model->count(); ++index) {
        // All items should have the "text" and "owner" roles, but not "group".
        QVERIFY(m_model->data(index).contains("text"));
        QVERIFY(m_model->data(index).contains("owner"));
        QVERIFY(!m_model->data(index).contains("group"));
    }

    // Add a filter, such that only "aaa.txt" remains in the model.
    m_model->setNameFilter("aaa");
    QCOMPARE(itemsInModel(), QStringList() << "aaa.txt");

    // Add the "group" role.
    modelRoles << "group";
    m_model->setRoles(modelRoles);

    // Modify the filter, such that "aa.txt" reappears, and verify that all items have the expected roles.
    m_model->setNameFilter("aa");
    QCOMPARE(itemsInModel(),
             QStringList() << "aa.txt"
                           << "aaa.txt");

    for (int index = 0; index < m_model->count(); ++index) {
        // All items should have the "text", "owner", and "group" roles.
        QVERIFY(m_model->data(index).contains("text"));
        QVERIFY(m_model->data(index).contains("owner"));
        QVERIFY(m_model->data(index).contains("group"));
    }

    // Remove the "owner" role.
    modelRoles.remove("owner");
    m_model->setRoles(modelRoles);

    // Clear the filter, and verify that all items have the expected roles
    m_model->setNameFilter(QString());
    QCOMPARE(itemsInModel(),
             QStringList() << "a.txt"
                           << "aa.txt"
                           << "aaa.txt");

    for (int index = 0; index < m_model->count(); ++index) {
        // All items should have the "text" and "group" roles, but now "owner".
        QVERIFY(m_model->data(index).contains("text"));
        QVERIFY(!m_model->data(index).contains("owner"));
        QVERIFY(m_model->data(index).contains("group"));
    }
}

void KFileItemModelTest::testChangeSortRoleWhileFiltering()
{
    KFileItemList items;

    KIO::UDSEntry entry[3];

    entry[0].fastInsert(KIO::UDSEntry::UDS_NAME, "a.txt");
    entry[0].fastInsert(KIO::UDSEntry::UDS_USER, "user-b");

    entry[1].fastInsert(KIO::UDSEntry::UDS_NAME, "b.txt");
    entry[1].fastInsert(KIO::UDSEntry::UDS_USER, "user-c");

    entry[2].fastInsert(KIO::UDSEntry::UDS_NAME, "c.txt");
    entry[2].fastInsert(KIO::UDSEntry::UDS_USER, "user-a");

    for (int i = 0; i < 3; ++i) {
        entry[i].fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, 0100000); // S_IFREG might not be defined on non-Unix platforms.
        entry[i].fastInsert(KIO::UDSEntry::UDS_ACCESS, 07777);
        entry[i].fastInsert(KIO::UDSEntry::UDS_SIZE, 0);
        entry[i].fastInsert(KIO::UDSEntry::UDS_MODIFICATION_TIME, 0);
        entry[i].fastInsert(KIO::UDSEntry::UDS_GROUP, "group");
        entry[i].fastInsert(KIO::UDSEntry::UDS_ACCESS_TIME, 0);
        items.append(KFileItem(entry[i], m_testDir->url(), false, true));
    }

    m_model->slotItemsAdded(m_testDir->url(), items);
    m_model->slotCompleted();

    QCOMPARE(itemsInModel(),
             QStringList() << "a.txt"
                           << "b.txt"
                           << "c.txt");

    // Add a filter.
    m_model->setNameFilter("a");
    QCOMPARE(itemsInModel(), QStringList() << "a.txt");

    // Sort by "owner".
    m_model->setSortRole("owner");

    // Clear the filter, and verify that the items are sorted correctly.
    m_model->setNameFilter(QString());
    QCOMPARE(itemsInModel(),
             QStringList() << "c.txt"
                           << "a.txt"
                           << "b.txt");
}

void KFileItemModelTest::testRefreshFilteredItems()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    m_testDir->createFiles({"a.txt", "b.txt", "c.jpg", "d.jpg"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a.txt"
                           << "b.txt"
                           << "c.jpg"
                           << "d.jpg");

    const KFileItem fileItemC = m_model->fileItem(2);

    // Show only the .txt files.
    m_model->setNameFilter(".txt");
    QCOMPARE(itemsInModel(),
             QStringList() << "a.txt"
                           << "b.txt");

    // Rename one of the .jpg files.
    KFileItem fileItemE = fileItemC;
    QUrl urlE = fileItemE.url().adjusted(QUrl::RemoveFilename);
    urlE.setPath(urlE.path() + "/e.jpg");
    fileItemE.setUrl(urlE);

    m_model->slotRefreshItems({std::make_pair(fileItemC, fileItemE)});

    // Show all files again, and verify that the model has updated the file name.
    m_model->setNameFilter(QString());
    QCOMPARE(itemsInModel(),
             QStringList() << "a.txt"
                           << "b.txt"
                           << "d.jpg"
                           << "e.jpg");
}

void KFileItemModelTest::testCreateMimeData()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    QSet<QByteArray> modelRoles = m_model->roles();
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFile("a/1");

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(), QStringList() << "a");

    // Expand "a/".
    m_model->setExpanded(0, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a"
                           << "1");

    // Verify that creating the MIME data for a child of an expanded folder does
    // not cause a crash, see https://bugs.kde.org/show_bug.cgi?id=329119
    KItemSet selection;
    selection.insert(1);
    QMimeData *mimeData = m_model->createMimeData(selection);
    delete mimeData;
}

void KFileItemModelTest::testCollapseFolderWhileLoading()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    QSet<QByteArray> modelRoles = m_model->roles();
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFile("a2/b/c1.txt");

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(), QStringList() << "a2");

    // Expand "a2/".
    m_model->setExpanded(0, true);
    QVERIFY(m_model->isExpanded(0));
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a2"
                           << "b");

    // Expand "a2/b/".
    m_model->setExpanded(1, true);
    QVERIFY(m_model->isExpanded(1));
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a2"
                           << "b"
                           << "c1.txt");

    // Simulate that a new item "c2.txt" appears, but that the dir lister's completed()
    // signal is not emitted yet.
    const KFileItem fileItemC1 = m_model->fileItem(2);
    KFileItem fileItemC2 = fileItemC1;
    QUrl urlC2 = fileItemC2.url();
    urlC2 = urlC2.adjusted(QUrl::RemoveFilename);
    urlC2.setPath(urlC2.path() + "c2.txt");
    fileItemC2.setUrl(urlC2);

    const QUrl urlB = m_model->fileItem(1).url();
    m_model->slotItemsAdded(urlB, KFileItemList() << fileItemC2);
    QCOMPARE(itemsInModel(),
             QStringList() << "a2"
                           << "b"
                           << "c1.txt");

    // Collapse "a2/". This should also remove all its (indirect) children from
    // the model and from the model's m_pendingItemsToInsert member.
    m_model->setExpanded(0, false);
    QCOMPARE(itemsInModel(), QStringList() << "a2");

    // Simulate that the dir lister's completed() signal is emitted. If "c2.txt"
    // is still in m_pendingItemsToInsert, then we might get a crash, see
    // https://bugs.kde.org/show_bug.cgi?id=332102. Even if the crash is not
    // reproducible here, Valgrind will complain, and the item "c2.txt" will appear
    // without parent in the model.
    m_model->slotCompleted();
    QCOMPARE(itemsInModel(), QStringList() << "a2");

    // Expand "a2/" again.
    m_model->setExpanded(0, true);
    QVERIFY(m_model->isExpanded(0));
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a2"
                           << "b");

    // Now simulate that a new folder "a1/" is appears, but that the dir lister's
    // completed() signal is not emitted yet.
    const KFileItem fileItemA2 = m_model->fileItem(0);
    KFileItem fileItemA1 = fileItemA2;
    QUrl urlA1 = fileItemA1.url().adjusted(QUrl::RemoveFilename);
    urlA1.setPath(urlA1.path() + "a1");
    fileItemA1.setUrl(urlA1);

    m_model->slotItemsAdded(m_model->directory(), KFileItemList() << fileItemA1);
    QCOMPARE(itemsInModel(),
             QStringList() << "a2"
                           << "b");

    // Collapse "a2/". Note that this will cause "a1/" to be added to the model,
    // i.e., the index of "a2/" will change from 0 to 1. Check that this does not
    // confuse the code which collapses the folder.
    m_model->setExpanded(0, false);
    QCOMPARE(itemsInModel(),
             QStringList() << "a1"
                           << "a2");
    QVERIFY(!m_model->isExpanded(0));
    QVERIFY(!m_model->isExpanded(1));
}

void KFileItemModelTest::testDeleteFileMoreThanOnce()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    m_testDir->createFiles({"a.txt", "b.txt", "c.txt", "d.txt"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(itemsInModel(),
             QStringList() << "a.txt"
                           << "b.txt"
                           << "c.txt"
                           << "d.txt");

    const KFileItem fileItemB = m_model->fileItem(1);

    // Tell the model that a list of items has been deleted, where "b.txt" appears twice in the list.
    KFileItemList list;
    list << fileItemB << fileItemB;
    m_model->slotItemsDeleted(list);

    QVERIFY(m_model->isConsistent());
    QCOMPARE(itemsInModel(),
             QStringList() << "a.txt"
                           << "c.txt"
                           << "d.txt");
}

void KFileItemModelTest::testInsertAfterExpand()
{
    m_model->m_dirLister->setAutoUpdate(true);

    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QVERIFY(itemsInsertedSpy.isValid());
    QSignalSpy itemsRemovedSpy(m_model, &KFileItemModel::itemsRemoved);
    QVERIFY(itemsRemovedSpy.isValid());
    QSignalSpy loadingCompletedSpy(m_model, &KFileItemModel::directoryLoadingCompleted);
    QVERIFY(loadingCompletedSpy.isValid());

    // Test expanding subfolders in a folder with the items "a/", "a/a/"
    QSet<QByteArray> originalModelRoles = m_model->roles();
    QSet<QByteArray> modelRoles = originalModelRoles;
    modelRoles << "isExpanded"
               << "isExpandable"
               << "expandedParentsCount";
    m_model->setRoles(modelRoles);

    m_testDir->createFile("a/b/1");

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    // So far, the model contains only "a/"
    QCOMPARE(m_model->count(), 1);
    QVERIFY(m_model->isExpandable(0));
    QVERIFY(!m_model->isExpanded(0));
    QVERIFY(m_model->expandedDirectories().empty());

    QCOMPARE(itemsInsertedSpy.count(), 1);
    {
        KItemRangeList itemRangeList = itemsInsertedSpy.takeFirst().at(0).value<KItemRangeList>();
        QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(0, 1)); // 1 new item "a/" with index 0
        QCOMPARE(m_model->expandedParentsCount(0), 0);
    }
    itemsInsertedSpy.clear();

    // Expand the folder "a/" -> "a/b" become visible
    m_model->setExpanded(0, true);
    QVERIFY(m_model->isExpanded(0));
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 2); // 3 items: "a/", "a/a/"
    QCOMPARE(m_model->expandedDirectories(), QSet<QUrl>({QUrl::fromLocalFile(m_testDir->path() + "/a")}));

    QCOMPARE(itemsInsertedSpy.count(), 1);
    {
        KItemRangeList itemRangeList = itemsInsertedSpy.takeFirst().at(0).value<KItemRangeList>();
        QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(1, 1)); // 1 new item "a/b" with index 1
        QCOMPARE(m_model->expandedParentsCount(1), 1);
    }
    itemsInsertedSpy.clear();

    // Expand "a/b" -> "a/b/1" becomes visible
    m_model->setExpanded(1, true);
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->expandedDirectories(), QSet({QUrl::fromLocalFile(m_testDir->path() + "/a"), QUrl::fromLocalFile(m_testDir->path() + "/a/b")}));

    QCOMPARE(itemsInsertedSpy.count(), 1);
    {
        KItemRangeList itemRangeList = itemsInsertedSpy.takeFirst().at(0).value<KItemRangeList>();
        QCOMPARE(itemRangeList, KItemRangeList() << KItemRange(2, 1)); // 1 new item "a/b/1" with index 2
        QCOMPARE(m_model->expandedParentsCount(2), 2);
    }
    itemsInsertedSpy.clear();

    // Collapse "a" whilst leaving "b" expanded
    m_model->setExpanded(0, false);

    // "a/b/2" is inside the now collapsed subtree, so it must stay out of the model.
    m_testDir->createFile("a/b/2");

    // Create a file in the watched top directory and wait for its insertion. Its arrival
    // means the directory change has been processed and the model has settled, so "a/b/2"
    // has had its chance to appear: only "a" and the new top-level "c" are present.
    m_testDir->createFile("c");
    QTRY_COMPARE(itemsInModel(), QStringList({"a", "c"}));

    // Re-expanding "a" brings back "a/b" and its children, including "a/b/2" which is now
    // read from disk. "c" stays at the end as a top-level sibling.
    m_model->setExpanded(0, true);
    QTRY_COMPARE(itemsInModel(), QStringList({"a", "b", "1", "2", "c"}));

    QCOMPARE(m_model->expandedParentsCount(0), 0); // a
    QCOMPARE(m_model->expandedParentsCount(1), 1); // a/b
    QCOMPARE(m_model->expandedParentsCount(2), 2); // a/b/1
    QCOMPARE(m_model->expandedParentsCount(3), 2); // a/b/2
}

void KFileItemModelTest::testCurrentDirRemoved()
{
    m_model->m_dirLister->setAutoUpdate(true);
    QSignalSpy currentDirectoryRemovedSpy(m_model, &KFileItemModel::currentDirectoryRemoved);
    QVERIFY(currentDirectoryRemovedSpy.isValid());
    QSignalSpy loadingCompletedSpy(m_model, &KFileItemModel::directoryLoadingCompleted);
    QVERIFY(loadingCompletedSpy.isValid());
    QSignalSpy dirListerClearSpy(m_model->m_dirLister, &KCoreDirLister::clear);
    QVERIFY(dirListerClearSpy.isValid());

    m_testDir->createFiles({"dir/a.txt", "dir/b.txt"});
    m_model->loadDirectory(QUrl::fromLocalFile(m_testDir->path() + "/dir/"));
    QVERIFY(loadingCompletedSpy.wait());
    QCOMPARE(m_model->count(), 2);
    QVERIFY(m_model->isConsistent());

    m_testDir->removeDir("dir");
    QVERIFY(currentDirectoryRemovedSpy.wait());

    // dirLister calls clear
    QCOMPARE(dirListerClearSpy.count(), 2);
    QVERIFY(m_model->isConsistent());
    QVERIFY(m_model->m_itemData.isEmpty());
    QCOMPARE(m_model->count(), 0);
}

void KFileItemModelTest::testFilterModesAndCaseSensitivity()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    m_testDir->createFiles({"1_abc.txt", "2_aBc.txt", "3_a[b]c.txt", "4_test.txt", "5_test.cpp"});

    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    m_model->setSortRole("text");
    QCOMPARE(itemsInModel(),
             QStringList() << "1_abc.txt"
                           << "2_aBc.txt"
                           << "3_a[b]c.txt"
                           << "4_test.txt"
                           << "5_test.cpp");

    // Glob + case insensitive
    // no need to set the these options here as they are the default ones
    m_model->setNameFilter("*a?c*");
    QCOMPARE(itemsInModel(), QStringList() << "1_abc.txt" << "2_aBc.txt");

    m_model->setNameFilter("*.txt");
    QCOMPARE(itemsInModel(), QStringList() << "1_abc.txt" << "2_aBc.txt" << "3_a[b]c.txt" << "4_test.txt");

    m_model->setNameFilter("*a*c*");
    QCOMPARE(itemsInModel(), QStringList() << "1_abc.txt" << "2_aBc.txt" << "3_a[b]c.txt");

    // Glob + case sensitive
    m_model->setFilterCaseSensitive(true);

    m_model->setNameFilter("*bc*");
    QCOMPARE(itemsInModel(), QStringList() << "1_abc.txt");

    m_model->setNameFilter("*Bc*");
    QCOMPARE(itemsInModel(), QStringList() << "2_aBc.txt");

    m_model->setNameFilter("*.TXT");
    QCOMPARE(itemsInModel(), QStringList());

    // PlainText + case insensitive
    m_model->setFilterMode(KFileItemModelFilter::PlainText);
    m_model->setFilterCaseSensitive(false);

    m_model->setNameFilter("bc");
    QCOMPARE(itemsInModel(), QStringList() << "1_abc.txt" << "2_aBc.txt");

    m_model->setNameFilter("[b]");
    QCOMPARE(itemsInModel(), QStringList() << "3_a[b]c.txt");

    // PlainText + case sensitive
    m_model->setFilterCaseSensitive(true);

    m_model->setNameFilter("bc");
    QCOMPARE(itemsInModel(), QStringList() << "1_abc.txt");

    m_model->setNameFilter("Bc");
    QCOMPARE(itemsInModel(), QStringList() << "2_aBc.txt");

    m_model->setNameFilter("[b]");
    QCOMPARE(itemsInModel(), QStringList() << "3_a[b]c.txt");

    // Regex + case insensitive
    m_model->setFilterMode(KFileItemModelFilter::Regex);
    m_model->setFilterCaseSensitive(false);

    m_model->setNameFilter("a.c");
    QCOMPARE(itemsInModel(), QStringList() << "1_abc.txt" << "2_aBc.txt");

    m_model->setNameFilter("a[a-z]c");
    QCOMPARE(itemsInModel(), QStringList() << "1_abc.txt" << "2_aBc.txt");

    m_model->setNameFilter("a.*c");
    QCOMPARE(itemsInModel(), QStringList() << "1_abc.txt" << "2_aBc.txt" << "3_a[b]c.txt");

    m_model->setNameFilter("\\.txt$");
    QCOMPARE(itemsInModel(), QStringList() << "1_abc.txt" << "2_aBc.txt" << "3_a[b]c.txt" << "4_test.txt");

    // Regex + case sensitive
    m_model->setFilterCaseSensitive(true);

    m_model->setNameFilter("a[a-z]c");
    QCOMPARE(itemsInModel(), QStringList() << "1_abc.txt");

    m_model->setNameFilter("a[A-Z]c");
    QCOMPARE(itemsInModel(), QStringList() << "2_aBc.txt");

    m_model->setNameFilter("a\\[b\\]c");
    QCOMPARE(itemsInModel(), QStringList() << "3_a[b]c.txt");

    // Invalid Glob
    m_model->setFilterMode(KFileItemModelFilter::Glob);

    m_model->setNameFilter("a[");
    QCOMPARE(itemsInModel(), QStringList());

    // Invalid Regex
    m_model->setFilterMode(KFileItemModelFilter::Regex);

    m_model->setNameFilter("(abc");
    QCOMPARE(itemsInModel(), QStringList());

    // Clear filter, very that all the items reappear
    m_model->setNameFilter(QString());
    QCOMPARE(itemsInModel(),
             QStringList() << "1_abc.txt"
                           << "2_aBc.txt"
                           << "3_a[b]c.txt"
                           << "4_test.txt"
                           << "5_test.cpp");
}

QStringList KFileItemModelTest::itemsInModel() const
{
    QStringList items;
    for (int i = 0; i < m_model->count(); i++) {
        items << m_model->fileItem(i).text();
    }
    return items;
}

QUrl KFileItemModelTest::subDir(QUrl parent, const QString &relativePath)
{
    // assumes the parent Url has a scheme
    if (!parent.path().endsWith('/')) {
        parent.setPath(parent.path() + '/');
    }
    return parent.resolved(QUrl(relativePath));
}

void KFileItemModelTest::testGroupRoleFallsBackToSortRole()
{
    QCOMPARE(m_model->rawGroupRole(), QByteArray());
    QCOMPARE(m_model->groupRole(), m_model->sortRole());

    m_model->setSortRole("size");
    QCOMPARE(m_model->groupRole(), QByteArray("size"));
    QCOMPARE(m_model->rawGroupRole(), QByteArray());

    m_model->setGroupRole("text");
    QCOMPARE(m_model->groupRole(), QByteArray("text"));
    QCOMPARE(m_model->rawGroupRole(), QByteArray("text"));
    QCOMPARE(m_model->sortRole(), QByteArray("size"));

    m_model->setGroupRole(QByteArray());
    QCOMPARE(m_model->rawGroupRole(), QByteArray());
    QCOMPARE(m_model->groupRole(), QByteArray("size"));
}

void KFileItemModelTest::testGroupRoleNotResetBySortRoleChange()
{
    m_model->setGroupRole("type");
    QCOMPARE(m_model->rawGroupRole(), QByteArray("type"));

    m_model->setSortRole("size");
    QCOMPARE(m_model->rawGroupRole(), QByteArray("type"));
    QCOMPARE(m_model->groupRole(), QByteArray("type"));

    m_model->setSortRole("modificationtime");
    QCOMPARE(m_model->rawGroupRole(), QByteArray("type"));
}

void KFileItemModelTest::testGroupRoleIndependentFromSortRole()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    m_testDir->createFiles({"b.txt", "c.txt", "d.txt", "e.txt"});

    m_model->setGroupedSorting(true);
    m_model->setGroupRole("text");
    m_model->setSortRole("text");
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    QList<std::pair<int, QVariant>> expectedGroups;
    expectedGroups << std::pair<int, QVariant>(0, QLatin1String("B"));
    expectedGroups << std::pair<int, QVariant>(1, QLatin1String("C"));
    expectedGroups << std::pair<int, QVariant>(2, QLatin1String("D"));
    expectedGroups << std::pair<int, QVariant>(3, QLatin1String("E"));
    QCOMPARE(m_model->groups(), expectedGroups);

    m_model->setSortRole("size");
    QCOMPARE(m_model->groupRole(), QByteArray("text"));
    QCOMPARE(m_model->groups(), expectedGroups);
}

void KFileItemModelTest::testGroupRoleChangedSignal()
{
    QSignalSpy groupRoleChangedSpy(m_model, &KFileItemModel::groupRoleChanged);
    QVERIFY(groupRoleChangedSpy.isValid());

    m_model->setGroupRole("size");
    QCOMPARE(groupRoleChangedSpy.count(), 1);
    QCOMPARE(groupRoleChangedSpy.at(0).at(0).toByteArray(), QByteArray("size"));
    QCOMPARE(groupRoleChangedSpy.at(0).at(1).toByteArray(), QByteArray("text"));
    groupRoleChangedSpy.clear();

    m_model->setGroupRole("size");
    QCOMPARE(groupRoleChangedSpy.count(), 0);

    m_model->setGroupRole(QByteArray());
    QCOMPARE(groupRoleChangedSpy.count(), 1);
    groupRoleChangedSpy.clear();

    m_model->setSortRole("size");
    QCOMPARE(groupRoleChangedSpy.count(), 1);
}

void KFileItemModelTest::testResortAfterChangingGroupedSorting()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);

    m_testDir->createFile("a", QByteArray(30, 'x'));
    m_testDir->createFile("b", QByteArray(10, 'x'));
    m_testDir->createFile("c", QByteArray(20, 'x'));
    m_testDir->createFile("d", QByteArray(5, 'x'));

    m_model->setSortRole("size");
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    const QStringList sortedBySize{"d", "b", "c", "a"};
    const QStringList groupedByName{"a", "b", "c", "d"};
    QCOMPARE(itemsInModel(), sortedBySize);

    // Load the item data
    for (int i = 0; i < m_model->count(); ++i) {
        m_model->data(i);
    }

    m_model->setGroupedSorting(true);
    m_model->setGroupRole("text");
    QCOMPARE(itemsInModel(), groupedByName);

    // The group role is kept, but must not affect the sort order without grouping
    m_model->setGroupedSorting(false);
    QCOMPARE(m_model->rawGroupRole(), QByteArray("text"));
    QCOMPARE(itemsInModel(), sortedBySize);

    // Enable the grouping again with the unchanged group role
    m_model->setGroupedSorting(true);
    QCOMPARE(itemsInModel(), groupedByName);

    // Group by the sort role (Same as Sort)
    m_model->setGroupRole(QByteArray());
    QCOMPARE(itemsInModel(), sortedBySize);

    // Pick another group role while the grouping is disabled (like slotGroupByTriggered)
    m_model->setGroupedSorting(false);
    m_model->setGroupRole("text");
    QCOMPARE(itemsInModel(), sortedBySize);
    m_model->setGroupedSorting(true);
    QCOMPARE(itemsInModel(), groupedByName);
}

void KFileItemModelTest::insertGroupingItems(const GroupingItems &items)
{
    const QUrl parent = m_model->groupRole() == "deletiontime" ? QUrl(QStringLiteral("trash:/")) : QUrl(QStringLiteral("file:///grouping/"));
    KFileItemList fileItems;
    for (const GroupingItem &item : items) {
        fileItems.append(groupingItem(item, parent));
    }
    m_model->slotItemsAdded(m_model->directory(), fileItems);
    m_model->slotCompleted();
}

void KFileItemModelTest::setGroupingSnapshot(const QDate &date, bool cacheHeaders)
{
    m_model->m_groupDate = date;
    m_model->updateGroupIds(m_model->m_itemData.begin(), m_model->m_itemData.end());
    m_model->m_groups.clear();
    if (cacheHeaders && m_model->count() > 0) {
        m_model->m_groups = m_model->idRoleGroups(m_model->typeForRole(m_model->groupRole()));
    }
}

void KFileItemModelTest::testNameGroups_data()
{
    QTest::addColumn<QLocale>("locale");
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("expectedGroup");
    QTest::addColumn<bool>("knownLimitation");

    const QLocale german(QLocale::German, QLocale::Germany);
    QTest::newRow("lowercase") << german << QStringLiteral("apple") << QStringLiteral("A") << false;
    QTest::newRow("uppercase") << german << QStringLiteral("Zebra") << QStringLiteral("Z") << false;
    QTest::newRow("tilde-prefix") << german << QStringLiteral("~bar") << QStringLiteral("B") << false;
    QTest::newRow("umlaut") << german << QStringLiteral("Äpfel") << QStringLiteral("A") << false;
    QTest::newRow("fullwidth-latin") << german << QStringLiteral("Ａpple") << QStringLiteral("A") << false;
    QTest::newRow("supplementary-latin-uppercase") << german << QStringLiteral("\U0001D400pple") << QStringLiteral("A") << false;
    QTest::newRow("supplementary-latin-lowercase") << german << QStringLiteral("\U0001D41Apple") << QStringLiteral("A") << false;
    QTest::newRow("supplementary-latin-B") << german << QStringLiteral("\U0001D401anana") << QStringLiteral("B") << false;
    QTest::newRow("supplementary-latin-Z") << german << QStringLiteral("\U0001D419ebra") << QStringLiteral("Z") << false;
    QTest::newRow("tilde-supplementary-latin") << german << QStringLiteral("~\U0001D400pple") << QStringLiteral("A") << false;
    QTest::newRow("accent") << german << QStringLiteral("élan") << QStringLiteral("E") << false;
    QTest::newRow("accent-after-Z") << german << QStringLiteral("Žaba") << QStringLiteral("Z") << true;
    QTest::newRow("other-script") << german << QStringLiteral("яблоко") << QStringLiteral("Я") << false;
    QTest::newRow("arabic") << QLocale(QStringLiteral("ar_EG")) << QStringLiteral("باب") << QStringLiteral("ب") << false;
    QTest::newRow("cjk") << QLocale(QStringLiteral("zh_CN")) << QStringLiteral("中文") << QStringLiteral("中") << false;
    QTest::newRow("supplementary-cjk") << german << QStringLiteral("\U00020000-file") << QStringLiteral("\U00020000") << false;
    QTest::newRow("another-supplementary-cjk") << german << QStringLiteral("\U00020001-file") << QStringLiteral("\U00020001") << false;
    QTest::newRow("tilde-supplementary-cjk") << german << QStringLiteral("~\U00020000-file") << QStringLiteral("\U00020000") << false;
    QTest::newRow("supplementary-uppercase") << german << QStringLiteral("\U00010400-file") << QStringLiteral("\U00010400") << false;
    QTest::newRow("supplementary-lowercase") << german << QStringLiteral("\U00010428-file") << QStringLiteral("\U00010400") << false;
    QTest::newRow("supplementary-symbol") << german << QStringLiteral("\U0001F600-file") << QStringLiteral("Others") << false;
    QTest::newRow("unpaired-high-surrogate") << german << QString(QChar(char16_t(0xD840))) << QStringLiteral("Others") << false;
    QTest::newRow("unpaired-low-surrogate") << german << QString(QChar(char16_t(0xDC00))) << QStringLiteral("Others") << false;
    QTest::newRow("high-surrogate-before-letter") << german << (QString(QChar(char16_t(0xD840))) + QStringLiteral("a")) << QStringLiteral("Others") << false;
    QTest::newRow("tilde-unpaired-high-surrogate") << german << (QStringLiteral("~") + QChar(char16_t(0xD840))) << QStringLiteral("Others") << false;
    QTest::newRow("digit") << german << QStringLiteral("3d") << QStringLiteral("0 - 9") << false;
    QTest::newRow("punctuation") << german << QStringLiteral("_notes") << QStringLiteral("Others") << false;
    QTest::newRow("tilde-only") << german << QStringLiteral("~") << QStringLiteral("Others") << false;
    QTest::newRow("empty") << german << QString() << QStringLiteral("Others") << false;
    for (const QString &localeName : {QStringLiteral("lt_LT"), QStringLiteral("az_AZ")}) {
        const QLocale locale(localeName);
        QTest::newRow(qPrintable(localeName + QStringLiteral("-O"))) << locale << QStringLiteral("Öl") << QStringLiteral("O") << false;
        QTest::newRow(qPrintable(localeName + QStringLiteral("-N"))) << locale << QStringLiteral("Ñame") << QStringLiteral("N") << false;
        QTest::newRow(qPrintable(localeName + QStringLiteral("-U"))) << locale << QStringLiteral("Übel") << QStringLiteral("U") << false;
    }
}

void KFileItemModelTest::testNameGroups()
{
    QFETCH(QLocale, locale);
    QFETCH(QString, name);
    QFETCH(QString, expectedGroup);
    QFETCH(bool, knownLimitation);
    QCollator collator(locale);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    const QString group = KFileItemModel::nameGroupName(KFileItemModel::nameGroupId(name, collator));
    if (knownLimitation) {
        QEXPECT_FAIL("", "Letters collated after Z still get a group of their own", Continue);
    }
    QCOMPARE(group, expectedGroup);
}

void KFileItemModelTest::testNameGroupOrdering_data()
{
    QTest::addColumn<QString>("left");
    QTest::addColumn<QString>("right");
    QTest::addColumn<bool>("sameGroup");
    QTest::newRow("punctuation-before-digits") << QStringLiteral("_notes") << QStringLiteral("3d") << false;
    QTest::newRow("digits-before-letters") << QStringLiteral("3d") << QStringLiteral("apple") << false;
    QTest::newRow("latin-alphabet") << QStringLiteral("apple") << QStringLiteral("Zebra") << false;
    QTest::newRow("latin-before-other-script") << QStringLiteral("Zebra") << QStringLiteral("яблоко") << false;
    QTest::newRow("diacritic-same-group") << QStringLiteral("apple") << QStringLiteral("Äpfel") << true;
    QTest::newRow("supplementary-latin-same-group") << QStringLiteral("Apple") << QStringLiteral("\U0001D400pple") << true;
    QTest::newRow("digits-same-group") << QStringLiteral("3d") << QStringLiteral("9") << true;
    QTest::newRow("tilde-same-group") << QStringLiteral("~bar") << QStringLiteral("bar") << true;
}

void KFileItemModelTest::testNameGroupOrdering()
{
    QFETCH(QString, left);
    QFETCH(QString, right);
    QFETCH(bool, sameGroup);
    const QCollator collator(QLocale(QLocale::German, QLocale::Germany));
    const qint64 leftId = KFileItemModel::nameGroupId(left, collator);
    const qint64 rightId = KFileItemModel::nameGroupId(right, collator);
    if (sameGroup) {
        QCOMPARE(leftId, rightId);
    } else {
        QVERIFY(leftId < rightId);
    }
}

void KFileItemModelTest::testLocalizedNameGroupOrdering_data()
{
    QTest::addColumn<QLocale>("locale");
    QTest::addColumn<QStringList>("letters");
    QTest::addColumn<Qt::SortOrder>("order");
    for (const auto order : {Qt::AscendingOrder, Qt::DescendingOrder}) {
        const QString direction = order == Qt::AscendingOrder ? QStringLiteral("ascending") : QStringLiteral("descending");
        QTest::newRow(qPrintable(QStringLiteral("lithuanian/") + direction))
            << QLocale(QStringLiteral("lt_LT")) << QStringList{QStringLiteral("Y"), QStringLiteral("J")} << order;
        QTest::newRow(qPrintable(QStringLiteral("russian/") + direction))
            << QLocale(QStringLiteral("ru_RU")) << QStringList{QStringLiteral("Е"), QStringLiteral("Ё")} << order;
        QTest::newRow(qPrintable(QStringLiteral("swedish/") + direction))
            << QLocale(QStringLiteral("sv_SE")) << QStringList{QStringLiteral("Å"), QStringLiteral("Ä")} << order;
        QTest::newRow(qPrintable(QStringLiteral("chinese/") + direction))
            << QLocale(QStringLiteral("zh_CN")) << QStringList{QStringLiteral("丁"), QStringLiteral("一")} << order;

        const QLocale chinese(QStringLiteral("zh_CN"));
        const QCollator collator(chinese);
        QStringList mixedCjk{QStringLiteral("中"), QStringLiteral("\U00020000")};
        std::stable_sort(mixedCjk.begin(), mixedCjk.end(), [&collator](const QString &left, const QString &right) {
            return collator.compare(left, right) < 0;
        });
        QTest::newRow(qPrintable(QStringLiteral("chinese-supplementary/") + direction)) << chinese << mixedCjk << order;
    }
}

void KFileItemModelTest::testLocalizedNameGroupOrdering()
{
    QFETCH(QLocale, locale);
    QFETCH(QStringList, letters);
    QFETCH(Qt::SortOrder, order);
    m_model->m_collator.setLocale(locale);
    m_model->m_naturalSorting = true;
    m_model->setSortRole("size");
    m_model->setGroupRole("text");
    m_model->setSortOrder(order);
    m_model->setGroupedSorting(true);

    GroupingItems items{{QStringLiteral("_notes"), 1}, {QStringLiteral("3d"), 100}};
    QStringList expectedItems{QStringLiteral("_notes"), QStringLiteral("3d")};
    ItemGroups expectedGroups{{0, QStringLiteral("Others")}, {1, QStringLiteral("0 - 9")}};
    for (const QString &letter : letters) {
        const QString small = letter + QStringLiteral("-small");
        const QString big = letter + QStringLiteral("-big");
        // Sizes also oppose the group order, so they must only order members of each group.
        const qint64 size = 100 - items.count();
        items.append({small, size});
        items.append({big, size + 1});
        expectedGroups.append({expectedItems.count(), letter});
        expectedItems.append(order == Qt::AscendingOrder ? QStringList{small, big} : QStringList{big, small});
    }

    insertGroupingItems(items);
    QCOMPARE(itemsInModel(), expectedItems);
    QCOMPARE(m_model->groups(), expectedGroups);
    QVERIFY(m_model->isConsistent());

    const QString inserted = letters.first() + QStringLiteral("-inserted");
    insertGroupingItems({{inserted, 200}});
    expectedItems.insert(order == Qt::AscendingOrder ? 4 : 2, inserted);
    ++expectedGroups.last().first;
    QCOMPARE(itemsInModel(), expectedItems);
    QCOMPARE(m_model->groups(), expectedGroups);
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testEquivalentNameGroups_data()
{
    QTest::addColumn<QByteArray>("sortRole");
    QTest::addColumn<Qt::SortOrder>("order");
    for (const QByteArray &role : {QByteArray("text"), QByteArray("size")}) {
        QTest::newRow(qPrintable(QString::fromLatin1(role) + QStringLiteral("/ascending"))) << role << Qt::AscendingOrder;
        QTest::newRow(qPrintable(QString::fromLatin1(role) + QStringLiteral("/descending"))) << role << Qt::DescendingOrder;
    }
}

void KFileItemModelTest::testEquivalentNameGroups()
{
    QFETCH(QByteArray, sortRole);
    QFETCH(Qt::SortOrder, order);
    m_model->m_collator.setLocale(QLocale(QStringLiteral("de_DE")));
    m_model->m_collator.setCaseSensitivity(Qt::CaseInsensitive);
    m_model->m_naturalSorting = true;
    m_model->setSortRole(sortRole);
    m_model->setGroupRole("text");
    m_model->setSortOrder(order);
    m_model->setGroupedSorting(true);

    const QString plainA = QStringLiteral("Apple-4");
    const QString boldA = QStringLiteral("\U0001D400pple-1");
    const QString umlautA = QStringLiteral("Äpple-3");
    const QString fullwidthA = QStringLiteral("Ａpple-2");
    const QString plainB = QStringLiteral("Banana-6");
    const QString boldB = QStringLiteral("\U0001D401anana-5");
    // Within each group, sizes oppose the natural filename order.
    insertGroupingItems({{plainA, 10}, {boldA, 40}, {umlautA, 20}, {fullwidthA, 30}, {plainB, 50}, {boldB, 60}});

    QStringList expectedItems;
    ItemGroups expectedGroups{{0, QStringLiteral("A")}, {4, QStringLiteral("B")}};
    if (sortRole == "size") {
        expectedItems = order == Qt::AscendingOrder ? QStringList{plainA, umlautA, fullwidthA, boldA, plainB, boldB}
                                                    : QStringList{boldA, fullwidthA, umlautA, plainA, boldB, plainB};
    } else if (order == Qt::AscendingOrder) {
        expectedItems = {boldA, fullwidthA, umlautA, plainA, boldB, plainB};
    } else {
        expectedItems = {plainB, boldB, plainA, umlautA, fullwidthA, boldA};
        expectedGroups = {{0, QStringLiteral("B")}, {2, QStringLiteral("A")}};
    }
    QCOMPARE(itemsInModel(), expectedItems);
    QCOMPARE(m_model->groups(), expectedGroups);
    QVERIFY(m_model->isConsistent());

    if (sortRole == "size") {
        const QString inserted = QStringLiteral("~\U0001D400pple-new");
        insertGroupingItems({{inserted, 25}});
        expectedItems.insert(2, inserted);
        ++expectedGroups.last().first;
        QCOMPARE(itemsInModel(), expectedItems);
        QCOMPARE(m_model->groups(), expectedGroups);
        QVERIFY(m_model->isConsistent());
    }
}

void KFileItemModelTest::testSupplementaryNameGroupsSameAsSort_data()
{
    QTest::addColumn<Qt::SortOrder>("order");
    QTest::newRow("ascending") << Qt::AscendingOrder;
    QTest::newRow("descending") << Qt::DescendingOrder;
}

void KFileItemModelTest::testSupplementaryNameGroupsSameAsSort()
{
    QFETCH(Qt::SortOrder, order);
    const QCollator collator(QLocale(QStringLiteral("zh_CN")));
    m_model->m_collator = collator;
    m_model->m_naturalSorting = true;
    m_model->setSortOrder(order);
    m_model->setGroupedSorting(true);

    QStringList letters{QStringLiteral("\U00020001"), QStringLiteral("中"), QStringLiteral("\U00020000")};
    GroupingItems items;
    for (const QString &letter : letters) {
        items.append({letter + QStringLiteral("-file")});
    }
    std::stable_sort(letters.begin(), letters.end(), [&collator, order](const QString &left, const QString &right) {
        const int result = collator.compare(left, right);
        return order == Qt::AscendingOrder ? result < 0 : result > 0;
    });
    QStringList expectedItems;
    ItemGroups expectedGroups;
    for (const QString &letter : std::as_const(letters)) {
        expectedGroups.append({expectedItems.count(), letter});
        expectedItems.append(letter + QStringLiteral("-file"));
    }

    insertGroupingItems(items);
    QCOMPARE(itemsInModel(), expectedItems);
    QCOMPARE(m_model->groups(), expectedGroups);
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testSizeGroups_data()
{
    QTest::addColumn<qint64>("size");
    QTest::addColumn<bool>("isDir");
    QTest::addColumn<QString>("expectedGroup");
    constexpr qint64 MiB = 1024 * 1024;
    QTest::newRow("empty") << qint64(0) << false << QStringLiteral("Small");
    QTest::newRow("below-5-MiB") << 5 * MiB - 1 << false << QStringLiteral("Small");
    QTest::newRow("at-5-MiB") << 5 * MiB << false << QStringLiteral("Medium");
    QTest::newRow("above-5-MiB") << 5 * MiB + 1 << false << QStringLiteral("Medium");
    QTest::newRow("below-10-MiB") << 10 * MiB - 1 << false << QStringLiteral("Medium");
    QTest::newRow("at-10-MiB") << 10 * MiB << false << QStringLiteral("Big");
    QTest::newRow("above-10-MiB") << 10 * MiB + 1 << false << QStringLiteral("Big");
    QTest::newRow("directory-with-folders-first") << 100 * MiB << true << QStringLiteral("Folders");
}

void KFileItemModelTest::testSizeGroups()
{
    QFETCH(qint64, size);
    QFETCH(bool, isDir);
    QFETCH(QString, expectedGroup);
    KFileItemModel::ItemData itemData;
    itemData.item = groupingItem({QStringLiteral("item"), size, QDate(2020, 3, 20), isDir});
    QCOMPARE(KFileItemModel::sizeGroupName(m_model->sizeGroupId(&itemData)), expectedGroup);
}

void KFileItemModelTest::testTimeGroups_data()
{
    QTest::addColumn<QDate>("currentDate");
    QTest::addColumn<QDate>("fileDate");
    QTest::addColumn<QDate>("firstDay");
    QTest::addColumn<QString>("expectedGroup");
    const QDate monthEnd(2026, 3, 31);
    const QDate monthStart(2026, 3, 1);
    QTest::newRow("today") << monthEnd << QDate(2026, 3, 31) << QDate(2026, 3, 31) << QStringLiteral("Today");
    QTest::newRow("yesterday") << monthEnd << QDate(2026, 3, 30) << QDate(2026, 3, 30) << QStringLiteral("Yesterday");
    QTest::newRow("weekday") << monthEnd << QDate(2026, 3, 29) << QDate(2026, 3, 29) << QStringLiteral("Sunday");
    QTest::newRow("six-days") << monthEnd << QDate(2026, 3, 25) << QDate(2026, 3, 25) << QStringLiteral("Wednesday");
    QTest::newRow("seven-days") << monthEnd << QDate(2026, 3, 24) << QDate(2026, 3, 18) << QStringLiteral("One Week Ago");
    QTest::newRow("thirteen-days") << monthEnd << QDate(2026, 3, 18) << QDate(2026, 3, 18) << QStringLiteral("One Week Ago");
    QTest::newRow("fourteen-days") << monthEnd << QDate(2026, 3, 17) << QDate(2026, 3, 11) << QStringLiteral("Two Weeks Ago");
    QTest::newRow("twenty-days") << monthEnd << QDate(2026, 3, 11) << QDate(2026, 3, 11) << QStringLiteral("Two Weeks Ago");
    QTest::newRow("twenty-one-days") << monthEnd << QDate(2026, 3, 10) << QDate(2026, 3, 4) << QStringLiteral("Three Weeks Ago");
    QTest::newRow("twenty-seven-days") << monthEnd << QDate(2026, 3, 4) << QDate(2026, 3, 4) << QStringLiteral("Three Weeks Ago");
    QTest::newRow("twenty-eight-days") << monthEnd << QDate(2026, 3, 3) << monthStart << QStringLiteral("Earlier this Month");
    QTest::newRow("clipped-at-month-start") << QDate(2026, 3, 10) << monthStart << monthStart << QStringLiteral("One Week Ago");
    QTest::newRow("previous-month-yesterday") << monthStart << QDate(2026, 2, 28) << QDate(2026, 2, 28) << QStringLiteral("Yesterday (February, 2026)");
    QTest::newRow("previous-month-seven-days") << monthStart << QDate(2026, 2, 22) << QDate(2026, 2, 22) << QStringLiteral("Sunday (February, 2026)");
    QTest::newRow("previous-month-eight-days") << monthStart << QDate(2026, 2, 21) << QDate(2026, 2, 15) << QStringLiteral("One Week Ago (February, 2026)");
    QTest::newRow("previous-month-fourteen-days") << monthStart << QDate(2026, 2, 15) << QDate(2026, 2, 15) << QStringLiteral("One Week Ago (February, 2026)");
    QTest::newRow("previous-month-fifteen-days") << monthStart << QDate(2026, 2, 14) << QDate(2026, 2, 8) << QStringLiteral("Two Weeks Ago (February, 2026)");
    QTest::newRow("previous-month-twenty-one-days") << monthStart << QDate(2026, 2, 8) << QDate(2026, 2, 8) << QStringLiteral("Two Weeks Ago (February, 2026)");
    QTest::newRow("previous-month-twenty-two-days") << monthStart << QDate(2026, 2, 7) << QDate(2026, 2, 1)
                                                    << QStringLiteral("Three Weeks Ago (February, 2026)");
    QTest::newRow("previous-month-twenty-eight-days") << QDate(2026, 4, 1) << QDate(2026, 3, 4) << QDate(2026, 3, 4)
                                                      << QStringLiteral("Three Weeks Ago (March, 2026)");
    QTest::newRow("previous-month-twenty-nine-days") << QDate(2026, 4, 1) << QDate(2026, 3, 3) << monthStart << QStringLiteral("Earlier on March, 2026");
    QTest::newRow("older-month") << monthEnd << QDate(2026, 1, 20) << QDate(2026, 1, 1) << QStringLiteral("January, 2026");
    QTest::newRow("year-boundary") << QDate(2026, 1, 1) << QDate(2025, 12, 31) << QDate(2025, 12, 31) << QStringLiteral("Yesterday (December, 2025)");
    QTest::newRow("leap-day") << QDate(2024, 3, 1) << QDate(2024, 2, 29) << QDate(2024, 2, 29) << QStringLiteral("Yesterday (February, 2024)");
    QTest::newRow("missing-time") << monthEnd << QDate() << QDate() << QStringLiteral("No Date");
}

void KFileItemModelTest::testTimeGroups()
{
    QFETCH(QDate, currentDate);
    QFETCH(QDate, fileDate);
    QFETCH(QDate, firstDay);
    QFETCH(QString, expectedGroup);
    const QLocale previousLocale;
    const auto restoreLocale = qScopeGuard([previousLocale]() {
        QLocale::setDefault(previousLocale);
    });
    QLocale::setDefault(QLocale::c());
    const qint64 expectedId = firstDay.isValid() ? firstDay.toJulianDay() : std::numeric_limits<qint64>::min();
    QCOMPARE(KFileItemModel::timeGroupId(fileDate, currentDate), expectedId);
    QCOMPARE(KFileItemModel::timeGroupName(QDateTime(fileDate, QTime(12, 0)), currentDate), expectedGroup);
}

void KFileItemModelTest::testMissingTimeGroupedSorting_data()
{
    QTest::addColumn<QByteArray>("role");
    QTest::addColumn<bool>("sameAsSort");
    QTest::addColumn<Qt::SortOrder>("order");
    QTest::addColumn<bool>("mixedDates");
    for (const QByteArray &role : {QByteArray("modificationtime"), QByteArray("creationtime"), QByteArray("accesstime"), QByteArray("deletiontime")}) {
        for (const bool sameAsSort : {false, true}) {
            for (const auto order : {Qt::AscendingOrder, Qt::DescendingOrder}) {
                for (const bool mixedDates : {false, true}) {
                    const QString direction = order == Qt::AscendingOrder ? QStringLiteral("ascending") : QStringLiteral("descending");
                    const QString configuration = sameAsSort ? QStringLiteral("/same-as-sort/") : QStringLiteral("/size-sort/");
                    const QString dates = mixedDates ? QStringLiteral("/mixed-dates") : QStringLiteral("/all-missing");
                    QTest::newRow(qPrintable(QString::fromLatin1(role) + configuration + direction + dates)) << role << sameAsSort << order << mixedDates;
                }
            }
        }
    }
}

void KFileItemModelTest::testMissingTimeGroupedSorting()
{
    QFETCH(QByteArray, role);
    QFETCH(bool, sameAsSort);
    QFETCH(Qt::SortOrder, order);
    QFETCH(bool, mixedDates);
    m_model->setSortRole(sameAsSort ? role : QByteArray("size"));
    if (!sameAsSort) {
        m_model->setGroupRole(role);
    }
    m_model->setSortOrder(order);
    m_model->setGroupedSorting(true);

    // Missing UDS timestamps must stay missing, not turn into an epoch date.
    // Sizes oppose the filename order within the undated group.
    GroupingItems items{{QStringLiteral("missing-a"), 30, QDate()}, {QStringLiteral("missing-z"), 10, QDate()}};
    if (mixedDates) {
        items.append({QStringLiteral("valid-old"), 20, QDate(2019, 1, 10)});
        items.append({QStringLiteral("valid-new"), 40, QDate(2020, 3, 20)});
    }
    insertGroupingItems(items);

    const bool missingNamesAscending = sameAsSort ? order == Qt::AscendingOrder : order == Qt::DescendingOrder;
    QStringList expectedItems = missingNamesAscending ? QStringList{"missing-a", "missing-z"} : QStringList{"missing-z", "missing-a"};
    ItemGroups expectedGroups{{0, QStringLiteral("No Date")}};
    if (mixedDates) {
        if (sameAsSort && order == Qt::DescendingOrder) {
            expectedItems.prepend(QStringLiteral("valid-old"));
            expectedItems.prepend(QStringLiteral("valid-new"));
            expectedGroups = {{0, monthGroupName(QDate(2020, 3, 1))}, {1, monthGroupName(QDate(2019, 1, 1))}, {2, QStringLiteral("No Date")}};
        } else {
            expectedItems.append(QStringLiteral("valid-old"));
            expectedItems.append(QStringLiteral("valid-new"));
            expectedGroups.append({2, monthGroupName(QDate(2019, 1, 1))});
            expectedGroups.append({3, monthGroupName(QDate(2020, 3, 1))});
        }
    }
    QCOMPARE(itemsInModel(), expectedItems);
    QCOMPARE(m_model->groups(), expectedGroups);
    QVERIFY(m_model->isConsistent());

    insertGroupingItems({{QStringLiteral("missing-m"), 20, QDate()}});
    const int missingGroupIndex = mixedDates && sameAsSort && order == Qt::DescendingOrder ? 2 : 0;
    expectedItems.insert(missingGroupIndex + 1, QStringLiteral("missing-m"));
    if (mixedDates && missingGroupIndex == 0) {
        ++expectedGroups[1].first;
        ++expectedGroups[2].first;
    }
    QCOMPARE(itemsInModel(), expectedItems);
    QCOMPARE(m_model->groups(), expectedGroups);
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testFutureTimeGroups_data()
{
    QTest::addColumn<QDate>("currentDate");
    QTest::addColumn<QDate>("fileDate");
    const QDate reference(2026, 11, 5);
    for (const int days : {1, 6, 7, 9, 15, 22, 30, 400}) {
        QTest::newRow(qPrintable(QStringLiteral("%1-days-ahead").arg(days))) << reference << reference.addDays(days);
    }
    QTest::newRow("month-boundary") << QDate(2026, 11, 30) << QDate(2026, 12, 1);
    QTest::newRow("year-boundary") << QDate(2026, 12, 31) << QDate(2027, 1, 1);
    QTest::newRow("leap-day") << QDate(2024, 2, 28) << QDate(2024, 2, 29);
    QTest::newRow("after-leap-day") << QDate(2024, 2, 29) << QDate(2024, 3, 1);
}

void KFileItemModelTest::testFutureTimeGroups()
{
    QFETCH(QDate, currentDate);
    QFETCH(QDate, fileDate);
    const qint64 futureId = KFileItemModel::timeGroupId(fileDate, currentDate);
    QCOMPARE(futureId, KFileItemModel::timeGroupId(currentDate.addDays(1), currentDate));
    QVERIFY(KFileItemModel::timeGroupId(currentDate, currentDate) < futureId);
    QCOMPARE(KFileItemModel::timeGroupName(QDateTime(fileDate, QTime(12, 0)), currentDate), QStringLiteral("In the Future"));
}

void KFileItemModelTest::testFutureGroupedSorting_data()
{
    QTest::addColumn<QByteArray>("role");
    QTest::addColumn<bool>("sameAsSort");
    QTest::addColumn<Qt::SortOrder>("order");
    for (const QByteArray &role : {QByteArray("modificationtime"), QByteArray("creationtime"), QByteArray("accesstime"), QByteArray("deletiontime")}) {
        for (const bool sameAsSort : {false, true}) {
            for (const auto order : {Qt::AscendingOrder, Qt::DescendingOrder}) {
                const QString direction = order == Qt::AscendingOrder ? QStringLiteral("ascending") : QStringLiteral("descending");
                QTest::newRow(
                    qPrintable(QString::fromLatin1(role) + (sameAsSort ? QStringLiteral("/same-as-sort/") : QStringLiteral("/size-sort/")) + direction))
                    << role << sameAsSort << order;
            }
        }
    }
}

void KFileItemModelTest::testFutureGroupedSorting()
{
    QFETCH(QByteArray, role);
    QFETCH(bool, sameAsSort);
    QFETCH(Qt::SortOrder, order);
    const QDate today = QDate::currentDate();
    const QString pastGroup = monthGroupName(QDate(2020, 3, 1));
    m_model->setSortRole(sameAsSort ? role : QByteArray("size"));
    if (!sameAsSort) {
        m_model->setGroupRole(role);
    }
    m_model->setSortOrder(order);
    m_model->setGroupedSorting(true);
    insertGroupingItems({{QStringLiteral("old"), 100},
                         {QStringLiteral("today"), 200, today},
                         {QStringLiteral("future-small"), 10, today.addDays(22)},
                         {QStringLiteral("future-large"), 30, today.addDays(9)},
                         {QStringLiteral("future-medium"), 20, today.addDays(15)},
                         {QStringLiteral("future-next-month"), 15, today.addMonths(1)},
                         {QStringLiteral("future-next-year"), 25, today.addYears(1)}});

    QStringList expectedItems;
    ItemGroups expectedGroups{{0, pastGroup}, {1, QStringLiteral("Today")}, {2, QStringLiteral("In the Future")}};
    if (!sameAsSort) {
        expectedItems = order == Qt::AscendingOrder
            ? QStringList{"old", "today", "future-small", "future-next-month", "future-medium", "future-next-year", "future-large"}
            : QStringList{"old", "today", "future-large", "future-next-year", "future-medium", "future-next-month", "future-small"};
    } else if (order == Qt::AscendingOrder) {
        expectedItems = {"old", "today", "future-large", "future-medium", "future-small", "future-next-month", "future-next-year"};
    } else {
        expectedItems = {"future-next-year", "future-next-month", "future-small", "future-medium", "future-large", "today", "old"};
        expectedGroups = {{0, QStringLiteral("In the Future")}, {5, QStringLiteral("Today")}, {6, pastGroup}};
    }
    QCOMPARE(itemsInModel(), expectedItems);
    QCOMPARE(m_model->groups(), expectedGroups);
    QVERIFY(m_model->isConsistent());

    insertGroupingItems({{QStringLiteral("future-inserted"), 17, today.addDays(10)}});
    const int insertedIndex = !sameAsSort ? (order == Qt::AscendingOrder ? 4 : 5) : (order == Qt::AscendingOrder ? 3 : 4);
    expectedItems.insert(insertedIndex, QStringLiteral("future-inserted"));
    if (sameAsSort && order == Qt::DescendingOrder) {
        expectedGroups = {{0, QStringLiteral("In the Future")}, {6, QStringLiteral("Today")}, {7, pastGroup}};
    }
    QCOMPARE(itemsInModel(), expectedItems);
    QCOMPARE(m_model->groups(), expectedGroups);
    QVERIFY(m_model->isConsistent());

    const QUrl parent = role == "deletiontime" ? QUrl(QStringLiteral("trash:/")) : QUrl(QStringLiteral("file:///grouping/"));
    m_model->slotRefreshItems(
        {{groupingItem({QStringLiteral("future-small"), 10, today.addDays(22)}, parent), groupingItem({QStringLiteral("future-small"), 10, today}, parent)}});
    expectedItems.removeAll(QStringLiteral("future-small"));
    const int refreshedIndex = sameAsSort ? (order == Qt::AscendingOrder ? 1 : 6) : (order == Qt::AscendingOrder ? 1 : 2);
    expectedItems.insert(refreshedIndex, QStringLiteral("future-small"));
    expectedGroups = sameAsSort && order == Qt::DescendingOrder
        ? ItemGroups{{0, QStringLiteral("In the Future")}, {5, QStringLiteral("Today")}, {7, pastGroup}}
        : ItemGroups{{0, pastGroup}, {1, QStringLiteral("Today")}, {3, QStringLiteral("In the Future")}};
    QTRY_COMPARE(itemsInModel(), expectedItems);
    QCOMPARE(m_model->groups(), expectedGroups);
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testTimeGroupConsistency_data()
{
    QTest::addColumn<QDate>("currentDate");
    QTest::newRow("month-start") << QDate(2026, 3, 1);
    QTest::newRow("month-middle") << QDate(2026, 3, 15);
    QTest::newRow("month-end") << QDate(2026, 3, 31);
    QTest::newRow("year-start") << QDate(2026, 1, 1);
    QTest::newRow("leap-day") << QDate(2024, 2, 29);
}

void KFileItemModelTest::testTimeGroupConsistency()
{
    QFETCH(QDate, currentDate);
    QDate date = currentDate.addDays(400);
    qint64 previousId = KFileItemModel::timeGroupId(date, currentDate);
    QString previousName = KFileItemModel::timeGroupName(QDateTime(date, QTime(12, 0)), currentDate);
    for (int i = 0; i < 520; ++i) {
        date = date.addDays(-1);
        const qint64 id = KFileItemModel::timeGroupId(date, currentDate);
        const QString name = KFileItemModel::timeGroupName(QDateTime(date, QTime(12, 0)), currentDate);
        QVERIFY2(!name.isEmpty(), qPrintable(date.toString(Qt::ISODate)));
        QVERIFY2(id <= previousId, qPrintable(date.toString(Qt::ISODate)));
        QVERIFY2((id == previousId) == (name == previousName), qPrintable(date.toString(Qt::ISODate) + QLatin1Char(' ') + name));
        previousId = id;
        previousName = name;
    }
}

void KFileItemModelTest::testGroupedSorting_data()
{
    QTest::addColumn<GroupingItems>("items");
    QTest::addColumn<QByteArray>("sortRole");
    QTest::addColumn<QByteArray>("groupRole");
    QTest::addColumn<Qt::SortOrder>("order");
    QTest::addColumn<QStringList>("expectedItems");
    QTest::addColumn<ItemGroups>("expectedGroups");
    for (const auto order : {Qt::AscendingOrder, Qt::DescendingOrder}) {
        const QString direction = order == Qt::AscendingOrder ? QStringLiteral("ascending") : QStringLiteral("descending");
        const GroupingItems names{{QStringLiteral("a1"), 30}, {QStringLiteral("a2"), 10}, {QStringLiteral("b1"), 20}, {QStringLiteral("b2"), 5}};
        const QStringList bySize = order == Qt::AscendingOrder ? QStringList{"a2", "a1", "b2", "b1"} : QStringList{"a1", "a2", "b1", "b2"};
        QTest::newRow(qPrintable(QStringLiteral("name/") + direction))
            << names << QByteArray("size") << QByteArray("text") << order << bySize << ItemGroups{{0, QStringLiteral("A")}, {2, QStringLiteral("B")}};
        const GroupingItems sizes{{QStringLiteral("a"), 20},
                                  {QStringLiteral("b"), 10},
                                  {QStringLiteral("c"), 5},
                                  {QStringLiteral("big"), 11 * 1024 * 1024},
                                  {QStringLiteral("medium"), 5 * 1024 * 1024}};
        const QStringList byName = order == Qt::AscendingOrder ? QStringList{"a", "b", "c", "medium", "big"} : QStringList{"c", "b", "a", "medium", "big"};
        QTest::newRow(qPrintable(QStringLiteral("size/") + direction))
            << sizes << QByteArray("text") << QByteArray("size") << order << byName
            << ItemGroups{{0, QStringLiteral("Small")}, {3, QStringLiteral("Medium")}, {4, QStringLiteral("Big")}};
        const GroupingItems dates{{QStringLiteral("a"), 0, QDate(2020, 3, 20)},
                                  {QStringLiteral("b"), 0, QDate(2020, 3, 5)},
                                  {QStringLiteral("c"), 0, QDate(2019, 1, 10)}};
        const QStringList byDateGroup = order == Qt::AscendingOrder ? QStringList{"c", "a", "b"} : QStringList{"c", "b", "a"};
        for (const QByteArray &role : {QByteArray("modificationtime"), QByteArray("creationtime"), QByteArray("accesstime"), QByteArray("deletiontime")}) {
            QTest::newRow(qPrintable(QString::fromLatin1(role) + QLatin1Char('/') + direction))
                << dates << QByteArray("text") << role << order << byDateGroup
                << ItemGroups{{0, monthGroupName(QDate(2019, 1, 1))}, {1, monthGroupName(QDate(2020, 3, 1))}};
        }
    }
}

void KFileItemModelTest::testGroupedSorting()
{
    QFETCH(GroupingItems, items);
    QFETCH(QByteArray, sortRole);
    QFETCH(QByteArray, groupRole);
    QFETCH(Qt::SortOrder, order);
    QFETCH(QStringList, expectedItems);
    QFETCH(ItemGroups, expectedGroups);
    m_model->setSortRole(sortRole);
    m_model->setGroupRole(groupRole);
    m_model->setSortOrder(order);
    m_model->setGroupedSorting(true);
    insertGroupingItems(items);
    QCOMPARE(itemsInModel(), expectedItems);
    QCOMPARE(m_model->groups(), expectedGroups);
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testPermissionGroups_data()
{
    QTest::addColumn<int>("executableMode");
    QTest::addColumn<int>("nonExecutableMode");
    QTest::addColumn<bool>("naturalSorting");
    QTest::addColumn<Qt::SortOrder>("order");
    for (const bool natural : {false, true}) {
        for (const auto order : {Qt::AscendingOrder, Qt::DescendingOrder}) {
            const QString suffix = (natural ? QStringLiteral("/natural/") : QStringLiteral("/lexical/"))
                + (order == Qt::AscendingOrder ? QStringLiteral("ascending") : QStringLiteral("descending"));
            QTest::newRow(qPrintable(QStringLiteral("setuid") + suffix)) << 04755 << 04655 << natural << order;
            QTest::newRow(qPrintable(QStringLiteral("setgid") + suffix)) << 02755 << 02745 << natural << order;
            QTest::newRow(qPrintable(QStringLiteral("sticky") + suffix)) << 01755 << 01754 << natural << order;
        }
    }
}

void KFileItemModelTest::testPermissionGroups()
{
#ifndef Q_OS_UNIX
    QSKIP("Special Unix permission bits are not available on this platform.");
#else
    QFETCH(int, executableMode);
    QFETCH(int, nonExecutableMode);
    QFETCH(bool, naturalSorting);
    QFETCH(Qt::SortOrder, order);
    m_model->m_naturalSorting = naturalSorting;
    m_model->m_collator.setLocale(QLocale(QStringLiteral("en_US")));
    m_model->m_collator.setCaseSensitivity(Qt::CaseInsensitive);
    m_model->setGroupRole("permissions");
    m_model->setGroupedSorting(true);
    m_model->setSortOrder(order);
    m_testDir->createFiles({"a", "b", "c", "d"});
    const auto itemWithPermissions = [this](const QString &name, int mode) {
        KIO::UDSEntry entry;
        entry.fastInsert(KIO::UDSEntry::UDS_NAME, name);
        entry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, 0100000);
        entry.fastInsert(KIO::UDSEntry::UDS_ACCESS, mode);
        return KFileItem(entry, m_testDir->url(), false, true);
    };
    for (const QString &name : {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c"), QStringLiteral("d")}) {
        const int mode = name == QLatin1String("a") || name == QLatin1String("c") ? executableMode : nonExecutableMode;
        const QString path = m_testDir->filePath(name);
        const QByteArray encodedPath = QFile::encodeName(path);
        // BSD files inherit the directory's group for which setgid may be refused.
        QVERIFY(::chown(encodedPath.constData(), static_cast<uid_t>(-1), ::getegid()) == 0);
        if (::chmod(encodedPath.constData(), mode) != 0) {
            // E.g. FreeBSD refuses the sticky bit on files for non-root users.
            QSKIP(qPrintable(QStringLiteral("Cannot set mode %1: %2").arg(mode, 0, 8).arg(QString::fromLocal8Bit(strerror(errno)))));
        }
        if (KFileItem(QUrl::fromLocalFile(path)).permissionsString() != itemWithPermissions(name, mode).permissionsString()) {
            QSKIP("The test filesystem does not preserve the requested special permission bits.");
        }
    }
    const KFileItem a = itemWithPermissions(QStringLiteral("a"), executableMode);
    const KFileItem b = itemWithPermissions(QStringLiteral("b"), nonExecutableMode);
    // These are distinct permissions, even when their strings collate equally ignoring case.
    QVERIFY(a.permissionsString() != b.permissionsString());
    QCOMPARE(a.permissionsString().compare(b.permissionsString(), Qt::CaseInsensitive), 0);
    m_model->slotItemsAdded(m_model->directory(), {a, b, itemWithPermissions(QStringLiteral("c"), executableMode)});
    m_model->slotCompleted();
    const bool ascending = order == Qt::AscendingOrder;
    QCOMPARE(itemsInModel(), ascending ? QStringList({"b", "a", "c"}) : QStringList({"b", "c", "a"}));
    const ItemGroups groups = m_model->groups();
    QCOMPARE(groups.count(), 2);
    QCOMPARE(groups.at(0).first, 0);
    QCOMPARE(groups.at(1).first, 1);
    QVERIFY(groups.at(0).second != groups.at(1).second);

    m_model->slotItemsAdded(m_model->directory(), {itemWithPermissions(QStringLiteral("d"), nonExecutableMode)});
    m_model->slotCompleted();
    QCOMPARE(itemsInModel(), ascending ? QStringList({"b", "d", "a", "c"}) : QStringList({"d", "b", "c", "a"}));
    QCOMPARE(m_model->groups(), (ItemGroups{{0, groups.at(0).second}, {2, groups.at(1).second}}));

    QVERIFY(::chmod(QFile::encodeName(m_testDir->filePath(QStringLiteral("a"))).constData(), nonExecutableMode) == 0);
    m_model->slotRefreshItems({{a, itemWithPermissions(QStringLiteral("a"), nonExecutableMode)}});
    QTRY_COMPARE(itemsInModel(), ascending ? QStringList({"a", "b", "d", "c"}) : QStringList({"d", "b", "a", "c"}));
    QCOMPARE(m_model->groups(), (ItemGroups{{0, groups.at(0).second}, {3, groups.at(1).second}}));
    QVERIFY(m_model->isConsistent());
#endif
}

void KFileItemModelTest::testGroupMembershipChanges_data()
{
    QTest::addColumn<GroupingItems>("items");
    QTest::addColumn<QByteArray>("groupRole");
    QTest::addColumn<QByteArray>("sortRole");
    QTest::addColumn<GroupingItem>("replacement");
    QTest::addColumn<bool>("throughRefresh");
    QTest::addColumn<QStringList>("expectedItems");
    QTest::addColumn<ItemGroups>("expectedGroups");
    const GroupingItems names{{QStringLiteral("a1"), 30}, {QStringLiteral("a2"), 10}, {QStringLiteral("b1"), 20}};
    for (const bool throughRefresh : {false, true}) {
        const QString delivery = throughRefresh ? QStringLiteral("refresh") : QStringLiteral("set-data");
        QTest::newRow(qPrintable(QStringLiteral("between-name-groups/") + delivery))
            << names << QByteArray("text") << QByteArray("size") << GroupingItem{QStringLiteral("c1"), 30} << throughRefresh << QStringList{"a2", "b1", "c1"}
            << ItemGroups{{0, QStringLiteral("A")}, {1, QStringLiteral("B")}, {2, QStringLiteral("C")}};
        QTest::newRow(qPrintable(QStringLiteral("within-name-group/") + delivery))
            << names << QByteArray("text") << QByteArray("size") << GroupingItem{QStringLiteral("a3"), 30} << throughRefresh << QStringList{"a2", "a3", "b1"}
            << ItemGroups{{0, QStringLiteral("A")}, {2, QStringLiteral("B")}};
    }
    QTest::newRow("size-category-changes") << GroupingItems{{QStringLiteral("a"), 20}, {QStringLiteral("b"), 11 * 1024 * 1024}, {QStringLiteral("c"), 10}}
                                           << QByteArray("size") << QByteArray("text") << GroupingItem{QStringLiteral("a"), 12 * 1024 * 1024} << true
                                           << QStringList{"c", "a", "b"} << ItemGroups{{0, QStringLiteral("Small")}, {1, QStringLiteral("Big")}};
    QTest::newRow("date-category-changes") << GroupingItems{{QStringLiteral("a"), 0, QDate(2020, 3, 20)},
                                                            {QStringLiteral("b"), 0, QDate(2020, 3, 5)},
                                                            {QStringLiteral("c"), 0, QDate(2019, 1, 10)}}
                                           << QByteArray("modificationtime") << QByteArray("text") << GroupingItem{QStringLiteral("a"), 0, QDate(2019, 1, 12)}
                                           << true << QStringList{"a", "c", "b"}
                                           << ItemGroups{{0, monthGroupName(QDate(2019, 1, 1))}, {2, monthGroupName(QDate(2020, 3, 1))}};
}

void KFileItemModelTest::testGroupMembershipChanges()
{
    QFETCH(GroupingItems, items);
    QFETCH(QByteArray, groupRole);
    QFETCH(QByteArray, sortRole);
    QFETCH(GroupingItem, replacement);
    QFETCH(bool, throughRefresh);
    QFETCH(QStringList, expectedItems);
    QFETCH(ItemGroups, expectedGroups);
    m_model->setGroupRole(groupRole);
    m_model->setSortRole(sortRole);
    m_model->setGroupedSorting(true);
    insertGroupingItems(items);
    m_model->groups(); // Populate the cache before changing a member.
    const KFileItem oldItem = groupingItem(items.first());
    if (throughRefresh) {
        m_model->slotRefreshItems({{oldItem, groupingItem(replacement)}});
    } else {
        SmallHash values;
        values.insert("text", replacement.name);
        QVERIFY(m_model->setData(m_model->index(oldItem), values));
    }
    QTRY_COMPARE(itemsInModel(), expectedItems);
    QTRY_COMPARE(m_model->groups(), expectedGroups);
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testGroupingConfigurationChanges_data()
{
    QTest::addColumn<GroupingConfigurationChange>("change");
    QTest::addColumn<QByteArray>("groupRole");
    QTest::addColumn<bool>("staleSnapshot");
    for (const auto change :
         {GroupingConfigurationChange::GroupRole, GroupingConfigurationChange::SortRoleDeferred, GroupingConfigurationChange::EnableGrouping}) {
        const QString action = change == GroupingConfigurationChange::GroupRole ? QStringLiteral("group-role")
            : change == GroupingConfigurationChange::SortRoleDeferred           ? QStringLiteral("sort-role-deferred")
                                                                                : QStringLiteral("enable-grouping");
        for (const QByteArray &role : {QByteArray("text"), QByteArray("modificationtime")}) {
            for (const bool stale : {false, true}) {
                QTest::newRow(
                    qPrintable(action + QLatin1Char('/') + QString::fromLatin1(role) + (stale ? QStringLiteral("/stale") : QStringLiteral("/current"))))
                    << change << role << stale;
            }
        }
    }
}

void KFileItemModelTest::testGroupingConfigurationChanges()
{
    QFETCH(GroupingConfigurationChange, change);
    QFETCH(QByteArray, groupRole);
    QFETCH(bool, staleSnapshot);
    if (change == GroupingConfigurationChange::SortRoleDeferred) {
        m_model->setSortRole(groupRole);
        m_model->setGroupRole(groupRole);
    } else {
        m_model->setSortRole("size");
        if (change == GroupingConfigurationChange::EnableGrouping) {
            m_model->setGroupRole(groupRole);
        }
    }
    m_model->setGroupedSorting(change != GroupingConfigurationChange::EnableGrouping);
    const QDate today = QDate::currentDate();
    insertGroupingItems({{QStringLiteral("a"), 20, today}, {QStringLiteral("b"), 10, today}});
    setGroupingSnapshot(staleSnapshot ? today.addDays(-9) : today);
    const ItemGroups expectedGroups =
        groupRole == "text" ? ItemGroups{{0, QStringLiteral("A")}, {1, QStringLiteral("B")}} : ItemGroups{{0, QStringLiteral("Today")}};
    QList<ItemGroups> observedGroups;
    const auto connection = connect(m_model, &KFileItemModel::itemsChanged, this, [&]() {
        observedGroups.append(m_model->groups());
    });
    const auto disconnectObserver = qScopeGuard([connection]() {
        disconnect(connection);
    });
    const QStringList previousOrder = itemsInModel();
    switch (change) {
    case GroupingConfigurationChange::GroupRole:
        m_model->setGroupRole(groupRole);
        break;
    case GroupingConfigurationChange::SortRoleDeferred:
        m_model->setSortRole("size", false);
        QCOMPARE(itemsInModel(), previousOrder);
        break;
    case GroupingConfigurationChange::EnableGrouping:
        m_model->setGroupedSorting(true);
        break;
    }
    // Observers may query groups synchronously; they must never see a stale date classification.
    for (const ItemGroups &groups : std::as_const(observedGroups)) {
        QCOMPARE(groups, expectedGroups);
    }
    QCOMPARE(m_model->groups(), expectedGroups);
    m_model->resortAllItems();
    QCOMPARE(itemsInModel(), groupRole == "text" ? QStringList({"a", "b"}) : QStringList({"b", "a"}));
    QCOMPARE(m_model->groups(), expectedGroups);
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testDeferredGroupingChanges()
{
    m_model->setGroupedSorting(true);
    m_model->setGroupRole("text");
    m_model->setSortRole("size");
    insertGroupingItems({{QStringLiteral("a"), 20}, {QStringLiteral("b"), 10}});
    m_model->setSortRole("text", false);
    SmallHash values;
    values.insert("text", QStringLiteral("z"));
    QVERIFY(m_model->setData(m_model->index(groupingItem({QStringLiteral("a")})), values));
    m_model->setSortRole("size", false);
    // The order is deliberately deferred, but group headers must describe the current names.
    QCOMPARE(itemsInModel(), QStringList({"z", "b"}));
    QCOMPARE(m_model->groups(), (ItemGroups{{0, QStringLiteral("Z")}, {1, QStringLiteral("B")}}));
    m_model->resortAllItems();
    QCOMPARE(itemsInModel(), QStringList({"b", "z"}));
    QCOMPARE(m_model->groups(), (ItemGroups{{0, QStringLiteral("B")}, {1, QStringLiteral("Z")}}));
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testGroupDataPreparedWhenEnabled_data()
{
    QTest::addColumn<QByteArray>("role");
    QTest::addColumn<bool>("activateAsSortRole");
    for (const QByteArray &role : {QByteArray("extension"), QByteArray("owner"), QByteArray("group")}) {
        QTest::newRow(qPrintable(QString::fromLatin1(role) + QStringLiteral("/group"))) << role << false;
        QTest::newRow(qPrintable(QString::fromLatin1(role) + QStringLiteral("/sort"))) << role << true;
    }
}

void KFileItemModelTest::testGroupDataPreparedWhenEnabled()
{
    QFETCH(QByteArray, role);
    QFETCH(bool, activateAsSortRole);
    m_model->setGroupRole(role);
    KFileItemList items;
    for (const QString &name : {QStringLiteral("a.z"), QStringLiteral("b.a")}) {
        KIO::UDSEntry entry;
        const QString group = name.endsWith(QLatin1Char('a')) ? QStringLiteral("a") : QStringLiteral("z");
        entry.fastInsert(KIO::UDSEntry::UDS_NAME, name);
        entry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, 0100000);
        entry.fastInsert(KIO::UDSEntry::UDS_USER, group);
        entry.fastInsert(KIO::UDSEntry::UDS_GROUP, group);
        items.append(KFileItem(entry, QUrl(QStringLiteral("file:///grouping/")), false, true));
    }
    m_model->slotItemsAdded(m_model->directory(), items);
    m_model->slotCompleted();
    QCOMPARE(itemsInModel(), (QStringList{"a.z", "b.a"}));
    for (const auto *itemData : std::as_const(m_model->m_itemData)) {
        // Merely remembering a group role must not eagerly populate its data.
        QVERIFY(itemData->values.isEmpty());
    }

    // No data() calls or asynchronous roles updater may be needed when activating the role.
    if (activateAsSortRole) {
        m_model->setSortRole(role);
    } else {
        m_model->setGroupedSorting(true);
    }
    QCOMPARE(itemsInModel(), (QStringList{"b.a", "a.z"}));
    QCOMPARE(m_model->groups(), (ItemGroups{{0, QStringLiteral("a")}, {1, QStringLiteral("z")}}));
    for (const auto *itemData : std::as_const(m_model->m_itemData)) {
        QVERIFY(itemData->values.contains(role));
    }
    m_model->setGroupedSorting(false);
    m_model->setSortRole("text");
    QCOMPARE(itemsInModel(), (QStringList{"a.z", "b.a"}));
    m_model->setGroupedSorting(true);
    QCOMPARE(itemsInModel(), (QStringList{"b.a", "a.z"}));
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testNameGroupRanksAfterUpdates_data()
{
    QTest::addColumn<Qt::SortOrder>("order");
    QTest::addColumn<bool>("throughRefresh");
    for (const auto order : {Qt::AscendingOrder, Qt::DescendingOrder}) {
        for (const bool refresh : {false, true}) {
            const QString direction = order == Qt::AscendingOrder ? QStringLiteral("ascending") : QStringLiteral("descending");
            QTest::newRow(qPrintable(direction + (refresh ? QStringLiteral("/refresh") : QStringLiteral("/set-data")))) << order << refresh;
        }
    }
}

void KFileItemModelTest::testNameGroupRanksAfterUpdates()
{
    QFETCH(Qt::SortOrder, order);
    QFETCH(bool, throughRefresh);
    m_model->m_collator.setLocale(QLocale(QStringLiteral("de_DE")));
    m_model->setSortRole("size");
    m_model->setGroupRole("text");
    m_model->setSortOrder(order);
    m_model->setGroupedSorting(true);
    insertGroupingItems({{QStringLiteral("A"), 30}, {QStringLiteral("Z"), 10}});
    insertGroupingItems({{QStringLiteral("M"), 20}});
    QCOMPARE(itemsInModel(), (QStringList{"A", "M", "Z"}));
    QCOMPARE(m_model->groups(), (ItemGroups{{0, QStringLiteral("A")}, {1, QStringLiteral("M")}, {2, QStringLiteral("Z")}}));

    // Introducing a group in a partial refresh must update the ranks of untouched items too.
    if (throughRefresh) {
        m_model->slotRefreshItems({{groupingItem({QStringLiteral("A"), 30}), groupingItem({QStringLiteral("Y"), 30})}});
    } else {
        SmallHash values;
        values.insert("text", QStringLiteral("Y"));
        QVERIFY(m_model->setData(m_model->index(groupingItem({QStringLiteral("A")})), values));
    }
    QTRY_COMPARE(itemsInModel(), (QStringList{"M", "Y", "Z"}));
    QCOMPARE(m_model->groups(), (ItemGroups{{0, QStringLiteral("M")}, {1, QStringLiteral("Y")}, {2, QStringLiteral("Z")}}));
    m_model->slotItemsDeleted({groupingItem({QStringLiteral("M")})});
    insertGroupingItems({{QStringLiteral("B"), 50}});
    QCOMPARE(itemsInModel(), (QStringList{"B", "Y", "Z"}));
    QCOMPARE(m_model->groups(), (ItemGroups{{0, QStringLiteral("B")}, {1, QStringLiteral("Y")}, {2, QStringLiteral("Z")}}));
    QVERIFY(m_model->isConsistent());

    m_model->slotClear();
    QVERIFY(m_model->m_nameGroupRanks.isEmpty());
    insertGroupingItems({{QStringLiteral("C"), 10}, {QStringLiteral("A"), 20}});
    QCOMPARE(itemsInModel(), (QStringList{"A", "C"}));
    m_model->slotSortingChoiceChanged();
    QCOMPARE(itemsInModel(), (QStringList{"A", "C"}));
    QVERIFY(m_model->isConsistent());

    m_model->slotClear();
    insertGroupingItems({{QStringLiteral("J"), 10}, {QStringLiteral("Y"), 20}});
    QCOMPARE(itemsInModel(), (QStringList{"J", "Y"}));
    m_model->m_collator.setLocale(QLocale(QStringLiteral("lt_LT")));
    m_model->slotSortingChoiceChanged();
    QCOMPARE(itemsInModel(), (QStringList{"Y", "J"}));
    QCOMPARE(m_model->groups(), (ItemGroups{{0, QStringLiteral("Y")}, {1, QStringLiteral("J")}}));
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testGroupDateTimerLifecycle()
{
    m_model->setGroupRole("modificationtime");
    QVERIFY(!m_model->m_groupDateTimer->isActive());
    m_model->setGroupedSorting(true);
    QVERIFY(m_model->m_groupDateTimer->isActive());
    QVERIFY(m_model->m_groupDateTimer->isSingleShot());
    QCOMPARE(m_model->m_groupDateTimer->timerType(), Qt::PreciseTimer);
    const QDateTime now = QDateTime::currentDateTime();
    const qint64 untilMidnight = now.msecsTo(now.date().addDays(1).startOfDay(now.timeZone()));
    const qint64 expectedInterval = std::min(untilMidnight, qint64(60 * 60 * 1000));
    QVERIFY(qAbs(m_model->m_groupDateTimer->remainingTime() - expectedInterval) < 1000);
    m_model->setGroupRole("creationtime");
    QVERIFY(m_model->m_groupDateTimer->isActive());
    m_model->setGroupedSorting(false);
    QVERIFY(!m_model->m_groupDateTimer->isActive());
    m_model->setGroupedSorting(true);
    QVERIFY(m_model->m_groupDateTimer->isActive());
    m_model->setSortRole("creationtime");
    QVERIFY(!m_model->m_groupDateTimer->isActive());
    m_model->setSortRole("size");
    QVERIFY(m_model->m_groupDateTimer->isActive());
    m_model->setGroupRole("text");
    QVERIFY(!m_model->m_groupDateTimer->isActive());
}

void KFileItemModelTest::testGroupDateTimerTimeout_data()
{
    QTest::addColumn<bool>("staleSnapshot");
    QTest::addColumn<bool>("emptyModel");
    QTest::newRow("current/populated") << false << false;
    QTest::newRow("stale/populated") << true << false;
    QTest::newRow("current/empty") << false << true;
    QTest::newRow("stale/empty") << true << true;
}

void KFileItemModelTest::testGroupDateTimerTimeout()
{
    QFETCH(bool, staleSnapshot);
    QFETCH(bool, emptyModel);
    m_model->setGroupedSorting(true);
    m_model->setGroupRole("modificationtime");
    const QDate today = QDate::currentDate();
    if (!emptyModel) {
        insertGroupingItems({{QStringLiteral("a"), 0, today.addDays(-1)}});
    }
    const QDate snapshot = staleSnapshot ? today.addDays(-1) : today;
    setGroupingSnapshot(snapshot);
    QSignalSpy sortingFinishedSpy(m_model, &KFileItemModel::sortingFinished);

    // Simulate expiration after a suspend or an hourly date check.
    m_model->m_groupDateTimer->stop();
    QVERIFY(QMetaObject::invokeMethod(m_model->m_groupDateTimer, "timeout", Qt::DirectConnection));
    if (staleSnapshot && !emptyModel) {
        QVERIFY(m_model->m_resortAllItemsTimer->isActive());
        QCOMPARE(m_model->m_groupDate, snapshot); // Keep the snapshot until the deferred resort.
        QTRY_COMPARE(sortingFinishedSpy.count(), 1);
        QCOMPARE(m_model->m_groupDate, today);
    } else {
        QVERIFY(!m_model->m_resortAllItemsTimer->isActive());
        QVERIFY(sortingFinishedSpy.isEmpty());
    }
    QVERIFY(m_model->m_groupDateTimer->isActive());
    QVERIFY(m_model->m_groupDateTimer->remainingTime() > 0);
    QVERIFY(m_model->m_groupDateTimer->interval() <= 60 * 60 * 1000);
}

void KFileItemModelTest::testDateGroupsAtMidnight_data()
{
    QTest::addColumn<QByteArray>("role");
    QTest::addColumn<bool>("cacheHeaders");
    for (const QByteArray &role : {QByteArray("modificationtime"), QByteArray("creationtime"), QByteArray("accesstime"), QByteArray("deletiontime")}) {
        QTest::newRow(qPrintable(QString::fromLatin1(role) + QStringLiteral("/uncached"))) << role << false;
        QTest::newRow(qPrintable(QString::fromLatin1(role) + QStringLiteral("/cached"))) << role << true;
    }
}

void KFileItemModelTest::testDateGroupsAtMidnight()
{
    QFETCH(QByteArray, role);
    QFETCH(bool, cacheHeaders);
    const QDate today = QDate::currentDate();
    const QDate yesterday = today.addDays(-1);
    m_model->setGroupedSorting(true);
    m_model->setGroupRole(role);
    insertGroupingItems({{QStringLiteral("a"), 0, yesterday}, {QStringLiteral("b"), 0, yesterday}});
    setGroupingSnapshot(yesterday, cacheHeaders);
    const QString expectedName = yesterday.month() == today.month() && yesterday.year() == today.year()
        ? QStringLiteral("Yesterday")
        : QLocale().toString(yesterday, QStringLiteral("'Yesterday' (MMMM, yyyy)"));
    const ItemGroups expectedGroups{{0, expectedName}};
    QSignalSpy groupsChangedSpy(m_model, &KFileItemModel::groupsChanged);
    QSignalSpy sortingFinishedSpy(m_model, &KFileItemModel::sortingFinished);
    QSignalSpy itemsMovedSpy(m_model, &KFileItemModel::itemsMoved);
    QCOMPARE(m_model->groups(), (ItemGroups{{0, QStringLiteral("Today")}}));
    QVERIFY(!m_model->m_resortAllItemsTimer->isActive());
    // Trigger the actual timer path without waiting for wall-clock midnight.
    m_model->m_groupDateTimer->start(0);
    QTRY_COMPARE(m_model->groups(), expectedGroups);
    QVERIFY(!groupsChangedSpy.isEmpty());
    QCOMPARE(sortingFinishedSpy.count(), 1);
    QVERIFY(itemsMovedSpy.isEmpty());
    QCOMPARE(m_model->m_groupDate, today);
    QVERIFY(m_model->m_groupDateTimer->isActive());
    QVERIFY(m_model->m_groupDateTimer->remainingTime() > 0);
}

void KFileItemModelTest::testDateGroupsMergeAtMidnight()
{
    const QDate today = QDate::currentDate();
    const QDate oldMonth = QDate(today.year(), today.month(), 1).addMonths(-3);
    m_model->setGroupedSorting(true);
    m_model->setGroupRole("modificationtime");
    insertGroupingItems({{QStringLiteral("a"), 0, oldMonth.addDays(1)}, {QStringLiteral("b"), 0, oldMonth}});
    // Simulate a model whose snapshot predates a day boundary (or a longer suspension).
    setGroupingSnapshot(oldMonth, false);
    m_model->sort(m_model->m_itemData.begin(), m_model->m_itemData.end());
    m_model->m_items.clear();
    QCOMPARE(itemsInModel(), (QStringList{"b", "a"}));
    QCOMPARE(m_model->groups(), (ItemGroups{{0, QStringLiteral("Today")}, {1, QStringLiteral("In the Future")}}));
    QSignalSpy itemsMovedSpy(m_model, &KFileItemModel::itemsMoved);
    QSignalSpy sortingFinishedSpy(m_model, &KFileItemModel::sortingFinished);
    m_model->m_groupDateTimer->start(0);
    QTRY_COMPARE(itemsInModel(), (QStringList{"a", "b"}));
    QCOMPARE(m_model->groups(), (ItemGroups{{0, monthGroupName(oldMonth)}}));
    QCOMPARE(itemsMovedSpy.count(), 1);
    QCOMPARE(sortingFinishedSpy.count(), 1);
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testDateGroupsDuringUpdates_data()
{
    QTest::addColumn<GroupingUpdate>("update");
    QTest::addColumn<int>("referenceAge");
    QTest::addColumn<GroupingItem>("replacement");
    QTest::addColumn<QStringList>("expectedItems");
    QTest::addColumn<ItemGroups>("expectedGroups");
    const QDate today = QDate::currentDate();
    const QString oldMonth = monthGroupName(QDate(2020, 3, 1));
    for (const int age : {9, 61}) {
        QTest::newRow(qPrintable(QStringLiteral("insert/%1-days").arg(age)))
            << GroupingUpdate::Insert << age << GroupingItem{QStringLiteral("c"), 0, today} << QStringList{"a", "b", "c"}
            << ItemGroups{{0, oldMonth}, {2, QStringLiteral("Today")}};
        QTest::newRow(qPrintable(QStringLiteral("refresh/%1-days").arg(age)))
            << GroupingUpdate::Refresh << age << GroupingItem{QStringLiteral("a"), 0, today} << QStringList{"b", "a"}
            << ItemGroups{{0, oldMonth}, {1, QStringLiteral("Today")}};
        QTest::newRow(qPrintable(QStringLiteral("refresh-then-remove/%1-days").arg(age)))
            << GroupingUpdate::RefreshAndRemove << age << GroupingItem{QStringLiteral("a"), 0, today} << QStringList{"a"}
            << ItemGroups{{0, QStringLiteral("Today")}};
    }
}

void KFileItemModelTest::testDateGroupsDuringUpdates()
{
    QFETCH(GroupingUpdate, update);
    QFETCH(int, referenceAge);
    QFETCH(GroupingItem, replacement);
    QFETCH(QStringList, expectedItems);
    QFETCH(ItemGroups, expectedGroups);
    const QDate today = QDate::currentDate();
    m_model->setGroupedSorting(true);
    m_model->setGroupRole("modificationtime");
    insertGroupingItems({{QStringLiteral("a")}, {QStringLiteral("b")}});
    setGroupingSnapshot(today.addDays(-referenceAge));
    if (update == GroupingUpdate::Insert) {
        insertGroupingItems({replacement});
    } else {
        m_model->slotRefreshItems({{groupingItem({QStringLiteral("a")}), groupingItem(replacement)}});
        if (update == GroupingUpdate::RefreshAndRemove) {
            m_model->slotItemsDeleted({groupingItem({QStringLiteral("b")})});
        }
    }
    // Updates before the timeout keep using the common date snapshot.
    QCOMPARE(m_model->m_groupDate, today.addDays(-referenceAge));
    m_model->m_groupDateTimer->start(0);
    QTRY_COMPARE(itemsInModel(), expectedItems);
    QTRY_COMPARE(m_model->groups(), expectedGroups);
    QVERIFY(m_model->isConsistent());
}

void KFileItemModelTest::testSortingCompletion_data()
{
    QTest::addColumn<GroupingItems>("items");
    QTest::addColumn<GroupingItem>("replacement");
    QTest::addColumn<GroupingUpdate>("update");
    QTest::addColumn<QString>("filter");
    QTest::addColumn<bool>("staleSnapshot");
    QTest::addColumn<QStringList>("expectedItems");
    QTest::addColumn<ItemGroups>("expectedGroups");
    const GroupingItems items{{QStringLiteral("a")}, {QStringLiteral("b")}};
    const GroupingItem renamed{QStringLiteral("z")};
    const ItemGroups monthGroup{{0, monthGroupName(QDate(2020, 3, 1))}};
    QTest::newRow("rename/current") << items << renamed << GroupingUpdate::Refresh << QString() << false << QStringList{"b", "z"} << monthGroup;
    QTest::newRow("rename/stale") << items << renamed << GroupingUpdate::Refresh << QString() << true << QStringList{"b", "z"} << monthGroup;
    QTest::newRow("unchanged-sort-roles") << items << GroupingItem{QStringLiteral("a"), 7} << GroupingUpdate::Refresh << QString() << true
                                          << QStringList{"a", "b"} << monthGroup;
    QTest::newRow("insert") << items << renamed << GroupingUpdate::Insert << QString() << true << QStringList{"a", "b", "z"} << monthGroup;
    QTest::newRow("rename-out-of-filter") << items << renamed << GroupingUpdate::Refresh << QStringLiteral("[ab]") << true << QStringList{"b"} << monthGroup;
    QTest::newRow("rename-last-item-out-of-filter") << GroupingItems{{QStringLiteral("a")}} << renamed << GroupingUpdate::Refresh << QStringLiteral("[ab]")
                                                    << true << QStringList() << ItemGroups();
    QTest::newRow("refresh-then-remove") << items << GroupingItem{QStringLiteral("a"), 0, QDate::currentDate()} << GroupingUpdate::RefreshAndRemove << QString()
                                         << true << QStringList{"a"} << ItemGroups{{0, QStringLiteral("Today")}};
}

void KFileItemModelTest::testSortingCompletion()
{
    QFETCH(GroupingItems, items);
    QFETCH(GroupingItem, replacement);
    QFETCH(GroupingUpdate, update);
    QFETCH(QString, filter);
    QFETCH(bool, staleSnapshot);
    QFETCH(QStringList, expectedItems);
    QFETCH(ItemGroups, expectedGroups);
    m_model->setNameFilter(filter);
    m_model->setGroupedSorting(true);
    m_model->setGroupRole("modificationtime");
    insertGroupingItems(items);
    for (int i = 0; i < m_model->count(); ++i) {
        m_model->data(i);
    }
    const QDate today = QDate::currentDate();
    setGroupingSnapshot(staleSnapshot ? today.addDays(-1) : today);
    if (staleSnapshot) {
        // Let midnight request one deferred resort, then update before that resort runs.
        QVERIFY(QMetaObject::invokeMethod(m_model->m_groupDateTimer, "timeout", Qt::DirectConnection));
    }
    int completionCount = 0;
    QStringList notifiedItems;
    ItemGroups notifiedGroups;
    const auto connection = connect(m_model, &KFileItemModel::sortingFinished, this, [&]() {
        if (completionCount++ == 0) {
            // Record what a one-shot consumer observes, whether completion is synchronous or delayed.
            notifiedItems = itemsInModel();
            notifiedGroups = m_model->groups();
        }
    });
    const auto disconnectObserver = qScopeGuard([connection]() {
        disconnect(connection);
    });
    if (update == GroupingUpdate::Insert) {
        insertGroupingItems({replacement});
    } else {
        m_model->slotRefreshItems({{groupingItem(items.first()), groupingItem(replacement)}});
        if (update == GroupingUpdate::RefreshAndRemove) {
            m_model->slotItemsDeleted({groupingItem(items.last())});
        }
    }
    QTRY_VERIFY(completionCount > 0);
    QCOMPARE(completionCount, 1);
    QCOMPARE(notifiedItems, expectedItems);
    QCOMPARE(notifiedGroups, expectedGroups);
    QCOMPARE(itemsInModel(), expectedItems);
    QCOMPARE(m_model->groups(), expectedGroups);
    QVERIFY(m_model->isConsistent());
}

QTEST_MAIN(KFileItemModelTest)

#include "kfileitemmodeltest.moc"
