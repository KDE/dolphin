/*
 * SPDX-FileCopyrightText: 2011 Tirtha Chatterjee <tirtha.p.chatterjee@gmail.com>
 *
 * Based on the Itemviews NG project from Trolltech Labs
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KITEMLISTKEYBOARDSEARCHMANAGER_H
#define KITEMLISTKEYBOARDSEARCHMANAGER_H

#include "dolphin_export.h"
#include "kitemviews/kitemset.h"

#include <QElapsedTimer>
#include <QObject>
#include <QString>

/**
 * @brief Controls the keyboard searching ability for a KItemListController.
 *
 * @see KItemListController
 * @see KItemModelBase
 */
class DOLPHIN_EXPORT KItemListKeyboardSearchManager : public QObject
{
    Q_OBJECT

public:
    explicit KItemListKeyboardSearchManager(QObject *parent = nullptr);
    ~KItemListKeyboardSearchManager() override;

    /**
     * Add \a keys to the text buffer used for searching. If \a searchBackwards
     * is true, the match before the current item is selected instead of the one
     * after it (used for Shift+letter backward navigation).
     */
    void addKeys(const QString &keys, bool searchBackwards = false);

    /**
     * Sets the delay after which the search is cancelled to \a milliseconds.
     * If the time interval between two calls of addKeys(const QString&) is
     * larger than this, the second call will start a new search, rather than
     * combining the keys received from both calls to a single search string.
     */
    void setTimeout(qint64 milliseconds);
    qint64 timeout() const;

    void cancelSearch();

    /**
     * @return \c true if search as you type is active, or \c false otherwise.
     */
    bool isSearchAsYouTypeActive() const;

    /**
     * Removes the last character from the text buffer used for searching.
     * @return \c true if search as you type was active and a character was removed,
     *         or \c false otherwise.
     */
    bool removeLastKey();

public Q_SLOTS:

    void slotCurrentChanged(int current, int previous);
    void slotSelectionChanged(const KItemSet &current, const KItemSet &previous);

Q_SIGNALS:
    /**
     * Is emitted if the current item should be changed corresponding
     * to \a text.
     * @param searchFromNextItem If true start searching from item next to the
     *                           current item. Otherwise, search from the
     *                           current item.
     * @param searchBackwards    If true search towards the beginning of the list
     *                           instead of towards the end.
     */
    void changeCurrentItem(const QString &string, bool searchFromNextItem, bool searchBackwards, bool *found);

private:
    bool shouldClearSearchIfInputTimeReached();

    QString m_searchedString;
    /** Measures the time since the last key press. */
    QElapsedTimer m_keyboardInputTime;
    /** Time in milliseconds in which a key press is considered as a continuation of the previous search input. */
    qint64 m_timeout;
    QString m_lastSuccessfulSearch;
};

#endif
