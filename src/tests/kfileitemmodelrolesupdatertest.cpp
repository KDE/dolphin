/*
 * SPDX-FileCopyrightText: 2026 Méven Car <meven@kde.org>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kitemviews/kfileitemmodelrolesupdater.h"
#include "dolphin_contentdisplaysettings.h"
#include "kitemviews/kfileitemmodel.h"
#include "testdir.h"

#include <KIO/PreviewJob>
#include <KSambaShare>

#include <QMimeDatabase>
#include <QScopeGuard>
#include <QTimer>

#include <QSignalSpy>
#include <QTest>

#ifndef Q_OS_WIN
#include <sys/stat.h>
#endif

#include "kitemviews/private/kdirectorycontentscounterworker.h"
#include "testenvironment.h"

class KFileItemModelRolesUpdaterTest : public QObject
{
    Q_OBJECT

public:
    static void initMain()
    {
        TestEnvironment::isolate();
    }

private Q_SLOTS:
    void testSharesChangedUpdatesOverlays();
    void testVersionOnlyChangesDoNotScheduleRoleResolution();
    void testDirectoryContentsCounterWorkerDoesNotChangeCwd();
    void testDirectoryContentsCounterWorkerTotals_data();
    void testDirectoryContentsCounterWorkerTotals();
    void testDirectoryContentsCounterWorkerMissingFolder();
    void testAFileThatKeepsChangingGetsItsPreviewOnceItIsQuiet();
    void testFolderItemCountFollowsHiddenFiles_data();
    void testFolderItemCountFollowsHiddenFiles();
    void testTypeFromContentReachesTheItem();
};

void KFileItemModelRolesUpdaterTest::testTypeFromContentReachesTheItem()
{
    // A file whose name gives no type gets the type of its content, its icon and its "type" role.
    TestDir testDir;
    testDir.createFile(QStringLiteral("noExtension"), QByteArray("%PDF-1.4\n"));

    KFileItemModel model;
    KFileItemModelRolesUpdater updater(&model);
    updater.setRoles({"text", "type"});
    QSignalSpy loadingCompletedSpy(&model, &KFileItemModel::directoryLoadingCompleted);
    model.loadDirectory(testDir.url());
    QVERIFY(loadingCompletedSpy.wait());
    QCOMPARE(model.count(), 1);
    updater.setVisibleIndexRange(0, 1);

    QTRY_VERIFY(model.fileItem(0).isMimeTypeKnown());
    QCOMPARE(model.fileItem(0).currentMimeType().name(), QStringLiteral("application/pdf"));
    const QMimeType pdf = QMimeDatabase().mimeTypeForName(QStringLiteral("application/pdf"));
    QTRY_COMPARE(model.data(0).value("iconName").toString(), pdf.iconName());
    QTRY_COMPARE(model.data(0).value("type").toString(), pdf.comment());
}

void KFileItemModelRolesUpdaterTest::testSharesChangedUpdatesOverlays()
{
#ifdef Q_OS_WIN
    QSKIP("KFileItem::overlays() does not look at the samba shares on Windows");
#endif
    TestDir testDir;
    testDir.createDir(QStringLiteral("folder"));

    KFileItemModel model;
    KFileItemModelRolesUpdater updater(&model);
    updater.setRoles({"text", "type"});
    QSignalSpy loadingCompletedSpy(&model, &KFileItemModel::directoryLoadingCompleted);
    model.loadDirectory(testDir.url());
    QVERIFY(loadingCompletedSpy.wait());
    QCOMPARE(model.count(), 1);
    updater.setVisibleIndexRange(0, 1);
    // rolesData() resolved the folder, which connects to KSambaShare.
    QTRY_VERIFY(model.data(0).contains("type"));

    // An overlay that KSambaShare no longer reports, written without the updater seeing it.
    SmallHash data = model.data(0);
    data.insert("iconOverlays", QStringList{QStringLiteral("emblem-shared")});
    model.blockSignals(true);
    model.setData(0, data);
    model.blockSignals(false);

    KSambaShare *const shares = KSambaShare::instance();
    Q_EMIT shares->changed();
    QTRY_VERIFY(!model.data(0).value("iconOverlays").toStringList().contains(QStringLiteral("emblem-shared")));
}

void KFileItemModelRolesUpdaterTest::testVersionOnlyChangesDoNotScheduleRoleResolution()
{
    TestDir testDir;
    testDir.createFile(QStringLiteral("file.txt"));

    KFileItemModel model;
    QSignalSpy loadingCompletedSpy(&model, &KFileItemModel::directoryLoadingCompleted);
    model.loadDirectory(testDir.url());
    QVERIFY(loadingCompletedSpy.wait());
    QCOMPARE(model.count(), 1);

    KFileItemModelRolesUpdater updater(&model);
    QVERIFY(updater.m_pendingIndexes.isEmpty());

    SmallHash versionData;
    versionData.insert("version", QStringLiteral("1"));
    QVERIFY(model.setData(0, versionData));
    QVERIFY(updater.m_pendingIndexes.isEmpty());
    QVERIFY(updater.m_changedItems.isEmpty());

    SmallHash nonVersionData;
    nonVersionData.insert("iconName", QStringLiteral("text-x-generic"));
    QVERIFY(model.setData(0, nonVersionData));
    QVERIFY(!updater.m_pendingIndexes.isEmpty());
}

void KFileItemModelRolesUpdaterTest::testAFileThatKeepsChangingGetsItsPreviewOnceItIsQuiet()
{
#ifdef Q_OS_WIN
    QSKIP("QFileSystemWatcher cannot watch temp directories on Windows CI (access denied).");
#endif
    // A file that is being downloaded changes about every 500 ms. Its preview used to be
    // generated again for each change, which kept a worker busy for the whole download. Another
    // file that changes once in the meantime still gets its preview at once.
    TestDir testDir;
    testDir.createFile(QStringLiteral("growing.txt"), "start\n");
    testDir.createFile(QStringLiteral("other.txt"), "other\n");

    KFileItemModel model;
    model.setRoles({"text", "size"});
    KFileItemModelRolesUpdater updater(&model);
    updater.setEnabledPlugins(KIO::PreviewJob::availablePlugins());
    updater.setIconSize(QSize(128, 128));
    updater.setPreviewsShown(true);
    // Leaves a slow CI machine several seconds to preview other.txt below.
    updater.m_changedItemQuietTime = std::chrono::seconds(10);
    QSignalSpy loadingCompletedSpy(&model, &KFileItemModel::directoryLoadingCompleted);
    model.loadDirectory(testDir.url());
    QVERIFY(loadingCompletedSpy.wait());
    QCOMPARE(model.count(), 2);
    updater.setVisibleIndexRange(0, model.count());
    QTRY_VERIFY(model.data(model.index(QUrl::fromLocalFile(testDir.path() + QStringLiteral("/growing.txt")))).contains("iconPixmap"));
    QTRY_VERIFY(model.data(model.index(QUrl::fromLocalFile(testDir.path() + QStringLiteral("/other.txt")))).contains("iconPixmap"));

    QHash<QString, int> previews;
    QHash<QString, int> sizeReports;
    connect(&model, &KFileItemModel::itemsChanged, this, [&](const KItemRangeList &ranges, const QSet<QByteArray> &roles) {
        for (const KItemRange &range : ranges) {
            for (int i = range.index; i < range.index + range.count; ++i) {
                if (roles.contains("iconPixmap")) {
                    ++previews[model.fileItem(i).name()];
                }
                if (roles.contains("size")) {
                    ++sizeReports[model.fileItem(i).name()];
                }
            }
        }
    });

    QFile growing(testDir.path() + QStringLiteral("/growing.txt"));
    QVERIFY(growing.open(QIODevice::Append));
    QTimer writer;
    writer.setInterval(100);
    connect(&writer, &QTimer::timeout, this, [&growing]() {
        growing.write("more data\n");
        growing.flush();
    });
    writer.start();
    QTRY_VERIFY_WITH_TIMEOUT(sizeReports.value(QStringLiteral("growing.txt")) >= 3, 10000);
    // The preview of the first change, so that no preview job is running when other.txt changes.
    QTRY_COMPARE_WITH_TIMEOUT(previews.value(QStringLiteral("growing.txt")), 1, 10000);

    QFile other(testDir.path() + QStringLiteral("/other.txt"));
    QVERIFY(other.open(QIODevice::Append));
    other.write("changed once\n");
    other.close();
    // Shorter than the quiet time, so a preview held back until other.txt is quiet comes too late.
    QTRY_COMPARE_WITH_TIMEOUT(previews.value(QStringLiteral("other.txt")), 1, 8000);

    const int reportsBefore = sizeReports.value(QStringLiteral("growing.txt"));
    QTRY_VERIFY_WITH_TIMEOUT(sizeReports.value(QStringLiteral("growing.txt")) >= reportsBefore + 3, 10000);
    writer.stop();
    // The first change is resolved at once, the others wait until the file is quiet.
    QVERIFY2(previews.value(QStringLiteral("growing.txt")) <= 1, qPrintable(QString::number(previews.value(QStringLiteral("growing.txt")))));
    const int whileWriting = previews.value(QStringLiteral("growing.txt"));
    QTRY_COMPARE_WITH_TIMEOUT(previews.value(QStringLiteral("growing.txt")), whileWriting + 1, 15000);
}

void KFileItemModelRolesUpdaterTest::testFolderItemCountFollowsHiddenFiles_data()
{
    QTest::addColumn<bool>("showHiddenFiles");
    QTest::addColumn<int>("expectedCount");

    QTest::newRow("hidden files shown") << true << 3;
    QTest::newRow("hidden files not shown") << false << 1;
}

void KFileItemModelRolesUpdaterTest::testFolderItemCountFollowsHiddenFiles()
{
    // With "Show number of items", a folder shows how many items it holds. The hidden items
    // count only when the view shows hidden files, see BUG 528198.
    QFETCH(bool, showHiddenFiles);
    QFETCH(int, expectedCount);

    const auto previousMode = ContentDisplaySettings::directorySizeMode();
    ContentDisplaySettings::setDirectorySizeMode(ContentDisplaySettings::EnumDirectorySizeMode::ContentCount);
    const auto restoreMode = qScopeGuard([previousMode] {
        ContentDisplaySettings::setDirectorySizeMode(previousMode);
    });

    TestDir testDir;
    testDir.createFile(QStringLiteral("folder/visible.txt"));
    testDir.createFile(QStringLiteral("folder/.hidden.txt"));
    testDir.createDir(QStringLiteral("folder/.hiddenfolder"));

    KFileItemModel model;
    model.setShowHiddenFiles(showHiddenFiles);
    KFileItemModelRolesUpdater updater(&model);
    updater.setRoles({"text", "size"});
    QSignalSpy loadingCompletedSpy(&model, &KFileItemModel::directoryLoadingCompleted);
    model.loadDirectory(testDir.url());
    QVERIFY(loadingCompletedSpy.wait());
    QCOMPARE(model.count(), 1);
    updater.setVisibleIndexRange(0, 1);

    QTRY_COMPARE(model.data(0).value("count").toInt(), expectedCount);
}

void KFileItemModelRolesUpdaterTest::testDirectoryContentsCounterWorkerDoesNotChangeCwd()
{
#ifdef Q_OS_WIN
    QSKIP("the walker is not used on Windows");
#endif
    TestDir testDir;
    testDir.createDir(QStringLiteral("dir1/dir2/dir3"));
    testDir.createFile(QStringLiteral("dir1/dir2/dir3/file1.txt"), "content1");
    testDir.createFile(QStringLiteral("dir1/file2.txt"), "content2");

    const QString initialCwd = QDir::currentPath();

    KDirectoryContentsCounterWorker worker;
    QSignalSpy resultSpy(&worker, &KDirectoryContentsCounterWorker::result);
    QSignalSpy intermediateSpy(&worker, &KDirectoryContentsCounterWorker::intermediateResult);

    QString intermediateCwd;
    connect(&worker, &KDirectoryContentsCounterWorker::intermediateResult, this, [&intermediateCwd]() {
        intermediateCwd = QDir::currentPath();
    });

    worker.countDirectoryContents(testDir.url().toLocalFile(), KDirectoryContentsCounterWorker::NoOptions, 10);

    QCOMPARE(resultSpy.count(), 1);
    const QList<QVariant> arguments = resultSpy.takeFirst();
    QCOMPARE(arguments.at(1).toInt(), 1); // 1 item directly inside testDir (dir1)
    if (!intermediateCwd.isEmpty()) {
        QCOMPARE(intermediateCwd, initialCwd);
    }
    QCOMPARE(QDir::currentPath(), initialCwd);
}

void KFileItemModelRolesUpdaterTest::testDirectoryContentsCounterWorkerTotals_data()
{
    QTest::addColumn<bool>("countHiddenFiles");
    QTest::addColumn<int>("maxRecursiveLevel");
    QTest::addColumn<int>("expectedCount");
    QTest::addColumn<QStringList>("sizedFiles");

    // a, .git, link, top.txt and empty are visible, .hidden and .hiddenfile are not
    const QStringList visible{QStringLiteral("a/f1"),
                              QStringLiteral("a/b/f2"),
                              QStringLiteral("a/b/c/f3"),
                              QStringLiteral(".git/f5"),
                              QStringLiteral("top.txt")};
    QTest::newRow("visible only") << false << 10 << 5 << visible;
    QTest::newRow("hidden too") << true << 10 << 7 << (visible + QStringList{QStringLiteral(".hidden/f4"), QStringLiteral(".hiddenfile")});
    // a and .git are entered, a/b is not
    QTest::newRow("one level") << false << 1 << 5 << QStringList{QStringLiteral("a/f1"), QStringLiteral(".git/f5"), QStringLiteral("top.txt")};
}

void KFileItemModelRolesUpdaterTest::testDirectoryContentsCounterWorkerTotals()
{
#ifdef Q_OS_WIN
    QSKIP("the walker is not used on Windows");
#else
    QFETCH(bool, countHiddenFiles);
    QFETCH(int, maxRecursiveLevel);
    QFETCH(int, expectedCount);
    QFETCH(QStringList, sizedFiles);

    TestDir testDir;
    testDir.createFile(QStringLiteral("a/f1"), QByteArray(100, 'x'));
    testDir.createFile(QStringLiteral("a/b/f2"), QByteArray(200, 'x'));
    testDir.createFile(QStringLiteral("a/b/c/f3"), QByteArray(300, 'x'));
    testDir.createFile(QStringLiteral(".hidden/f4"), QByteArray(400, 'x'));
    testDir.createFile(QStringLiteral(".hiddenfile"), QByteArray(50, 'x'));
    testDir.createFile(QStringLiteral(".git/f5"), QByteArray(60, 'x'));
    testDir.createFile(QStringLiteral("top.txt"), QByteArray(10, 'x'));
    testDir.createFile(QStringLiteral("empty"), QByteArray());
    // a symlink is counted, its target is not added to the size
    QVERIFY(QFile::link(testDir.path() + QStringLiteral("/a/f1"), testDir.path() + QStringLiteral("/link")));

    // The size adds the files that use disk blocks. Some file systems, such as ZFS, report no
    // blocks for a file that was just written, so the expected size follows what lstat reports.
    long long expectedSize = 0;
    for (const QString &file : std::as_const(sizedFiles)) {
        struct stat st;
        QCOMPARE(::lstat(QFile::encodeName(testDir.path() + QLatin1Char('/') + file).constData(), &st), 0);
        if (st.st_blocks > 0) {
            expectedSize += st.st_size;
        }
    }

    KDirectoryContentsCounterWorker worker;
    QSignalSpy resultSpy(&worker, &KDirectoryContentsCounterWorker::result);
    const auto options = countHiddenFiles ? KDirectoryContentsCounterWorker::CountHiddenFiles : KDirectoryContentsCounterWorker::NoOptions;
    worker.countDirectoryContents(testDir.path(), options, maxRecursiveLevel);

    QCOMPARE(resultSpy.count(), 1);
    const QList<QVariant> arguments = resultSpy.takeFirst();
    QCOMPARE(arguments.at(1).toInt(), expectedCount);
    QCOMPARE(arguments.at(2).toLongLong(), expectedSize);
#endif
}

void KFileItemModelRolesUpdaterTest::testDirectoryContentsCounterWorkerMissingFolder()
{
#ifdef Q_OS_WIN
    QSKIP("the walker is not used on Windows");
#endif
    TestDir testDir;
    KDirectoryContentsCounterWorker worker;
    QSignalSpy resultSpy(&worker, &KDirectoryContentsCounterWorker::result);
    worker.countDirectoryContents(testDir.path() + QStringLiteral("/missing"), KDirectoryContentsCounterWorker::NoOptions, 10);

    QCOMPARE(resultSpy.count(), 1);
    const QList<QVariant> arguments = resultSpy.takeFirst();
    QCOMPARE(arguments.at(1).toInt(), -1);
    QCOMPARE(arguments.at(2).toLongLong(), -1LL);
}

QTEST_MAIN(KFileItemModelRolesUpdaterTest)

#include "kfileitemmodelrolesupdatertest.moc"
