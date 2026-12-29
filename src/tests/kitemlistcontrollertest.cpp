/*
 * SPDX-FileCopyrightText: 2012 Frank Reininghaus <frank78ac@googlemail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kitemviews/kitemlistcontroller.h"
#include "kitemviews/kfileitemlistview.h"
#include "kitemviews/kfileitemmodel.h"
#include "kitemviews/kitemlistcontainer.h"
#include "kitemviews/kitemlistgroupheader.h"
#include "kitemviews/kitemlistselectionmanager.h"
#include "kitemviews/private/kitemlistviewlayouter.h"
#include "testdir.h"
#include "testenvironment.h"

#include <QContextMenuEvent>
#include <QGraphicsSceneDragDropEvent>
#include <QGraphicsSceneMouseEvent>
#include <QMimeData>
#include <QProxyStyle>
#include <QSignalSpy>
#include <QTest>

/**
 * \class KItemListControllerTestStyle is a proxy style for testing the
 * KItemListController with different style hint options, e.g. single/double
 * click activation.
 */
class KItemListControllerTestStyle : public QProxyStyle
{
    Q_OBJECT
public:
    KItemListControllerTestStyle(QStyle *style)
        : QProxyStyle(nullptr)
        , m_activateItemOnSingleClick((bool)style->styleHint(SH_ItemView_ActivateItemOnSingleClick))
    {
    }

    void setActivateItemOnSingleClick(bool activateItemOnSingleClick)
    {
        m_activateItemOnSingleClick = activateItemOnSingleClick;
    }

    bool activateItemOnSingleClick() const
    {
        return m_activateItemOnSingleClick;
    }

    int styleHint(StyleHint hint, const QStyleOption *option = nullptr, const QWidget *widget = nullptr, QStyleHintReturn *returnData = nullptr) const override
    {
        switch (hint) {
        case QStyle::SH_ItemView_ActivateItemOnSingleClick:
            return (int)activateItemOnSingleClick();
        default:
            return QProxyStyle::styleHint(hint, option, widget, returnData);
        }
    }

private:
    bool m_activateItemOnSingleClick;
};

Q_DECLARE_METATYPE(KFileItemListView::ItemLayout)
Q_DECLARE_METATYPE(Qt::Orientation)
Q_DECLARE_METATYPE(KItemListController::SelectionBehavior)
Q_DECLARE_METATYPE(KItemSet)

class KItemListControllerTest : public QObject
{
    Q_OBJECT

public:
    static void initMain()
    {
        TestEnvironment::isolate();
    }

private Q_SLOTS:
    void initTestCase();
    void cleanupTestCase();

    void init();
    void cleanup();

    void testKeyboardNavigationMultiSelection_data();
    void testKeyboardNavigationMultiSelection();
    void testKeyboardNavigationSingleSelectionNoSelection_data();
    void testKeyboardNavigationSingleSelectionNoSelection();
    void testMouseClickActivation();
    void testRapidRightClickShowsItemContextMenu();
    void testKeyboardNavigationAfterMouseSelection();

    void testDragMoveHoverIdempotency();
    void testDragLeaveHoverCleanup();

    void testCollapsibleGroups();
    void testRestartingInlineRenameKeepsEditor();

    void testTypeControlKeysOnSearch();

private:
    /**
     * Make sure that the number of columns in the view is equal to \a count
     * by changing the geometry of the container.
     */
    void adjustGeometryForColumnCount(int count);
    void simulateMouseClickOnItem(int index);
    void simulateMouseClickOnGroupHeader(int firstItemIndex);
    void simulateDragMove(const QPointF &pos, QMimeData *mimeData);
    void simulateDragLeave(QMimeData *mimeData);

private:
    KFileItemListView *m_view;
    KItemListController *m_controller;
    KItemListSelectionManager *m_selectionManager;
    KFileItemModel *m_model;
    TestDir *m_testDir;
    KItemListContainer *m_container;
    KItemListControllerTestStyle *m_testStyle;
};

/**
 * This function initializes the member objects, creates the temporary files, and
 * shows the view on the screen on startup. This could also be done before every
 * single test, but this would make the time needed to run the test much larger.
 */
void KItemListControllerTest::initTestCase()
{
    qRegisterMetaType<KItemSet>("KItemSet");

    m_testDir = new TestDir();
    m_model = new KFileItemModel();
    m_view = new KFileItemListView();
    m_controller = new KItemListController(m_model, m_view, this);
    m_container = new KItemListContainer(m_controller);
#ifndef QT_NO_ACCESSIBILITY
    m_view->setAccessibleParentsObject(m_container);
#endif
    m_controller = m_container->controller();
    m_controller->setSelectionBehavior(KItemListController::MultiSelection);
    m_selectionManager = m_controller->selectionManager();
    m_testStyle = new KItemListControllerTestStyle(m_view->style());
    m_view->setStyle(m_testStyle);

    QStringList files;
    files << "a1"
          << "a2"
          << "a3"
          << "b1"
          << "c1"
          << "c2"
          << "c3"
          << "c4"
          << "c5"
          << "d1"
          << "d2"
          << "d3"
          << "d4"
          << "e"
          << "e 2"
          << "e 3"
          << "e 4"
          << "e 5"
          << "e 6"
          << "e 7";

    m_testDir->createFiles(files);
    m_model->loadDirectory(m_testDir->url());
    QSignalSpy spyDirectoryLoadingCompleted(m_model, &KFileItemModel::directoryLoadingCompleted);
    QVERIFY(spyDirectoryLoadingCompleted.wait());

    m_container->show();
#ifdef Q_OS_WIN
    if (!QTest::qWaitForWindowExposed(m_container)) {
        QSKIP("Window not exposed on Windows, probably running in a headless CI environment.");
    }
#else
    QVERIFY(QTest::qWaitForWindowExposed(m_container));
#endif
}

void KItemListControllerTest::cleanupTestCase()
{
    delete m_container;
    m_container = nullptr;

    delete m_testStyle;
    m_testStyle = nullptr;

    delete m_testDir;
    m_testDir = nullptr;
}

/** Before each test, the current item, selection, and item size are reset to the defaults. */
void KItemListControllerTest::init()
{
    m_selectionManager->setCurrentItem(0);
    QCOMPARE(m_selectionManager->currentItem(), 0);

    m_selectionManager->clearSelection();
    QVERIFY(!m_selectionManager->hasSelection());

    const QSizeF itemSize(50, 50);
    m_view->setItemSize(itemSize);
    QCOMPARE(m_view->itemSize(), itemSize);

    m_controller->setSelectionBehavior(KItemListController::MultiSelection);
    QCOMPARE(m_controller->selectionBehavior(), KItemListController::MultiSelection);
}

void KItemListControllerTest::cleanup()
{
    m_controller->setSelectionModeEnabled(false);
}

/**
 * \class KeyPress is a small helper struct that represents a key press event,
 * including the key and the keyboard modifiers.
 */
struct KeyPress {
    KeyPress(Qt::Key key, Qt::KeyboardModifiers modifier = Qt::NoModifier)
        : m_key(key)
        , m_modifier(modifier)
    {
    }

    Qt::Key m_key;
    Qt::KeyboardModifiers m_modifier;
};

/**
 * \class ViewState is a small helper struct that represents a certain state
 * of the view, including the current item, the selected items in MultiSelection
 * mode (in the other modes, the selection is either empty or equal to the
 * current item), and the information whether items were activated by the last
 * key press.
 */
struct ViewState {
    ViewState(int current, const KItemSet &selection, bool activated = false)
        : m_current(current)
        , m_selection(selection)
        , m_activated(activated)
    {
    }

    int m_current;
    KItemSet m_selection;
    bool m_activated;
};

// We have to define a typedef for the pair in order to make the test compile.
typedef std::pair<KeyPress, ViewState> keyPressViewStatePair;
Q_DECLARE_METATYPE(QList<keyPressViewStatePair>)

/**
 * This function tests all possible combinations of view layouts, layout direction,
 * and enabled/disabled groupings for different column counts, and
 * provides a list of key presses and the states that the view should be in
 * after the key press event.
 */
