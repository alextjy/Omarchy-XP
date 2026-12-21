#include "explorer.h"
#include "reorderbuttons.h"

#include <QAbstractButton>
#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QHeaderView>
#include <QPainter>
#include <QScrollBar>
#include <QShortcut>
#include <QStylePainter>
#include <QToolButton>

class TaskHeading : public QAbstractButton {
public:
    explicit TaskHeading(const QString &title, bool special) : special(special) {
        setText(title);
        setAccessibleName(title);
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(25);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        const QString prefix = special ? ":/art/specialgroup" : ":/art/normalgroup";
        const QPixmap head(prefix + "head.png");
        painter.drawPixmap(rect(), head);
        const QPixmap arrows(prefix + (isChecked() ? "collapse.png" : "expand.png"));
        const int state = isDown() ? 2 : underMouse() ? 1 : 0;
        painter.drawPixmap(width() - 23, 3, arrows, 0, 19 * state, 19, 19);
        auto font = this->font();
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(special ? Qt::white : underMouse() ? QColor("#428eff") : QColor("#215dc6"));
        painter.drawText(rect().adjusted(10, 0, -24, 0), Qt::AlignVCenter, text());
    }

private:
    bool special;
};

class FolderModel : public QFileSystemModel {
    const QJsonObject icons = folderIcons();
public:
    using QFileSystemModel::QFileSystemModel;
    QVariant data(const QModelIndex &index, int role) const override {
        if (role == Qt::AccessibleDescriptionRole && index.column() == 0)
            return filePath(index);
        if (role == Qt::DecorationRole && index.column() == 0)
            return art(locationIcon(filePath(index), icons));
        if (role == Qt::DisplayRole && index.column() == 0 && filePath(index) == "/")
            return locationName("/");
        return QFileSystemModel::data(index, role);
    }
};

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
QScrollArea *bluePane() {
    auto *area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setFrameShape(QFrame::NoFrame);
    area->viewport()->setObjectName("blue");
    area->setStyleSheet(R"(
        QWidget#taskSurface { background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #7ba2e7,stop:1 #6375d6); }
        QFrame#group { background: #d6dff7; border: 1px solid white; border-top: none; }
        QFrame#special { background: #eff3ff; border: 1px solid white; border-top: none; }
        QToolButton#link { border: none; padding: 1px 0; color: #215dc6; text-align: left; background: transparent; }
        QToolButton#link:hover, QToolButton#link:focus { border-image: none; color: #428eff; text-decoration: underline; }
        QToolButton#link:disabled { color: #7f8eb6; }
    )");
    return area;
}

QVBoxLayout *panel(QScrollArea *area) {
    if (auto *old = area->takeWidget())
        old->deleteLater();
    auto *content = new QWidget;
    content->setObjectName("taskSurface");
    content->setAttribute(Qt::WA_StyledBackground);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(12);
    area->setWidget(content);
    content->setAutoFillBackground(false);
    return layout;
}

QVBoxLayout *groupBox(QVBoxLayout *parent, const QString &title, QSet<QString> *collapsed, bool special) {
    auto *box = new QVBoxLayout;
    parent->addLayout(box);
    box->setSpacing(0);
    auto *heading = new TaskHeading(title, special);
    box->addWidget(heading);
    auto *body = new QFrame;
    body->setObjectName(special ? "special" : "group");
    auto *layout = new QVBoxLayout(body);
    layout->setContentsMargins(10, 9, 6, 10);
    layout->setSpacing(2);
    box->addWidget(body);
    heading->setChecked(!collapsed || !collapsed->contains(title));
    body->setVisible(heading->isChecked());
    QObject::connect(heading, &QAbstractButton::toggled, body, [body, collapsed, title](bool expanded) {
        body->setVisible(expanded);
        if (collapsed) {
            if (expanded)
                collapsed->remove(title);
            else
                collapsed->insert(title);
        }
    });
    return layout;
}

