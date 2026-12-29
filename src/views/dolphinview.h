/*
 * SPDX-FileCopyrightText: 2006-2009 Peter Penz <peter.penz19@gmail.com>
 * SPDX-FileCopyrightText: 2006 Gregor Kališnik <gregor@podnapisi.net>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef DOLPHINVIEW_H
#define DOLPHINVIEW_H

#include "dolphin_export.h"
#include "dolphintabwidget.h"
#include "kitemviews/private/kfileitemmodelfilter.h"
#include "tooltips/tooltipmanager.h"

#include "config-dolphin.h"
#include <KFileItem>
#include <KIO/StatJob>
#include <kio/fileundomanager.h>
#include <kparts/part.h>

#include <QMimeData>
#include <QPointer>
#include <QUrl>
#include <QWidget>

#include <memory>
#include <optional>
#include <utility>

using CommandType = KIO::FileUndoManager::CommandType;
class QVBoxLayout;
class DolphinItemListView;
class KFileItemModel;
class KItemListContainer;
class KItemListController;
class KItemModelBase;
class KItemSet;
class ToolTipManager;
class KItemListSelectionManager;
class VersionControlObserver;
class ViewProperties;
class QLabel;
class QGraphicsSceneDragDropEvent;
class QHelpEvent;
class QProxyStyle;
class QRegularExpression;

/**
 * @short Represents a view for the directory content.
 *
 * View modes for icons, compact and details are supported. It's
 * possible to adjust:
 * - sort order
 * - sort type
 * - show hidden files
 * - show previews
 * - enable grouping
 */
class DOLPHIN_EXPORT DolphinView : public QWidget
{
    Q_OBJECT

public:
    /**
     * Defines the view mode for a directory. The
     * view mode is automatically updated if the directory itself
     * defines a view mode (see class ViewProperties for details).
     */
    enum Mode {
        /**
         * The items are shown as icons with a name-label below.
         */
        IconsView = 0,

        /**
         * The icon, the name and the size of the items are
         * shown per default as a table.
         */
        DetailsView,

        /**
         * The items are shown as icons with the name-label aligned
         * to the right side.
         */
        CompactView,

        /**
         * Miller columns: one column per folder, drawn by DolphinColumnsView.
         */
        ColumnsView
    };

    /**
     * @param url              Specifies the content which should be shown.
     * @param parent           Parent widget of the view.
     */
    /**
     * @p canDisplayColumns is true for a subclass that draws the columns mode. The base
     * constructor needs it, so it cannot be a virtual.
     */
    explicit DolphinView(const QUrl &url, QWidget *parent, std::optional<Mode> initialMode = std::nullopt, bool canDisplayColumns = false);

    ~DolphinView() override;

    /**
     * Returns the current active URL, where all actions are applied.
     * The URL navigator is synchronized with this URL.
     */
    QUrl url() const;

    /**
     * If \a active is true, the view will marked as active. The active
     * view is defined as view where all actions are applied to.
     */
    virtual void setActive(bool active);
    bool isActive() const;

    Mode viewMode() const;

    /**
     * Enables or disables a mode for quick and easy selection of items.
     */
    virtual void setSelectionModeEnabled(bool enabled);
    bool selectionMode() const;

    /**
     * The controller that runs a drag of items from this view, or nullptr when no drag runs.
     */
    virtual KItemListController *draggingController() const;

    /**
     * Turns on the file preview for the all files of the current directory,
     * if \a show is true.
     * If the view properties should be remembered for each directory
     * (GeneralSettings::globalViewProps() returns false), then the
     * preview setting will be stored automatically.
     */
    void setPreviewsShown(bool show);
    bool previewsShown() const;

    /**
     * Shows all hidden files of the current directory,
     * if \a show is true.
     * If the view properties should be remembered for each directory
     * (GeneralSettings::globalViewProps() returns false), then the
     * show hidden file setting will be stored automatically.
     */
    void setHiddenFilesShown(bool show);
    bool hiddenFilesShown() const;

    /**
     * Turns on sorting by groups if \a enable is true.
     */
    void setGroupedSorting(bool grouped);
    bool groupedSorting() const;

    /**
     * Returns the items of the view.
     */
    KFileItemList items() const;

    /**
     * @return The number of items. itemsCount() is faster in comparison
     *         to items().count().
     */
    int itemsCount() const;

    /**
     * Returns the selected items. The list is empty if no item has been
     * selected.
     */
    KFileItemList selectedItems() const;

    /**
     * Returns the number of selected items (this is faster than
     * invoking selectedItems().count()).
     */
    int selectedItemsCount() const;

    /**
     * Returns the selected kfileitem if one is selected and only one
     */
    std::optional<KFileItem> firstSelectedItem() const;