void KItemListControllerTest::testKeyboardNavigationMultiSelection_data()
{
    QTest::addColumn<KFileItemListView::ItemLayout>("layout");
    QTest::addColumn<Qt::Orientation>("scrollOrientation");
    QTest::addColumn<int>("columnCount");
    QTest::addColumn<bool>("groupingEnabled");
    QTest::addColumn<Qt::LayoutDirection>("layoutDirection");
    QTest::addColumn<bool>(
        "selectionModeEnabled"); // Don't confuse this with "selectionBehaviour". This is about changing controls for users to help multi-selecting.
    QTest::addColumn<QList<std::pair<KeyPress, ViewState>>>("testList");

    QList<KFileItemListView::ItemLayout> layoutList;
    QHash<KFileItemListView::ItemLayout, QString> layoutNames;
    layoutList.append(KFileItemListView::IconsLayout);
    layoutNames[KFileItemListView::IconsLayout] = "Icons";
    layoutList.append(KFileItemListView::CompactLayout);
    layoutNames[KFileItemListView::CompactLayout] = "Compact";
    layoutList.append(KFileItemListView::DetailsLayout);
    layoutNames[KFileItemListView::DetailsLayout] = "Details";

    QList<bool> groupingEnabledList;
    QHash<bool, QString> groupingEnabledNames;
    groupingEnabledList.append(false);
    groupingEnabledNames[false] = "ungrouped";
    groupingEnabledList.append(true);
    groupingEnabledNames[true] = "grouping enabled";

    QList<Qt::LayoutDirection> layoutDirectionList;
    QHash<Qt::LayoutDirection, QString> layoutDirectionNames;
    layoutDirectionList.append(Qt::LeftToRight);
    layoutDirectionNames[Qt::LeftToRight] = "Left-to-Right LayoutDirection";
    layoutDirectionList.append(Qt::RightToLeft);
    layoutDirectionNames[Qt::RightToLeft] = "Right-to-Left LayoutDirection";

    bool selectionModeEnabled = false; // For most tests this is kept disabled because it is not really affected by all the other test conditions.
                                       // We only enable it for a few separate tests at the end.

    for (const KFileItemListView::ItemLayout &layout : layoutList) {
        // The following settings depend on the layout.
        // Note that 'columns' are actually 'rows' in
        // Compact layout.
        Qt::Orientation scrollOrientation;
        QList<int> columnCountList;
        Qt::Key nextItemKey = Qt::Key_Right;
        Qt::Key previousItemKey = Qt::Key_Right;
        Qt::Key nextRowKey = Qt::Key_Right;
        Qt::Key previousRowKey = Qt::Key_Right;

        switch (layout) {
        case KFileItemListView::IconsLayout:
            scrollOrientation = Qt::Vertical;
            columnCountList << 1 << 3 << 5;
            nextItemKey = Qt::Key_Right;
            previousItemKey = Qt::Key_Left;
            nextRowKey = Qt::Key_Down;
            previousRowKey = Qt::Key_Up;
            break;
        case KFileItemListView::CompactLayout:
            scrollOrientation = Qt::Horizontal;
            columnCountList << 1 << 3 << 5;
            nextItemKey = Qt::Key_Down;
            previousItemKey = Qt::Key_Up;
            nextRowKey = Qt::Key_Right;
            previousRowKey = Qt::Key_Left;
            break;
        case KFileItemListView::DetailsLayout:
            scrollOrientation = Qt::Vertical;
            columnCountList << 1;
            nextItemKey = Qt::Key_Down;
            previousItemKey = Qt::Key_Up;
            nextRowKey = Qt::Key_Down;
            previousRowKey = Qt::Key_Up;
            break;
        }
        for (auto layoutDirection : std::as_const(layoutDirectionList)) {
            if (layoutDirection == Qt::RightToLeft) {
                switch (layout) {
                case KFileItemListView::IconsLayout:
                    std::swap(nextItemKey, previousItemKey);
                    break;
                case KFileItemListView::CompactLayout:
                    std::swap(nextRowKey, previousRowKey);
                    break;
                default:
                    break;
                }
            }
            for (int columnCount : std::as_const(columnCountList)) {
                for (bool groupingEnabled : std::as_const(groupingEnabledList)) {
                    QList<std::pair<KeyPress, ViewState>> testList;

                    // First, key presses which should have the same effect
                    // for any layout and any number of columns.
                    testList << std::make_pair(KeyPress(nextItemKey), ViewState(1, KItemSet() << 1))
                             << std::make_pair(KeyPress(Qt::Key_Return), ViewState(1, KItemSet() << 1, true))
                             << std::make_pair(KeyPress(Qt::Key_Enter), ViewState(1, KItemSet() << 1, true))
                             << std::make_pair(KeyPress(nextItemKey), ViewState(2, KItemSet() << 2))
                             << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(3, KItemSet() << 2 << 3))
                             << std::make_pair(KeyPress(Qt::Key_Return), ViewState(3, KItemSet() << 2 << 3, true))
                             << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(2, KItemSet() << 2))
                             << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(3, KItemSet() << 2 << 3))
                             << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(4, KItemSet() << 2 << 3))
                             << std::make_pair(KeyPress(Qt::Key_Return), ViewState(4, KItemSet() << 2 << 3, true))
                             << std::make_pair(KeyPress(previousItemKey), ViewState(3, KItemSet() << 3))
                             << std::make_pair(KeyPress(Qt::Key_Home, Qt::ShiftModifier), ViewState(0, KItemSet() << 0 << 1 << 2 << 3))
                             << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(1, KItemSet() << 0 << 1 << 2 << 3))
                             << std::make_pair(KeyPress(Qt::Key_Space, Qt::ControlModifier), ViewState(1, KItemSet() << 0 << 2 << 3))
                             << std::make_pair(KeyPress(Qt::Key_Space, Qt::ControlModifier), ViewState(1, KItemSet() << 0 << 1 << 2 << 3))
                             << std::make_pair(KeyPress(Qt::Key_End), ViewState(19, KItemSet() << 19))
                             << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(18, KItemSet() << 18 << 19))
                             << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 0))
                             << std::make_pair(KeyPress(Qt::Key_Space, Qt::ControlModifier), ViewState(0, KItemSet()))
                             << std::make_pair(KeyPress(Qt::Key_Enter), ViewState(0, KItemSet(), true))
                             << std::make_pair(KeyPress(Qt::Key_Space, Qt::ControlModifier), ViewState(0, KItemSet() << 0))
                             << std::make_pair(KeyPress(Qt::Key_Space, Qt::ControlModifier), ViewState(0, KItemSet()))
                             << std::make_pair(KeyPress(Qt::Key_Space), ViewState(0, KItemSet() << 0))
                             << std::make_pair(KeyPress(Qt::Key_E), ViewState(13, KItemSet() << 13))
                             << std::make_pair(KeyPress(Qt::Key_Space), ViewState(14, KItemSet() << 14))
                             << std::make_pair(KeyPress(Qt::Key_3), ViewState(15, KItemSet() << 15))
                             << std::make_pair(KeyPress(Qt::Key_Escape), ViewState(15, KItemSet()))
                             << std::make_pair(KeyPress(Qt::Key_E), ViewState(13, KItemSet() << 13))
                             << std::make_pair(KeyPress(Qt::Key_E), ViewState(14, KItemSet() << 14))
                             << std::make_pair(KeyPress(previousItemKey), ViewState(13, KItemSet() << 13))
                             << std::make_pair(KeyPress(Qt::Key_E), ViewState(14, KItemSet() << 14))
                             << std::make_pair(KeyPress(Qt::Key_Escape), ViewState(14, KItemSet()))
                             << std::make_pair(KeyPress(Qt::Key_E), ViewState(13, KItemSet() << 13))
                             << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 0))
                             << std::make_pair(KeyPress(Qt::Key_Escape), ViewState(0, KItemSet()));

                    // Next, we test combinations of key presses which only work for a
                    // particular number of columns and either enabled or disabled grouping.

                    // One column.
                    if (columnCount == 1) {
                        testList << std::make_pair(KeyPress(nextRowKey), ViewState(1, KItemSet() << 1))
                                 << std::make_pair(KeyPress(nextRowKey, Qt::ShiftModifier), ViewState(2, KItemSet() << 1 << 2))
                                 << std::make_pair(KeyPress(nextRowKey, Qt::ControlModifier), ViewState(3, KItemSet() << 1 << 2))
                                 << std::make_pair(KeyPress(previousRowKey), ViewState(2, KItemSet() << 2))
                                 << std::make_pair(KeyPress(previousItemKey), ViewState(1, KItemSet() << 1))
                                 << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 0));
                    }

                    // Multiple columns: we test both 3 and 5 columns with grouping
                    // enabled or disabled. For each case, the layout of the items
                    // in the view is shown (both using file names and indices) to
                    // make it easier to understand what the tests do.

                    if (columnCount == 3 && !groupingEnabled) {
                        // 3 columns, no grouping:
                        //
                        // a1 a2 a3 |  0  1  2
                        // b1 c1 c2 |  3  4  5
                        // c3 c4 c5 |  6  7  8
                        // d1 d2 d3 |  9 10 11
                        // d4 e1 e2 | 12 13 14
                        // e3 e4 e5 | 15 16 17
                        // e6 e7    | 18 19
                        testList << std::make_pair(KeyPress(nextRowKey), ViewState(3, KItemSet() << 3))
                                 << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(4, KItemSet() << 3))
                                 << std::make_pair(KeyPress(nextRowKey), ViewState(7, KItemSet() << 7))
                                 << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(8, KItemSet() << 7 << 8))
                                 << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(9, KItemSet() << 7 << 8 << 9))
                                 << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(8, KItemSet() << 7 << 8))
                                 << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(7, KItemSet() << 7))
                                 << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(6, KItemSet() << 6 << 7))
                                 << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(5, KItemSet() << 5 << 6 << 7))
                                 << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(6, KItemSet() << 6 << 7))
                                 << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(7, KItemSet() << 7))
                                 << std::make_pair(KeyPress(nextRowKey), ViewState(10, KItemSet() << 10))
                                 << std::make_pair(KeyPress(nextItemKey), ViewState(11, KItemSet() << 11))
                                 << std::make_pair(KeyPress(nextRowKey), ViewState(14, KItemSet() << 14))
                                 << std::make_pair(KeyPress(nextRowKey), ViewState(17, KItemSet() << 17))
                                 << std::make_pair(KeyPress(nextRowKey), ViewState(19, KItemSet() << 19))
                                 << std::make_pair(KeyPress(previousRowKey), ViewState(17, KItemSet() << 17))
                                 << std::make_pair(KeyPress(Qt::Key_End), ViewState(19, KItemSet() << 19))
                                 << std::make_pair(KeyPress(previousRowKey), ViewState(16, KItemSet() << 16))
                                 << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 0));
                    }

                    if (columnCount == 5 && !groupingEnabled) {
                        // 5 columns, no grouping:
                        //
                        // a1 a2 a3 b1 c1 |  0  1  2  3  4
                        // c2 c3 c4 c5 d1 |  5  6  7  8  9
                        // d2 d3 d4 e1 e2 | 10 11 12 13 14
                        // e3 e4 e5 e6 e7 | 15 16 17 18 19
                        testList << std::make_pair(KeyPress(nextRowKey), ViewState(5, KItemSet() << 5))
                                 << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(6, KItemSet() << 5))
                                 << std::make_pair(KeyPress(nextRowKey), ViewState(11, KItemSet() << 11))
                                 << std::make_pair(KeyPress(nextItemKey), ViewState(12, KItemSet() << 12))
                                 << std::make_pair(KeyPress(nextRowKey, Qt::ShiftModifier), ViewState(17, KItemSet() << 12 << 13 << 14 << 15 << 16 << 17))
                                 << std::make_pair(KeyPress(previousRowKey, Qt::ShiftModifier), ViewState(12, KItemSet() << 12))
                                 << std::make_pair(KeyPress(previousRowKey, Qt::ShiftModifier), ViewState(7, KItemSet() << 7 << 8 << 9 << 10 << 11 << 12))
                                 << std::make_pair(KeyPress(nextRowKey, Qt::ShiftModifier), ViewState(12, KItemSet() << 12))
                                 << std::make_pair(KeyPress(Qt::Key_End, Qt::ControlModifier), ViewState(19, KItemSet() << 12))
                                 << std::make_pair(KeyPress(previousRowKey), ViewState(14, KItemSet() << 14))
                                 << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 0));
                    }

                    if (columnCount == 3 && groupingEnabled) {
                        // 3 columns, with grouping:
                        //
                        // a1 a2 a3 |  0  1  2
                        // b1       |  3
                        // c1 c2 c3 |  4  5  6
                        // c4 c5    |  7  8
                        // d1 d2 d3 |  9 10 11
                        // d4       | 12
                        // e1 e2 e3 | 13 14 15
                        // e4 e5 e6 | 16 17 18
                        // e7       | 19
                        testList << std::make_pair(KeyPress(nextItemKey), ViewState(1, KItemSet() << 1))
                                 << std::make_pair(KeyPress(nextItemKey), ViewState(2, KItemSet() << 2))
                                 << std::make_pair(KeyPress(nextRowKey, Qt::ShiftModifier), ViewState(3, KItemSet() << 2 << 3))
                                 << std::make_pair(KeyPress(nextRowKey, Qt::ShiftModifier), ViewState(6, KItemSet() << 2 << 3 << 4 << 5 << 6))
                                 << std::make_pair(KeyPress(nextRowKey), ViewState(8, KItemSet() << 8))
                                 << std::make_pair(KeyPress(nextRowKey), ViewState(11, KItemSet() << 11))
                                 << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(12, KItemSet() << 11))
                                 << std::make_pair(KeyPress(nextRowKey), ViewState(13, KItemSet() << 13))
                                 << std::make_pair(KeyPress(nextRowKey), ViewState(16, KItemSet() << 16))
                                 << std::make_pair(KeyPress(nextItemKey), ViewState(17, KItemSet() << 17))
                                 << std::make_pair(KeyPress(nextRowKey), ViewState(19, KItemSet() << 19))
                                 << std::make_pair(KeyPress(previousRowKey), ViewState(17, KItemSet() << 17))
                                 << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 0));
                    }

                    if (columnCount == 5 && groupingEnabled) {
                        // 5 columns, with grouping:
                        //
                        // a1 a2 a3       |  0  1  2
                        // b1             |  3
                        // c1 c2 c3 c4 c5 |  4  5  6  7  8
                        // d1 d2 d3 d4    |  9 10 11 12
                        // e1 e2 e3 e4 e5 | 13 14 15 16 17
                        // e6 e7          | 18 19
                        testList << std::make_pair(KeyPress(nextItemKey), ViewState(1, KItemSet() << 1))
                                 << std::make_pair(KeyPress(nextRowKey, Qt::ShiftModifier), ViewState(3, KItemSet() << 1 << 2 << 3))
                                 << std::make_pair(KeyPress(nextRowKey, Qt::ShiftModifier), ViewState(5, KItemSet() << 1 << 2 << 3 << 4 << 5))
                                 << std::make_pair(KeyPress(nextItemKey), ViewState(6, KItemSet() << 6))
                                 << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(7, KItemSet() << 6))
                                 << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(8, KItemSet() << 6))
                                 << std::make_pair(KeyPress(nextRowKey), ViewState(12, KItemSet() << 12))
                                 << std::make_pair(KeyPress(nextRowKey), ViewState(17, KItemSet() << 17))
                                 << std::make_pair(KeyPress(nextRowKey), ViewState(19, KItemSet() << 19))
                                 << std::make_pair(KeyPress(previousRowKey), ViewState(17, KItemSet() << 17))
                                 << std::make_pair(KeyPress(Qt::Key_End, Qt::ShiftModifier), ViewState(19, KItemSet() << 17 << 18 << 19))
                                 << std::make_pair(KeyPress(previousRowKey, Qt::ShiftModifier), ViewState(14, KItemSet() << 14 << 15 << 16 << 17))
                                 << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 0));
                    }

                    const QString testName = layoutNames[layout] + ", " + QStringLiteral("%1 columns, ").arg(columnCount)
                        + groupingEnabledNames[groupingEnabled] + ", " + layoutDirectionNames[layoutDirection];

                    const QByteArray testNameAscii = testName.toLatin1();

                    QTest::newRow(testNameAscii.data())
                        << layout << scrollOrientation << columnCount << groupingEnabled << layoutDirection << selectionModeEnabled << testList;
                }
            }
        }
    }

    /**
     * Selection mode tests
     * We only test for the default icon view mode with typical scrollOrientation, selectionBehaviour, no grouping, left-to-right layoutDirection because none
     * of this should affect selection mode and special-casing selection mode within the above test would make the above code even more complex than it already
     * is.
     */
    selectionModeEnabled = true;
    const KFileItemListView::ItemLayout layout = KFileItemListView::IconsLayout;
    const Qt::Orientation scrollOrientation = Qt::Vertical;
    const int columnCount = 3;
    const Qt::Key nextItemKey = Qt::Key_Right;
    const Qt::Key previousItemKey = Qt::Key_Left;
    const Qt::Key nextRowKey = Qt::Key_Down;
    const Qt::Key previousRowKey = Qt::Key_Up;

    const Qt::LayoutDirection layoutDirection = Qt::LeftToRight;
    const bool groupingEnabled = false;

    QList<std::pair<KeyPress, ViewState>> testList;

    testList << std::make_pair(KeyPress(nextItemKey), ViewState(1, KItemSet())) // In selection mode nothing is selected simply by moving with arrow keys.
             << std::make_pair(KeyPress(Qt::Key_Return), ViewState(1, KItemSet() << 1)) // Pressing Return toggles the selection but does not activate.
             << std::make_pair(KeyPress(Qt::Key_Enter), ViewState(1, KItemSet())) // Pressing Enter toggles the selection but does not activate.
             << std::make_pair(KeyPress(nextItemKey), ViewState(2, KItemSet()))
             << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(3, KItemSet() << 2 << 3)) // Shift+Arrow key still selects in selection mode.
             << std::make_pair(KeyPress(Qt::Key_Return), ViewState(3, KItemSet() << 2))
             << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(2, KItemSet() << 2 << 3))
             << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier),
                               ViewState(3, KItemSet() << 2)) // Shift+Left and then Shift+Right cancel each other out.
             << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(4, KItemSet() << 2))
             << std::make_pair(KeyPress(Qt::Key_Return), ViewState(4, KItemSet() << 2 << 4))
             << std::make_pair(KeyPress(previousItemKey), ViewState(3, KItemSet() << 2 << 4))
             << std::make_pair(KeyPress(Qt::Key_Home, Qt::ShiftModifier), ViewState(0, KItemSet() << 0 << 1 << 2 << 3 << 4))
             << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(1, KItemSet() << 0 << 1 << 2 << 3 << 4))
             << std::make_pair(KeyPress(Qt::Key_Space, Qt::ControlModifier), ViewState(1, KItemSet() << 0 << 2 << 3 << 4))
             << std::make_pair(KeyPress(Qt::Key_Space, Qt::ControlModifier), ViewState(1, KItemSet() << 0 << 1 << 2 << 3 << 4))
             << std::make_pair(KeyPress(Qt::Key_End), ViewState(19, KItemSet() << 0 << 1 << 2 << 3 << 4))
             << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(18, KItemSet() << 0 << 1 << 2 << 3 << 4 << 18 << 19))
             << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 0 << 1 << 2 << 3 << 4 << 18 << 19))
             << std::make_pair(KeyPress(Qt::Key_Space, Qt::ControlModifier), ViewState(0, KItemSet() << 1 << 2 << 3 << 4 << 18 << 19))
             << std::make_pair(KeyPress(Qt::Key_Enter), ViewState(0, KItemSet() << 0 << 1 << 2 << 3 << 4 << 18 << 19))
             << std::make_pair(KeyPress(Qt::Key_Space, Qt::ControlModifier), ViewState(0, KItemSet() << 1 << 2 << 3 << 4 << 18 << 19))
             << std::make_pair(KeyPress(Qt::Key_Space, Qt::ControlModifier), ViewState(0, KItemSet() << 0 << 1 << 2 << 3 << 4 << 18 << 19))
             << std::make_pair(KeyPress(Qt::Key_Space), ViewState(0, KItemSet() << 1 << 2 << 3 << 4 << 18 << 19)) // Space toggles selection in selection mode.
             << std::make_pair(KeyPress(Qt::Key_D), ViewState(9, KItemSet() << 1 << 2 << 3 << 4 << 18 << 19)) // No selection change by type-ahead.
             << std::make_pair(KeyPress(Qt::Key_Space), ViewState(9, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19)) // Space is not added to type-ahead.
             << std::make_pair(KeyPress(Qt::Key_4), ViewState(12, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19)) // No selection change by type-ahead.
             << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19))

             // The following tests assume a columnCount of three and no grouping enabled.
             << std::make_pair(KeyPress(nextRowKey), ViewState(3, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19))
             << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(4, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19))
             << std::make_pair(KeyPress(nextRowKey), ViewState(7, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19))
             << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(8, KItemSet() << 1 << 2 << 3 << 4 << 7 << 8 << 9 << 18 << 19))
             << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(9, KItemSet() << 1 << 2 << 3 << 4 << 7 << 8 << 9 << 18 << 19))
             << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(8, KItemSet() << 1 << 2 << 3 << 4 << 7 << 8 << 9 << 18 << 19))
             << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(7, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19))
             << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(6, KItemSet() << 1 << 2 << 3 << 4 << 6 << 7 << 9 << 18 << 19))
             << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(5, KItemSet() << 1 << 2 << 3 << 4 << 5 << 6 << 7 << 9 << 18 << 19))
             << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(6, KItemSet() << 1 << 2 << 3 << 4 << 6 << 7 << 9 << 18 << 19))
             << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(7, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19))
             << std::make_pair(KeyPress(nextRowKey), ViewState(10, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19))
             << std::make_pair(KeyPress(nextItemKey), ViewState(11, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19))
             << std::make_pair(KeyPress(nextRowKey), ViewState(14, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19))
             << std::make_pair(KeyPress(nextRowKey), ViewState(17, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19))
             << std::make_pair(KeyPress(nextRowKey), ViewState(19, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19))
             << std::make_pair(KeyPress(previousRowKey), ViewState(17, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19))
             << std::make_pair(KeyPress(Qt::Key_End), ViewState(19, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19))
             << std::make_pair(KeyPress(previousRowKey), ViewState(16, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19))
             << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 1 << 2 << 3 << 4 << 9 << 18 << 19));

    const QString testName = "Selection Mode: " + layoutNames[layout] + ", " + QStringLiteral("%1 columns, ").arg(columnCount)
        + groupingEnabledNames[groupingEnabled] + ", " + layoutDirectionNames[layoutDirection];

    const QByteArray testNameAscii = testName.toLatin1();

    QTest::newRow(testNameAscii.data()) << layout << scrollOrientation << columnCount << groupingEnabled << layoutDirection << selectionModeEnabled << testList;
}

