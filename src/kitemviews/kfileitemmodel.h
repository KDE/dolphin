/*
 * SPDX-FileCopyrightText: 2011 Peter Penz <peter.penz19@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KFILEITEMMODEL_H
#define KFILEITEMMODEL_H

#include "dolphin_export.h"
#include "kitemviews/kitemmodelbase.h"
#include "kitemviews/private/kfileitemmodelfilter.h"
#include "smallhash.h"

#include <KFileItem>
#include <KLazyLocalizedString>

#include <QCollator>
#include <QDate>
#include <QHash>
#include <QSet>
#include <QUrl>
#include <QVariant>

class KDirLister;

class QTimer;

namespace KIO
{
class Job;
}

/**
 * @brief KItemModelBase implementation for KFileItems.
 *
 * Allows to load items of a directory. Sorting and grouping of
 * items are supported. Roles that are not part of KFileItem can
 * be added with KFileItemModel::setData().
 *
 * Recursive expansion of sub-directories is supported by
 * KFileItemModel::setExpanded().
 */
class DOLPHIN_EXPORT KFileItemModel : public KItemModelBase
{
    Q_OBJECT

public:
    explicit KFileItemModel(QObject *parent = nullptr);
    ~KFileItemModel() override;

    /**
     * Loads the directory specified by \a url. The signals
     * directoryLoadingStarted(), directoryLoadingProgress() and directoryLoadingCompleted()
     * indicate the current state of the loading process. The items
     * of the directory are added after the loading has been completed.
     */
    void loadDirectory(const QUrl &url);

    /**
     * Throws away all currently loaded items and refreshes the directory
     * by reloading all items again.
     */
    void refreshDirectory(const QUrl &url);

    /**
     * @return Parent directory of the items that are shown. In case
     *         if a directory tree is shown, KFileItemModel::dir() returns
     *         the root-parent of all items.
     * @see rootItem()
     */
    QUrl directory() const override;

    /**
     * Cancels the loading of a directory which has been started by either
     * loadDirectory() or refreshDirectory().
     */
    void cancelDirectoryLoading();

    int count() const override;
    SmallHash data(int index) const override;
    QUrl url(int index) const override;
    bool setData(int index, const SmallHash &values) override;

    /**
     * Sets a separate sorting with directories first (true) or a mixed
     * sorting of files and directories (false).
     */
    void setSortDirectoriesFirst(bool dirsFirst);
    bool sortDirectoriesFirst() const;

    /**
     * Sets a separate sorting with hidden files and folders last (true) or not (false).
     */
    void setSortHiddenLast(bool hiddenLast);
    bool sortHiddenLast() const;

    void setShowHiddenFiles(bool show);
    bool showHiddenFiles() const;

    /**
     * If set to true, only directories are shown as items of the model. Files
     * are ignored.
     */
    void setShowDirectoriesOnly(bool enabled);
    bool showDirectoriesOnly() const;

    QMimeData *createMimeData(const KItemSet &indexes) const override;

    int indexForKeyboardSearch(const QString &text, int startFromIndex = 0, bool searchBackwards = false) const override;

    bool supportsDropping(int index) const override;

    bool canEnterOnHover(int index) const override;

    QString roleDescription(const QByteArray &role) const override;

    QList<std::pair<int, QVariant>> groups() const override;

    /**
     * @return The file-item for the index \a index. If the index is in a valid
     *         range it is assured that the file-item is not null. The runtime
     *         complexity of this call is O(1).
     */
    KFileItem fileItem(int index) const;

    /**
     * @return The file-item for the url \a url. If no file-item with the given
     *         URL is found KFileItem::isNull() will be true for the returned
     *         file-item. The runtime complexity of this call is O(1).
     */
    KFileItem fileItem(const QUrl &url) const;

    /**
     * @return The index for the file-item \a item. -1 is returned if no file-item
     *         is found or if the file-item is null. The amortized runtime
     *         complexity of this call is O(1).
     */
    int index(const KFileItem &item) const;

    /**
     * @return The index for the URL \a url. -1 is returned if no file-item
     *         is found. The amortized runtime complexity of this call is O(1).
     */
    int index(const QUrl &url) const;

    /**
     * @return Root item of all items representing the item
     *         for KFileItemModel::dir().
     */
    KFileItem rootItem() const;

    /**
     * Clears all items of the model.
     */
    void clear();

    /**
     * Sets the roles that should be shown for each item.
     */
    void setRoles(const QSet<QByteArray> &roles);
    QSet<QByteArray> roles() const;