    /**
     * Marks the items indicated by \p urls to get selected after the
     * directory DolphinView::url() has been loaded. Note that nothing
     * gets selected if no loading of a directory has been triggered
     * by DolphinView::setUrl() or DolphinView::reload().
     */
    void markUrlsAsSelected(const QList<QUrl> &urls);

    /**
     * Marks the item indicated by \p url to be scrolled to and as the
     * current item after directory DolphinView::url() has been loaded.
     */
    void markUrlAsCurrent(const QUrl &url);

    /// Gives the selection to the part of the view that shows url(), where marked and created items are selected.
    virtual void activateUrlFolder();

    /**
     * All items that match the regular expression \a regexp will get selected
     * if \a enabled is true and deselected if \a enabled is false.
     *
     * Note that to match the whole string the pattern should be anchored:
     * - you can anchor the pattern with QRegularExpression::anchoredPattern()
     * - if you use QRegularExpresssion::wildcardToRegularExpression(), don't use
     *   QRegularExpression::anchoredPattern() as the former already returns an
     *   anchored pattern
     */
    void selectItems(const QRegularExpression &regexp, bool enabled);

    /**
     * Sets the zoom level to \a level. It is assured that the used
     * level is adjusted to be inside the range ZoomLevelInfo::minimumLevel() and
     * ZoomLevelInfo::maximumLevel().
     */
    void setZoomLevel(int level);
    int zoomLevel() const;

    /**
     * Resets the view's icon size to the default value
     */
    void resetZoomLevel();

    /**
     * Updates the view properties of the current URL to the
     * sorting given by \a role.
     */
    void setSortRole(const QByteArray &role);
    QByteArray sortRole() const;

    void setGroupRole(const QByteArray &role);
    QByteArray groupRole() const;
    QByteArray rawGroupRole() const;

    /**
     * Updates the view properties of the current URL to the
     * sort order given by \a order.
     */
    void setSortOrder(Qt::SortOrder order);
    Qt::SortOrder sortOrder() const;

    /** Sets a separate sorting with folders first (true) or a mixed sorting of files and folders (false). */
    void setSortFoldersFirst(bool foldersFirst);
    bool sortFoldersFirst() const;

    /** Sets a separate sorting with hidden files and folders last (true) or not (false). */
    void setSortHiddenLast(bool hiddenLast);
    bool sortHiddenLast() const;

    /** Sets the additional information which should be shown for the items. */
    void setVisibleRoles(const QList<QByteArray> &roles);

    /** Returns the additional information which should be shown for the items. */
    QList<QByteArray> visibleRoles() const;

    /**
     * Returns the preferred sort order for a given role, taking into account
     * user preferences and default sort orders.
     */
    Qt::SortOrder preferredSortOrder(const QByteArray &role) const;

    /**
     * Sets the preferred sort order for a given role. This remembers user
     * preferences when switching between different sort roles.
     */
    void setPreferredSortOrder(const QByteArray &role, Qt::SortOrder order);

    /**
     * Refreshes the view to get synchronized with the settings (e.g. icons size,
     * font, ...).
     */
    virtual void readSettings();

    /**
     * Saves the current settings (e.g. icons size, font, ..).
     */
    void writeSettings();

    /**
     * Filters the currently shown items by \a nameFilter. All items
     * which contain the given filter string will be shown.
     */
    virtual void setNameFilter(const QString &nameFilter);
    QString nameFilter() const;

    /**
     * Filters the currently shown items by \a filters. All items
     * whose content-type matches those given by the list of filters
     * will be shown.
     */
    void setMimeTypeFilters(const QStringList &filters);
    QStringList mimeTypeFilters() const;

    /**
     * Sets the filtering mode of the currently used nameFilter.
     */
    virtual void setFilterMode(KFileItemModelFilter::FilterMode mode);
    KFileItemModelFilter::FilterMode filterMode() const;

    /**
     * Enables or disable the caseSensitive matching of the currently used nameFilter.
     */
    virtual void setFilterCaseSensitive(bool caseSensitive);
    bool isFilterCaseSensitive() const;

    /**
     * Tells the view to generate an updated status bar text. The result
     * is returned through the statusBarTextChanged(QString statusBarText) signal.
     * It will carry a textual representation of the state of the current
     * folder or selected items, suitable for use in the status bar.
     * Any pending requests of status bar text are killed.
     */
    void requestStatusBarText();

    /**
     * Returns the version control actions that are provided for the items \p items.
     * Usually the actions are presented in the context menu.
     */
    QList<QAction *> versionControlActions(const KFileItemList &items) const;