/**
 * This function sets the view's properties according to the data provided.
 *
 * The list \a testList contains pairs of key presses, which are sent to the
 * container, and expected view states, which are verified then.
 */
void KItemListControllerTest::testKeyboardNavigationMultiSelection()
{
    QFETCH(KFileItemListView::ItemLayout, layout);
    QFETCH(Qt::Orientation, scrollOrientation);
    QFETCH(int, columnCount);
    QFETCH(bool, groupingEnabled);
    QFETCH(Qt::LayoutDirection, layoutDirection);
    QFETCH(bool, selectionModeEnabled);
    QFETCH(QList<keyPressViewStatePair>, testList);

    QApplication::setLayoutDirection(layoutDirection);
    m_view->setLayoutDirection(layoutDirection);

    m_view->setItemLayout(layout);
    QCOMPARE(m_view->itemLayout(), layout);

    m_view->setScrollOrientation(scrollOrientation);
    QCOMPARE(m_view->scrollOrientation(), scrollOrientation);

    m_controller->setSelectionBehavior(KItemListController::MultiSelection);
    QCOMPARE(m_controller->selectionBehavior(), KItemListController::MultiSelection);

    m_model->setGroupedSorting(groupingEnabled);
    QCOMPARE(m_model->groupedSorting(), groupingEnabled);

    m_controller->setSelectionModeEnabled(selectionModeEnabled);
    QCOMPARE(m_controller->selectionMode(), selectionModeEnabled);

    adjustGeometryForColumnCount(columnCount);
    QCOMPARE(m_view->m_layouter->m_columnCount, columnCount);

    QSignalSpy spySingleItemActivated(m_controller, &KItemListController::itemActivated);
    QSignalSpy spyMultipleItemsActivated(m_controller, &KItemListController::itemsActivated);

    int rowCount = 0;
    while (!testList.isEmpty()) {
        ++rowCount;
        const std::pair<KeyPress, ViewState> test = testList.takeFirst();
        const Qt::Key key = test.first.m_key;
        const Qt::KeyboardModifiers modifier = test.first.m_modifier;
        const int current = test.second.m_current;
        const KItemSet selection = test.second.m_selection;
        const bool activated = test.second.m_activated;

        QTest::keyClick(m_container, key, modifier);

        QVERIFY2(
            m_selectionManager->currentItem() == current,
            qPrintable(QStringLiteral("currentItem() returns index %1 but %2 would be expected. Before this, key \"%3\" was pressed. This test case is defined "
                                      "in row %4 of the testList from KItemListControllerTest::testKeyboardNavigationMultiSelection_data().")
                           .arg(m_selectionManager->currentItem())
                           .arg(current)
                           .arg(QKeySequence(key).toString())
                           .arg(rowCount)));
        QCOMPARE(m_selectionManager->selectedItems(), selection);

        if (activated) {
            if (!selection.isEmpty()) {
                // The selected items should be activated.
                if (selection.count() == 1) {
                    QVERIFY(!spySingleItemActivated.isEmpty());
                    QCOMPARE(qvariant_cast<int>(spySingleItemActivated.takeFirst().at(0)), selection.first());
                    QVERIFY(spyMultipleItemsActivated.isEmpty());
                } else {
                    QVERIFY(spySingleItemActivated.isEmpty());
                    QVERIFY(!spyMultipleItemsActivated.isEmpty());
                    QCOMPARE(qvariant_cast<KItemSet>(spyMultipleItemsActivated.takeFirst().at(0)), selection);
                }
            } else {
                QVERIFY(!spySingleItemActivated.isEmpty());
                QCOMPARE(qvariant_cast<int>(spySingleItemActivated.takeFirst().at(0)), current);
                QVERIFY(spyMultipleItemsActivated.isEmpty());
            }
        }
    }
}

