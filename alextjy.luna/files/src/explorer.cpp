#include "explorer.h"
#include "language.h"
#include "archives.h"
#include "preview.h"

#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QMimeDatabase>
#include <QMimeData>
#include <QShortcut>
#include <QSplitter>
#include <QStorageInfo>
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
        refreshComputers();
    });
    auto *mounts = new QTimer(this);
    connect(mounts, &QTimer::timeout, this, [this] {
        if (isVisible() && !isMinimized())
            updateDrives();
    });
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
        refreshComputers();
    };
    connect(favoritesWatcher, &QFileSystemWatcher::fileChanged, this, syncFavorites);
    connect(favoritesWatcher, &QFileSystemWatcher::directoryChanged, this, syncFavorites);

    connect(QApplication::clipboard(), &QClipboard::dataChanged, this, &Explorer::updateSelection);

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
    active->pendingSelection = paths;
    active->pendingProperties = showProperties;
    for (const auto &path : paths) {
        if (QFileInfo(path).isHidden() && !showHidden->isChecked()) {
            showHidden->setChecked(true);
            active->refresh(true);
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
    paneLayout = new QVBoxLayout(files);
    paneLayout->setContentsMargins(0, 0, 0, 0);
    auto *split = new QSplitter;
    paneLayout->addWidget(split);
    active = new FilePane(this, 0);
    panes.append(active);
    split->addWidget(active);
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
}

void Explorer::slideShow() {
    QStringList pictures;
    int index = 0;
    for (int row = 0; row < active->catalog->rowCount(); ++row) {
        if (active->catalog->at(row).icon != "image")
            continue;
        if (view()->currentIndex().row() == row)
            index = pictures.size();
        pictures.append(active->catalog->at(row).path());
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

bool Explorer::cancelSearch() {
    if (!current.searching() || !active->scanner.isRunning())
        return false;
    active->scanner.cancel();
    return true;
}

void Explorer::filterChanged(const QString &text) {
    const auto selection = selectedPaths();
    const auto index = view()->currentIndex();
    const auto focus = index.isValid() ? active->catalog->at(index.row()).path() : QString();
    page().place().filter = text;
    active->catalog->setFilter(text);
    active->updateHeader();
    active->updateResults(selection, focus);
}

void Explorer::refreshComputers() {
    for (auto *pane : std::as_const(panes))
        if (pane->location().path == computer)
            pane->refresh();
}

void Explorer::updateDrives() {
    if (!diskJob.isRunning())
        diskJob.setFuture(QtConcurrent::run(drives));
    if (!networkScan.isRunning())
        updateNetwork();
}

void Explorer::updateNetwork() {
    networkScan.start(QtConcurrent::run(RemoteDrives::mounted), [](const QString &) {},
                      [this](std::optional<QList<RemoteDrives::Drive>> drives) {
        if (drives && *drives != networkDrives) {
            networkDrives = std::move(*drives);
            for (auto *pane : std::as_const(panes))
                pane->updateHeader();
            updateTitle();
            updatePlaces();
        }
    });
}

void Explorer::connectServer() {
    const auto origin = locationRevision;
    const auto path = RemoteDrives::connectToServer(this);
    updateNetwork();
    if (!path.isEmpty() && origin == locationRevision)
        navigate({path});
}

void Explorer::disconnectDrive(const RemoteDrives::Drive &drive) {
    if (busy || !RemoteDrives::disconnectDrive(this, drive))
        return;
    for (auto *pane : std::as_const(panes)) {
        const auto &path = pane->location().path;
        if (path == drive.path || path.startsWith(drive.path + "/")) {
            pane->page().place() = History{{computer}};
            pane->page().searchForm = {};
            pane->load();
            if (pane == active)
                displayActive();
        }
    }
    updateNetwork();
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
        const auto index = active->catalog->find(path);
        if (index.isValid() && active->catalog->at(index.row()).disk()) {
            openDrive(active->catalog->at(index.row()));
            return;
        }
        if (path == recycleBin || path == computer) {
            navigate({path});
            return;
        }
    }
    if (current.path == recycleBin && active->catalog->find(path).isValid()) {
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

void Explorer::updateSelection() {
    active->selectionDelay.stop();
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
    emptyBinAction->setEnabled(active->catalog->totalCount() && !busy && filter->text().isEmpty());
    newMenu->setEnabled(destination);
    newFolder->setEnabled(destination);
    copyPath->setEnabled(!trash && (current.folder() || has));
    const auto *clipboard = QApplication::clipboard()->mimeData();
    pasteAction->setEnabled(destination && clipboard &&
                            (clipboard->hasUrls() || clipboard->hasFormat("x-special/gnome-copied-files")));
    linkAction->setEnabled(pasteAction->isEnabled());
    undoAction->setEnabled(!undoStack.isEmpty() && !busy);
    propertyAction->setEnabled(has || current.folder());

    active->updateStatus(entries.size());
    qint64 bytes = 0;
    for (const auto &entry : entries)
        bytes += entry.size;
    total->setText(has && (bytes || !entries.first().file.isDir()) ? prettySize(bytes) : QString());
    updateTasks(entries);
}