    bool setExpanded(int index, bool expanded) override;
    bool isExpanded(int index) const override;
    bool isExpandable(int index) const override;
    int expandedParentsCount(int index) const override;

    QSet<QUrl> expandedDirectories() const;

    /**
     * Marks the URLs in \a urls as sub-directories which were expanded previously.
     * After calling loadDirectory() or refreshDirectory() the marked sub-directories
     * will be expanded step-by-step.
     */
    void restoreExpandedDirectories(const QSet<QUrl> &urls);

    /**
     * Expands all parent-directories of the item \a url.
     */
    void expandParentDirectories(const QUrl &url);

    void setNameFilter(const QString &nameFilter);
    QString nameFilter() const;

    void setMimeTypeFilters(const QStringList &filters);
    QStringList mimeTypeFilters() const;

    void setFilterMode(KFileItemModelFilter::FilterMode mode);
    KFileItemModelFilter::FilterMode filterMode() const;

    void setFilterCaseSensitive(bool caseSensitive);
    bool isFilterCaseSensitive() const;

    void setExcludeMimeTypeFilter(const QStringList &filters);
    QStringList excludeMimeTypeFilter() const;

    struct RoleInfo {
        QByteArray role;
        QString translation;
        QString group;
        QString tooltip;
        bool requiresBaloo = false;
        bool requiresIndexer = false;
    };

    /**
     * @return Provides static information for all available roles that
     *         are supported by KFileItemModel. Some roles can only be
     *         determined if Baloo is enabled and/or the Baloo
     *         indexing is enabled.
     */
    static QList<RoleInfo> rolesInformation();

    /**
     * @return A sentence for the user that says why the File Search index has no values for the roles
     *         with requiresIndexer set, for the items of \a folder. It is empty when the index has them.
     *         Only a local \a folder is checked against the folders that File Search indexes.
     */
    static QString indexerUnavailableReason(const QUrl &folder);

    /** set to true to hide application/x-trash files */
    void setShowTrashMime(bool show);

Q_SIGNALS:
    /**
     * Is emitted if the loading of a directory has been started. It is
     * assured that a signal directoryLoadingCompleted() will be send after
     * the loading has been finished. For tracking the loading progress
     * the signal directoryLoadingProgress() gets emitted in between.
     */
    void directoryLoadingStarted();

    /**
     * Is emitted after the loading of a directory has been completed or new
     * items have been inserted to an already loaded directory. Usually
     * one or more itemsInserted() signals are emitted before loadingCompleted()
     * (the only exception is loading an empty directory, where only a
     * loadingCompleted() signal gets emitted).
     */
    void directoryLoadingCompleted();

    /**
     * Is emitted when the model is being refreshed (F5 key press)
     */
    void directoryRefreshing();

    /**
     * Is emitted after the loading of a directory has been canceled.
     */
    void directoryLoadingCanceled();

    /**
     * Informs about the progress in percent when loading a directory. It is assured
     * that the signal directoryLoadingStarted() has been emitted before.
     */
    void directoryLoadingProgress(int percent);

    /**
     * Is emitted if the sort-role gets resolved asynchronously and provides
     * the progress-information of the sorting in percent. It is assured
     * that the last sortProgress-signal contains 100 as value.
     */
    void directorySortingProgress(int percent);

    /**
     * Emitted once sorting has fully settled after a sort-relevant change and no
     * further resort is pending, even when no item moved. At this point the item
     * order is final, so a consumer can react exactly once and does not need a
     * timeout to know that nothing more is coming.
     */
    void sortingFinished();

    /**
     * Is emitted if an information message (e.g. "Connecting to host...")
     * should be shown.
     */
    void infoMessage(const QString &message);

    /**
     * Is emitted if an error message (e.g. "Unknown location")
     * should be shown.
     */
    void errorMessage(const QString &message, const int kioErrorCode);

    /**
     * Is emitted if a redirection from the current URL \a oldUrl
     * to the new URL \a newUrl has been done.
     */
    void directoryRedirection(const QUrl &oldUrl, const QUrl &newUrl);

    /**
     * Is emitted when the URL passed by KFileItemModel::setUrl() represents a file.
     * In this case no signal errorMessage() will be emitted.
     */
    void urlIsFileError(const QUrl &url);

    /**
     * It is emitted for files when they change and
     * for dirs when files are added or removed.
     */
    void fileItemsChanged(const KFileItemList &changedFileItems);