    /**
     * Returns the state of the paste action:
     * first is whether the action should be enabled
     * second is the text for the action
     */
    std::pair<bool, QString> pasteInfo() const;

    /**
     * If \a tabsForFiles is true, the signal tabRequested() will also
     * emitted also for files. Per default tabs for files is disabled
     * and hence the signal tabRequested() will only be emitted for
     * directories.
     */
    void setTabsForFilesEnabled(bool tabsForFiles);
    bool isTabsForFilesEnabled() const;

    /**
     * Returns true if the current view allows folders to be expanded,
     * i.e. presents a hierarchical view to the user.
     */
    bool itemsExpandable() const;

    /**
     * @returns true if the @p item is one of the items() of this view and
     * is currently expanded. false otherwise.
     * Only directories in view modes that allow expanding can ever be expanded.
     */
    bool isExpanded(const KFileItem &item) const;

    /**
     * Restores the view state (current item, contents position, open folders)
     */
    void restoreState(QDataStream &stream);

    /**
     * Saves the view state (current item, contents position, open folders)
     */
    void saveState(QDataStream &stream);

    /**
     * Returns the root item which represents the current URL.
     */
    virtual KFileItem rootItem() const;

    /**
     * Sets a context that is used for remembering the view-properties.
     * Per default the context is empty and the path of the currently set URL
     * is used for remembering the view-properties. Setting a custom context
     * makes sense if specific types of URLs (e.g. search-URLs) should
     * share common view-properties.
     */
    void setViewPropertiesContext(const QString &context);
    QString viewPropertiesContext() const;

    /**
     * Checks if the given \a item can be opened as folder (e.g. archives).
     * This function will also adjust the \a url (e.g. change the protocol).
     * @return a valid and adjusted url if the item can be opened as folder,
     * otherwise return an empty url.
     */
    static QUrl openItemAsFolderUrl(const KFileItem &item, const bool browseThroughArchives = true);

    /** The text that an empty listing of @p url shows, which names @p nameFilter when it is set. */
    static QString emptyFolderText(const QUrl &url, const QString &nameFilter);

    /** A label for that text, centered in @p container. */
    static QLabel *createPlaceholderLabel(QWidget *container);

    /**
     * Set the default order for a given sort role.
     * Time-based roles, size/dimension roles, and quality/quantity roles
     * default to descending order. All other roles default to ascending order.
     */
    static Qt::SortOrder defaultSortOrderForRole(const QByteArray &role);

    /**
     * Hides tooltip displayed over element.
     */
    void hideToolTip(const ToolTipManager::HideBehavior behavior = ToolTipManager::HideBehavior::Later);

    /**
     * Check if the space key should be handled as a normal key, even if it's
     * used as a keyboard shortcut.
     *
     * See BUG 465489
     */
    virtual bool handleSpaceAsNormalKey() const;

    /**
     * Checks if the Backspace key should be handled as a normal key, even if
     * it's used as a keyboard shortcut.
     */
    virtual bool handleBackspaceAsNormalKey() const;

    /// Whether a change of url leaves the selection behind, which ends selection mode.
    virtual bool urlChangeLeavesTheSelectionBehind() const;

    /** Activates the view if the item list container gets focus. */
    bool eventFilter(QObject *watched, QEvent *event) override;

    /**
     * Returns whether the folder represented by the current URL is writable.
     */
    bool isFolderWritable() const;

    /**
     * @returns the height of the scrollbar at the bottom of the view or zero if no such scroll bar is visible.
     */
    virtual int horizontalScrollBarHeight() const;

    /**
     * @returns the width of the scrollbar at the side of the view or zero if no such scroll bar is visible.
     */
    virtual int verticalScrollBarWidth() const;

    /**
     * Set the offset for any view items that small statusbar would otherwise
     * cover. For example, in compact view this is used to make sure no
     * item is covered by statusbar.
     */
    virtual void setStatusBarOffset(int offset);

    /**
     * Expands to directory if in detail mode
     */
    void expandToUrl(const QUrl &directory);

    /**
     * Whether or not the current view has the default settings
     */
    bool isViewSettingsDefaults() const;

public Q_SLOTS:

    virtual void reload();

    /**
     * Changes the directory to \a url. If the current directory is equal to
     * \a url, nothing will be done (use DolphinView::reload() instead).
     */
    virtual void setUrl(const QUrl &url);

    /**
     * Selects all items.
     * @see DolphinView::selectedItems()
     */
    void selectAll();

    /**
     * Inverts the current selection: selected items get unselected,
     * unselected items get selected.
     * @see DolphinView::selectedItems()
     */
    void invertSelection();

    void clearSelection();

    /**
     * Triggers the renaming of the currently selected items, where
     * the user must input a new name for the items.
     */
    void renameSelectedItems();

