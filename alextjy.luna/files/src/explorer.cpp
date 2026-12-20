#include "explorer.h"
#include "language.h"
#include "archives.h"
#include "preview.h"

#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDialog>
#include <QHeaderView>
#include <QInputDialog>
#include <QMessageBox>
#include <QMimeDatabase>
#include <QMimeData>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QStorageInfo>
#include <QToolButton>
#include <QUrl>
#include <QtConcurrentRun>

// A desktop MIME association can hand us an archive without a filename
// extension. Inspect content only on open, never while scanning a folder.
static bool opensAsArchive(const QString &path) {
    if (!QFileInfo(path).isFile())
        return false;
    if (!Archives::suffix(path).isEmpty())
        return true;
    const auto mime = QMimeDatabase().mimeTypeForFile(path);
    return !Archives::suffix("." + mime.preferredSuffix()).isEmpty();
}

Explorer::Explorer(const QString &start, QWidget *parent)
    : QWidget(parent), settings(QSettings::IniFormat, QSettings::UserScope, "alextjy.luna", "files") {
    setMinimumSize(480, 270);
    // Qt can replace inherited fonts when it polishes a Wayland surface.
    // Scope explicit sizes to the file manager and leave dialog metrics local.
    sidebar->setObjectName("sidebar");
    setStyleSheet(QString(R"(
        #menu QMenuBar, #menu QToolButton, #commands QToolButton, #navigation QComboBox,
        #navigation QLineEdit, #navigation QToolButton, QTabBar#locations, #status QLabel,
        #status QCheckBox, #sidebar QToolButton, #sidebar QLabel, #sidebar QTreeView,
        #sidebar QLineEdit, #sidebar QCheckBox, #details QHeaderView {
            font-family: "%1"; font-size: 13px;
        }
        QListView#icons, QTreeView#details, QLabel#emptyState {
            font-family: "%1"; font-size: 14px;
        }
    )").arg(lunaFont(13).families().join("\", \"")));
    resizeForScreen(this, {1060, 660});
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    buildMenus();
    buildToolbar(layout);
    buildViews(layout);

    connect(&diskJob, &QFutureWatcherBase::finished, this, [this] {
        if (disks == diskJob.result())
            return;
        disks = diskJob.result();
        updatePlaces();
        if (current.path == computer)
            refresh();
    });
    auto *mounts = new QTimer(this);
    connect(mounts, &QTimer::timeout, this, &Explorer::updateDrives);
    mounts->start(15000);
    updateDrives();

    auto *favoritesWatcher = new QFileSystemWatcher(this);
    watchChanges(*favoritesWatcher, {settings.fileName()});
    const auto syncFavorites = [this, favoritesWatcher] {
        watchChanges(*favoritesWatcher, {settings.fileName()});
        settings.sync();
        const auto paths = favoritePaths();
        if (paths == savedFavorites)
            return;
        savedFavorites = paths;
        updatePlaces();
        if (!pathEdit->hasFocus())
            updateAddress();
        if (current.path == computer)
            refresh();
    };
    connect(favoritesWatcher, &QFileSystemWatcher::fileChanged, this, syncFavorites);
    connect(favoritesWatcher, &QFileSystemWatcher::directoryChanged, this, syncFavorites);

    reload.setSingleShot(true);
    reload.setInterval(150);
    connect(&monitor, &QFileSystemWatcher::directoryChanged, this, [this] { reload.start(); });
    connect(&reload, &QTimer::timeout, this, [this] {
        if (qobject_cast<QLineEdit *>(QApplication::focusWidget()) && view()->isAncestorOf(QApplication::focusWidget())) {
            reload.start();
            return;
        }
        if ((scanner.isRunning() || busy) && !current.searching()) {
            reload.start();
            return;
        }
        if (!current.searching()) {
            if (current.folder() && !QFileInfo(current.path).isDir())
                up();
            else
                refresh();
        }
    });
    selectionDelay.setSingleShot(true);
    connect(&selectionDelay, &QTimer::timeout, this, &Explorer::updateSelection);
    connect(icons->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] { selectionDelay.start(); });
    connect(QApplication::clipboard(), &QClipboard::dataChanged, this, &Explorer::updateSelection);
    connect(catalog, &Catalog::renamed, this, &Explorer::rename, Qt::QueuedConnection);
    previewDelay.setSingleShot(true);
    connect(&previewDelay, &QTimer::timeout, this, &Explorer::updateFilmstrip);
    connect(icons->selectionModel(), &QItemSelectionModel::currentChanged, this, [this] {
        if (mode == View::Filmstrip) {
            filmstrip->clear();
            previewDelay.start(60);
        }
    });
    setPane(Tasks);

    QString path = start.isEmpty() ? QDir::homePath() : start;
    QString selected;
    if (path != computer && path != recycleBin) {
        const QFileInfo info(path);
        if (info.isDir() && info.isReadable() && info.isExecutable())
            path = info.absoluteFilePath();
        else if (!info.isDir() && (info.exists() || info.isSymLink())) {
            selected = info.absoluteFilePath();
            if (info.isHidden())
                showHidden->setChecked(true);
            path = info.absolutePath();
        } else {
            QTimer::singleShot(0, this, [this, path] { warning(tr("Cannot find %1.").arg(path)); });
            path = QDir::homePath();
        }
    }
    navigate({path}, -1, selected);
    view()->setFocus();
    if (const auto action = Privacy::openFile(selected))
        QTimer::singleShot(0, this, [this, selected, action] { managePrivacy(*action, {selected}); });
    else if (!selected.isEmpty() && opensAsArchive(selected))
        QTimer::singleShot(0, this, [this, selected] { showArchive(selected); });
}