    /**
     * Emitted for items whose file was written while their KFileItem stayed the same,
     * for example by a rewrite that kept the modification time and the size.
     */
    void itemsContentChanged(const KItemRangeList &itemRanges);

    /**
     * It is emitted when the parent directory was removed.
     */
    void currentDirectoryRemoved();

protected:
    void onGroupedSortingChanged(bool current) override;
    void onSortRoleChanged(const QByteArray &current, const QByteArray &previous, bool resortItems = true) override;
    void onSortOrderChanged(Qt::SortOrder current, Qt::SortOrder previous) override;
    void onGroupRoleChanged(const QByteArray &current, const QByteArray &previous, bool resortItems = true) override;

private Q_SLOTS:
    /**
     * Resorts all items dependent on the set sortRole(), sortOrder()
     * and foldersFirst() settings.
     */
    void resortAllItems();

    void slotCompleted();
    void slotCanceled();
    void slotItemsAdded(const QUrl &directoryUrl, const KFileItemList &items);
    void slotItemsDeleted(const KFileItemList &items);
    void slotRefreshItems(const QList<std::pair<KFileItem, KFileItem>> &items);
    void slotItemsContentChanged(const KFileItemList &items);
    void slotClear();
    void slotSortingChoiceChanged();
    void slotListerError(KIO::Job *job);

    void dispatchPendingItemsToInsert();

private:
    enum RoleType {
        // User visible roles:
        NoRole,
        NameRole,
        SizeRole,
        ModificationTimeRole,
        CreationTimeRole,
        AccessTimeRole,
        PermissionsRole,
        OwnerRole,
        GroupRole,
        TypeRole,
        ExtensionRole,
        DestinationRole,
        PathRole,
        FolderRole,
        DeletionTimeRole,
        // User visible roles available with Baloo:
        CommentRole,
        TagsRole,
        RatingRole,
        DimensionsRole,
        WidthRole,
        HeightRole,
        ImageDateTimeRole,
        OrientationRole,
        PublisherRole,
        PageCountRole,
        WordCountRole,
        TitleRole,
        AuthorRole,
        LineCountRole,
        ArtistRole,
        GenreRole,
        AlbumRole,
        DurationRole,
        TrackRole,
        ReleaseYearRole,
        BitrateRole,
        OriginUrlRole,
        AspectRatioRole,
        FrameRateRole,
        AudioCodecRole,
        VideoCodecRole,
        PixelFormatRole,
        ColorSpaceRole,
        // Non-visible roles:
        IsDirRole,
        IsLinkRole,
        IsHiddenRole,
        IsExpandedRole,
        IsExpandableRole,
        ExpandedParentsCountRole,
        // Mandatory last entry:
        RolesCount
    };

    struct ItemData {
        KFileItem item;
        SmallHash values;
        ItemData *parent = nullptr;
        qint64 groupId = 0;
        int groupRank = 0;
    };

    enum RemoveItemsBehavior {
        KeepItemData,
        DeleteItemData,
        DeleteItemDataIfUnfiltered
    };

    void insertItems(QList<ItemData *> &items);
    void removeItems(const KItemRangeList &itemRanges, RemoveItemsBehavior behavior);

    /**
     * Helper method for insertItems() and removeItems(): Creates
     * a list of ItemData elements based on the given items.
     * Note that the ItemData instances are created dynamically and
     * must be deleted by the caller.
     */
    QList<ItemData *> createItemDataList(const QUrl &parentUrl, const KFileItemList &items) const;

    /**
     * Prepares the items for sorting. Normally, the hash 'values' in ItemData is filled
     * lazily to save time and memory, but for some sort roles, it is expected that the
     * sort role data is stored in 'values'.
     */
    void prepareItemsForSorting(const QList<ItemData *> &itemDataList);

    void prepareItemsForRole(const QList<ItemData *> &itemDataList, RoleType roleType);

    static int expandedParentsCount(const ItemData *data);

    void removeExpandedItems();

    /**
     * This function is called by setData() and slotRefreshItems(). It emits
     * the itemsChanged() signal, checks if the sort order is still correct,
     * and starts m_resortAllItemsTimer if that is not the case.
     */
    void emitItemsChangedAndTriggerResorting(const KItemRangeList &itemRanges, const QSet<QByteArray> &changedRoles);

    /**
     * Resets all values from m_requestRole to false.
     */
    void resetRoles();

    /**
     * @return Role-type for the given role.
     *         Runtime complexity is O(1).
     */
    RoleType typeForRole(const QByteArray &role) const;

