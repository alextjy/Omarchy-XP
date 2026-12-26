#pragma once

#include "operations.h"
#include "addressedit.h"
#include "remotedrives.h"
#include "scanjob.h"
#include "skin.h"
#include "privacy.h"
#include <QActionGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFileSystemModel>
#include <QFileSystemWatcher>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QSet>
#include <QSettings>
#include <QScrollArea>
#include <QPushButton>
#include <QStackedWidget>
#include <QTabBar>
#include <QTimer>
#include <QTreeView>
#include <QVBoxLayout>
#include <optional>

class Language;
class QSplitter;
class QToolButton;

void playSound(const QString &name);
bool emptyRecycleBin(QWidget *parent = nullptr);
struct TrashVolume {
    QString folder;
    QString mount;
    int items;
    qint64 free;
};
QList<TrashVolume> trashVolumes();
void recycleProperties();
int watchDesktop(Language &language);
int desktopAction(const QString &action, const QStringList &arguments);
void showFileProperties(QWidget *parent, const QList<Entry> &entries);
QList<Files::Change> confirmDelete(QWidget *parent, const QStringList &paths, bool permanently);
void watchChanges(QFileSystemWatcher &watcher, const QStringList &paths);

class FolderModel final : public QFileSystemModel {
public:
    using QFileSystemModel::QFileSystemModel;
    QVariant data(const QModelIndex &index, int role) const override;

private:
    const QJsonObject icons = folderIcons();
};

class FolderTree final : public QTreeView {
public:
    explicit FolderTree(QFileSystemModel *folders);
    void scrollTo(const QModelIndex &index, ScrollHint hint = EnsureVisible) override;
};