    /**
     * Moves all selected items to the trash.
     */
    void trashSelectedItems();

    /**
     * Deletes all selected items.
     */
    void deleteSelectedItems();

    /**
     * Copies all selected items to the clipboard and marks
     * the items as cut.
     */
    void cutSelectedItemsToClipboard();

    /** Copies all selected items to the clipboard. */
    void copySelectedItemsToClipboard();

    /**
     * Copies all selected items to @p destinationUrl.
     */
    void copySelectedItems(const KFileItemList &selection, const QUrl &destinationUrl);

    /**
     * Moves all selected items to @p destinationUrl.
     */
    void moveSelectedItems(const KFileItemList &selection, const QUrl &destinationUrl);

    /** Pastes the clipboard data to this view. */
    virtual void paste();

    /**
     * Pastes the clipboard data into the currently selected
     * folder. If the current selection is not exactly one folder, no
     * paste operation is done.
     */
    void pasteIntoFolder();

    /**
     * Copies the path of the first selected KFileItem into Clipboard.
     */
    void copyPathToClipboard();

    /**
     * Creates duplicates of selected items, appending "copy"
     * to the end.
     */
    void duplicateSelectedItems();

    /**
     * Handles a drop of @p dropEvent onto widget @p dropWidget and destination @p destUrl
     */
    void dropUrls(const QUrl &destUrl, QDropEvent *dropEvent, QWidget *dropWidget);

    virtual void stopLoading();

    /**
     * Applies the state that has been restored by restoreViewState()
     * to the view.
     */
    void updateViewState();

    void restoreViewSettingsToDefaults();

Q_SIGNALS:
    /**
     * Is emitted if the view has been activated by e. g. a mouse click.
     */
    void activated();

    /** Is emitted if the URL of the view has been changed to \a url. */
    void urlChanged(const QUrl &url);

    /**
     * Is emitted when clicking on an item with the left mouse button.
     */
    void itemActivated(const KFileItem &item);

    /**
     * request the property dialog
     */
    void requestPropertyDialog();

    /**
     * Is emitted when clicking on a file with the middle mouse button.
     * @note: This will not be emitted for folders or file archives that will/can be opened like folders.
     */
    void fileMiddleClickActivated(const KFileItem &item);

    /**
     * Is emitted when multiple items have been activated by e. g.
     * context menu open with.
     */
    void itemsActivated(const KFileItemList &items);

    /**
     * Is emitted if items have been added or deleted.
     */
    void itemCountChanged();

    /**
     * Is emitted when a scroll bar of the view is shown, hidden or moved.
     */
    void scrollBarsChanged();

    /**
     * Is emitted if a new tab should be opened for the URL \a url.
     */
    void tabRequested(const QUrl &url);

    /**
     * Is emitted if a new tab should be opened for the URL \a url and set as active.
     */
    void activeTabRequested(const QUrl &url);

    /**
     * Is emitted if a new window should be opened for the URL \a url.
     */
    void windowRequested(const QUrl &url);

    /**
     * Is emitted if the view mode (IconsView, DetailsView,
     * PreviewsView) has been changed.
     */
    void modeChanged(DolphinView::Mode current, DolphinView::Mode previous);

    /** Is emitted if the 'show preview' property has been changed. */
    void previewsShownChanged(bool shown);

    /** Is emitted if the 'show hidden files' property has been changed. */
    void hiddenFilesShownChanged(bool shown);

    /** Is emitted if the 'grouped sorting' property has been changed. */
    void groupedSortingChanged(bool groupedSorting);

    /** Is emitted in reaction to a requestStatusBarText() call.
     * @see requestStatusBarText() */
    void statusBarTextChanged(QString statusBarText);

    /** Is emitted if the sorting by name, size or date has been changed. */
    void sortRoleChanged(const QByteArray &role);

    /**
     * Is emitted when the explicit group role changes. Passes the raw role —
     * an empty byte array means grouping follows the sort role (see rawGroupRole()).
     */
    void groupRoleChanged(const QByteArray &role);

    /** Is emitted if the sort order (ascending or descending) has been changed. */
    void sortOrderChanged(Qt::SortOrder order);

    /**
     * Is emitted if the sorting of files and folders (separate with folders
     * first or mixed) has been changed.
     */
    void sortFoldersFirstChanged(bool foldersFirst);

    /**
     * Is emitted if the sorting of hidden files has been changed.
     */
    void sortHiddenLastChanged(bool hiddenLast);

    /** Is emitted if the additional information shown for this view has been changed. */
    void visibleRolesChanged(const QList<QByteArray> &current, const QList<QByteArray> &previous);

    /** Is emitted if the zoom level has been changed by zooming in or out. */
    void zoomLevelChanged(int current, int previous);