    /**
     * @return Role-byte-array for the given role-type.
     *         Runtime complexity is O(1).
     */
    QByteArray roleForType(RoleType roleType) const;

    SmallHash retrieveData(const KFileItem &item, const ItemData *parent) const;

    /**
     * Copies \a newValues into \a currentValues and adds the roles that changed to \a changedRoles.
     */
    static void mergeRoleValues(SmallHash &currentValues, const SmallHash &newValues, QSet<QByteArray> &changedRoles);

    /**
     * @return True if role values benefit from natural or case insensitive sorting.
     */
    static bool isRoleValueNatural(const RoleType roleType);

    /**
     * @return True if \a a has a KFileItem whose text is 'less than' the one
     *         of \a b according to QString::operator<(const QString&).
     */
    static bool nameLessThan(const ItemData *a, const ItemData *b);

    /**
     * @return True if the item-data \a a should be ordered before the item-data
     *         \b. The item-data may have different parent-items.
     */
    bool lessThan(const ItemData *a, const ItemData *b, const QCollator &collator) const;

    static bool isTimeRole(RoleType roleType);

    static bool hasGroupId(RoleType roleType);

    /**
     * @return The group of \a itemData for \a roleType. Equal ids mean the same group,
     *         and the ids sort like the groups except for name groups, which use the collator.
     *         Date groups are relative to \a currentDate.
     */
    qint64 groupIdForItem(const ItemData *itemData, RoleType roleType, const QDate &currentDate, const QCollator &collator) const;

    static QVariant groupNameForItem(const ItemData *itemData, RoleType roleType, qint64 id, const QDate &currentDate);

    static qint64 nameGroupId(const QString &name, const QCollator &collator);
    static QString nameGroupName(qint64 id);
    qint64 sizeGroupId(const ItemData *itemData) const;
    static QString sizeGroupName(qint64 id);
    static qint64 timeGroupId(const QDate &fileDate, const QDate &currentDate);
    static QString timeGroupName(const QDateTime &fileTime, const QDate &currentDate);
    static QDateTime groupTime(const ItemData *itemData, RoleType roleType);

    void updateGroupCompareRole();

    void scheduleGroupDateUpdate();

    void updateGroupIds(const QList<ItemData *>::iterator &begin, const QList<ItemData *>::iterator &end);

    /**
     * Sorts the items between \a begin and \a end using the comparison
     * function lessThan().
     */
    void sort(const QList<ItemData *>::iterator &begin, const QList<ItemData *>::iterator &end);

    /**
     * Helper method for lessThan() and expandedParentsCountCompare(): Compares
     * the passed item-data using m_sortRole as criteria. Both items must
     * have the same parent item, otherwise the comparison will be wrong.
     */
    int sortRoleCompare(const ItemData *a, const ItemData *b, const QCollator &collator) const;

    int stringCompare(const QString &a, const QString &b, const QCollator &collator) const;

    QList<std::pair<int, QVariant>> idRoleGroups(RoleType roleType) const;
    QList<std::pair<int, QVariant>> permissionRoleGroups() const;
    QList<std::pair<int, QVariant>> genericStringRoleGroups(const QByteArray &typeForRole) const;

    /**
     * Helper method for all xxxRoleGroups() methods to check whether the
     * item with the given index is a child-item. A child-item is defined
     * as item having an expansion-level > 0. All xxxRoleGroups() methods
     * should skip the grouping if the item is a child-item (although
     * KItemListView would be capable to show sub-groups in groups this
     * results in visual clutter for most usecases).
     */
    bool isChildItem(int index) const;

    void scheduleResortAllItems();

    /**
     * Is invoked by KFileItemModelRolesUpdater and results in emitting the
     * sortProgress signal with a percent-value of the progress.
     */
    void emitSortProgress(int resolvedCount);

    /**
     * Applies the filters set through @ref setNameFilter and @ref setMimeTypeFilters.
     */
    void applyFilters();

    /**
     * Removes filtered items whose expanded parents have been deleted
     * or collapsed via setExpanded(parentIndex, false).
     */
    void removeFilteredChildren(const KItemRangeList &parents);

    /**
     * Loads the selected choice of sorting method from Dolphin General Settings
     */
    void loadSortingSettings();