/**
 * This function tests all possible combinations of view layouts, layout direction,
 * and enabled/disabled groupings for different column counts, and
 * provides a list of key presses and the states that the view should be in
 * after the key press event.
 */
void KItemListControllerTest::testKeyboardNavigationSingleSelectionNoSelection_data()
{
    QTest::addColumn<KFileItemListView::ItemLayout>("layout");
    QTest::addColumn<Qt::Orientation>("scrollOrientation");
    QTest::addColumn<int>("columnCount");
    QTest::addColumn<KItemListController::SelectionBehavior>("selectionBehavior"); // Defines how many items can be selected at the same time.
    QTest::addColumn<bool>("groupingEnabled");
    QTest::addColumn<Qt::LayoutDirection>("layoutDirection");
    QTest::addColumn<bool>(
        "selectionModeEnabled"); // Don't confuse this with "selectionBehaviour". This is about changing controls for users to help multi-selecting.
    QTest::addColumn<QList<std::pair<KeyPress, ViewState>>>("testList");

    QList<KFileItemListView::ItemLayout> layoutList;
    QHash<KFileItemListView::ItemLayout, QString> layoutNames;
    layoutList.append(KFileItemListView::IconsLayout);
    layoutNames[KFileItemListView::IconsLayout] = "Icons";
    layoutList.append(KFileItemListView::CompactLayout);
    layoutNames[KFileItemListView::CompactLayout] = "Compact";
    layoutList.append(KFileItemListView::DetailsLayout);
    layoutNames[KFileItemListView::DetailsLayout] = "Details";

    QList<KItemListController::SelectionBehavior> selectionBehaviorList;
    QHash<KItemListController::SelectionBehavior, QString> selectionBehaviorNames;
    selectionBehaviorList.append(KItemListController::NoSelection);
    selectionBehaviorNames[KItemListController::NoSelection] = "NoSelection";
    selectionBehaviorList.append(KItemListController::SingleSelection);
    selectionBehaviorNames[KItemListController::SingleSelection] = "SingleSelection";

    QList<bool> groupingEnabledList;
    QHash<bool, QString> groupingEnabledNames;
    groupingEnabledList.append(false);
    groupingEnabledNames[false] = "ungrouped";
    groupingEnabledList.append(true);
    groupingEnabledNames[true] = "grouping enabled";

    QList<Qt::LayoutDirection> layoutDirectionList;
    QHash<Qt::LayoutDirection, QString> layoutDirectionNames;
    layoutDirectionList.append(Qt::LeftToRight);
    layoutDirectionNames[Qt::LeftToRight] = "Left-to-Right LayoutDirection";
    layoutDirectionList.append(Qt::RightToLeft);
    layoutDirectionNames[Qt::RightToLeft] = "Right-to-Left LayoutDirection";

    bool selectionModeEnabled = false; // For most tests this is kept disabled because it is not really affected by all the other test conditions.
                                       // We only enable it for a few separate tests at the end.

    for (const KFileItemListView::ItemLayout &layout : layoutList) {
        // The following settings depend on the layout.
        // Note that 'columns' are actually 'rows' in
        // Compact layout.
        Qt::Orientation scrollOrientation;
        QList<int> columnCountList;
        Qt::Key nextItemKey = Qt::Key_Right;
        Qt::Key previousItemKey = Qt::Key_Right;
        Qt::Key nextRowKey = Qt::Key_Right;
        Qt::Key previousRowKey = Qt::Key_Right;

        switch (layout) {
        case KFileItemListView::IconsLayout:
            scrollOrientation = Qt::Vertical;
            columnCountList << 1 << 3 << 5;
            nextItemKey = Qt::Key_Right;
            previousItemKey = Qt::Key_Left;
            nextRowKey = Qt::Key_Down;
            previousRowKey = Qt::Key_Up;
            break;
        case KFileItemListView::CompactLayout:
            scrollOrientation = Qt::Horizontal;
            columnCountList << 1 << 3 << 5;
            nextItemKey = Qt::Key_Down;
            previousItemKey = Qt::Key_Up;
            nextRowKey = Qt::Key_Right;
            previousRowKey = Qt::Key_Left;
            break;
        case KFileItemListView::DetailsLayout:
            scrollOrientation = Qt::Vertical;
            columnCountList << 1;
            nextItemKey = Qt::Key_Down;
            previousItemKey = Qt::Key_Up;
            nextRowKey = Qt::Key_Down;
            previousRowKey = Qt::Key_Up;
            break;
        }
        for (auto layoutDirection : std::as_const(layoutDirectionList)) {
            if (layoutDirection == Qt::RightToLeft) {
                switch (layout) {
                case KFileItemListView::IconsLayout:
                    std::swap(nextItemKey, previousItemKey);
                    break;
                case KFileItemListView::CompactLayout:
                    std::swap(nextRowKey, previousRowKey);
                    break;
                default:
                    break;
                }
            }
            for (int columnCount : std::as_const(columnCountList)) {
                for (const KItemListController::SelectionBehavior &selectionBehavior : std::as_const(selectionBehaviorList)) {
                    for (bool groupingEnabled : std::as_const(groupingEnabledList)) {
                        QList<std::pair<KeyPress, ViewState>> testList;

                        // First, key presses which should have the same effect
                        // for any layout and any number of columns.
                        testList << std::make_pair(KeyPress(nextItemKey), ViewState(1, KItemSet() << 1))
                                 << std::make_pair(KeyPress(Qt::Key_Return), ViewState(1, KItemSet() << 1, true))
                                 << std::make_pair(KeyPress(Qt::Key_Enter), ViewState(1, KItemSet() << 1, true))
                                 << std::make_pair(KeyPress(nextItemKey), ViewState(2, KItemSet() << 2))
                                 << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(3, KItemSet() << 2 << 3))
                                 << std::make_pair(KeyPress(Qt::Key_Return), ViewState(3, KItemSet() << 2 << 3, true))
                                 << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(2, KItemSet() << 2))
                                 << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(3, KItemSet() << 2 << 3))
                                 << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(4, KItemSet() << 2 << 3))
                                 << std::make_pair(KeyPress(Qt::Key_Return), ViewState(4, KItemSet() << 2 << 3, true))
                                 << std::make_pair(KeyPress(previousItemKey), ViewState(3, KItemSet() << 3))
                                 << std::make_pair(KeyPress(Qt::Key_Home, Qt::ShiftModifier), ViewState(0, KItemSet() << 0 << 1 << 2 << 3))
                                 << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(1, KItemSet() << 0 << 1 << 2 << 3))
                                 << std::make_pair(KeyPress(Qt::Key_Space, Qt::ControlModifier), ViewState(1, KItemSet() << 0 << 2 << 3))
                                 << std::make_pair(KeyPress(Qt::Key_Space, Qt::ControlModifier), ViewState(1, KItemSet() << 0 << 1 << 2 << 3))
                                 << std::make_pair(KeyPress(Qt::Key_End), ViewState(19, KItemSet() << 19))
                                 << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(18, KItemSet() << 18 << 19))
                                 << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 0))
                                 << std::make_pair(KeyPress(Qt::Key_Space, Qt::ControlModifier), ViewState(0, KItemSet()))
                                 << std::make_pair(KeyPress(Qt::Key_Enter), ViewState(0, KItemSet(), true))
                                 << std::make_pair(KeyPress(Qt::Key_Space, Qt::ControlModifier), ViewState(0, KItemSet() << 0))
                                 << std::make_pair(KeyPress(Qt::Key_Space, Qt::ControlModifier), ViewState(0, KItemSet()))
                                 << std::make_pair(KeyPress(Qt::Key_Space), ViewState(0, KItemSet() << 0))
                                 << std::make_pair(KeyPress(Qt::Key_E), ViewState(13, KItemSet() << 13))
                                 << std::make_pair(KeyPress(Qt::Key_Space), ViewState(14, KItemSet() << 14))
                                 << std::make_pair(KeyPress(Qt::Key_3), ViewState(15, KItemSet() << 15))
                                 << std::make_pair(KeyPress(Qt::Key_Escape), ViewState(15, KItemSet()))
                                 << std::make_pair(KeyPress(Qt::Key_E), ViewState(16, KItemSet() << 16))
                                 << std::make_pair(KeyPress(Qt::Key_E), ViewState(17, KItemSet() << 17))
                                 << std::make_pair(KeyPress(previousItemKey), ViewState(16, KItemSet() << 16))
                                 << std::make_pair(KeyPress(Qt::Key_E), ViewState(17, KItemSet() << 17))
                                 << std::make_pair(KeyPress(Qt::Key_Escape), ViewState(17, KItemSet()))
                                 << std::make_pair(KeyPress(Qt::Key_E), ViewState(18, KItemSet() << 18))
                                 << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 0))
                                 << std::make_pair(KeyPress(Qt::Key_Escape), ViewState(0, KItemSet()));

                        // Next, we test combinations of key presses which only work for a
                        // particular number of columns and either enabled or disabled grouping.

                        // One column.
                        if (columnCount == 1) {
                            testList << std::make_pair(KeyPress(nextRowKey), ViewState(1, KItemSet() << 1))
                                     << std::make_pair(KeyPress(nextRowKey, Qt::ShiftModifier), ViewState(2, KItemSet() << 1 << 2))
                                     << std::make_pair(KeyPress(nextRowKey, Qt::ControlModifier), ViewState(3, KItemSet() << 1 << 2))
                                     << std::make_pair(KeyPress(previousRowKey), ViewState(2, KItemSet() << 2))
                                     << std::make_pair(KeyPress(previousItemKey), ViewState(1, KItemSet() << 1))
                                     << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 0));
                        }

                        // Multiple columns: we test both 3 and 5 columns with grouping
                        // enabled or disabled. For each case, the layout of the items
                        // in the view is shown (both using file names and indices) to
                        // make it easier to understand what the tests do.

                        if (columnCount == 3 && !groupingEnabled) {
                            // 3 columns, no grouping:
                            //
                            // a1 a2 a3 |  0  1  2
                            // b1 c1 c2 |  3  4  5
                            // c3 c4 c5 |  6  7  8
                            // d1 d2 d3 |  9 10 11
                            // d4 e1 e2 | 12 13 14
                            // e3 e4 e5 | 15 16 17
                            // e6 e7    | 18 19
                            testList << std::make_pair(KeyPress(nextRowKey), ViewState(3, KItemSet() << 3))
                                     << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(4, KItemSet() << 3))
                                     << std::make_pair(KeyPress(nextRowKey), ViewState(7, KItemSet() << 7))
                                     << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(8, KItemSet() << 7 << 8))
                                     << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(9, KItemSet() << 7 << 8 << 9))
                                     << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(8, KItemSet() << 7 << 8))
                                     << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(7, KItemSet() << 7))
                                     << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(6, KItemSet() << 6 << 7))
                                     << std::make_pair(KeyPress(previousItemKey, Qt::ShiftModifier), ViewState(5, KItemSet() << 5 << 6 << 7))
                                     << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(6, KItemSet() << 6 << 7))
                                     << std::make_pair(KeyPress(nextItemKey, Qt::ShiftModifier), ViewState(7, KItemSet() << 7))
                                     << std::make_pair(KeyPress(nextRowKey), ViewState(10, KItemSet() << 10))
                                     << std::make_pair(KeyPress(nextItemKey), ViewState(11, KItemSet() << 11))
                                     << std::make_pair(KeyPress(nextRowKey), ViewState(14, KItemSet() << 14))
                                     << std::make_pair(KeyPress(nextRowKey), ViewState(17, KItemSet() << 17))
                                     << std::make_pair(KeyPress(nextRowKey), ViewState(19, KItemSet() << 19))
                                     << std::make_pair(KeyPress(previousRowKey), ViewState(17, KItemSet() << 17))
                                     << std::make_pair(KeyPress(Qt::Key_End), ViewState(19, KItemSet() << 19))
                                     << std::make_pair(KeyPress(previousRowKey), ViewState(16, KItemSet() << 16))
                                     << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 0));
                        }

                        if (columnCount == 5 && !groupingEnabled) {
                            // 5 columns, no grouping:
                            //
                            // a1 a2 a3 b1 c1 |  0  1  2  3  4
                            // c2 c3 c4 c5 d1 |  5  6  7  8  9
                            // d2 d3 d4 e1 e2 | 10 11 12 13 14
                            // e3 e4 e5 e6 e7 | 15 16 17 18 19
                            testList << std::make_pair(KeyPress(nextRowKey), ViewState(5, KItemSet() << 5))
                                     << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(6, KItemSet() << 5))
                                     << std::make_pair(KeyPress(nextRowKey), ViewState(11, KItemSet() << 11))
                                     << std::make_pair(KeyPress(nextItemKey), ViewState(12, KItemSet() << 12))
                                     << std::make_pair(KeyPress(nextRowKey, Qt::ShiftModifier), ViewState(17, KItemSet() << 12 << 13 << 14 << 15 << 16 << 17))
                                     << std::make_pair(KeyPress(previousRowKey, Qt::ShiftModifier), ViewState(12, KItemSet() << 12))
                                     << std::make_pair(KeyPress(previousRowKey, Qt::ShiftModifier), ViewState(7, KItemSet() << 7 << 8 << 9 << 10 << 11 << 12))
                                     << std::make_pair(KeyPress(nextRowKey, Qt::ShiftModifier), ViewState(12, KItemSet() << 12))
                                     << std::make_pair(KeyPress(Qt::Key_End, Qt::ControlModifier), ViewState(19, KItemSet() << 12))
                                     << std::make_pair(KeyPress(previousRowKey), ViewState(14, KItemSet() << 14))
                                     << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 0));
                        }

                        if (columnCount == 3 && groupingEnabled) {
                            // 3 columns, with grouping:
                            //
                            // a1 a2 a3 |  0  1  2
                            // b1       |  3
                            // c1 c2 c3 |  4  5  6
                            // c4 c5    |  7  8
                            // d1 d2 d3 |  9 10 11
                            // d4       | 12
                            // e1 e2 e3 | 13 14 15
                            // e4 e5 e6 | 16 17 18
                            // e7       | 19
                            testList << std::make_pair(KeyPress(nextItemKey), ViewState(1, KItemSet() << 1))
                                     << std::make_pair(KeyPress(nextItemKey), ViewState(2, KItemSet() << 2))
                                     << std::make_pair(KeyPress(nextRowKey, Qt::ShiftModifier), ViewState(3, KItemSet() << 2 << 3))
                                     << std::make_pair(KeyPress(nextRowKey, Qt::ShiftModifier), ViewState(6, KItemSet() << 2 << 3 << 4 << 5 << 6))
                                     << std::make_pair(KeyPress(nextRowKey), ViewState(8, KItemSet() << 8))
                                     << std::make_pair(KeyPress(nextRowKey), ViewState(11, KItemSet() << 11))
                                     << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(12, KItemSet() << 11))
                                     << std::make_pair(KeyPress(nextRowKey), ViewState(13, KItemSet() << 13))
                                     << std::make_pair(KeyPress(nextRowKey), ViewState(16, KItemSet() << 16))
                                     << std::make_pair(KeyPress(nextItemKey), ViewState(17, KItemSet() << 17))
                                     << std::make_pair(KeyPress(nextRowKey), ViewState(19, KItemSet() << 19))
                                     << std::make_pair(KeyPress(previousRowKey), ViewState(17, KItemSet() << 17))
                                     << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 0));
                        }

                        if (columnCount == 5 && groupingEnabled) {
                            // 5 columns, with grouping:
                            //
                            // a1 a2 a3       |  0  1  2
                            // b1             |  3
                            // c1 c2 c3 c4 c5 |  4  5  6  7  8
                            // d1 d2 d3 d4    |  9 10 11 12
                            // e1 e2 e3 e4 e5 | 13 14 15 16 17
                            // e6 e7          | 18 19
                            testList << std::make_pair(KeyPress(nextItemKey), ViewState(1, KItemSet() << 1))
                                     << std::make_pair(KeyPress(nextRowKey, Qt::ShiftModifier), ViewState(3, KItemSet() << 1 << 2 << 3))
                                     << std::make_pair(KeyPress(nextRowKey, Qt::ShiftModifier), ViewState(5, KItemSet() << 1 << 2 << 3 << 4 << 5))
                                     << std::make_pair(KeyPress(nextItemKey), ViewState(6, KItemSet() << 6))
                                     << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(7, KItemSet() << 6))
                                     << std::make_pair(KeyPress(nextItemKey, Qt::ControlModifier), ViewState(8, KItemSet() << 6))
                                     << std::make_pair(KeyPress(nextRowKey), ViewState(12, KItemSet() << 12))
                                     << std::make_pair(KeyPress(nextRowKey), ViewState(17, KItemSet() << 17))
                                     << std::make_pair(KeyPress(nextRowKey), ViewState(19, KItemSet() << 19))
                                     << std::make_pair(KeyPress(previousRowKey), ViewState(17, KItemSet() << 17))
                                     << std::make_pair(KeyPress(Qt::Key_End, Qt::ShiftModifier), ViewState(19, KItemSet() << 17 << 18 << 19))
                                     << std::make_pair(KeyPress(previousRowKey, Qt::ShiftModifier), ViewState(14, KItemSet() << 14 << 15 << 16 << 17))
                                     << std::make_pair(KeyPress(Qt::Key_Home), ViewState(0, KItemSet() << 0));
                        }

                        const QString testName = layoutNames[layout] + ", " + QStringLiteral("%1 columns, ").arg(columnCount)
                            + selectionBehaviorNames[selectionBehavior] + ", " + groupingEnabledNames[groupingEnabled] + ", "
                            + layoutDirectionNames[layoutDirection];

                        const QByteArray testNameAscii = testName.toLatin1();

                        QTest::newRow(testNameAscii.data()) << layout << scrollOrientation << columnCount << selectionBehavior << groupingEnabled
                                                            << layoutDirection << selectionModeEnabled << testList;
                    }
                }
            }
        }
    }
}