    /**
     * Is emitted if information of an item is requested to be shown e. g. in the panel.
     * If item is null, no item information request is pending.
     */
    void requestItemInfo(const KFileItem &item);

    /**
     * Is emitted whenever the selection has been changed.
     */
    void selectionChanged(const KFileItemList &selection);

    /**
     * Is emitted if a context menu is requested for the item \a item,
     * which is part of \a url. If the item is null, the context menu
     * for the URL should be shown.
     */
    void requestContextMenu(const QPoint &pos, const KFileItem &item, const KFileItemList &selectedItems, const QUrl &url);

    /**
     * Is emitted if an information message with the content \a msg
     * should be shown.
     */
    void infoMessage(const QString &msg);

    /**
     * Is emitted if an error message with the content \a msg
     * should be shown.
     */
    void errorMessage(const QString &message, const int kioErrorCode);

    /**
     * Is emitted if an "operation completed" message with the content \a msg
     * should be shown.
     */
    void operationCompletedMessage(const QString &msg);

    /**
     * Is emitted so the \a typeAheadFeedback is displayed to the user. Beware: \a typeAheadFeedback is HTML-escaped rich text.
     */
    void showTypeAheadFeedback(const QString &typeAheadFeedback);

    /**
     * Is emitted after DolphinView::setUrl() has been invoked and
     * the current directory is loaded. If this signal is emitted,
     * it is assured that the view contains already the correct root
     * URL and property settings.
     */
    void directoryLoadingStarted();

    /**
     * Is emitted after the directory triggered by DolphinView::setUrl()
     * has been loaded.
     */
    void directoryLoadingCompleted();

    /**
     * Is emitted after the directory loading triggered by DolphinView::setUrl()
     * has been canceled.
     */
    void directoryLoadingCanceled();

    /**
     * Is emitted after DolphinView::setUrl() has been invoked and provides
     * the information how much percent of the current directory have been loaded.
     */
    void directoryLoadingProgress(int percent);

    /**
     * Is emitted if the sorting is done asynchronously and provides the
     * progress information of the sorting.
     */
    void directorySortingProgress(int percent);

    /**
     * Emitted when the file-item-model emits redirection.
     * Testcase: fish://localhost
     */
    void redirection(const QUrl &oldUrl, const QUrl &newUrl);

    /**
     * Is emitted when the URL set by DolphinView::setUrl() represents a file.
     * In this case no signal errorMessage() will be emitted.
     */
    void urlIsFileError(const QUrl &url);

    /**
     * Is emitted when the write state of the folder has been changed. The application
     * should disable all actions like "Create New..." that depend on the write
     * state.
     */
    void writeStateChanged(bool isFolderWritable);

    /**
     * Is emitted if the URL should be changed to the previous URL of the
     * history (e.g. because the "back"-mousebutton has been pressed).
     */
    void goBackRequested();

    /**
     * Is emitted if the URL should be changed to the next URL of the
     * history (e.g. because the "next"-mousebutton has been pressed).
     */
    void goForwardRequested();

    /**
     * Used to request either entering or leaving of selection mode
     * Entering is typically requested on press and hold.
     * Leaving by pressing Escape when no item is selected.
     */
    void selectionModeChangeRequested(bool enabled);

    /**
     * Is emitted when the user wants to move the focus to another view.
     */
    void toggleActiveViewRequested();

    /**
     * Is emitted when the user clicks a tag or a link
     * in the metadata widget of a tooltip.
     */
    void urlActivated(const QUrl &url);

    void goUpRequested();

    void fileItemsChanged(const KFileItemList &changedFileItems);

    /**
     * Emitted when the current directory of the model was removed.
     */
    void currentDirectoryRemoved();

    /**
     * Emitted when the view's background is clicked.
     * Used to trigger a user configured action.
     */
    void clickViewBackground(Qt::MouseButton button);

    /**
     * Emitted when the view's background is double-clicked.
     * Used to trigger an user configured action.
     */
    void doubleClickViewBackground(Qt::MouseButton button);

    void viewSettingsChanged(bool isDefault);

protected:
    /** Changes the zoom level if Control is pressed during a wheel event. */
    void wheelEvent(QWheelEvent *event) override;

    void hideEvent(QHideEvent *event) override;
    bool event(QEvent *event) override;

    /** @internal Accessors for subclasses (e.g. DolphinColumnsView). */
    QVBoxLayout *topLayout() const;
    /** The style of an item view in selection mode, or nullptr when selection mode is off. */
    QStyle *selectionModeStyle() const;
    KItemListContainer *itemListContainer() const;
    /** Connects the signals of @p controller that every item view of this view forwards. */
    QList<QMetaObject::Connection> connectItemController(KItemListController *controller);
    /** Shows the tooltip and the information for @p item, hovered at @p index in @p container. */
    void showHoveredItem(KItemListContainer *container, const KFileItem &item, int index);
    void setBaseModel(KFileItemModel *model)
    {
        m_model = model;
    }

