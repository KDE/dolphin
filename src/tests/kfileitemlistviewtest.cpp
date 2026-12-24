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
#include "kitemviews/kstandarditemlistwidget.h"
#include "kitemviews/private/kitemlistviewanimation.h"
#include "testdir.h"
#include "testenvironment.h"

#include <KDirLister>
#include <KFormat>

#include <QGraphicsView>
#include <QGraphicsWidget>
#include <QProxyStyle>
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

QTEST_MAIN(KFileItemListViewTest)

#include "kfileitemlistviewtest.moc"
