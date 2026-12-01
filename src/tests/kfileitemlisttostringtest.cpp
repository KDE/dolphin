/*
    SPDX-FileCopyrightText: 2026 Méven Car <meven@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "kitemviews/kfileitemlisttostring.h"

#include <KFileItem>

#include <QFont>
#include <QFontMetrics>
#include <QTest>

#include <sys/stat.h>

class KFileItemListToStringTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testCount_data();
    void testCount();
};

static KFileItem item(const QString &name, mode_t mode)
{
    // The folder does not exist, so the text can only come from the items.
    return KFileItem(QUrl::fromLocalFile(QStringLiteral("/nonexistent-dolphin-test/") + name), QString(), mode);
}

void KFileItemListToStringTest::testCount_data()
{
    QTest::addColumn<KFileItemList>("items");
    QTest::addColumn<QString>("selected");
    QTest::addColumn<QString>("unselected");

    KFileItemList files;
    KFileItemList folders;
    for (int i = 0; i < 6; ++i) {
        files << item(QStringLiteral("file%1").arg(i), S_IFREG);
        folders << item(QStringLiteral("folder%1").arg(i), S_IFDIR);
    }
    KFileItemList mixed = files.mid(0, 3);
    mixed << folders.mid(0, 3);

    QTest::newRow("files") << files << QStringLiteral("6 Selected Files") << QStringLiteral("6 Files");
    QTest::newRow("folders") << folders << QStringLiteral("6 Selected Folders") << QStringLiteral("6 Folders");
    QTest::newRow("mixed") << mixed << QStringLiteral("6 Selected Items") << QStringLiteral("6 Items");
    QTest::newRow("empty") << KFileItemList() << QStringLiteral("0 Selected Items") << QStringLiteral("0 Items");
}

void KFileItemListToStringTest::testCount()
{
    QFETCH(KFileItemList, items);
    QFETCH(QString, selected);
    QFETCH(QString, unselected);

    const QFontMetrics fontMetrics(QFont{});
    QCOMPARE(fileItemListToString(items, 10000, fontMetrics, ItemsState::Selected), selected);
    QCOMPARE(fileItemListToString(items, 10000, fontMetrics, ItemsState::None), unselected);
}

QTEST_MAIN(KFileItemListToStringTest)

#include "kfileitemlisttostringtest.moc"
