/*
 * SPDX-FileCopyrightText: 2011 Peter Penz <peter.penz19@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kitemviews/kfileitemlistview.h"
#include "dolphin_contentdisplaysettings.h"
#include "kitemviews/kfileitemmodel.h"
#include "kitemviews/kitemlistcontainer.h"
#include "kitemviews/kitemlistcontroller.h"
#include "kitemviews/kitemlistgroupheader.h"
#include "kitemviews/kitemlistheader.h"
#include "kitemviews/kstandarditemlistwidget.h"
#include "kitemviews/private/kitemlistheaderwidget.h"
#include "kitemviews/private/kitemlistviewanimation.h"
#include "testdir.h"
#include "testenvironment.h"

#include <KDirLister>
#include <KFormat>

#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QGraphicsWidget>
#include <QProxyStyle>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTest>

class KFileItemListViewTest : public QObject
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
    void testGroupedItemChanges();
    void testEmptiedFolderShowsNoGroupHeader();
    void testInstantAnimationDuration();
    void testRelativeDateFollowsTheClock();
    void testColumnSizeRecalculationAfterItemCountChange_data();
    void testColumnSizeRecalculationAfterItemCountChange();
    void testDragRightEdgeOfLastColumn_data();
    void testDragRightEdgeOfLastColumn();

private:
    KFileItemListView *m_listView;
    KFileItemModel *m_model;
    TestDir *m_testDir;
    QGraphicsView *m_graphicsView;
};

void KFileItemListViewTest::init()
{
    qRegisterMetaType<KItemRangeList>("KItemRangeList");
    qRegisterMetaType<KFileItemList>("KFileItemList");

    m_testDir = new TestDir();
    m_model = new KFileItemModel();
    m_model->m_dirLister->setAutoUpdate(false);

    m_listView = new KFileItemListView();
    m_listView->onModelChanged(m_model, nullptr);

    m_graphicsView = new QGraphicsView();
    m_graphicsView->show();
#ifdef Q_OS_WIN
    if (!QTest::qWaitForWindowExposed(m_graphicsView)) {
        QSKIP("Window not exposed on Windows, probably running in a headless CI environment.");
    }
#else
    QVERIFY(QTest::qWaitForWindowExposed(m_graphicsView));
#endif
}

void KFileItemListViewTest::cleanup()
{
    delete m_graphicsView;
    m_graphicsView = nullptr;

    delete m_listView;
    m_listView = nullptr;

    delete m_model;
    m_model = nullptr;

    delete m_testDir;
    m_testDir = nullptr;
}

/**
 * If grouping is enabled, the group headers must be updated
 * when items have been inserted or removed. This updating
 * may only be done after all multiple ranges have been inserted
 * or removed and not after each individual range (see description
 * in #ifndef QT_NO_DEBUG-block of KItemListView::slotItemsInserted()
 * and KItemListView::slotItemsRemoved()). This test inserts and
 * removes multiple ranges and will trigger the Q_ASSERT in the
 * ifndef QT_NO_DEBUG-block in case if a group-header will be updated
 * too early.
 */
void KFileItemListViewTest::testGroupedItemChanges()
{
    QSignalSpy itemsInsertedSpy(m_model, &KFileItemModel::itemsInserted);
    QVERIFY(itemsInsertedSpy.isValid());
    QSignalSpy itemsRemovedSpy(m_model, &KFileItemModel::itemsRemoved);
    QVERIFY(itemsRemovedSpy.isValid());

    m_model->setGroupedSorting(true);

    m_testDir->createFiles({"1", "3", "5"});
    m_model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 3);

    m_testDir->createFiles({"2", "4"});
    m_model->m_dirLister->updateDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QCOMPARE(m_model->count(), 5);

    m_testDir->removeFiles({"1", "3", "5"});
    m_model->m_dirLister->updateDirectory(m_testDir->url());
    QVERIFY(itemsRemovedSpy.wait());
    QCOMPARE(m_model->count(), 2);
}

