/*
 * SPDX-FileCopyrightText: 2026 Sebastian Englbrecht
 * SPDX-FileCopyrightText: 2026 Méven Car <meven@kde.org>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "testenvironment.h"

#include <QObject>
#include <QUrl>

class DolphinColumnPane;
class DolphinColumnsView;
class TestDir;

/**
 * @brief The fixture of the tests of DolphinColumnsView (Miller Columns).
 *
 * Test directory structure:
 *   root/
 *     alpha/
 *       alpha-child/
 *         deep-file.txt
 *       file1.txt
 *       file2.txt
 *     beta/
 *       beta-file.txt
 *     gamma/           (empty directory)
 *     single-file.txt
 *
 * DolphinColumnsView auto-selects the first item when a column loads.
 * If the first item is a directory, a child column is opened automatically.
 * This means the initial column count after construction may be > 1.
 */
class DolphinColumnsViewTestBase : public QObject
{
    Q_OBJECT

public:
    static void initMain()
    {
        TestEnvironment::isolate();
    }

protected Q_SLOTS:
    void init();
    void cleanup();

protected:
    void waitForStableState();
    void resetSettings();
    bool isLoading() const;
    static int indexOfName(const DolphinColumnPane *pane, const QString &name);
    /// A left press and its release on the item at @p index, as a click delivers them.
    void clickItem(DolphinColumnPane *pane, int index);
    QUrl urlOf(const QString &relativePath) const;
    void navigateRight();
    void navigateLeft();
    void selectItemInColumn(int columnIndex, const QString &name);
    void activateColumn(int index);
    void sendKeyToActivePane(Qt::Key key, Qt::KeyboardModifiers mod = Qt::NoModifier);

    DolphinColumnsView *m_view = nullptr;
    TestDir *m_testDir = nullptr;
};