static QToolButton *addLink(QToolButton *button, QVBoxLayout *layout, const QString &title, const QString &icon,
                            std::function<void()> action) {
    button->setObjectName("link");
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    button->setText(QString(title).replace("&", "&&"));
    button->setToolTip(title);
    button->setIcon(art(icon));
    button->setCursor(Qt::PointingHandCursor);
    button->setIconSize({16, 16});
    QObject::connect(button, &QToolButton::clicked, button, std::move(action));
    layout->addWidget(button);
    return button;
}

QToolButton *link(QVBoxLayout *layout, const QString &title, const QString &icon, std::function<void()> action) {
    return addLink(new QToolButton, layout, title, icon, std::move(action));
}
}

using namespace Sidebar;

namespace {
class PlaceButton final : public QToolButton {
protected:
    void nextCheckState() override {
        // Navigation determines the active place, including when opening fails.
        if (!property("active").isValid())
            QToolButton::nextCheckState();
    }

    void paintEvent(QPaintEvent *) override {
        QStyleOptionToolButton option;
        initStyleOption(&option);
        // The standard tool button clips long paths at the right edge.
        // Keep the complete label for keyboard navigation and accessibility.
        const int available = qMax(0, width() - option.iconSize.width() - 26);
        option.text = " " + option.fontMetrics.elidedText(option.text, Qt::ElideMiddle, available, Qt::TextShowMnemonic);
        QStylePainter painter(this);
        painter.drawComplexControl(QStyle::CC_ToolButton, option);
    }
};

void setActivePlace(QToolButton *button, bool active) {
    button->setProperty("active", active);
    button->setCheckable(true);
    button->setChecked(active);
}

QToolButton *placeLink(QVBoxLayout *layout, const QString &title, const QString &icon, std::function<void()> action) {
    return Sidebar::addLink(new PlaceButton, layout, title, icon, std::move(action));
}

QScrollArea *placesPane() {
    auto *area = bluePane();
    area->setStyleSheet(R"(
        QWidget#taskSurface { background: #eaf1fb; }
        QWidget#taskSurface QToolButton#section { border: none; padding: 2px 4px; background: transparent;
                              font-weight: bold; color: #365d8a; text-align: left; }
        QWidget#taskSurface QToolButton#section:hover, QWidget#taskSurface QToolButton#section:focus { color: #105ab4; background: #deebfc; }
        QWidget#taskSurface QToolButton { border: 1px solid transparent; border-radius: 4px; padding: 2px 7px;
                           color: #17395e; text-align: left; background: transparent; }
        QWidget#taskSurface QToolButton:hover { background: #dae9fc; }
        QWidget#taskSurface QToolButton:focus { border-color: #558bcd; }
        QWidget#taskSurface QToolButton[active="true"] { background: #2666b8; color: white; }
        QWidget#taskSurface QToolButton:pressed { background: #184d95; color: white; }
        QWidget#taskSurface QToolButton:disabled { color: #72849a; }
        QWidget#taskSurface QToolButton { border-image: none; }
        QLineEdit { background: white; min-height: 21px; padding: 2px 4px; border: 1px solid #a9bdd6; border-radius: 3px; }
        QLineEdit:focus { border-color: #3579cc; }
        QLabel, QCheckBox { color: #17395e; }
    )");
    return area;
}

QVBoxLayout *section(QVBoxLayout *parent, const QString &title, QSet<QString> &collapsed) {
    auto *box = new QVBoxLayout;
    parent->addLayout(box);
    box->setSpacing(2);
    auto *heading = new PlaceButton;
    heading->setObjectName("section");
    heading->setText(title);
    heading->setCheckable(true);
    heading->setCursor(Qt::PointingHandCursor);
    heading->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    heading->setIconSize({16, 16});
    heading->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    box->addWidget(heading);
    auto *body = new QWidget;
    box->addWidget(body);
    auto *links = new QVBoxLayout(body);
    links->setContentsMargins(0, 0, 0, 0);
    links->setSpacing(1);
    const auto expand = [heading, body, &collapsed, title](bool expanded) {
        body->setVisible(expanded);
        QPixmap arrow(16, 16);
        arrow.fill(Qt::transparent);
        QPainter painter(&arrow);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor("#426d99"), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (expanded)
            painter.drawPolyline(QPolygon{{4, 6}, {8, 10}, {12, 6}});
        else
            painter.drawPolyline(QPolygon{{6, 4}, {10, 8}, {6, 12}});
        painter.end();
        heading->setIcon(arrow);
        if (expanded)
            collapsed.remove(title);
        else
            collapsed.insert(title);
    };
    heading->setChecked(!collapsed.contains(title));
    expand(heading->isChecked());
    QObject::connect(heading, &QToolButton::toggled, body, expand);
    return links;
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
        page->setStyleSheet("QWidget#sidePane { background: #eaf1fb; }");
        header->setContentsMargins(12, 7, 9, 7);
        header->addWidget(new QLabel(name));
        auto *close = new QToolButton;
        close->setObjectName("closePane");
        close->setFixedSize(16, 16);
        close->setAccessibleName(tr("&Close").remove('&'));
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
    tree->setStyleSheet("QTreeView#tree { background: white; border: none; color: #17395e; }"
                        "QTreeView#tree::item { height: 25px; }");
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
    auto *criteria = panel(page);
    criteria->setContentsMargins(12, 4, 12, 6);
    criteria->setSpacing(6);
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
    row->setContentsMargins(12, 5, 12, 10);
    row->setSpacing(3);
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
    auto *layout = panel(tasks);
    layout->setContentsMargins(8, 8, 8, 10);
    layout->setSpacing(6);
    const auto icons = folderIcons();
    auto addPlace = [this, &icons](QVBoxLayout *group, const QString &path) {
        auto *button = placeLink(group, locationName(path), locationIcon(path, icons), [this, path] { navigate({path}); });
        button->setAccessibleDescription(path);
        button->setToolTip(Qt::convertFromPlainText(path));
        button->setProperty("locationPath", path);
        setActivePlace(button, current.path == path && !current.searching());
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
    auto *places = new QVBoxLayout;
    places->setSpacing(1);
    layout->addLayout(places);
    addPlace(places, computer);
    addPlace(places, recycleBin);

    if (!savedFavorites.isEmpty() || current.folder()) {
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
        if (current.folder() && !savedFavorites.contains(current.path)) {
            placeLink(favorites, tr("Add to Favorites"), "add", [this] {
                auto paths = favoritePaths();
                if (!paths.contains(current.path))
                    saveFavorites(paths + QStringList{current.path});
            });
        }
    }
    if (!disks.isEmpty()) {
        auto *devices = section(layout, tr("Devices"), collapsed);
        for (const auto &drive : std::as_const(disks)) {
            auto *button = placeLink(devices, drive.name, drive.icon, [this, drive] { openDrive(drive); });
            setActivePlace(button, drive.mounts.contains(current.path));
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

    auto *network = section(layout, tr("Network Drives"), collapsed);
    placeLink(network, tr("Connect to Server…"), "network-places", [this] { connectServer(); });
    for (const auto &drive : std::as_const(networkDrives)) {
        auto *button = placeLink(network, drive.name, "networkdrive", [this, drive] { navigate({drive.path}); });
        button->setToolTip(Qt::convertFromPlainText(drive.name + "\n" + drive.path));
        button->setAccessibleDescription(drive.path);
        button->setProperty("locationPath", drive.path);
        setActivePlace(button, current.path == drive.path || current.path.startsWith(drive.path + "/"));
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
    } else {
        contextTasks->setVisible(active->hasPictures && (entries.isEmpty() || (single && entries.first().icon == "image")));
        contextTasks->findChild<QToolButton *>("compress")->setVisible(single);
        contextTasks->findChild<QToolButton *>("openWith")->setVisible(single);
        contextTasks->findChild<QToolButton *>("filmstrip")->setVisible(active->mode != View::Filmstrip);
    }
}
