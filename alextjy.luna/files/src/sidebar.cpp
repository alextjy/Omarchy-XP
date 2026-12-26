#include "explorer.h"
#include "k1.h"
#include "reorderbuttons.h"

#include <QAbstractButton>
#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QHeaderView>
#include <QScrollBar>
#include <QShortcut>
#include <QToolButton>

QVariant FolderModel::data(const QModelIndex &index, int role) const {
    if (index.column() == 0) {
        if (role == Qt::AccessibleDescriptionRole)
            return filePath(index);
        if (role == Qt::DecorationRole) {
            if (isDir(index))
                return art(locationIcon(filePath(index), icons));
            return ::fileIcon(fileEntry(fileInfo(index)));
        }
        if (role == Qt::DisplayRole && filePath(index) == "/")
            return locationName("/");
    }
    return QFileSystemModel::data(index, role);
}

FolderTree::FolderTree(QFileSystemModel *folders) {
    setAccessibleName(tr("Folders"));
    setModel(folders);
    setHeaderHidden(true);
    header()->setStretchLastSection(false);
    header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    setUniformRowHeights(true);
    setIndentation(16);
    setIconSize({16, 16});
    for (int i = 1; i < folders->columnCount(); ++i)
        hideColumn(i);
    // Folders are populated and sorted asynchronously. Reposition only
    // after the ancestor rows have reached their final order.
    connect(folders, &QFileSystemModel::directoryLoaded, this, [this, folders](const QString &path) {
        if (isVisible() && currentIndex().isValid() && folders->filePath(currentIndex()).startsWith(path))
            scrollTo(currentIndex());
    }, Qt::QueuedConnection);
    connect(folders, &QAbstractItemModel::layoutChanged, this, [this] {
        if (isVisible() && currentIndex().isValid() && !visualRect(currentIndex()).intersects(viewport()->rect()))
            scrollTo(currentIndex());
    }, Qt::QueuedConnection);
}

void FolderTree::scrollTo(const QModelIndex &index, ScrollHint hint) {
    QTreeView::scrollTo(index, hint);
    if (!index.isValid())
        return;
    // Qt scrolls to the column, which can leave the actual tree item off-screen.
    auto *bar = horizontalScrollBar();
    const int left = visualRect(index).left();
    const int width = qMin(viewport()->width() - indentation(),
                           fontMetrics().horizontalAdvance(index.data().toString()) + 2 * indentation());
    if (left < indentation())
        bar->setValue(bar->value() + left - indentation());
    else if (left + width > viewport()->width())
        bar->setValue(bar->value() + left + width - viewport()->width());
}

namespace Sidebar {
static QToolButton *addLink(QToolButton *button, QVBoxLayout *layout, std::function<void()> action) {
    button->setObjectName("link");
    if (action)
        QObject::connect(button, &QToolButton::clicked, button, std::move(action));
    layout->addWidget(button);
    return button;
}

QToolButton *link(QVBoxLayout *layout, const QString &title, const QString &icon, std::function<void()> action) {
    auto *button = new QToolButton;
    K1::railLink(button, title, art(icon));
    return addLink(button, layout, std::move(action));
}
}

namespace {
QToolButton *placeLink(QVBoxLayout *layout, const QString &title, const QString &icon, std::function<void()> action,
                       K1::RailRole role = K1::RailRole::Action) {
    return Sidebar::addLink(K1::railButton(title, art(icon), role), layout, std::move(action));
}

QScrollArea *placesPane() {
    auto *area = K1::railArea();
    area->setStyleSheet(QString(R"(
        QWidget[k1="rail"] { background: qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 %1,stop:1 %2); }
        QWidget[k1="rail"] QToolButton { background: transparent; border: none; padding: 0; }
        QLabel, QCheckBox { color: %3; }
    )").arg(K1::railStart, K1::railEnd, K1::railText));
    return area;
}

QVBoxLayout *section(QVBoxLayout *parent, const QString &title, QSet<QString> &collapsed) {
    return K1::railGroup(parent, title, !collapsed.contains(title), [&collapsed, title](bool expanded) {
        if (expanded)
            collapsed.remove(title);
        else
            collapsed.insert(title);
    });
}
}