/**
 * This function sets the view's properties according to the data provided.
 *
 * The list \a testList contains pairs of key presses, which are sent to the
 * container, and expected view states, which are verified then.
 */
void KItemListControllerTest::testKeyboardNavigationSingleSelectionNoSelection()
{
    QFETCH(KFileItemListView::ItemLayout, layout);
    QFETCH(Qt::Orientation, scrollOrientation);
    QFETCH(int, columnCount);
    QFETCH(KItemListController::SelectionBehavior, selectionBehavior);
    QFETCH(bool, groupingEnabled);
    QFETCH(Qt::LayoutDirection, layoutDirection);
    QFETCH(bool, selectionModeEnabled);
    QFETCH(QList<keyPressViewStatePair>, testList);

    QApplication::setLayoutDirection(layoutDirection);
    m_view->setLayoutDirection(layoutDirection);

    m_view->setItemLayout(layout);
    QCOMPARE(m_view->itemLayout(), layout);

    m_view->setScrollOrientation(scrollOrientation);
    QCOMPARE(m_view->scrollOrientation(), scrollOrientation);

    m_controller->setSelectionBehavior(selectionBehavior);
    QCOMPARE(m_controller->selectionBehavior(), selectionBehavior);

    m_model->setGroupedSorting(groupingEnabled);
    QCOMPARE(m_model->groupedSorting(), groupingEnabled);

    m_controller->setSelectionModeEnabled(selectionModeEnabled);
    QCOMPARE(m_controller->selectionMode(), selectionModeEnabled);

    adjustGeometryForColumnCount(columnCount);
    QCOMPARE(m_view->m_layouter->m_columnCount, columnCount);

    QSignalSpy spySingleItemActivated(m_controller, &KItemListController::itemActivated);
    QSignalSpy spyMultipleItemsActivated(m_controller, &KItemListController::itemsActivated);

    int rowCount = 0;
    while (!testList.isEmpty()) {
        ++rowCount;
        const std::pair<KeyPress, ViewState> test = testList.takeFirst();
        const Qt::Key key = test.first.m_key;
        const Qt::KeyboardModifiers modifier = test.first.m_modifier;
        const int current = test.second.m_current;
        const KItemSet selection = test.second.m_selection;
        const bool activated = test.second.m_activated;

        QTest::keyClick(m_container, key, modifier);

        QVERIFY2(
            m_selectionManager->currentItem() == current,
            qPrintable(QStringLiteral("currentItem() returns index %1 but %2 would be expected. Before this, key \"%3\" was pressed. This test case is defined "
                                      "in row %4 of the testList from KItemListControllerTest::testKeyboardNavigationSingleSelectionNoSelection_data().")
                           .arg(m_selectionManager->currentItem())
                           .arg(current)
                           .arg(QKeySequence(key).toString())
                           .arg(rowCount)));
        switch (selectionBehavior) {
        case KItemListController::NoSelection:
            QVERIFY(m_selectionManager->selectedItems().isEmpty());
            break;
        case KItemListController::SingleSelection:
            QCOMPARE(m_selectionManager->selectedItems(), KItemSet() << current);
            break;
        default:
            Q_UNREACHABLE();
        }

        if (activated) {
            switch (selectionBehavior) {
            case KItemListController::NoSelection:
            case KItemListController::SingleSelection:
                // In NoSelection and SingleSelection mode, the current item should be activated.
                QVERIFY(!spySingleItemActivated.isEmpty());
                QCOMPARE(qvariant_cast<int>(spySingleItemActivated.takeFirst().at(0)), current);
                QVERIFY(spyMultipleItemsActivated.isEmpty());
                break;
            default:
                Q_UNREACHABLE();
            }
        }
    }
}

