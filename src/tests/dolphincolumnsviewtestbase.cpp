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

#include <QCoreApplication>
#include <QDir>
#include <QKeyEvent>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

void DolphinColumnsViewTestBase::init()
{
    QCOMPARE(QGuiApplication::keyboardModifiers(), Qt::NoModifier);
    resetSettings();
    m_testDir = new TestDir();

    m_testDir->createDir("alpha");
    m_testDir->createDir("alpha/alpha-child");
    m_testDir->createFile("alpha/alpha-child/deep-file.txt");
    m_testDir->createFile("alpha/file1.txt");
    m_testDir->createFile("alpha/file2.txt");
    m_testDir->createDir("beta");
    m_testDir->createFile("beta/beta-file.txt");
    m_testDir->createDir("gamma");
    m_testDir->createFile("single-file.txt");

    m_view = new DolphinColumnsView(m_testDir->url(), nullptr, DolphinView::ColumnsView);
    m_view->setPreviewsShown(false);
    m_view->resize(800, 400);

    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view));

    waitForStableState();
}

void DolphinColumnsViewTestBase::cleanup()
{
    // Qt keeps the modifiers of the last key or mouse event until a modifier key is released
    if (m_view) {
        for (const auto &[modifier, key] : {std::pair{Qt::ControlModifier, Qt::Key_Control}, std::pair{Qt::ShiftModifier, Qt::Key_Shift}}) {
            if (QGuiApplication::keyboardModifiers() & modifier) {
                QTest::keyRelease(m_view, key);
            }
        }
        QVERIFY(QTest::qWaitFor([this] {
            return !isLoading();
        }));
    }

    delete m_view;
    m_view = nullptr;
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    delete m_testDir;
    m_testDir = nullptr;

    resetSettings();
}

bool DolphinColumnsViewTestBase::isLoading() const
{
    for (int i = 0; i < m_view->columnCount(); ++i) {
        if (m_view->columnAt(i)->isLoading()) {
            return true;
        }
    }
    return false;
}

void DolphinColumnsViewTestBase::resetSettings()
{
    // Every test starts from the default settings, whatever the one before it changed.
    for (KCoreConfigSkeleton *settings : std::initializer_list<KCoreConfigSkeleton *>{ColumnsModeSettings::self(),
                                                                                      IconsModeSettings::self(),
                                                                                      DetailsModeSettings::self(),
                                                                                      GeneralSettings::self()}) {
        settings->setDefaults();
        settings->save();
    }
    // A sort or group role set on the view is saved to the global view properties.
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/view_properties")).removeRecursively();
}

int DolphinColumnsViewTestBase::indexOfName(const DolphinColumnPane *pane, const QString &name)
{
    for (int i = 0; i < pane->model()->count(); ++i) {
        if (pane->model()->fileItem(i).name() == name) {
            return i;
        }
    }
    return -1;
}

QUrl DolphinColumnsViewTestBase::urlOf(const QString &relativePath) const
{
    return QUrl::fromLocalFile(m_testDir->path() + QLatin1Char('/') + relativePath);
}

void DolphinColumnsViewTestBase::clickItem(DolphinColumnPane *pane, int index)
{
    m_view->handleMouseButtonPressed(pane, index, Qt::LeftButton);
    m_view->handleMouseButtonReleased(pane, index);
}

void DolphinColumnsViewTestBase::waitForStableState()
{
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnCount() >= 1, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->columnAt(0)->model()->count() > 0, 5000);

    // Wait for any pending directory loads to complete
    QSignalSpy loadSpy(m_view, &DolphinView::directoryLoadingCompleted);
    QTRY_VERIFY_WITH_TIMEOUT(loadSpy.count() > 0 || m_view->columnAt(0)->model()->count() > 0, 5000);
}

void DolphinColumnsViewTestBase::navigateRight()
{
    const int activeBefore = m_view->activeColumnIndex();
    QSignalSpy loadSpy(m_view, &DolphinView::directoryLoadingCompleted);

    sendKeyToActivePane(Qt::Key_Right);

    // Wait for active column to change
    QTRY_VERIFY_WITH_TIMEOUT(m_view->activeColumnIndex() > activeBefore, 5000);

    // Wait for the child column's directory to finish loading
    auto *childPane = m_view->columnAt(m_view->activeColumnIndex());
    if (childPane && childPane->model()->count() == 0) {
        QTRY_VERIFY_WITH_TIMEOUT(loadSpy.count() > 0 || childPane->model()->count() > 0, 5000);
    }
}

void DolphinColumnsViewTestBase::navigateLeft()
{
    const int activeBefore = m_view->activeColumnIndex();
    sendKeyToActivePane(Qt::Key_Left);
    QTRY_VERIFY_WITH_TIMEOUT(m_view->activeColumnIndex() < activeBefore || activeBefore == 0, 5000);
}

void DolphinColumnsViewTestBase::selectItemInColumn(int columnIndex, const QString &name)
{
    auto *pane = m_view->columnAt(columnIndex);
    QVERIFY2(pane, qPrintable(QStringLiteral("Column %1 does not exist").arg(columnIndex)));

    QTRY_VERIFY2_WITH_TIMEOUT(indexOfName(pane, name) >= 0, qPrintable(QStringLiteral("Item '%1' not found in column %2").arg(name).arg(columnIndex)), 5000);
    const int index = indexOfName(pane, name);
    auto *selectionManager = pane->controller()->selectionManager();
    // As KItemListController does for a click or an arrow key.
    selectionManager->setCurrentItem(index);
    selectionManager->clearSelection();
    selectionManager->setSelected(index, 1, KItemListSelectionManager::Select);
    QTRY_VERIFY_WITH_TIMEOUT(selectionManager->isSelected(index), 5000);
}

void DolphinColumnsViewTestBase::activateColumn(int index)
{
    QVERIFY(index >= 0 && index < m_view->columnCount());
    m_view->setActiveColumn(index);
    QTRY_COMPARE_WITH_TIMEOUT(m_view->activeColumnIndex(), index, 5000);
}

void DolphinColumnsViewTestBase::sendKeyToActivePane(Qt::Key key, Qt::KeyboardModifiers mod)
{
    auto *pane = m_view->columnAt(m_view->activeColumnIndex());
    QVERIFY(pane);
    QKeyEvent press(QEvent::KeyPress, key, mod);
    QCoreApplication::sendEvent(pane->container()->viewport(), &press);
    QCoreApplication::processEvents();
}

#include "moc_dolphincolumnsviewtestbase.cpp"