    /**
     * Helper method for DolphinView::paste() and DolphinView::pasteIntoFolder().
     * Pastes the clipboard data into the URL \a url.
     */
    void pasteToUrl(const QUrl &url);

    /** Updates the url without loading it, for a subclass that loads its own folders. */
    void updateUrl(const QUrl &url);

    /** Emits errorMessage() for an empty or invalid @p url, and returns whether @p url is valid. */
    bool reportInvalidUrl(const QUrl &url);

    /**
     * Changes the view mode for the current directory to \a mode. If the view
     * properties should be remembered for each directory
     * (GeneralSettings::globalViewProps() returns false), then the changed view
     * mode will be stored automatically.
     *
     * Only DolphinViewContainer (a friend) may call this: switching to or from
     * the columns view mode requires swapping the DolphinView for a different
     * subclass, which only the container can do.
     */
    void setViewMode(Mode mode);

    /**
     * Applies the m_mode property to the corresponding
     * itemlayout-property of the KItemListView.
     */
    virtual void applyModeToView();

    /// Whether this view is able to draw @p mode. See the constructor.
    bool canDisplayMode(Mode mode) const;

    /**
     * The folders that the view state keeps open next to the url: the expanded folders of the
     * details view. Empty when no folder is open.
     */
    virtual QSet<QUrl> openFolders() const;

    /**
     * Opens the @p folders of a restored view state. @p currentItemUrl is the current item of
     * that state.
     */
    virtual void restoreOpenFolders(const QSet<QUrl> &folders, const QUrl &currentItemUrl);

    /**
     * Returns the MIME data for all selected items.
     */
    QMimeData *selectionMimeData() const;

    /** As the public dropUrls(), and the dropped items are selected when @p selectDroppedItems is true. */
    void dropUrls(const QUrl &destUrl, QDropEvent *dropEvent, QWidget *dropWidget, bool selectDroppedItems);

    /**
     * Drops on item @p index of @p model, or on @p fallbackUrl when that is not a folder.
     * The dropped items are selected when they land in the folder of the view and
     * @p selectDroppedItems is true.
     */
    void handleItemDropEvent(KFileItemModel *model, const QUrl &fallbackUrl, int index, QGraphicsSceneDragDropEvent *event, bool selectDroppedItems = true);

    /**
     * Returns the selection manager for the currently active view.
     */
    virtual KItemListSelectionManager *activeSelectionManager() const;

    /**
     * Returns the model for the currently active view.
     */
    virtual KFileItemModel *activeModel() const;

    /**
     * Returns whether the listing of the folder of rootItem() ended early, because it was stopped
     * or because the folder cannot be read.
     */
    virtual bool isLoadingCanceled() const;

    /**
     * Returns the item list view of the currently active view, such as the active column.
     */
    virtual DolphinItemListView *activeItemListView() const;

    /** Updates m_isFolderWritable from the folder of the active view, emitting writeStateChanged(). */
    void updateWritableState();

    /** Emits selectionChanged() once the current event is handled, together with any selection change it makes. */
    void scheduleSelectionChangedSignal();

protected Q_SLOTS:
    void slotItemUnhovered(int index);

private Q_SLOTS:
    /**
     * Marks the view as active (DolphinView:isActive() will return true)
     * and emits the 'activated' signal if it is not already active.
     */
    void activate();

    void slotItemActivated(int index);
    void slotItemsActivated(const KItemSet &indexes);
    void slotItemMiddleClicked(int index);
    void slotItemContextMenuRequested(int index, const QPointF &pos);
    void slotViewContextMenuRequested(const QPointF &pos);
    void slotHeaderContextMenuRequested(const QPointF &pos);
    void slotHeaderColumnWidthChangeFinished(const QByteArray &role, qreal current);
    void slotSidePaddingWidthChanged(qreal leftPaddingWidth, qreal rightPaddingWidth);
    void slotItemHovered(int index);
    void slotItemDropEvent(int index, QGraphicsSceneDragDropEvent *event);
    void slotModelChanged(KItemModelBase *current, KItemModelBase *previous);
    void slotMouseButtonPressed(int itemIndex, Qt::MouseButtons buttons);
    void slotSelectedItemTextPressed(int index);
    void slotItemCreatedFromJob(KIO::Job *, const QUrl &, const QUrl &to);
    void slotItemLinkCreatedFromJob(KIO::Job *, const QUrl &, const QString &, const QUrl &to);
    void slotIncreaseZoom();
    void slotDecreaseZoom();
    void slotSwipeUp();