void KItemListControllerTest::testMouseClickActivation()
{
    m_view->setItemLayout(KFileItemListView::IconsLayout);

    // Make sure that we have a large window, such that
    // the items are visible and clickable.
    adjustGeometryForColumnCount(5);

    // Make sure that the first item is visible in the view.
    m_view->setScrollOffset(0);
    QCOMPARE(m_view->firstVisibleIndex(), 0);

    const QPointF pos = m_view->itemContextRect(0).center();

    // Save the "single click" setting.
    const bool restoreSettingsSingleClick = m_testStyle->activateItemOnSingleClick();

    QGraphicsSceneMouseEvent mousePressEvent(QEvent::GraphicsSceneMousePress);
    mousePressEvent.setPos(pos);
    mousePressEvent.setButton(Qt::LeftButton);
    mousePressEvent.setButtons(Qt::LeftButton);

    QGraphicsSceneMouseEvent mouseReleaseEvent(QEvent::GraphicsSceneMouseRelease);
    mouseReleaseEvent.setPos(pos);
    mouseReleaseEvent.setButton(Qt::LeftButton);
    mouseReleaseEvent.setButtons(Qt::NoButton);

    QGraphicsSceneMouseEvent mouseDoubleClickEvent(QEvent::GraphicsSceneMouseDoubleClick);
    mouseDoubleClickEvent.setPos(pos);
    mouseDoubleClickEvent.setButton(Qt::LeftButton);
    mouseDoubleClickEvent.setButtons(Qt::LeftButton);

    QGraphicsSceneMouseEvent mouseRightPressEvent(QEvent::GraphicsSceneMousePress);
    mouseRightPressEvent.setPos(pos);
    mouseRightPressEvent.setButton(Qt::RightButton);
    mouseRightPressEvent.setButtons(Qt::RightButton);

    QGraphicsSceneMouseEvent mouseRightReleaseEvent(QEvent::GraphicsSceneMouseRelease);
    mouseRightReleaseEvent.setPos(pos);
    mouseRightReleaseEvent.setButton(Qt::RightButton);
    mouseRightReleaseEvent.setButtons(Qt::NoButton);

    QGraphicsSceneMouseEvent mouseRightDoubleClickEvent(QEvent::GraphicsSceneMouseDoubleClick);
    mouseRightDoubleClickEvent.setPos(pos);
    mouseRightDoubleClickEvent.setButton(Qt::RightButton);
    mouseRightDoubleClickEvent.setButtons(Qt::RightButton);

    QGraphicsSceneMouseEvent mouseBackPressEvent(QEvent::GraphicsSceneMousePress);
    mouseBackPressEvent.setPos(pos);
    mouseBackPressEvent.setButton(Qt::BackButton);
    mouseBackPressEvent.setButtons(Qt::BackButton);

    QGraphicsSceneMouseEvent mouseBackReleaseEvent(QEvent::GraphicsSceneMouseRelease);
    mouseBackReleaseEvent.setPos(pos);
    mouseBackReleaseEvent.setButton(Qt::BackButton);
    mouseBackReleaseEvent.setButtons(Qt::NoButton);

    QGraphicsSceneMouseEvent mouseBackDoubleClickEvent(QEvent::GraphicsSceneMouseDoubleClick);
    mouseBackDoubleClickEvent.setPos(pos);
    mouseBackDoubleClickEvent.setButton(Qt::BackButton);
    mouseBackDoubleClickEvent.setButtons(Qt::BackButton);

    QSignalSpy spyItemActivated(m_controller, &KItemListController::itemActivated);

    // Default setting: single click activation.
    m_testStyle->setActivateItemOnSingleClick(true);
    m_view->event(&mousePressEvent);
    m_view->event(&mouseReleaseEvent);
    QCOMPARE(spyItemActivated.count(), 1);
    spyItemActivated.clear();

    // Set the global setting to "double click activation".
    m_testStyle->setActivateItemOnSingleClick(false);
    m_view->event(&mousePressEvent);
    m_view->event(&mouseReleaseEvent);
    QCOMPARE(spyItemActivated.count(), 0);
    spyItemActivated.clear();

    // emulation of double click according to https://doc.qt.io/qt-6/qgraphicsscene.html#mouseDoubleClickEvent
    m_view->event(&mousePressEvent);
    m_view->event(&mouseReleaseEvent);
    m_view->event(&mouseDoubleClickEvent);
    m_view->event(&mouseReleaseEvent);
    QCOMPARE(spyItemActivated.count(), 1);
    spyItemActivated.clear();

    // right mouse button should not trigger activation
    m_view->event(&mouseRightPressEvent);
    m_view->event(&mouseRightReleaseEvent);
    m_view->event(&mouseRightDoubleClickEvent);
    m_view->event(&mouseRightReleaseEvent);
    QCOMPARE(spyItemActivated.count(), 0);

    // back mouse button should not trigger activation
    m_view->event(&mouseBackPressEvent);
    m_view->event(&mouseBackReleaseEvent);
    m_view->event(&mouseBackDoubleClickEvent);
    m_view->event(&mouseBackReleaseEvent);
    QCOMPARE(spyItemActivated.count(), 0);

    // Enforce single click activation in the controller.
    m_controller->setSingleClickActivationEnforced(true);
    m_view->event(&mousePressEvent);
    m_view->event(&mouseReleaseEvent);
    QCOMPARE(spyItemActivated.count(), 1);
    spyItemActivated.clear();

    // Do not enforce single click activation in the controller.
    m_controller->setSingleClickActivationEnforced(false);
    m_view->event(&mousePressEvent);
    m_view->event(&mouseReleaseEvent);
    QCOMPARE(spyItemActivated.count(), 0);
    spyItemActivated.clear();

    // Set the global setting back to "single click activation".
    m_testStyle->setActivateItemOnSingleClick(true);
    m_view->event(&mousePressEvent);
    m_view->event(&mouseReleaseEvent);
    QCOMPARE(spyItemActivated.count(), 1);
    spyItemActivated.clear();

    // Enforce single click activation in the controller.
    m_controller->setSingleClickActivationEnforced(true);
    m_view->event(&mousePressEvent);
    m_view->event(&mouseReleaseEvent);
    QCOMPARE(spyItemActivated.count(), 1);
    spyItemActivated.clear();

    // Restore previous settings.
    m_controller->setSingleClickActivationEnforced(true);
    m_testStyle->setActivateItemOnSingleClick(restoreSettingsSingleClick);
}