class Explorer : public QWidget {
    Q_OBJECT
public:
    explicit Explorer(const QString &start, QWidget *parent = nullptr);
    void showFolders() { setPane(Folders); }
    bool showLayout(const QString &layout);
    void reveal(const QStringList &paths, bool showProperties);
    static int runPrivacy(Privacy::Action action, const QString &folder, const QStringList &paths = {});
    struct ShortcutGroup {
        QString title;
        QList<QPair<QString, QString>> rows;
    };
    static QList<ShortcutGroup> shortcutGroups();

protected:
    bool eventFilter(QObject *object, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    enum Pane { Tasks, Folders, Search };
    struct History {
        Location location;
        QStringList selection = {};
        // A tab can lose its visible pane before the scan reveals these paths.
        QStringList pendingSelection = {};
        QString focus = {};
        QPoint scroll = {};
        QString filter = {};
        Catalog::Order order = {};
        std::optional<View> mode = {};
    };
    struct Page {
        QList<History> history;
        int position = -1;
        Pane pane = Tasks;
        Location searchForm;
        History &place() { return history[position]; }
    };
    struct Tab {
        QSize grid{1, 1};
        int paneCount = 1;
        bool columns = false;
        int active = 0;
        QList<Page> pages{Page{}};
        QList<QByteArray> splitters;
        Page &page() { return pages[active]; }
    };
    // Only visible panes own models, scans and watches. Inactive tabs retain
    // their navigation state in Page, just like a collapsed split.
    struct FilePane final : QWidget {
        FilePane(Explorer *owner, int index);
        ~FilePane() override;
        bool eventFilter(QObject *object, QEvent *event) override;
        void paintEvent(QPaintEvent *) override;
        void fitView();
        Page &page() const { return owner->tab().pages[index]; }
        const Location &location() const { return page().place().location; }
        void savePosition();
        void load(const QString &selectPath = {});
        QString restore();
        QString displayName() const;
        void updateHeader();
        void refresh();
        void applyScan(QList<Entry> rows, Catalog::Order order);
        bool cancelSearch();
        bool searchStopped() const { return scanPhase == ScanPhase::Stopping || scanPhase == ScanPhase::Stopped; }
        void fitNameColumn();
        void setView(View value);
        QString viewKey() const;
        void selectFirstPicture();
        void updateFilmstrip();
        void bindView(QAbstractItemView *area);
        void buildColumns();
        void updateColumns();
        void updateInspector(const QList<Entry> &entries);
        bool inColumns() const { return columns && views->currentWidget() == columns; }
        bool browseColumn(const QModelIndex &index);
        void updateResults(const QStringList &selection, const QString &focus = {});
        void updateStatus(int selected = 0);
        QAbstractItemView *view() const;
        QList<Entry> selected() const;
        QStringList selectedPaths() const;
        int lastSelectionColumn() const { return view() == details ? catalog->columnCount() - 1 : Catalog::Name; }
        void select(const QStringList &paths, const QString &focus = {});

        Explorer *owner;
        int index;
        QToolButton *header;
        QWidget *paneTitle = new QWidget;
        QToolButton *paneUp;
        Catalog *catalog = new Catalog(this);
        IconView *icons = new IconView(catalog);
        QTreeView *details = new QTreeView;
        int automaticNameWidth = 215;
        QStackedWidget *views = new QStackedWidget;
        QScrollArea *columns = nullptr;
        QFileSystemModel *ancestors = nullptr;
        QString parentColumn;
        QListView *columnFiles = nullptr;
        QToolButton *columnTitle = nullptr;
        QWidget *inspector = nullptr;
        QLabel *inspectImage = nullptr;
        QLabel *inspectName = nullptr;
        QLabel *inspectInfo = nullptr;
        QPersistentModelIndex inspected;
        View mode = View::Tiles;
        QLabel *filmstrip = new QLabel;
        QWidget *preview = new QWidget;
        QLabel *emptyState = new QLabel;
        bool hasPictures = false;
        QFutureWatcher<QImage> *previewJob = nullptr;
        QFileSystemWatcher monitor;
        QTimer reload;
        QTimer selectionDelay;
        QTimer previewDelay;
        QString pendingEdit;
        QSet<QString> pendingProperties;

    private:
        enum class ScanPhase { Ready, Scanning, Stopping, Stopped };
        ScanPhase scanPhase = ScanPhase::Ready;
        ScanJob scanner;
    };
    Tab &tab() { return tabs[activeTab]; }
    Page &page() { return tab().page(); }
    void buildLayoutMenu(QMenu *menu);
    void setGrid(QSize grid, int count = 0);
    void setColumns(bool enabled);
    static constexpr int maxPanes = 64;
    bool splitPanes(int count, int perRow);
    void customSplit();
    void arrangePanes(bool switching);
    void activatePane(FilePane *pane);
    void displayActive();
    void updateTitle();
    void saveForm();
    void refreshComputers();
    void openTab(const QString &path);
    void saveTab();
    void closeTab(int index);
    void switchTab(int index);
    void buildMenus();
    void buildToolbar(QVBoxLayout *layout);
    void fitToolbar();
    void buildFileBar(QVBoxLayout *layout);
    void updateFileBar();
    void fitFileBar();
    void buildStatus(QVBoxLayout *layout);
    void fitStatus();
    void buildViews(QVBoxLayout *layout);
    void buildSidebar();
    void setPane(Pane pane, bool focus = true);
    void updatePlaces();
    void updateTasks(const QList<Entry> &entries);
    void updateDrives();
    void updateNetwork();
    void connectServer();
    void disconnectDrive(const RemoteDrives::Drive &drive);
    QString mountPoint(const Entry &drive);
    void openDrive(const Entry &drive);
    QString analysisPath();
    void showDiskTree(const QString &path);
    QMenu *buildMoleMenu();
    QAction *moleMenuEntry() const;
    void updateTree();
    void updateSelection();
    void updateAddress();
    void filterChanged(const QString &text);
    void slideShow();
    void navigate(Location location, int position = -1, const QString &select = {});
    void travel(int step);
    void up();
    QString resolvePath(QString path) const;
    void addressEntered();
    void refresh() { active->refresh(); }
    bool cancelSearch() { return active->cancelSearch(); }
    void open(const QString &path);
    void buildPrivacyMenu(QMenu *tools);
    void managePrivacy(Privacy::Action action, const QStringList &paths = {});
    void useVolume(const Files::MountedDestination &target);
    void showArchive(const QString &path);
    void createArchive(const QString &quickFormat = {});
    void extractArchives(bool here);
    void openWith(const QString &path);
    void openSelected();
    void previewSelected();
    void newWindow(const QString &path);
    void warning(const QString &text);
    QAbstractItemView *view() const { return active->view(); }
    QList<Entry> selected() const { return active->selected(); }
    QStringList selectedPaths() const { return active->selectedPaths(); }

    QAction *command(const QString &label, const QString &icon, const QKeySequence &key,
                     std::function<void()> handler);
    void contextMenu(QAbstractItemView *source, const QPoint &point);
    bool fileDrop(QWidget *area, QDropEvent *event, FilePane *pane = nullptr);
    void properties();
    void options();
    void favorites(QMenu *menu);
    void shortcuts();
    void create(bool folder);
    void rename(const QString &path, const QString &name);
    void remove(bool permanently);
    void restore();
    void copy(bool cut);
    void paste(bool link = false);
    void copyTo(bool moving);
    void transfer(const QStringList &paths, const QString &target, Files::Action action,
                  const Files::MountedDestination *volume = nullptr);
    void perform(const QList<Files::Change> &changes, bool undoing = false,
                 std::function<void()> finished = {});
    void undo();

    QSettings settings;
    QStringList savedFavorites = favoritePaths();
    Location current;
    QTabBar *tabBar = new QTabBar;
    QFrame *dropIndicator = new QFrame(this);
    QList<Tab> tabs{Tab{}};
    QList<Tab> closedTabs;
    int activeTab = 0;
    quint64 locationRevision = 0;
    QScrollArea *paneScroll = new QScrollArea;
    QMenu *layoutMenu = nullptr;
    QAction *customLayout = nullptr;
    QList<FilePane *> panes;
    FilePane *active = nullptr;
    bool arranging = false;
    QList<QList<Files::Change>> undoStack;
    bool busy = false;
    QList<Entry> disks;
    QFutureWatcher<QList<Entry>> diskJob;
    QList<RemoteDrives::Drive> networkDrives;
    ScanJob networkScan;

    QStackedWidget *sidebar = new QStackedWidget;
    QScrollArea *tasks = nullptr;
    QWidget *contextTasks = nullptr;
    QSet<QString> collapsed;
    QTreeView *tree = nullptr;
    QFileSystemModel *directories = nullptr;
    QLineEdit *pattern = nullptr;
    QLineEdit *contents = nullptr;
    QLineEdit *lookIn = nullptr;
    QCheckBox *recursive = nullptr;
    QPushButton *stop = nullptr;
    QLabel *count = new QLabel;
    QLabel *total = new QLabel;
    QLabel *statusPath = nullptr;
    QCheckBox *hiddenItems = nullptr;
    QWidget *selectionBar = new QWidget;
    QWidget *status = new QWidget;
    QMenuBar *menuBar = new QMenuBar;
    QComboBox *address = new QComboBox;
    AddressEdit *pathEdit = new AddressEdit;
    QLineEdit *filter = new QLineEdit;
    QWidget *toolbar = new QWidget;
    QWidget *addressBar = new QWidget;
    QWidget *fileBar = new QWidget;
    QWidget *viewButtons = new QWidget;
    QList<QToolButton *> displayModes;
    QLabel *folderName = nullptr;
    QMenu *toolsMenu = nullptr;
    QMenu *viewMenu = nullptr;
    QMenu *arrangeMenu = nullptr;
    QMenu *newMenu = nullptr;
    QList<QAction *> modes;
    QAction *newTab;
    QAction *reopenTab;
    QAction *toggleAddress;
    QAction *toggleToolbar;
    QAction *newFolder;
    QAction *copyPath;
    QAction *toggleSidebar;
    QAction *back;
    QAction *forward;
    QAction *parentFolder;
    QAction *search;
    QAction *folders;
    QAction *showHidden;
    QAction *openAction;
    QAction *compressAction;
    QAction *formatConverter;
    QAction *imageUpload;
    QAction *archives;
    QAction *createArchiveAction;
    QAction *extractAction;
    QAction *extractHereAction;
    QAction *quickView;
    QAction *sendFiles;
    QAction *manageSync;
    QAction *privacy;
    QMenu *privacyMenu;
    QActionGroup *privacySelection;
    QActionGroup *privacyFile;
    QAction *openVault;
    QAction *openVolume;
    QAction *diskTree;
    QAction *mole;
    QMenu *moleMenu;
    QAction *cutAction;
    QAction *copyAction;
    QAction *pasteAction;
    QAction *linkAction;
    QAction *deleteAction;
    QAction *renameAction;
    QAction *restoreAction;
    QAction *undoAction;
    QAction *propertyAction;
    QAction *copyToAction;
    QAction *moveToAction;
    QAction *shortcutAction;
    QAction *emptyBinAction;
};