    /*
     * Is called when new items get pasted or dropped.
     */
    void slotItemCreated(const QUrl &url);
    /*
     * Is called after all pasted or dropped items have been copied to destination.
     */
    void slotJobResult(KJob *job);

    /**
     * Emits the signal \a selectionChanged() with a small delay. This is
     * because getting all file items for the selection can be an expensive
     * operation. Fast selection changes are collected in this case and
     * the signal is emitted only after no selection change has been done
     * within a small delay.
     */
    void slotSelectionChanged(const KItemSet &current, const KItemSet &previous);

    /**
     * Is called by emitDelayedSelectionChangedSignal() and emits the
     * signal \a selectionChanged() with all selected file items as parameter.
     */
    void emitSelectionChangedSignal();

    /**
     * Helper method for DolphinView::requestStatusBarText().
     * Calculates the amount of folders and files and their total size in
     * response to a KStatJob::result(), then calls emitStatusBarText().
     * @see requestStatusBarText()
     * @see emitStatusBarText()
     */
    void slotStatJobResult(KJob *job);

    /**
     * Updates the view properties of the current URL to the
     * sorting of files and folders (separate with folders first or mixed) given by \a foldersFirst.
     */
    void updateSortFoldersFirst(bool foldersFirst);

    /**
     * Cache out zoom mode changes to prevent constant Settings requests
     */
    void updateDefaultZoomLevel();

    /**
     * Updates the view properties of the current URL to the
     * sorting of hidden files given by \a hiddenLast.
     */
    void updateSortHiddenLast(bool hiddenLast);

    /**
     * Indicates in the status bar that the delete operation
     * of the job \a job has been finished.
     */
    void slotDeleteFileFinished(KJob *job);

    /**
     * Indicates in the status bar that the trash operation
     * of the job \a job has been finished.
     */
    void slotTrashFileFinished(KJob *job);

    /**
     * Invoked when the rename job is done, for error handling.
     */
    void slotRenamingResult(KJob *job);

    /**
     * Invoked when the file item model has started the loading
     * of the directory specified by DolphinView::url().
     */
    void slotDirectoryLoadingStarted();

    /**
     * Invoked when the file item model indicates that the loading of a directory has
     * been completed. Assures that pasted items and renamed items get selected.
     */
    void slotDirectoryLoadingCompleted();

    /**
     * Invoked when the file item model indicates that the loading of a directory has
     * been canceled.
     */
    void slotDirectoryLoadingCanceled();

    /**
     * Is invoked when items of KFileItemModel have been changed.
     */
    void slotItemsChanged();

    /**
     * Is invoked when the sort order has been changed by the user by clicking
     * on a header item. The view properties of the directory will get updated.
     */
    void slotSortOrderChangedByHeader(Qt::SortOrder current, Qt::SortOrder previous);

    /**
     * Is invoked when the sort role has been changed by the user by clicking
     * on a header item. The view properties of the directory will get updated.
     */
    void slotSortRoleChangedByHeader(const QByteArray &current, const QByteArray &previous);

    /**
     * Is invoked when the visible roles have been changed by the user by dragging
     * a header item. The view properties of the directory will get updated.
     */
    void slotVisibleRolesChangedByHeader(const QList<QByteArray> &current, const QList<QByteArray> &previous);

    void slotRoleEditingCanceled();
    void slotRoleEditingFinished(int index, const QByteArray &role, const QVariant &value);

    /**
     * Observes the item with the URL \a url. As soon as the directory
     * model indicates that the item is available, the item will
     * get selected and it is assured that the item stays visible.
     */
    void observeCreatedItem(const QUrl &url);

    void observeCreatedDirectory(const QUrl &url);

    /**
     * Selects the next item after prev selection deleted/trashed
     */
    void selectNextItem();

    /**
     * Called when a redirection happens.
     * Testcase: fish://localhost
     */
    void slotDirectoryRedirection(const QUrl &oldUrl, const QUrl &newUrl);

    void slotTwoClicksRenamingTimerTimeout();

    void onDirectoryLoadingCompletedAfterJob();

private:
    void loadDirectory(const QUrl &url, bool reload = false);

    /**
     * Applies the view properties which are defined by the current URL
     * to the DolphinView properties. The view properties are read from a
     * .directory file either in the current directory, or in the
     * share/apps/dolphin/view_properties/ subfolder of the user's .kde folder.
     */
    void applyViewProperties();

    /**
     * Applies the given view properties to the DolphinView.
     */
    void applyViewProperties(const ViewProperties &props);