void Explorer::buildSidebar() {
    tasks = placesPane();
    sidebar->addWidget(tasks);
    auto makePane = [this](const QString &name) {
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        layout->setSpacing(0);
        layout->setContentsMargins(0, 0, 0, 0);
        auto *header = new QHBoxLayout;
        page->setObjectName("sidePane");
        page->setStyleSheet(QString("QWidget#sidePane { background: %1; } QLabel { color: %2; }")
                                .arg(K1::railEnd, K1::railText));
        header->setContentsMargins(K1::inset, K1::gap, K1::gap, K1::gap);
        header->addWidget(new QLabel(name));
        auto *close = new QToolButton;
        close->setObjectName("closePane");
        close->setProperty("k1", "dismiss");
        close->setFixedSize(16, 16);
        close->setAccessibleName(K1::buttonLabel(tr("&Close")));
        close->setToolTip(close->accessibleName() + " (Esc)");
        connect(close, &QToolButton::clicked, this, [this] { setPane(Tasks); });
        auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), page, [this] {
            if (search->isChecked() && cancelSearch())
                return;
            setPane(Tasks);
        }, Qt::WidgetWithChildrenShortcut);
        escape->setAutoRepeat(false);
        header->addWidget(close);
        layout->addLayout(header);
        sidebar->addWidget(page);
        return layout;
    };
    auto *directoryPane = makePane(tr("Folders"));
    directories = new FolderModel(this);
    directories->setReadOnly(true);
    directories->setOption(QFileSystemModel::DontUseCustomDirectoryIcons);
    directories->setFilter(QDir::AllDirs | QDir::NoDotAndDotDot);
    directories->setRootPath("/");
    tree = new FolderTree(directories);
    tree->setObjectName("tree");
    K1::rows(tree, K1::navHeight);
    tree->viewport()->setAcceptDrops(true);
    tree->viewport()->installEventFilter(this);
    connect(tree, &QTreeView::clicked, this, [this](const QModelIndex &index) {
        navigate({directories->filePath(index)});
    });
    connect(tree, &QTreeView::activated, this, [this](const QModelIndex &index) {
        navigate({directories->filePath(index)});
    });
    directoryPane->addWidget(tree);

    auto *searchPane = makePane(tr("Search for files"));
    auto *page = placesPane();
    page->setObjectName("searchFields");
    page->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    searchPane->addWidget(page);
    auto *criteria = K1::panel(page);
    criteria->setContentsMargins(K1::inset, K1::tight, K1::inset, K1::gap);
    criteria->setSpacing(K1::gap);
    auto field = [criteria](const QString &name, const QString &id) {
        auto *label = new QLabel(name);
        label->setWordWrap(true);
        criteria->addWidget(label);
        auto *entry = new QLineEdit;
        entry->setMinimumWidth(50);
        entry->setObjectName(id);
        entry->setAccessibleName(name);
        label->setBuddy(entry);
        criteria->addWidget(entry);
        return entry;
    };
    pattern = field(tr("File name"), "pattern");
    pattern->setClearButtonEnabled(true);
    pattern->setPlaceholderText(tr("Name or *.txt"));
    contents = field(tr("File contents"), "contents");
    contents->setClearButtonEnabled(true);
    lookIn = field(tr("Search in"), "lookIn");
    auto *choose = lookIn->addAction(art("folder"), QLineEdit::TrailingPosition);
    choose->setText(tr("Choose folder…"));
    connect(choose, &QAction::triggered, this, [this, choose] {
        const auto path = QFileDialog::getExistingDirectory(this, choose->text(), resolvePath(lookIn->text()));
        if (!path.isEmpty())
            lookIn->setText(path);
    });
    recursive = new QCheckBox(tr("Search subfolders"));
    recursive->setChecked(true);
    criteria->addWidget(recursive);
    // Keep the actions reachable while the fields scroll in a short window.
    auto *row = new QHBoxLayout;
    row->setContentsMargins(K1::inset, K1::tight, K1::inset, K1::inset);
    row->setSpacing(K1::tight);
    auto *start = new QPushButton(tr("Search"));
    stop = new QPushButton(tr("Stop"));
    stop->setEnabled(false);
    for (auto *button : {start, stop}) {
        button->setStyleSheet("min-width: 38px;");
        row->addWidget(button);
    }
    searchPane->addLayout(row);
    searchPane->addStretch();
    connect(start, &QPushButton::clicked, this, [this] {
        QString name = pattern->text();
        if (name.isEmpty() && contents->text().isEmpty())
            name = "*";
        navigate({resolvePath(lookIn->text()), name, contents->text(), recursive->isChecked()});
    });
    for (auto *input : {pattern, contents, lookIn})
        connect(input, &QLineEdit::returnPressed, start, &QPushButton::click);
    connect(stop, &QPushButton::clicked, this, &Explorer::cancelSearch);
}