void KItemListControllerTest::testRapidRightClickShowsItemContextMenu()
{
    // Bug 504878: right-clicking an item, then rapidly right-clicking a second item, opened the
    // general view context menu instead of the second item's menu. The rapid second click is
    // delivered as a double-click rather than a press, so the item was never selected and the
    // context menu, which only targets selected items, fell back to the view menu.
    m_view->setItemLayout(KFileItemListView::IconsLayout);
    adjustGeometryForColumnCount(5);
    m_view->setScrollOffset(0);
    QCOMPARE(m_view->firstVisibleIndex(), 0);

    const QPointF firstItemPos = m_view->itemContextRect(0).center();
    const QPointF secondItemPos = m_view->itemContextRect(1).center();

    QSignalSpy spyItemContextMenu(m_controller, &KItemListController::itemContextMenuRequested);
    QSignalSpy spyViewContextMenu(m_controller, &KItemListController::viewContextMenuRequested);

    // Right-click the first item so that a different item is selected to begin with.
    QGraphicsSceneMouseEvent firstPress(QEvent::GraphicsSceneMousePress);
    firstPress.setPos(firstItemPos);
    firstPress.setButton(Qt::RightButton);
    firstPress.setButtons(Qt::RightButton);
    QGraphicsSceneMouseEvent firstRelease(QEvent::GraphicsSceneMouseRelease);
    firstRelease.setPos(firstItemPos);
    firstRelease.setButton(Qt::RightButton);
    firstRelease.setButtons(Qt::NoButton);
    m_view->event(&firstPress);
    m_view->event(&firstRelease);
    QCOMPARE(m_selectionManager->selectedItems(), KItemSet() << 0);

    // The rapid second right-click on the second item arrives as a double-click, because the
    // press that would normally precede it was consumed by dismissing the first menu.
    QGraphicsSceneMouseEvent secondDoubleClick(QEvent::GraphicsSceneMouseDoubleClick);
    secondDoubleClick.setPos(secondItemPos);
    secondDoubleClick.setButton(Qt::RightButton);
    secondDoubleClick.setButtons(Qt::RightButton);
    QGraphicsSceneMouseEvent secondRelease(QEvent::GraphicsSceneMouseRelease);
    secondRelease.setPos(secondItemPos);
    secondRelease.setButton(Qt::RightButton);
    secondRelease.setButtons(Qt::NoButton);
    m_view->event(&secondDoubleClick);
    m_view->event(&secondRelease);

    // The second item is now the only selected item.
    QCOMPARE(m_selectionManager->selectedItems(), KItemSet() << 1);

    // A context menu request on the second item therefore opens its menu, not the view menu.
    QContextMenuEvent contextMenu(QContextMenuEvent::Mouse, secondItemPos.toPoint(), secondItemPos.toPoint());
    m_view->event(&contextMenu);
    QCOMPARE(spyViewContextMenu.count(), 0);
    QCOMPARE(spyItemContextMenu.count(), 1);
    QCOMPARE(spyItemContextMenu.first().at(0).toInt(), 1);
}

/**
 * This function simulates a mouse click on an item under a given index.
 */
void KItemListControllerTest::simulateMouseClickOnItem(int index)
{
    const QPointF pos = m_view->itemContextRect(index).center();
    QGraphicsSceneMouseEvent mousePressEvent(QEvent::GraphicsSceneMousePress);
    mousePressEvent.setPos(pos);
    mousePressEvent.setButton(Qt::LeftButton);
    mousePressEvent.setButtons(Qt::LeftButton);

    QGraphicsSceneMouseEvent mouseReleaseEvent(QEvent::GraphicsSceneMouseRelease);
    mouseReleaseEvent.setPos(pos);
    mouseReleaseEvent.setButton(Qt::LeftButton);
    mouseReleaseEvent.setButtons(Qt::NoButton);

    m_view->event(&mousePressEvent);
    m_view->event(&mouseReleaseEvent);
}

void KItemListControllerTest::simulateMouseClickOnGroupHeader(int firstItemIndex)
{
    const QPointF pos = m_view->m_layouter->groupHeaderRect(firstItemIndex).center();

    QGraphicsSceneMouseEvent mousePressEvent(QEvent::GraphicsSceneMousePress);
    mousePressEvent.setPos(pos);
    mousePressEvent.setButton(Qt::LeftButton);
    mousePressEvent.setButtons(Qt::LeftButton);

    QGraphicsSceneMouseEvent mouseReleaseEvent(QEvent::GraphicsSceneMouseRelease);
    mouseReleaseEvent.setPos(pos);
    mouseReleaseEvent.setButton(Qt::LeftButton);
    mouseReleaseEvent.setButtons(Qt::NoButton);

    m_view->event(&mousePressEvent);
    m_view->event(&mouseReleaseEvent);
}

void KItemListControllerTest::testKeyboardNavigationAfterMouseSelection()
{
    QApplication::setLayoutDirection(Qt::LeftToRight);
    m_view->setLayoutDirection(Qt::LeftToRight);
    m_view->setItemLayout(KFileItemListView::IconsLayout);
    m_model->setGroupedSorting(false);

    adjustGeometryForColumnCount(3);
    QCOMPARE(m_view->m_layouter->m_columnCount, 3);

    m_view->setScrollOffset(0);
    QCOMPARE(m_view->firstVisibleIndex(), 0);

    simulateMouseClickOnItem(0);
    QCOMPARE(m_selectionManager->currentItem(), 0);

    QTest::keyClick(m_container, Qt::Key_Down);
    QCOMPARE(m_selectionManager->currentItem(), 3);

    QTest::keyClick(m_container, Qt::Key_Down);
    QCOMPARE(m_selectionManager->currentItem(), 6);

    simulateMouseClickOnItem(1);
    QCOMPARE(m_selectionManager->currentItem(), 1);

    QTest::keyClick(m_container, Qt::Key_Down);
    QCOMPARE(m_selectionManager->currentItem(), 4);

    QTest::keyClick(m_container, Qt::Key_Down);
    QCOMPARE(m_selectionManager->currentItem(), 7);

    simulateMouseClickOnItem(2);
    QCOMPARE(m_selectionManager->currentItem(), 2);

    QTest::keyClick(m_container, Qt::Key_Down);
    QCOMPARE(m_selectionManager->currentItem(), 5);

    QTest::keyClick(m_container, Qt::Key_Down);
    QCOMPARE(m_selectionManager->currentItem(), 8);

    simulateMouseClickOnItem(10);
    QCOMPARE(m_selectionManager->currentItem(), 10);

    QTest::keyClick(m_container, Qt::Key_Up);
    QCOMPARE(m_selectionManager->currentItem(), 7);

    QTest::keyClick(m_container, Qt::Key_Up);
    QCOMPARE(m_selectionManager->currentItem(), 4);
}

void KItemListControllerTest::adjustGeometryForColumnCount(int count)
{
    const QSize size = m_view->itemSize().toSize();

    QRect rect = m_container->geometry();
    rect.setSize(size * count);
    m_container->setGeometry(rect);

    // Increase the size of the container until the correct column count is reached.
    while (m_view->m_layouter->m_columnCount < count) {
        rect = m_container->geometry();
        rect.setSize(rect.size() + size);
        m_container->setGeometry(rect);
    }
}