Explorer::~Explorer() {
    if (previewJob)
        previewJob->cancel();
}

void Explorer::closeEvent(QCloseEvent *event) {
    if (busy)
        event->ignore();
    else
        QWidget::closeEvent(event);
}

void Explorer::warning(const QString &text) {
    playSound("dialog-warning");
    QMessageBox message(QMessageBox::Warning, locationName(computer), text, QMessageBox::Ok, this);
    message.setTextFormat(Qt::PlainText);
    message.exec();
}

void Explorer::reveal(const QStringList &paths, bool showProperties) {
    pendingSelection = paths;
    pendingProperties = showProperties;
    for (const auto &path : paths) {
        if (QFileInfo(path).isHidden() && !showHidden->isChecked()) {
            showHidden->setChecked(true);
            refresh(true);
            break;
        }
    }
}

void Explorer::buildViews(QVBoxLayout *layout) {
    dropIndicator->setAttribute(Qt::WA_TransparentForMouseEvents);
    dropIndicator->setStyleSheet("border: 2px solid #387fcf; border-radius: 4px; background: rgba(116, 180, 255, 32);");
    dropIndicator->hide();
    auto *splitter = new QSplitter(this);
    splitter->setHandleWidth(1);
    splitter->setStyleSheet("QSplitter::handle { background: #c6d8eb; } QSplitter::handle:hover { background: #3276c5; }");
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(sidebar);
    sidebar->setMinimumWidth(164);
    sidebar->setMaximumWidth(380);
    // The sidebar must inherit the Explorer font before the search form
    // is measured by its scroll area.
    buildSidebar();
    auto *files = new QWidget;
    files->setMinimumWidth(296);
    auto *column = new QVBoxLayout(files);
    files->setStyleSheet("QWidget#fileArea { background: white; }");
    files->setObjectName("fileArea");
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    auto *previewLayout = new QHBoxLayout(preview);
    previewLayout->setContentsMargins(6, 5, 6, 5);
    filmstrip->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    filmstrip->setAlignment(Qt::AlignCenter);
    filmstrip->installEventFilter(this);
    for (int direction : {-1, 1}) {
        auto *button = new QToolButton;
        button->setIcon(art(direction < 0 ? "back" : "forward"));
        button->setToolTip(direction < 0 ? tr("Previous picture") : tr("Next picture"));
        button->setAccessibleName(button->toolTip());
        button->setFocusPolicy(Qt::NoFocus);
        button->setIconSize({24, 24});
        connect(button, &QToolButton::clicked, this, [this, direction] {
            const int count = catalog->rowCount();
            for (int step = 1; step <= count; ++step) {
                const int row = (icons->currentIndex().row() + step * direction + count * 2) % count;
                if (catalog->at(row).icon == "image") {
                    icons->setCurrentIndex(catalog->index(row, 0));
                    break;
                }
            }
        });
        previewLayout->addWidget(button);
        if (direction < 0)
            previewLayout->addWidget(filmstrip, 1);
    }
    column->addWidget(preview, 2);
    details->setObjectName("details");
    details->setFrameShape(QFrame::NoFrame);
    details->setRootIsDecorated(false);
    details->setUniformRowHeights(true);
    details->setItemsExpandable(false);
    details->setTextElideMode(Qt::ElideMiddle);
    details->setMouseTracking(true);
    details->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    details->setStyleSheet(R"(
        QTreeView#details { color: #1b324a; }
        QTreeView#details::item { height: 27px; padding: 0 5px; }
        QTreeView#details::item:hover { background: #edf5ff; }
        QTreeView#details::item:selected { background: #cfe5ff; color: #0c3669; }
        QHeaderView::section { border-image: none; background: #f5f8fc; color: #3b5474; padding: 5px 7px;
                               border: none; border-right: 1px solid #d8e2ef; border-bottom: 1px solid #cedced; }
        QHeaderView::section:hover { background: #e0edff; }
    )");
    details->setSelectionMode(QAbstractItemView::ExtendedSelection);
    details->setSelectionBehavior(QAbstractItemView::SelectRows);
    details->setModel(catalog);
    details->setItemDelegateForColumn(Catalog::Name, new NameDelegate(details));
    details->setSelectionModel(icons->selectionModel());
    details->setSortingEnabled(true);
    details->sortByColumn(Catalog::Name, Qt::AscendingOrder);
    details->header()->setStretchLastSection(false);
    details->header()->setSectionsMovable(true);
    details->header()->setMinimumSectionSize(80);
    details->setColumnWidth(Catalog::Name, automaticNameWidth);
    details->setColumnWidth(Catalog::Size, 96);
    details->setColumnWidth(Catalog::Type, 132);
    const auto sample = QLocale().toString(QDateTime(QDate(2026, 12, 28), QTime(22, 55)), QLocale::ShortFormat);
    details->setColumnWidth(Catalog::Modified, qMax(164, QFontMetrics(lunaFont(14)).horizontalAdvance(sample) + 28));
    details->setColumnWidth(Catalog::Folder, 185);
    for (QAbstractItemView *area : {static_cast<QAbstractItemView *>(icons), static_cast<QAbstractItemView *>(details)}) {
        area->setDragEnabled(true);
        area->viewport()->setAcceptDrops(true);
        area->setDefaultDropAction(Qt::MoveAction);
        area->setContextMenuPolicy(Qt::CustomContextMenu);
        area->viewport()->installEventFilter(this);
        area->installEventFilter(this);
        connect(area, &QAbstractItemView::customContextMenuRequested, this,
                [this, area](QPoint point) { contextMenu(area, point); });
        connect(area, &QAbstractItemView::doubleClicked, this, [this](const QModelIndex &index) {
            open(catalog->at(index.row()).path());
        });
        views->addWidget(area);
    }
    column->addWidget(views, 1);
    files->installEventFilter(this);
    splitter->addWidget(files);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({settings.value("sidebarWidth", 208).toInt(), 800});
    connect(splitter, &QSplitter::splitterMoved, this, [this](int width) {
        settings.setValue("sidebarWidth", width);
    });
    layout->addWidget(splitter, 1);
    status->setObjectName("status");
    status->setStyleSheet(R"(
        QWidget#status { background: #f2f6fc; border-top: 1px solid #c1d2e7; }
        QLabel, QCheckBox { color: #345372; }
    )");
    auto *line = new QHBoxLayout(status);
    line->setContentsMargins(12, 4, 12, 4);
    line->setSpacing(14);
    count->setObjectName("itemCount");
    count->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    line->addWidget(count);
    line->addWidget(total);
    line->addStretch();
    auto *hidden = new QCheckBox(tr("Hidden items"));
    hidden->setToolTip(showHidden->toolTip() + " (Ctrl+H)");
    hidden->setChecked(showHidden->isChecked());
    connect(hidden, &QCheckBox::clicked, showHidden, &QAction::trigger);
    connect(showHidden, &QAction::toggled, hidden, &QCheckBox::setChecked);
    line->addWidget(hidden);
    layout->addWidget(status);

    emptyState->setObjectName("emptyState");
    emptyState->setAttribute(Qt::WA_TransparentForMouseEvents);
    emptyState->setAlignment(Qt::AlignCenter);
    emptyState->setWordWrap(true);
    emptyState->setStyleSheet("color: #506883; padding: 8px;");
}

void Explorer::fitNameColumn() {
    // Once the user drags the column boundary, keep the chosen width.
    if (details->columnWidth(Catalog::Name) != automaticNameWidth)
        return;
    const int others = details->header()->length() - automaticNameWidth;
    automaticNameWidth = qMax(174, details->viewport()->width() - others);
    details->setColumnWidth(Catalog::Name, automaticNameWidth);
}

QAbstractItemView *Explorer::view() const {
    return mode == View::Details ? static_cast<QAbstractItemView *>(details) : icons;
}

QString Explorer::viewKey() const {
    if (!settings.value("rememberViews", true).toBool())
        return "view";
    if (current.searching())
        return "folderViews/search";
    return "folderViews/" + QUrl::toPercentEncoding(current.path);
}

void Explorer::setView(View value) {
    const bool changingColumns = (mode == View::Details) != (value == View::Details);
    mode = value;
    const bool film = mode == View::Filmstrip;
    modes.at(int(mode))->setChecked(true);
    preview->setVisible(film);
    views->setMaximumHeight(film ? qMin(135 + 2 * fontMetrics().height(), views->parentWidget()->height() / 2)
                                 : QWIDGETSIZE_MAX);
    views->setCurrentWidget(view());
    emptyState->setParent(view()->viewport());
    emptyState->setGeometry(view()->viewport()->rect());
    updateStatus(selected().size());
    details->setColumnHidden(Catalog::Folder, !current.searching() && current.path != recycleBin);
    auto *selection = view()->selectionModel();
    if (mode == View::Details) {
        fitNameColumn();
    } else {
        if (selection->currentIndex().column() > Catalog::Name)
            selection->setCurrentIndex(selection->currentIndex().siblingAtColumn(Catalog::Name), QItemSelectionModel::NoUpdate);
        icons->configure(mode, current.path == computer);
    }
    if (changingColumns && selection->hasSelection()) {
        // Both views share the same selection model. Remove hidden columns
        // when returning to icons so an invert can actually clear a row.
        QItemSelection rows;
        for (const auto &range : selection->selection())
            if (range.left() == Catalog::Name)
                rows.select(range.topLeft(), catalog->index(range.bottom(), lastSelectionColumn()));
        selection->select(rows, QItemSelectionModel::ClearAndSelect);
    }
    selectFirstPicture();
    view()->scrollTo(view()->currentIndex());
    view()->setFocus();
    updateFilmstrip();
}

void Explorer::selectFirstPicture() {
    if (mode != View::Filmstrip || icons->selectionModel()->hasSelection())
        return;
    if (!catalog->rowCount()) {
        filmstrip->clear();
        return;
    }
    int row = 0;
    if (hasPictures)
        while (row < catalog->rowCount() && catalog->at(row).icon != "image")
            ++row;
    icons->setCurrentIndex(catalog->index(row, Catalog::Name));
}

void Explorer::updateFilmstrip() {
    previewDelay.stop();
    const auto index = icons->currentIndex();
    if (mode != View::Filmstrip || !index.isValid()) {
        filmstrip->clear();
        return;
    }
    const auto &entry = catalog->at(index.row());
    if (entry.icon != "image") {
        filmstrip->setPixmap(fileIcon(entry).pixmap(48));
        return;
    }
    // QImageReader cannot cancel an active decode. Keep at most one in
    // flight and load the newest selection when that job finishes.
    if (previewJob)
        return;
    auto *job = new QFutureWatcher<QImage>(this);
    previewJob = job;
    const auto target = filmstrip->size();
    connect(job, &QFutureWatcher<QImage>::finished, this, [this, job, target, item = QPersistentModelIndex(index)] {
        job->deleteLater();
        previewJob = nullptr;
        if (mode != View::Filmstrip)
            return;
        if (!item.isValid() || item != icons->currentIndex() || target != filmstrip->size()) {
            if (!previewDelay.isActive())
                updateFilmstrip();
            return;
        }
        const auto image = job->future().takeResult();
        filmstrip->setPixmap(image.isNull() ? art("image").pixmap(48) : QPixmap::fromImage(image));
    });
    job->setFuture(QtConcurrent::run(readImage, entry.path(), target));
}

void Explorer::slideShow() {
    QStringList pictures;
    int index = 0;
    for (int row = 0; row < catalog->rowCount(); ++row) {
        if (catalog->at(row).icon != "image")
            continue;
        if (view()->currentIndex().row() == row)
            index = pictures.size();
        pictures.append(catalog->at(row).path());
    }
    if (pictures.isEmpty())
        return;

    QDialog dialog(this, Qt::FramelessWindowHint);
    dialog.setWindowTitle(tr("Slide Show"));
    dialog.setStyleSheet("background: black;");
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *picture = new QLabel;
    picture->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    picture->setAlignment(Qt::AlignCenter);
    layout->addWidget(picture);

    QTimer advance;
    advance.setInterval(5000);
    QFutureWatcher<QImage> loader;
    connect(&loader, &QFutureWatcherBase::finished, picture, [&] {
        const auto image = loader.result();
        picture->setPixmap(image.isNull() ? art("image").pixmap(48) : QPixmap::fromImage(image));
    });
    auto step = [&](int direction) {
        index = (index + direction + pictures.size()) % pictures.size();
        loader.setFuture(QtConcurrent::run(readImage, pictures.at(index), dialog.size()));
        if (advance.isActive())
            advance.start();
    };
    connect(&advance, &QTimer::timeout, &dialog, [&] { step(1); });
    new QShortcut(Qt::Key_Left, &dialog, [&] { step(-1); });
    new QShortcut(Qt::Key_Right, &dialog, [&] { step(1); });
    new QShortcut(Qt::Key_Space, &dialog, [&] {
        if (advance.isActive())
            advance.stop();
        else
            advance.start();
    });
    dialog.setWindowState(Qt::WindowFullScreen);
    QTimer::singleShot(0, &dialog, [&] { step(0); });
    advance.start();
    dialog.exec();
}

void Explorer::refresh(bool navigating) {
    reload.stop();
    if (current.path == recycleBin)
        watchChanges(monitor, trashFolders());
    const auto order = catalog->order();
    auto read = [location = current, hidden = showHidden->isChecked(), drives = disks, order]
                (QPromise<QList<Entry>> &job) {
        auto rows = location.path == computer ? computerEntries(drives) : scan(location, hidden, &job);
        if (job.isCanceled())
            return;
        order.arrange(rows);
        job.addResult(std::move(rows));
    };
    auto progress = [this](const QString &text) {
        if (!text.isEmpty())
            count->setText(text);
    };
    scanner.start(QtConcurrent::run(read), progress, [this, navigating, order](std::optional<QList<Entry>> rows) {
        stop->setEnabled(false);
        if (!rows) {
            searchStopped = true;
            updateStatus();
            return;
        }
        applyScan(std::move(*rows), navigating, order);
    });
    searchStopped = false;
    stop->setEnabled(current.searching());
    updateStatus();
}

bool Explorer::cancelSearch() {
    if (!current.searching() || !scanner.isRunning())
        return false;
    scanner.cancel();
    return true;
}

void Explorer::applyScan(QList<Entry> rows, bool navigating, Catalog::Order order) {
    if (!navigating && catalog->totalCount())
        savePosition();
    const auto &place = tab().place();
    const bool reveal = !pendingSelection.isEmpty();
    const auto selection = reveal ? pendingSelection : place.selection;
    pendingSelection.clear();
    catalog->replace(std::move(rows), current, order);
    if (current.path == recycleBin) {
        const auto icon = art(catalog->totalCount() ? "full" : "trash");
        setWindowIcon(icon);
        tabBar->setTabIcon(activeTab, icon);
        address->setItemIcon(0, icon);
    }
    // A new name may no longer match the filter that was active at creation.
    if (reveal && !filter->text().isEmpty() && QFileInfo(selection.first()).absolutePath() == current.path
        && !catalog->find(selection.first()).isValid()) {
        const QSignalBlocker block(filter);
        filter->clear();
        catalog->setFilter({});
    }
    updateResults(selection, reveal ? QString() : place.focus);
    if (!reveal) {
        view()->horizontalScrollBar()->setValue(place.scroll.x());
        view()->verticalScrollBar()->setValue(place.scroll.y());
    }
    if (pendingProperties && !selected().isEmpty()) {
        pendingProperties = false;
        QTimer::singleShot(0, this, &Explorer::properties);
    }
    if (!pendingEdit.isEmpty()) {
        const auto index = catalog->find(pendingEdit);
        pendingEdit.clear();
        if (index.isValid())
            view()->edit(index);
    }
}

void Explorer::filterChanged(const QString &text) {
    const auto selection = selectedPaths();
    const auto index = view()->currentIndex();
    const auto focus = index.isValid() ? catalog->at(index.row()).path() : QString();
    catalog->setFilter(text);
    updateResults(selection, focus);
}

void Explorer::updateResults(const QStringList &selection, const QString &focus) {
    hasPictures = false;
    for (int i = 0; i < catalog->rowCount() && !hasPictures; ++i)
        hasPictures = catalog->at(i).icon == "image";
    view()->doItemsLayout();
    select(selection, focus);
    for (auto *button : preview->findChildren<QToolButton *>())
        button->setEnabled(hasPictures);
    selectFirstPicture();
    updateSelection();
}

void Explorer::updateStatus(int selected) {
    QString message;
    if (scanner.isRunning())
        message = current.searching() ? tr("Searching…") : tr("Reading folder…");
    else if (searchStopped)
        message = tr("Search stopped.");
    else if (!catalog->rowCount()) {
        if (!filter->text().isEmpty())
            message = tr("No matches. Press Esc to clear the filter.");
        else if (current.searching())
            message = tr("No matching files or folders.");
        else if (current.path == recycleBin)
            message = tr("The Recycle Bin is empty.");
        else
            message = current.folder() ? tr("This folder is empty.") : tr("No items to display");
    }
    emptyState->setText(message);
    emptyState->setVisible(!catalog->rowCount() && !message.isEmpty());
    if (scanner.isRunning() || searchStopped) {
        count->setText(message);
        return;
    }
    const int visible = catalog->rowCount();
    auto text = itemCount(visible);
    if (!filter->text().isEmpty())
        text = tr("%1 of %2 shown").arg(visible).arg(catalog->totalCount());
    if (selected)
        text += "    ·    " + tr("Selected: %1").arg(selected);
    count->setText(text);
}

void Explorer::updateDrives() {
    if (!diskJob.isRunning())
        diskJob.setFuture(QtConcurrent::run(drives));
}

QString Explorer::mountPoint(const Entry &drive) {
    if (!drive.encryptedDevice.isEmpty()) {
        const QStorageInfo storage(drive.path());
        if (!storage.isReady() || storage.rootPath() != drive.path() || storage.device() != drive.encryptedDevice) {
            updateDrives();
            warning(tr("The mount point changed. Refresh and try again."));
            return {};
        }
    }
    if (drive.mounts.isEmpty()) {
        QMessageBox::information(this, drive.name, tr("This disk has no mounted volumes."));
        return {};
    }
    return drive.mounts.size() == 1 ? drive.mounts.first()
        : QInputDialog::getItem(this, drive.name, tr("Mount point"), drive.mounts, 0, false);
}

void Explorer::openDrive(const Entry &drive) {
    const auto path = mountPoint(drive);
    if (!path.isEmpty())
        navigate({path});
}

QString Explorer::analysisPath() {
    const auto items = selected();
    if (items.size() == 1 && current.path != recycleBin) {
        const auto &item = items.first();
        if (item.disk())
            return mountPoint(item);
        if (item.file.isDir())
            return item.path();
        if (current.searching())
            return item.file.absolutePath();
    }
    return current.folder() ? current.path : QDir::homePath();
}

void Explorer::open(const QString &path) {
    if (current.path == computer) {
        const auto index = catalog->find(path);
        if (index.isValid() && catalog->at(index.row()).disk()) {
            openDrive(catalog->at(index.row()));
            return;
        }
        if (path == recycleBin || path == computer) {
            navigate({path});
            return;
        }
    }
    if (current.path == recycleBin && catalog->find(path).isValid()) {
        properties();
        return;
    }
    if (QFileInfo(path).isDir()) {
        if (Privacy::isVaultFolder(path))
            managePrivacy(Cryptomator::Action::Open, {path});
        else
            navigate({path});
    } else if (const auto action = Privacy::openFile(path))
        managePrivacy(*action, {path});
    else if (opensAsArchive(path))
        showArchive(path);
    else if (QFileInfo(path).isFile() && QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension)
                                                  .name().startsWith("image/"))
        Preview::show(this, path);
    else if (!QFileInfo::exists(path) || !QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
        warning(tr("Cannot open %1.").arg(path));
}

void Explorer::newWindow(const QString &path) {
    auto *window = new Explorer(path);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->show();
}

void Explorer::previewSelected() {
    const auto items = selected();
    if (!current.folder() || items.size() != 1)
        return;
    const auto &item = items.first();
    if (opensAsArchive(item.path()))
        showArchive(item.path());
    else
        Preview::show(this, item.path());
}

void Explorer::openSelected() {
    const auto entries = selected();
    bool viewingPictures = false;
    for (const auto &entry : entries) {
        if (entry.icon == "image" && current.folder()) {
            if (!viewingPictures)
                Preview::show(this, entry.path());
            viewingPictures = true;
        } else if (entries.size() > 1 && entry.file.isDir())
            newWindow(entry.path());
        else
            open(entry.path());
    }
}

QList<Entry> Explorer::selected() const {
    QList<Entry> result;
    for (const auto &range : icons->selectionModel()->selection()) {
        if (range.left() == Catalog::Name)
            for (int row = range.top(); row <= range.bottom(); ++row)
                result.append(catalog->at(row));
    }
    return result;
}

QStringList Explorer::selectedPaths() const {
    QStringList paths;
    for (const auto &entry : selected())
        paths.append(entry.path());
    return paths;
}

void Explorer::select(const QStringList &paths, const QString &focus) {
    if (paths.isEmpty() && focus.isEmpty())
        return;
    QSet<QString> wanted(paths.cbegin(), paths.cend());
    QItemSelection selection;
    for (int row = 0; row < catalog->rowCount() && !wanted.isEmpty(); ++row) {
        if (!wanted.remove(catalog->at(row).path()))
            continue;
        const int start = row;
        while (row + 1 < catalog->rowCount() && wanted.remove(catalog->at(row + 1).path()))
            ++row;
        selection.select(catalog->index(start, 0), catalog->index(row, lastSelectionColumn()));
    }
    auto *model = view()->selectionModel();
    if (!selection.isEmpty())
        model->select(selection, QItemSelectionModel::ClearAndSelect);
    auto current = focus.isEmpty() ? QModelIndex() : catalog->find(focus);
    if (!current.isValid() && !selection.isEmpty())
        current = selection.first().topLeft();
    if (current.isValid()) {
        model->setCurrentIndex(current, QItemSelectionModel::NoUpdate);
        view()->scrollTo(current);
    }
}

void Explorer::updateSelection() {
    selectionDelay.stop();
    const auto entries = selected();
    const bool has = !entries.isEmpty();
    const bool change = has && current.folder() && !busy;
    const bool destination = current.folder() && !busy && !current.searching();
    const bool trash = current.path == recycleBin;
    openAction->setEnabled(has && !trash);
    quickView->setEnabled(current.folder() && entries.size() == 1 && entries.first().file.isFile());
    compressAction->setEnabled(change && std::all_of(entries.begin(), entries.end(), [](const Entry &entry) {
        return entry.icon == "image";
    }));
    archives->setEnabled(!busy);
    archives->setToolTip(change ? tr("Create Archive…") : tr("Archive Manager"));
    createArchiveAction->setEnabled(change);
    privacy->setEnabled(!busy);
    privacyMenu->setEnabled(!busy);
    privacySelection->setEnabled(change);
    privacyFile->setEnabled(change && std::ranges::all_of(entries, [](const Entry &entry) {
        return entry.file.isFile();
    }));
    openVault->setEnabled(change && entries.size() == 1
                          && (entries.first().file.isDir() || entries.first().icon == "cryptomator"));
    openVolume->setEnabled(!busy && !trash && entries.size() == 1
                           && (entries.first().file.isFile()
                               || (entries.first().disk() && entries.first().encryptedDevice.isEmpty())));
    const bool canExtract = change && std::all_of(entries.begin(), entries.end(), [](const Entry &entry) {
        return entry.icon == "archive" && entry.file.isFile();
    });
    extractAction->setEnabled(canExtract);
    extractHereAction->setEnabled(canExtract);
    extractAction->setText(canExtract && entries.size() == 1
        ? tr("Extract to “%1”").arg(Archives::baseName(entries.first().path()).replace("&", "&&"))
        : tr("Extract to Separate Folders"));
    renameAction->setEnabled(change && entries.size() == 1);
    deleteAction->setEnabled(has && current.path != computer && !busy);
    for (auto *action : {cutAction, copyAction, copyToAction, moveToAction, shortcutAction})
        action->setEnabled(change);
    restoreAction->setVisible(trash);
    restoreAction->setEnabled(has && !busy);
    emptyBinAction->setVisible(trash);
    emptyBinAction->setEnabled(catalog->totalCount() && !busy && filter->text().isEmpty());
    newMenu->setEnabled(destination);
    newFolder->setEnabled(destination);
    copyPath->setEnabled(!trash && (current.folder() || has));
    const auto *clipboard = QApplication::clipboard()->mimeData();
    pasteAction->setEnabled(destination && clipboard &&
                            (clipboard->hasUrls() || clipboard->hasFormat("x-special/gnome-copied-files")));
    linkAction->setEnabled(pasteAction->isEnabled());
    undoAction->setEnabled(!undoStack.isEmpty() && !busy);
    propertyAction->setEnabled(has || current.folder());

    updateStatus(entries.size());
    qint64 bytes = 0;
    for (const auto &entry : entries)
        bytes += entry.size;
    total->setText(has && (bytes || !entries.first().file.isDir()) ? prettySize(bytes) : QString());
    updateTasks(entries);
}