void Explorer::setPane(Pane pane, bool focus) {
    sidebar->setVisible(pane != Tasks || settings.value("tasks", true).toBool());
    toggleSidebar->setChecked(!sidebar->isHidden());
    sidebar->setCurrentIndex(pane);
    search->setChecked(pane == Search);
    folders->setChecked(pane == Folders);
    if (pane == Folders)
        updateTree();
    else if (pane == Tasks)
        updatePlaces();
    if (!focus)
        return;
    if (pane == Search) {
        pattern->setFocus();
        pattern->selectAll();
    } else if (pane == Folders) {
        tree->setFocus();
    } else {
        view()->setFocus();
    }
}

void Explorer::updateTree() {
    directories->setFilter(QDir::AllDirs | QDir::NoDotAndDotDot | (showHidden->isChecked() ? QDir::Hidden : QDir::Filters{}));
    if (sidebar->currentIndex() != Folders || !current.folder())
        return;
    const auto index = directories->index(current.path);
    tree->setCurrentIndex(index);
    tree->scrollTo(index);
}

void Explorer::updatePlaces() {
    if (sidebar->currentIndex() != Tasks || current.path.isEmpty() || sidebar->isHidden())
        return;
    const int scroll = tasks->verticalScrollBar()->value();
    auto *layout = K1::panel(tasks);
    layout->setContentsMargins(0, K1::tight, 0, K1::tight);
    layout->setSpacing(K1::gap);
    const auto icons = folderIcons();
    auto addPlace = [this, &icons](QVBoxLayout *group, const QString &path) {
        auto *button = placeLink(group, locationName(path), locationIcon(path, icons),
                                 [this, path] { navigate({path}); }, K1::RailRole::Destination);
        button->setAccessibleDescription(path);
        button->setToolTip(Qt::convertFromPlainText(path));
        button->setProperty("locationPath", path);
        button->setChecked(current.path == path && !current.searching());
        button->installEventFilter(this);
        button->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(button, &QToolButton::customContextMenuRequested, this, [this, button, path](QPoint point) {
            QMenu menu(this);
            menu.addAction(tr("Open in New Tab"), this, [this, path] { openTab(path); });
            menu.addAction(tr("Open in New Window"), this, [this, path] { newWindow(path); });
            if (path != computer && path != recycleBin) {
                menu.addAction(tr("Copy path"), this, [path] { QApplication::clipboard()->setText(path); });
                menu.addAction(art("drive"), tr("Analyze disk usage with DiskTree"), this,
                               [this, path] { showDiskTree(path); });
                menu.addAction(tr("Remove from Favorites"), this, [path] {
                    auto paths = favoritePaths();
                    paths.removeAll(path);
                    saveFavorites(paths);
                });
            }
            menu.exec(button->mapToGlobal(point));
        });
        return button;
    };
    if (!savedFavorites.isEmpty()) {
        auto *favorites = section(layout, tr("Favorites"), collapsed);
        QList<QToolButton *> links;
        for (const auto &path : std::as_const(savedFavorites)) {
            auto *button = addPlace(favorites, path);
            button->setProperty("favoritePath", path);
            button->setAcceptDrops(true);
            links.append(button);
        }
        if (links.size() > 1) {
            new ReorderButtons(favorites, links, [this](int from, int to) {
                auto paths = favoritePaths();
                if (paths == savedFavorites) {
                    paths.move(from, to);
                    saveFavorites(paths);
                }
            });
        }
    }
    auto *places = new QVBoxLayout;
    places->setSpacing(0);
    layout->addLayout(places);
    addPlace(places, computer);
    addPlace(places, recycleBin);
    if (!disks.isEmpty()) {
        auto *devices = section(layout, tr("Devices"), collapsed);
        for (const auto &drive : std::as_const(disks)) {
            auto *button = placeLink(devices, drive.name, drive.icon,
                                     [this, drive] { openDrive(drive); }, K1::RailRole::Destination);
            button->setChecked(drive.mounts.contains(current.path));
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QToolButton::customContextMenuRequested, this, [this, button, drive](QPoint point) {
                QMenu menu(this);
                menu.addAction(tr("Open in New Tab"), this, [this, drive] {
                    const auto path = mountPoint(drive);
                    if (!path.isEmpty())
                        openTab(path);
                });
                menu.addAction(art("drive"), tr("Analyze disk usage with DiskTree"), this,
                               [this, drive] { showDiskTree(mountPoint(drive)); });
                menu.exec(button->mapToGlobal(point));
            });
            const auto capacity = drive.free >= 0
                ? tr("%1 free of %2").arg(prettySize(drive.free), prettySize(drive.size)) : drive.type;
            button->setAccessibleDescription(capacity);
            button->setToolTip(Qt::convertFromPlainText(drive.name + "\n" + capacity));
        }
    }

    auto *network = networkDrives.isEmpty() ? nullptr : section(layout, tr("Network Drives"), collapsed);
    for (const auto &drive : std::as_const(networkDrives)) {
        auto *button = placeLink(network, drive.name, "networkdrive",
                                 [this, drive] { navigate({drive.path}); }, K1::RailRole::Destination);
        button->setToolTip(Qt::convertFromPlainText(drive.name + "\n" + drive.path));
        button->setAccessibleDescription(drive.path);
        button->setProperty("locationPath", drive.path);
        button->setChecked(current.path == drive.path || current.path.startsWith(drive.path + "/"));
        button->setAcceptDrops(true);
        button->installEventFilter(this);
        button->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(button, &QToolButton::customContextMenuRequested, this, [this, button, drive](QPoint point) {
            QMenu menu(this);
            menu.addAction(tr("Open in New Tab"), this, [this, drive] { openTab(drive.path); });
            menu.addAction(tr("Open in New Window"), this, [this, drive] { newWindow(drive.path); });
            menu.addAction(tr("Copy path"), this, [drive] { QApplication::clipboard()->setText(drive.path); });
            menu.addSeparator();
            menu.addAction(tr("Disconnect"), this, [this, drive] { disconnectDrive(drive); })->setEnabled(!busy);
            menu.exec(button->mapToGlobal(point));
        });
    }

    contextTasks = new QWidget;
    layout->addWidget(contextTasks);
    auto *actions = new QVBoxLayout(contextTasks);
    actions->setContentsMargins(0, 0, 0, 0);
    if (current.path == computer) {
        auto *disk = section(actions, tr("Disk Tasks"), collapsed);
        placeLink(disk, tr("Open this drive"), "drive", [this] { openSelected(); });
        placeLink(disk, privacy->text(), "lock", [this] { privacy->trigger(); });
        placeLink(disk, tr("Analyze disk usage with DiskTree"), "drive", [this] { showDiskTree(analysisPath()); });
        placeLink(disk, tr("View drive properties"), "properties", [this] { properties(); });
    } else if (current.path == recycleBin) {
        auto *trash = section(actions, tr("Recycle Bin Tasks"), collapsed);
        auto *empty = placeLink(trash, tr("Empty the Recycle Bin"), "trash", [this] { emptyBinAction->trigger(); });
        empty->setEnabled(emptyBinAction->isEnabled());
        connect(emptyBinAction, &QAction::enabledChanged, empty, &QToolButton::setEnabled);
        placeLink(trash, tr("Restore selected items"), "undo", [this] {
            if (selected().isEmpty())
                view()->selectAll();
            restore();
        })->setObjectName("restoreItems");
    } else {
        auto *pictures = section(actions, tr("Picture Tasks"), collapsed);
        placeLink(pictures, compressAction->text(), "image", [this] { compressAction->trigger(); })->setObjectName("compress");
        placeLink(pictures, tr("View as a slide show"), "play", [this] { slideShow(); });
        placeLink(pictures, tr("View as a filmstrip"), "image", [this] {
            modes.at(int(View::Filmstrip))->trigger();
        })->setObjectName("filmstrip");
        placeLink(pictures, tr("Open with…"), "app", [this] {
            const auto paths = selectedPaths();
            if (paths.size() == 1)
                openWith(paths.first());
        })->setObjectName("openWith");
    }
    layout->addStretch();
    auto *divider = new QFrame;
    divider->setFixedHeight(1);
    divider->setStyleSheet(QString("background: %1;").arg(K1::railBorder));
    layout->addWidget(divider);
    auto *options = new QVBoxLayout;
    options->setSpacing(0);
    layout->addLayout(options);
    auto *tools = placeLink(options, K1::buttonLabel(toolsMenu->title()), "settings", {}, K1::RailRole::Option);
    tools->setMenu(toolsMenu);
    tools->setPopupMode(QToolButton::InstantPopup);
    if (current.folder()) {
        const bool saved = savedFavorites.contains(current.path);
        placeLink(options, saved ? tr("Remove from Favorites") : tr("Add to Favorites"),
                  "favorite", [path = current.path, saved] {
            auto favorites = favoritePaths();
            if (saved)
                favorites.removeAll(path);
            else if (!favorites.contains(path))
                favorites.append(path);
            saveFavorites(favorites);
        }, K1::RailRole::Option);
    }
    placeLink(options, tr("Connect to Server…"), "network-places", [this] { connectServer(); }, K1::RailRole::Option);
    updateTasks(selected());
    tasks->verticalScrollBar()->setValue(scroll);
}

void Explorer::updateTasks(const QList<Entry> &entries) {
    if (!contextTasks || sidebar->currentIndex() != Tasks || sidebar->isHidden())
        return;
    const bool single = entries.size() == 1;
    if (current.path == computer) {
        contextTasks->setVisible(single && entries.first().disk());
    } else if (current.path == recycleBin) {
        contextTasks->setVisible(active->catalog->rowCount() > 0);
        auto *restore = contextTasks->findChild<QToolButton *>("restoreItems");
        restore->setEnabled(!busy);
        restore->setText(entries.isEmpty() && filter->text().isEmpty() ? tr("Restore all items")
                       : entries.isEmpty() ? tr("Restore visible items") : tr("Restore selected items"));
        restore->setToolTip(restore->text());
        restore->setAccessibleName(restore->text());
    } else {
        contextTasks->setVisible(active->hasPictures && (entries.isEmpty() || (single && entries.first().icon == "image")));
        contextTasks->findChild<QToolButton *>("compress")->setVisible(single);
        contextTasks->findChild<QToolButton *>("openWith")->setVisible(single);
        contextTasks->findChild<QToolButton *>("filmstrip")->setVisible(active->inColumns() || active->mode != View::Filmstrip);
    }
}