void KItemListControllerTest::simulateDragMove(const QPointF &pos, QMimeData *mimeData)
{
    QGraphicsSceneDragDropEvent ev(QEvent::GraphicsSceneDragMove);
    ev.setPos(pos);
    ev.setMimeData(mimeData);
    ev.setProposedAction(Qt::CopyAction);
    m_view->event(&ev);
}

void KItemListControllerTest::simulateDragLeave(QMimeData *mimeData)
{
    QGraphicsSceneDragDropEvent ev(QEvent::GraphicsSceneDragLeave);
    ev.setMimeData(mimeData);
    m_view->event(&ev);
}

/**
 * Dragging over the same item repeatedly must not emit itemHovered more than once.
 * Moving to a different item must emit itemUnhovered for the old and itemHovered for the new.
 */
void KItemListControllerTest::testDragMoveHoverIdempotency()
{
    m_view->setItemLayout(KFileItemListView::IconsLayout);
    m_view->setItemSize(QSizeF(100, 100));
    adjustGeometryForColumnCount(3);
    m_view->setScrollOffset(0);

    QMimeData mimeData;
    mimeData.setUrls({QUrl("file:///external/dragged-file")});

    // itemContextRect() is empty until the item's widget has been laid out, which can take
    // more than one event-loop iteration after an item-size and geometry change on slow CI.
    // Wait for it so the drag positions land on the items and not on the (0, 0) corner.
    QTRY_VERIFY(!m_view->itemContextRect(0).isEmpty());
    QTRY_VERIFY(!m_view->itemContextRect(1).isEmpty());

    const QPointF pos0 = m_view->itemContextRect(0).center();
    const QPointF pos1 = m_view->itemContextRect(1).center();

    QSignalSpy hoveredSpy(m_controller, &KItemListController::itemHovered);
    QSignalSpy unhoveredSpy(m_controller, &KItemListController::itemUnhovered);

    // First drag-move over item 0: itemHovered(0) must fire.
    simulateDragMove(pos0, &mimeData);
    QCOMPARE(hoveredSpy.count(), 1);
    QCOMPARE(hoveredSpy.first().first().toInt(), 0);
    QCOMPARE(unhoveredSpy.count(), 0);

    // Repeated drag-move over the same item: the isHovered() guard must suppress
    // a second itemHovered emission.
    simulateDragMove(pos0, &mimeData);
    QCOMPARE(hoveredSpy.count(), 1);
    QCOMPARE(unhoveredSpy.count(), 0);

    // Drag-move to item 1: itemUnhovered(0) then itemHovered(1).
    simulateDragMove(pos1, &mimeData);
    QCOMPARE(unhoveredSpy.count(), 1);
    QCOMPARE(unhoveredSpy.first().first().toInt(), 0);
    QCOMPARE(hoveredSpy.count(), 2);
    QCOMPARE(hoveredSpy.at(1).first().toInt(), 1);

    // Repeated drag-move over item 1: no additional signals.
    simulateDragMove(pos1, &mimeData);
    QCOMPARE(unhoveredSpy.count(), 1);
    QCOMPARE(hoveredSpy.count(), 2);

    simulateDragLeave(&mimeData);
}

/**
 * Verify that dragLeaveEvent emits itemUnhovered for the currently hovered item
 * and does not emit spurious signals when nothing is hovered.
 */
void KItemListControllerTest::testDragLeaveHoverCleanup()
{
    m_view->setItemLayout(KFileItemListView::IconsLayout);
    m_view->setItemSize(QSizeF(100, 100));
    adjustGeometryForColumnCount(3);
    m_view->setScrollOffset(0);

    QMimeData mimeData;
    mimeData.setUrls({QUrl("file:///external/dragged-file")});

    // itemContextRect() is empty until the item's widget has been laid out (see
    // testDragMoveHoverIdempotency). Wait so the drag position lands on the item.
    QTRY_VERIFY(!m_view->itemContextRect(0).isEmpty());

    const QPointF pos0 = m_view->itemContextRect(0).center();

    QSignalSpy hoveredSpy(m_controller, &KItemListController::itemHovered);
    QSignalSpy unhoveredSpy(m_controller, &KItemListController::itemUnhovered);

    // Establish a hovered item via drag-move.
    simulateDragMove(pos0, &mimeData);
    QCOMPARE(hoveredSpy.count(), 1);
    QCOMPARE(unhoveredSpy.count(), 0);

    // Drag-leave must emit itemUnhovered for the hovered item.
    simulateDragLeave(&mimeData);
    QCOMPARE(unhoveredSpy.count(), 1);
    QCOMPARE(unhoveredSpy.first().first().toInt(), 0);
    QCOMPARE(hoveredSpy.count(), 1);

    // A second drag-leave with nothing hovered must not emit any signal.
    simulateDragLeave(&mimeData);
    QCOMPARE(unhoveredSpy.count(), 1);
    QCOMPARE(hoveredSpy.count(), 1);
}

void KItemListControllerTest::testCollapsibleGroups()
{
    QApplication::setLayoutDirection(Qt::LeftToRight);
    m_view->setLayoutDirection(Qt::LeftToRight);
    m_view->setItemLayout(KFileItemListView::IconsLayout);
    m_view->setScrollOrientation(Qt::Vertical);

    m_model->setGroupedSorting(false);
    QCOMPARE(m_model->groupedSorting(), false);
    m_model->setGroupedSorting(true);
    QCOMPARE(m_model->groupedSorting(), true);
    QVERIFY(m_view->m_collapsedGroups.isEmpty());

    adjustGeometryForColumnCount(3);
    QCOMPARE(m_view->m_layouter->m_columnCount, 3);
    m_view->setScrollOffset(0);
    QCOMPARE(m_view->firstVisibleIndex(), 0);

    const QList<std::pair<int, QVariant>> groups = m_model->groups();
    QVERIFY(groups.count() >= 2);
    QCOMPARE(groups.at(0).first, 0);
    QCOMPARE(groups.at(1).first, 3);
    const QVariant groupAData = groups.at(0).second;

    QVERIFY(m_view->m_layouter->isFirstGroupItem(0));
    QVERIFY(!m_view->m_layouter->isCollapsedGroupItem(0));
    QVERIFY(!m_view->m_layouter->itemRect(0).isEmpty());

    KItemListGroupHeader *groupHeaderA = m_view->m_visibleGroups.value(0);
    QVERIFY(groupHeaderA);
    QVERIFY(!groupHeaderA->isCollapsed());

    const QRectF itemRectBeforeCollapse = m_view->m_layouter->itemRect(3);
    QVERIFY(!itemRectBeforeCollapse.isEmpty());

    simulateMouseClickOnGroupHeader(0);

    QVERIFY(m_view->m_collapsedGroups.contains(groupAData));
    QVERIFY(groupHeaderA->isCollapsed());
    QVERIFY(m_view->m_layouter->isCollapsedGroupFirstItem(0));
    QVERIFY(m_view->m_layouter->isCollapsedGroupItem(0));
    QVERIFY(m_view->m_layouter->isCollapsedGroupItem(1));
    QVERIFY(m_view->m_layouter->isCollapsedGroupItem(2));
    QVERIFY(!m_view->m_layouter->isCollapsedGroupItem(3));

    QVERIFY(m_view->m_layouter->itemRect(0).isEmpty());
    QVERIFY(m_view->m_layouter->itemRect(1).isEmpty());
    QVERIFY(m_view->m_layouter->itemRect(2).isEmpty());

    QVERIFY(!m_view->m_layouter->groupHeaderRect(0).isEmpty());

    const QRectF itemRectAfterCollapse = m_view->m_layouter->itemRect(3);
    QVERIFY(!itemRectAfterCollapse.isEmpty());
    QVERIFY(itemRectAfterCollapse.top() < itemRectBeforeCollapse.top());

    simulateMouseClickOnGroupHeader(0);

    QVERIFY(!m_view->m_collapsedGroups.contains(groupAData));
    QVERIFY(!groupHeaderA->isCollapsed());
    QVERIFY(!m_view->m_layouter->isCollapsedGroupItem(0));
    QVERIFY(!m_view->m_layouter->itemRect(0).isEmpty());
    QCOMPARE(m_view->m_layouter->itemRect(3), itemRectBeforeCollapse);
}

void KItemListControllerTest::testRestartingInlineRenameKeepsEditor()
{
    // Regression test: triggering inline renaming again on the item that is already being
    // renamed (e.g. pressing F2 a second time) must be a no-op. It must NOT cancel the running
    // edit - doing so used to silently discard the pending rename, so a later commit did nothing.
    // See KItemListView::editRole().
    m_selectionManager->setCurrentItem(0);

    m_view->editRole(0, "text"); // start editing item 0

    QSignalSpy canceledSpy(m_view, &KItemListView::roleEditingCanceled);
    QSignalSpy finishedSpy(m_view, &KItemListView::roleEditingFinished);
    QVERIFY(canceledSpy.isValid());

    m_view->editRole(0, "text"); // "second F2" on the same item and role

    // The ongoing edit must be left untouched: neither canceled nor finished.
    QCOMPARE(canceledSpy.count(), 0);
    QCOMPARE(finishedSpy.count(), 0);

    // Sanity check that the edit really was live: clearing the edited role now cancels it.
    m_view->editRole(0, QByteArray());
    QVERIFY(canceledSpy.count() >= 1);
}

void KItemListControllerTest::testTypeControlKeysOnSearch()
{
    QTest::keyClick(m_container, 'd');
    QCOMPARE(m_selectionManager->currentItem(), 9);

    // keyClick() would send "g" as the text, a real Ctrl+G sends the BEL character
    QTest::sendKeyEvent(QTest::Click, m_container, Qt::Key_G, QStringLiteral("\a"), Qt::ControlModifier);
    QCOMPARE(m_selectionManager->currentItem(), 9);

    QTest::keyClick(m_container, '4');
    QCOMPARE(m_selectionManager->currentItem(), 12);

    // Backspace removes the 4, so typing 2 searches for d2
    QTest::keyClick(m_container, Qt::Key_Backspace);
    QTest::keyClick(m_container, '2');
    QCOMPARE(m_selectionManager->currentItem(), 10);
}

QTEST_MAIN(KItemListControllerTest)

#include "kitemlistcontrollertest.moc"