void KFileItemListViewTest::testEmptiedFolderShowsNoGroupHeader()
{
    auto *model = new KFileItemModel();
    model->m_dirLister->setAutoUpdate(false);
    model->setGroupedSorting(true);
    auto *view = new KFileItemListView();
    std::unique_ptr<KItemListContainer> container(new KItemListContainer(new KItemListController(model, view)));
    container->resize(500, 500);
    container->show();
    QVERIFY(QTest::qWaitForWindowExposed(container.get()));

    const auto visibleGroupHeaderCount = [view]() {
        const QList<QGraphicsItem *> children = view->childItems();
        return std::count_if(children.cbegin(), children.cend(), [](QGraphicsItem *item) {
            return item->isVisible() && dynamic_cast<KItemListGroupHeader *>(item);
        });
    };

    QSignalSpy itemsInsertedSpy(model, &KFileItemModel::itemsInserted);
    QSignalSpy itemsRemovedSpy(model, &KFileItemModel::itemsRemoved);
    m_testDir->createFiles({"a", "b", "c"});
    model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QTRY_COMPARE(visibleGroupHeaderCount(), 3);

    m_testDir->removeFiles({"a", "b", "c"});
    model->m_dirLister->updateDirectory(m_testDir->url());
    QVERIFY(itemsRemovedSpy.wait());
    QCOMPARE(model->count(), 0);
    QTRY_COMPARE(visibleGroupHeaderCount(), 0);
}

namespace
{
class InstantAnimationStyle : public QProxyStyle
{
public:
    using QProxyStyle::QProxyStyle;
    int styleHint(StyleHint hint, const QStyleOption *option = nullptr, const QWidget *widget = nullptr, QStyleHintReturn *returnData = nullptr) const override
    {
        if (hint == SH_Widget_Animation_Duration) {
            return 0; // Simulate Plasma "Instant" animation setting
        }
        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }
};
}

/**
 * A relative date such as "Just now" reads differently as time passes, and the view shows the new
 * text without a reload, while an old date stays as it is. See bug 530589.
 */
void KFileItemListViewTest::testRelativeDateFollowsTheClock()
{
    ContentDisplaySettings::setUseShortRelativeDates(true);
    auto *model = new KFileItemModel();
    model->m_dirLister->setAutoUpdate(false);
    auto *view = new KFileItemListView();
    std::unique_ptr<KItemListContainer> container(new KItemListContainer(new KItemListController(model, view)));
    container->resize(500, 500);
    container->show();
    QVERIFY(QTest::qWaitForWindowExposed(container.get()));

    view->setVisibleRoles({"text", "modificationtime"});
    QVERIFY(view->m_relativeDatesTimer->isActive());

    // "Just now" becomes "2 minutes ago" when the file is 120 seconds old
    const QDateTime recentTime = QDateTime::fromSecsSinceEpoch(QDateTime::currentSecsSinceEpoch() - 117);
    m_testDir->createFile(QStringLiteral("recent"), QByteArray("test"), recentTime);
    m_testDir->createFile(QStringLiteral("old"), QByteArray("test"), recentTime.addDays(-10));
    QSignalSpy itemsInsertedSpy(model, &KFileItemModel::itemsInserted);
    model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());
    QTRY_COMPARE(view->visibleItemListWidgets().count(), 2);

    auto widgetFor = [view](const QString &name) {
        const QList<KItemListWidget *> widgets = view->visibleItemListWidgets();
        const auto it = std::find_if(widgets.cbegin(), widgets.cend(), [&name](KItemListWidget *widget) {
            return widget->value("text").toString() == name;
        });
        return it == widgets.cend() ? nullptr : static_cast<KStandardItemListWidget *>(*it);
    };
    auto shownDate = [](KStandardItemListWidget *widget) {
        widget->triggerCacheRefreshing();
        return widget->m_textInfo.value("modificationtime")->staticText.text();
    };
    KStandardItemListWidget *recent = widgetFor(QStringLiteral("recent"));
    KStandardItemListWidget *old = widgetFor(QStringLiteral("old"));
    QVERIFY(recent && old);

    const KFormat formatter;
    const QString justNow = formatter.formatRelativeDateTime(recentTime, QLocale::ShortFormat);
    QCOMPARE(shownDate(recent), justNow);
    shownDate(old);
    QTRY_VERIFY_WITH_TIMEOUT(formatter.formatRelativeDateTime(recentTime, QLocale::ShortFormat) != justNow, 10000);

    view->refreshRelativeDates();
    QVERIFY(!old->m_dirtyContent);
    QCOMPARE(shownDate(recent), formatter.formatRelativeDateTime(recentTime, QLocale::ShortFormat));

    view->setVisibleRoles({"text", "size"});
    QVERIFY(!view->m_relativeDatesTimer->isActive());
}

