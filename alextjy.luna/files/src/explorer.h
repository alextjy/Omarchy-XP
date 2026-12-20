#pragma once

#include "operations.h"
#include "addressedit.h"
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

void playSound(const QString &name);
bool emptyRecycleBin(QWidget *parent = nullptr);
void recycleProperties();
int watchDesktop(Language &language);
int desktopAction(const QString &action, const QStringList &arguments);
void showFileProperties(QWidget *parent, const QList<Entry> &entries);
QList<Files::Change> confirmDelete(QWidget *parent, const QStringList &paths, bool permanently);
void watchChanges(QFileSystemWatcher &watcher, const QStringList &paths);

class FolderTree final : public QTreeView {
public:
    explicit FolderTree(QFileSystemModel *folders);
    void scrollTo(const QModelIndex &index, ScrollHint hint = EnsureVisible) override;
};

class Explorer : public QWidget {
    Q_OBJECT
public:
    explicit Explorer(const QString &start, QWidget *parent = nullptr);
    ~Explorer() override;
    void showFolders() { setPane(Folders); }
    void reveal(const QStringList &paths, bool showProperties);
    static int runPrivacy(Privacy::Action action, const QString &folder, const QStringList &paths = {});

protected:
    bool eventFilter(QObject *object, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    enum Pane { Tasks, Folders, Search };
    struct History {
        Location location;
        QStringList selection = {};
        QString focus = {};
        QPoint scroll = {};
        QString filter = {};
        Catalog::Order order = {};
        std::optional<View> mode = {};
    };
    struct Tab {
        QList<History> history;
        int position = -1;
        Pane pane = Tasks;
        Location searchForm;
        History &place() { return history[position]; }
    };
    Tab &tab() { return tabs[activeTab]; }
    void openTab(const QString &path);
    void saveTab();
    void closeTab(int index);
    void switchTab(int index);
    void savePosition();
    void showLocation(const QString &selectPath = {});
    void buildMenus();
    void buildToolbar(QVBoxLayout *layout);
    void fitToolbar();
    void buildViews(QVBoxLayout *layout);
    void fitNameColumn();
    void buildSidebar();
    void setPane(Pane pane);
    void updatePlaces();
    void updateTasks(const QList<Entry> &entries);
    void updateDrives();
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
    void updateResults(const QStringList &selection, const QString &focus = {});
    void updateStatus(int selected = 0);
    QString viewKey() const;
    void setView(View mode);
    void selectFirstPicture();
    void updateFilmstrip();
    void slideShow();
    void navigate(Location location, int position = -1, const QString &select = {});
    void travel(int step);
    void up();
    QString resolvePath(QString path) const;
    void addressEntered();
    void refresh(bool navigating = false);
    bool cancelSearch();
    void applyScan(QList<Entry> rows, bool navigating, Catalog::Order order);
    void select(const QStringList &paths, const QString &focus = {});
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
    QAbstractItemView *view() const;
    QList<Entry> selected() const;
    QStringList selectedPaths() const;
    int lastSelectionColumn() const { return mode == View::Details ? catalog->columnCount() - 1 : Catalog::Name; }

    QAction *command(const QString &label, const QString &icon, const QKeySequence &key,
                     std::function<void()> handler);
    void contextMenu(QAbstractItemView *source, const QPoint &point);
    bool fileDrop(QWidget *area, QDropEvent *event);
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
    QStringList pendingSelection;
    QString pendingEdit;
    bool pendingProperties = false;
    QList<QList<Files::Change>> undoStack;
    bool busy = false;
    bool hasPictures = false;
    bool searchStopped = false;
    ScanJob scanner;
    QFutureWatcher<QImage> *previewJob = nullptr;
    QFileSystemWatcher monitor;
    QTimer reload;
    QTimer selectionDelay;
    QTimer previewDelay;
    QList<Entry> disks;
    QFutureWatcher<QList<Entry>> diskJob;

    Catalog *catalog = new Catalog(this);
    IconView *icons = new IconView(catalog);
    QTreeView *details = new QTreeView;
    int automaticNameWidth = 215;
    QStackedWidget *views = new QStackedWidget;
    View mode = View::Tiles;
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
    QLabel *filmstrip = new QLabel;
    QWidget *preview = new QWidget;
    QLabel *count = new QLabel;
    QLabel *total = new QLabel;
    QLabel *emptyState = new QLabel;
    QWidget *status = new QWidget;
    QMenuBar *menuBar = new QMenuBar;
    QComboBox *address = new QComboBox;
    AddressEdit *pathEdit = new AddressEdit;
    QLineEdit *filter = new QLineEdit;
    QWidget *toolbar = new QWidget;
    QWidget *addressBar = new QWidget;
    QMenu *viewMenu = nullptr;
    QMenu *arrangeMenu = nullptr;
    QMenu *newMenu = nullptr;
    QList<QAction *> modes;
    QAction *newTab;
    QAction *reopenTab;
    QAction *toggleAddress;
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