    /**
     * Maps the QByteArray-roles to RoleTypes and provides translation- and
     * group-contexts.
     */
    struct RoleInfoMap {
        const char *const role = nullptr;
        const RoleType roleType = NoRole;
        const KLazyLocalizedString roleTranslation;
        const KLazyLocalizedString groupTranslation;
        const KLazyLocalizedString tooltipTranslation;
        const bool requiresBaloo = false;
        const bool requiresIndexer = false;
    };

    /**
     * @return Map of user visible roles that are accessible by KFileItemModel::rolesInformation().
     */
    static const RoleInfoMap *rolesInfoMap(int &count);

    /**
     * Determines the MIME-types of all items that can be done within
     * the given timeout.
     */
    static void determineMimeTypes(const KFileItemList &items, int timeout);

    /**
     * @return Returns a copy of \a value that is implicitly shared
     * with other users to save memory.
     */
    static QByteArray sharedValue(const QByteArray &value);

    /**
     * Checks if the model's internal data structures are consistent.
     */
    bool isConsistent() const;

    /**
     * Filters out the expanded folders that don't pass the filter themselves and don't have any filter-passing children.
     * Will update the removedItemRanges arguments to include the parents that have been filtered.
     * @returns the number of parents that have been filtered.
     * @param removedItemRanges The ranges of items being deleted/filtered, will get updated
     * @param parentsToEnsureVisible Parents that must be visible no matter what due to being ancestors of newly visible items
     */
    int filterChildlessParents(KItemRangeList &removedItemRanges, const QSet<ItemData *> &parentsToEnsureVisible = QSet<ItemData *>());

private:
    KDirLister *m_dirLister = nullptr;

    QCollator m_collator;
    bool m_naturalSorting;
    bool m_sortDirsFirst;
    bool m_sortHiddenLast;

    RoleType m_sortRole;
    // The group role lessThan() orders by before the sort role, or NoRole
    RoleType m_groupCompareRole;
    QDate m_groupDate;
    QHash<qint64, int> m_nameGroupRanks;
    int m_sortingProgressPercent; // Value of directorySortingProgress() signal
    QSet<QByteArray> m_roles;

    QList<ItemData *> m_itemData;

    // m_items is a cache for the method index(const QUrl&). If it contains N
    // entries, it is guaranteed that these correspond to the first N items in
    // the model, i.e., that (for every i between 0 and N - 1)
    // m_items.value(fileItem(i).url()) == i
    mutable QHash<QUrl, int> m_items;

    KFileItemModelFilter m_filter;
    QHash<KFileItem, ItemData *> m_filteredItems; // Items that got hidden by KFileItemModel::setNameFilter()

    bool m_requestRole[RolesCount];

    QTimer *m_maximumUpdateIntervalTimer;
    QTimer *m_resortAllItemsTimer;
    QTimer *m_groupDateTimer;
    QList<ItemData *> m_pendingItemsToInsert;

    // Cache for KFileItemModel::groups()
    mutable QList<std::pair<int, QVariant>> m_groups;

    // Stores the URLs (key: target url, value: url) of the expanded directories.
    QHash<QUrl, QUrl> m_expandedDirs;

    // URLs that must be expanded. The expanding is initially triggered in setExpanded()
    // and done step after step in slotCompleted().
    QSet<QUrl> m_urlsToExpand;

    friend class KFileItemModelRolesUpdater; // Accesses emitSortProgress() method
    friend class KFileItemModelTest; // For unit testing
    friend class KFileItemModelBenchmark; // For unit testing
    friend class KFileItemListViewTest; // For unit testing
    friend class KItemListContainerTest; // For unit testing
    friend class DolphinPart; // Accesses m_dirLister
};

inline bool KFileItemModel::isRoleValueNatural(RoleType roleType)
{
    return (roleType == TypeRole || roleType == ExtensionRole || roleType == TagsRole || roleType == CommentRole || roleType == TitleRole
            || roleType == ArtistRole || roleType == GenreRole || roleType == AlbumRole || roleType == PathRole || roleType == DestinationRole
            || roleType == OriginUrlRole || roleType == OwnerRole || roleType == GroupRole);
}

inline bool KFileItemModel::nameLessThan(const ItemData *a, const ItemData *b)
{
    // Split extension, taking into account it can be empty
    constexpr QString::SectionFlags flags = QString::SectionSkipEmpty | QString::SectionIncludeLeadingSep;
    return a->item.text().section('.', 0, 0, flags) < b->item.text().section('.', 0, 0, flags);
}

inline bool KFileItemModel::isChildItem(int index) const
{
    if (m_itemData.at(index)->parent) {
        return true;
    } else {
        return false;
    }
}

#endif