void KFileItemListViewTest::testInstantAnimationDuration()
{
    KItemListViewAnimation anim;
    QGraphicsWidget widget;
    InstantAnimationStyle instantStyle;
    widget.setStyle(&instantStyle);

    QSignalSpy finishedSpy(&anim, &KItemListViewAnimation::finished);
    anim.start(&widget, KItemListViewAnimation::DeleteAnimation);

    // With instant animation (SH_Widget_Animation_Duration == 0), the animation duration is 1ms
    // and completes in the next event loop tick.
    QVERIFY(finishedSpy.wait(100));
    QVERIFY(!anim.isStarted(&widget, KItemListViewAnimation::DeleteAnimation));
}

void KFileItemListViewTest::testColumnSizeRecalculationAfterItemCountChange_data()
{
    QTest::addColumn<KStandardItemListView::ItemLayout>("layout");
    QTest::newRow("details") << KStandardItemListView::DetailsLayout;
    QTest::newRow("compact") << KStandardItemListView::CompactLayout;
}

void KFileItemListViewTest::testColumnSizeRecalculationAfterItemCountChange()
{
    QFETCH(KStandardItemListView::ItemLayout, layout);

    // Include the element count, then restore it at the end.
    const auto previousMode = ContentDisplaySettings::directorySizeMode();
    ContentDisplaySettings::setDirectorySizeMode(ContentDisplaySettings::EnumDirectorySizeMode::ContentCount);
    const auto restoreMode = qScopeGuard([previousMode] {
        ContentDisplaySettings::setDirectorySizeMode(previousMode);
    });

    // Real view with container.
    auto *model = new KFileItemModel();
    auto *view = new KFileItemListView();
    KItemListContainer container(new KItemListController(model, view));
#ifndef QT_NO_ACCESSIBILITY
    view->setAccessibleParentsObject(&container);
#endif
    view->setItemLayout(layout);
    view->setVisibleRoles({"text", "size"});
    container.resize(600, 400);
    container.show();
    QVERIFY(QTest::qWaitForWindowExposed(&container));

    // Wait for the actual count, or it will overwrite the value.
    m_testDir->createFile(QStringLiteral("d/file"));
    model->loadDirectory(m_testDir->url());
    QTRY_COMPARE(model->count(), 1);
    QTRY_COMPARE(model->data(0).value("count").toInt(), 1);

    // Update the item count.
    SmallHash data;
    data.insert("count", 1234567);
    QVERIFY(model->setData(0, data));

    // Text should fit.
    const qreal textWidth = view->styleOption().fontMetrics.horizontalAdvance(QStringLiteral("1234567 items"));
    const qreal width = layout == KStandardItemListView::DetailsLayout ? view->header()->columnWidth("size") : view->itemRect(0).width();
    QVERIFY2(width > textWidth, qPrintable(QStringLiteral("%1 <= %2").arg(width).arg(textWidth)));
}

void KFileItemListViewTest::testDragRightEdgeOfLastColumn_data()
{
    QTest::addColumn<bool>("automaticResizing");
    QTest::addColumn<qreal>("rightPadding");
    QTest::addColumn<bool>("resizesColumn");

    QTest::newRow("custom widths") << false << 20.0 << true;
    QTest::newRow("custom widths, huge padding") << false << 3000.0 << true;
    QTest::newRow("automatic widths") << true << 100.0 << false;
    QTest::newRow("automatic widths, huge padding") << true << 3000.0 << true;
}