    /**
     * Changes the current view based on the content of the directory.
     */
    void applyDynamicView();

    enum Selection {
        HasSelection,
        NoSelection
    };
    /**
     * Helper method for DolphinView::requestStatusBarText().
     * Generates the status bar text from the parameters and
     * then emits statusBarTextChanged().
     * @param totalFileSize the sum of the sizes of the files
     * @param selection     if HasSelection is passed, the emitted status bar text will say
     *                      that the folders and files which are counted here are selected.
     */
    void emitStatusBarText(const int folderCount, const int fileCount, KIO::filesize_t totalFileSize, const Selection selection);

    /**
     * Returns a list of URLs for all selected items. The list is
     * simplified, so that when the URLs are part of different tree
     * levels, only the parent is returned.
     */
    QList<QUrl> simplifiedSelectedUrls() const;

    /**
     * @return The current URL if no viewproperties-context is given (see
     *         DolphinView::viewPropertiesContext(), otherwise the context
     *         is returned.
     */
    QUrl viewPropertiesUrl() const;

    /**
     * Clears the selection and updates current item and selection according to the parameters
     *
     * @param current URL to be set as current
     * @param selected list of selected items
     */
    void forceUrlsSelection(const QUrl &current, const QList<QUrl> &selected);

    /**
     * Scrolls the view to the item at @p url after the next resort moves it, so a renamed item that
     * jumped to a new sort position stays visible. Single-shot.
     */
    void scrollToItemOnceResorted(const QUrl &url);

    void abortTwoClicksRenaming();

    void updatePlaceholderLabel();

    bool tryShowNameToolTip(QHelpEvent *event);

    void selectFileOnceAvailable(const QUrl &url, const std::function<bool()> &condition);

private:
    void updatePalette();
    void updateContainerFrame();
    void showLoadingPlaceholder();

    bool m_active;
    const bool m_canDisplayColumns;
    bool m_tabsForFiles;
    bool m_assureVisibleCurrentIndex;
    bool m_isFolderWritable;
    bool m_dragging; // True if a dragging is done. Required to be able to decide whether a
                     // tooltip may be shown when hovering an item.
    bool m_selectNextItem;

    enum class LoadingState {
        Idle,
        Loading,
        Canceled,
        Completed
    };
    LoadingState m_loadingState = LoadingState::Idle;

    QUrl m_url;
    QString m_viewPropertiesContext;
    Mode m_mode;
    QList<QByteArray> m_visibleRoles;

    QPointer<KIO::StatJob> m_statJobForStatusBarText;

    QVBoxLayout *m_topLayout;

    KFileItemModel *m_model;
    DolphinItemListView *m_view;
    KItemListContainer *m_container;

    ToolTipManager *m_toolTipManager;

    QTimer *m_selectionChangedTimer;

    QUrl m_currentItemUrl; // Used for making the view to remember the current URL after F5
    bool m_scrollToCurrentItem; // Used for marking we need to scroll to current item or not
    QPoint m_restoredContentsPosition;

    // Used for tracking the accumulated scroll amount (for zooming with high
    // resolution scroll wheels)
    int m_controlWheelAccumulatedDelta;

    // Cached out default zoom level after view mode changes
    int m_defaultZoomLevel = -1;

    QList<QUrl> m_selectedUrls; // Used for making the view to remember selections after F5 and file operations
    bool m_clearSelectionBeforeSelectingNewItems;
    bool m_markFirstNewlySelectedItemAsCurrent;
    /// Decides whether items created by jobs should automatically be selected.
    bool m_selectJobCreatedItems;

    VersionControlObserver *m_versionControlObserver;

    QTimer *m_twoClicksRenamingTimer;
    QUrl m_twoClicksRenamingItemUrl;
    QLabel *m_placeholderLabel;
    QTimer *m_showLoadingPlaceholderTimer;

    /// The information roleIndex of the list column header currently hovered
    std::optional<int> m_hoveredColumnHeaderIndex;

    /// Used for selection mode. @see setSelectionMode()
    std::unique_ptr<QProxyStyle> m_proxyStyle;

    /// Hash table of user-preferred sort orders for each role
    QHash<QByteArray, Qt::SortOrder> m_rolesSortOrder;

    // For unit tests
    friend class TestBase;
    friend class DolphinDetailsViewTest;
    friend class DolphinMainWindowTest;
    friend class DolphinViewTest; // Calls the protected setViewMode()
    friend class DolphinPart; // Accesses m_model
    friend class DolphinViewContainer; // Calls the protected setViewMode()
    void updateSelectionState();
};

/// Allow using DolphinView::Mode in QVariant
Q_DECLARE_METATYPE(DolphinView::Mode)

#endif // DOLPHINVIEW_H