/**
 * The right edge of the last column must follow the mouse in both directions, either by
 * resizing the column or by letting the name column make room for the side padding.
 */
void KFileItemListViewTest::testDragRightEdgeOfLastColumn()
{
    QFETCH(const bool, automaticResizing);
    QFETCH(const qreal, rightPadding);
    QFETCH(const bool, resizesColumn);

    auto *model = new KFileItemModel();
    model->m_dirLister->setAutoUpdate(false);
    auto *view = new KFileItemListView();
    std::unique_ptr<KItemListContainer> container(new KItemListContainer(new KItemListController(model, view)));
    container->resize(1000, 500);
    view->setItemLayout(KFileItemListView::DetailsLayout);
    view->setVisibleRoles({"text", "size"});
    view->setHeaderVisible(true);
    container->show();
    QVERIFY(QTest::qWaitForWindowExposed(container.get()));

    QSignalSpy itemsInsertedSpy(model, &KFileItemModel::itemsInserted);
    m_testDir->createFiles({"a", "b", "c"});
    model->loadDirectory(m_testDir->url());
    QVERIFY(itemsInsertedSpy.wait());

    KItemListHeader *header = view->header();
    header->setAutomaticColumnResizing(automaticResizing);
    if (!automaticResizing) {
        header->setColumnWidths({{"text", 300}, {"size", 200}});
    }
    header->setSidePadding(20, rightPadding);

    KItemListHeaderWidget *headerWidget = nullptr;
    const QList<QGraphicsItem *> children = view->childItems();
    for (QGraphicsItem *child : children) {
        if (auto *widget = dynamic_cast<KItemListHeaderWidget *>(child)) {
            headerWidget = widget;
        }
    }
    QVERIFY(headerWidget);

    const auto rightEdge = [header]() {
        return header->leftPadding() + header->columnWidth("text") + header->columnWidth("size");
    };
    const auto moveMouse = [headerWidget](QEvent::Type type, qreal x, qreal lastX) {
        QGraphicsSceneMouseEvent event(type);
        event.setButton(type == QEvent::GraphicsSceneMouseMove ? Qt::NoButton : Qt::LeftButton);
        event.setButtons(type == QEvent::GraphicsSceneMouseRelease ? Qt::NoButton : Qt::LeftButton);
        event.setPos(QPointF(x, headerWidget->size().height() / 2));
        event.setLastPos(QPointF(lastX, headerWidget->size().height() / 2));
        headerWidget->scene()->sendEvent(headerWidget, &event);
    };

    QSignalSpy widthChangeFinishedSpy(header, &KItemListHeader::columnWidthChangeFinished);
    for (const int step : {5, -5}) {
        const qreal oldEdge = rightEdge();
        const qreal oldWidth = header->columnWidth("size");
        const qreal oldPadding = header->rightPadding();

        qreal x = oldEdge;
        moveMouse(QEvent::GraphicsSceneMousePress, x, x);
        for (int i = 0; i < 6; ++i) {
            moveMouse(QEvent::GraphicsSceneMouseMove, x + step, x);
            x += step;
        }
        moveMouse(QEvent::GraphicsSceneMouseRelease, x, x);

        QCOMPARE(rightEdge(), oldEdge + 6 * step);
        QCOMPARE(header->columnWidth("size"), resizesColumn ? oldWidth + 6 * step : oldWidth);
        QCOMPARE(header->rightPadding(), resizesColumn ? oldPadding : oldPadding - 6 * step);
    }
    QCOMPARE(widthChangeFinishedSpy.count(), resizesColumn ? 2 : 0);
    QCOMPARE(header->automaticColumnResizing(), !resizesColumn);
}

QTEST_MAIN(KFileItemListViewTest)

#include "kfileitemlistviewtest.moc"
