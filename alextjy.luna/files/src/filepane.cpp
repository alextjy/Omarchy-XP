#include "explorer.h"
#include "language.h"

#include <QApplication>
#include <QDropEvent>
#include <QHeaderView>
#include <QScrollBar>
#include <QToolButton>
#include <QtConcurrentRun>

Explorer::FilePane::FilePane(Explorer *explorer, int slot)
    : owner(explorer), index(slot), header(new QToolButton) {
    setMinimumSize(72, 64);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    auto *column = new QVBoxLayout(this);
    setStyleSheet(R"(
        QWidget#fileArea { background: white; }
        QToolButton#panePath { border-image: none; background: #e7effb; color: #365d8a;
                              border: none; border-bottom: 1px solid #b8cce8; padding: 2px 6px; text-align: left; }
        QToolButton#panePath:hover { background: #d4e6ff; }
        QToolButton#panePath:checked { background: #2666b8; color: white; }
    )");
    setObjectName("fileArea");
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    header->setObjectName("panePath");
    header->setFont(lunaFont(13));
    header->setFocusPolicy(Qt::NoFocus);
    header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    header->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    header->setCheckable(true);
    header->setAcceptDrops(true);
    header->installEventFilter(this);
    header->hide();
    connect(header, &QToolButton::clicked, this, [this] {
        owner->activatePane(this);
        header->setChecked(true);
        view()->setFocus();
    });
    column->addWidget(header);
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
            owner->activatePane(this);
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
    details->header()->viewport()->installEventFilter(this);
    details->setColumnWidth(Catalog::Name, automaticNameWidth);
    details->setColumnWidth(Catalog::Size, 96);
    details->setColumnWidth(Catalog::Type, 132);
    const auto sample = QLocale().toString(QDateTime(QDate(2026, 12, 28), QTime(22, 55)), QLocale::ShortFormat);
    details->setColumnWidth(Catalog::Modified, qMax(164, QFontMetrics(lunaFont(14)).horizontalAdvance(sample) + 28));
    details->setColumnWidth(Catalog::Folder, 185);
    for (QAbstractItemView *area : {static_cast<QAbstractItemView *>(icons), static_cast<QAbstractItemView *>(details)}) {
        area->setAccessibleName(tr("Files and folders"));
        area->setDragEnabled(true);
        area->viewport()->setAcceptDrops(true);
        area->setDefaultDropAction(Qt::MoveAction);
        area->setContextMenuPolicy(Qt::CustomContextMenu);
        area->viewport()->installEventFilter(this);
        area->installEventFilter(this);
        connect(area, &QAbstractItemView::customContextMenuRequested, this,
                [this, area](QPoint point) {
                    owner->activatePane(this);
                    owner->contextMenu(area, point);
                });
        connect(area, &QAbstractItemView::doubleClicked, this, [this](const QModelIndex &index) {
            owner->activatePane(this);
            owner->open(catalog->at(index.row()).path());
        });
        views->addWidget(area);
    }
    column->addWidget(views, 1);
    installEventFilter(this);

    emptyState->setObjectName("emptyState");
    emptyState->setAttribute(Qt::WA_TransparentForMouseEvents);
    emptyState->setAlignment(Qt::AlignCenter);
    emptyState->setWordWrap(true);
    emptyState->setStyleSheet("color: #506883; padding: 8px;");

    reload.setSingleShot(true);
    reload.setInterval(150);
    connect(&monitor, &QFileSystemWatcher::directoryChanged, &reload, qOverload<>(&QTimer::start));
    connect(&reload, &QTimer::timeout, this, [this] {
        if (searchStopped())
            return;
        auto *focus = QApplication::focusWidget();
        if (scanPhase == ScanPhase::Scanning || owner->busy ||
            (qobject_cast<QLineEdit *>(focus) && view()->isAncestorOf(focus))) {
            reload.start();
            return;
        }
        const auto &current = location();
        if (current.folder() && !QFileInfo(current.path).isDir())
            restore();
        else
            refresh();
    });
    selectionDelay.setSingleShot(true);
    connect(&selectionDelay, &QTimer::timeout, this, [this] {
        if (owner->active == this)
            owner->updateSelection();
    });
    connect(icons->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] { selectionDelay.start(); });
    connect(catalog, &Catalog::renamed, owner, &Explorer::rename, Qt::QueuedConnection);
    previewDelay.setSingleShot(true);
    connect(&previewDelay, &QTimer::timeout, this, &FilePane::updateFilmstrip);
    connect(icons->selectionModel(), &QItemSelectionModel::currentChanged, this, [this] {
        if (mode == View::Filmstrip) {
            filmstrip->clear();
            filmstrip->setAccessibleName({});
            previewDelay.start(60);
        }
    });
}

Explorer::FilePane::~FilePane() {
    if (previewJob)
        previewJob->cancel();
}

QString Explorer::FilePane::displayName() const {
    const auto &where = location();
    auto name = locationName(where.path);
    for (const auto &drive : std::as_const(owner->networkDrives))
        if (where.path == drive.path)
            name = drive.name;
    return where.searching() ? tr("Search Results") + " · " + name : name;
}

void Explorer::FilePane::updateHeader() {
    const auto &place = page().place();
    const auto &where = place.location;
    const auto suffix = place.filter.isEmpty() ? QString() : " · " + place.filter;
    const auto title = displayName() + suffix;
    const auto path = where.folder() ? where.path + suffix : title;
    const auto description = where.searching() ? title + " · " + where.path : path;
    icons->setAccessibleDescription(description);
    details->setAccessibleDescription(description);
    if (header->isHidden())
        return;
    const auto available = qMax(0, header->width() - 44);
    const auto metrics = header->fontMetrics();
    const auto text = !where.searching() && metrics.horizontalAdvance(path) <= available ?
                      path : metrics.elidedText(title, Qt::ElideMiddle, available);
    header->setChecked(owner->active == this);
    header->setAccessibleName(title);
    header->setAccessibleDescription(path);
    header->setToolTip(Qt::convertFromPlainText(path));
    header->setText(QString(text).replace("&", "&&"));
}

bool Explorer::FilePane::eventFilter(QObject *object, QEvent *event) {
    if (event->type() == QEvent::Resize) {
        if (object == header && !owner->arranging)
            updateHeader();
        if (object == details->viewport())
            fitNameColumn();
        if (object == emptyState->parentWidget())
            emptyState->setGeometry(emptyState->parentWidget()->rect());
        if (object == this && mode == View::Filmstrip)
            views->setMaximumHeight(qMin(135 + 2 * fontMetrics().height(), height() / 2));
        if (object == filmstrip)
            previewDelay.start(75);
    }
    if (event->type() == QEvent::FocusIn || event->type() == QEvent::MouseButtonPress)
        owner->activatePane(this);
    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove || event->type() == QEvent::Drop)
        return owner->fileDrop(static_cast<QWidget *>(object), static_cast<QDropEvent *>(event), this);
    if (event->type() == QEvent::DragLeave || event->type() == QEvent::KeyPress || event->type() == QEvent::MouseButtonPress)
        return owner->eventFilter(object, event);
    return QWidget::eventFilter(object, event);
}

void Explorer::FilePane::fitNameColumn() {
    // Once the user drags the column boundary, keep the chosen width.
    if (details->columnWidth(Catalog::Name) != automaticNameWidth)
        return;
    const int others = details->header()->length() - automaticNameWidth;
    automaticNameWidth = qMax(174, details->viewport()->width() - others);
    details->setColumnWidth(Catalog::Name, automaticNameWidth);
}

QAbstractItemView *Explorer::FilePane::view() const {
    return mode == View::Details ? static_cast<QAbstractItemView *>(details) : icons;
}

QString Explorer::FilePane::viewKey() const {
    const auto &current = location();
    if (!owner->settings.value("rememberViews", true).toBool())
        return "view";
    if (current.searching())
        return "folderViews/search";
    return "folderViews/" + QUrl::toPercentEncoding(current.path);
}

void Explorer::FilePane::setView(View value) {
    const bool changingColumns = (mode == View::Details) != (value == View::Details);
    mode = value;
    const bool film = mode == View::Filmstrip;
    const auto &current = location();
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
    updateFilmstrip();
}

void Explorer::FilePane::selectFirstPicture() {
    if (mode != View::Filmstrip || icons->selectionModel()->hasSelection())
        return;
    if (!catalog->rowCount()) {
        filmstrip->clear();
        filmstrip->setAccessibleName({});
        return;
    }
    int row = 0;
    if (hasPictures)
        while (row < catalog->rowCount() && catalog->at(row).icon != "image")
            ++row;
    icons->setCurrentIndex(catalog->index(row, Catalog::Name));
}

void Explorer::FilePane::updateFilmstrip() {
    previewDelay.stop();
    const auto index = icons->currentIndex();
    if (mode != View::Filmstrip || !index.isValid()) {
        filmstrip->clear();
        filmstrip->setAccessibleName({});
        return;
    }
    const auto &entry = catalog->at(index.row());
    filmstrip->setAccessibleName(entry.name);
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

bool Explorer::FilePane::cancelSearch() {
    if (scanPhase != ScanPhase::Scanning)
        return scanPhase == ScanPhase::Stopping;
    if (!location().searching())
        return false;
    scanPhase = ScanPhase::Stopping;
    scanner.cancel();
    updateStatus();
    return true;
}

void Explorer::FilePane::refresh() {
    reload.stop();
    const auto &current = location();
    if (current.path == recycleBin)
        watchChanges(monitor, trashFolders());
    const auto order = catalog->order();
    auto read = [location = current, hidden = owner->showHidden->isChecked(), drives = owner->disks, order]
                (QPromise<QList<Entry>> &job) {
        auto rows = location.path == computer ? computerEntries(drives) : scan(location, hidden, &job);
        if (job.isCanceled())
            return;
        order.arrange(rows);
        job.addResult(std::move(rows));
    };
    auto progress = [this](const QString &text) {
        if (scanPhase == ScanPhase::Scanning && owner->active == this && !text.isEmpty())
            owner->count->setText(text);
    };
    scanPhase = ScanPhase::Scanning;
    scanner.start(QtConcurrent::run(read), progress, [this, order](std::optional<QList<Entry>> rows) {
        // Stop can arrive after the worker finished but before its queued result.
        if (scanPhase == ScanPhase::Stopping || !rows) {
            scanPhase = ScanPhase::Stopped;
            updateStatus();
            return;
        }
        scanPhase = ScanPhase::Ready;
        applyScan(std::move(*rows), order);
    });
    updateStatus();
}

void Explorer::FilePane::applyScan(QList<Entry> rows, Catalog::Order order) {
    // Navigation resets the catalog. Only a refresh has live rows to save.
    if (catalog->totalCount())
        savePosition();
    auto &place = page().place();
    const auto &current = place.location;
    const bool reveal = !place.pendingSelection.isEmpty();
    const auto selection = reveal ? place.pendingSelection : place.selection;
    place.pendingSelection.clear();
    catalog->replace(std::move(rows), current, order);
    if (owner->active == this && current.path == recycleBin) {
        const auto icon = art(catalog->totalCount() ? "full" : "trash");
        owner->setWindowIcon(icon);
        owner->tabBar->setTabIcon(owner->activeTab, icon);
        owner->address->setItemIcon(0, icon);
    }
    // A new name may no longer match the filter that was active at creation.
    if (reveal && !place.filter.isEmpty() && QFileInfo(selection.first()).absolutePath() == current.path
        && !catalog->find(selection.first()).isValid()) {
        place.filter.clear();
        if (owner->active == this) {
            const QSignalBlocker block(owner->filter);
            owner->filter->clear();
        }
        updateHeader();
        catalog->setFilter({});
    }
    updateResults(selection, reveal ? QString() : place.focus);
    if (!reveal) {
        view()->horizontalScrollBar()->setValue(place.scroll.x());
        view()->verticalScrollBar()->setValue(place.scroll.y());
    }
    if (!pendingProperties.isEmpty()) {
        // A vanished target can leave the filmstrip's automatic selection.
        // Consume the request once, even when none of its paths survived.
        auto entries = selected();
        entries.removeIf([this](const Entry &entry) { return !pendingProperties.contains(entry.path()); });
        pendingProperties.clear();
        if (!entries.isEmpty())
            showFileProperties(owner, entries);
    }
    if (!pendingEdit.isEmpty()) {
        const auto index = catalog->find(pendingEdit);
        pendingEdit.clear();
        if (owner->active == this && index.isValid())
            view()->edit(index);
    }
}

void Explorer::FilePane::updateResults(const QStringList &selection, const QString &focus) {
    hasPictures = false;
    for (int i = 0; i < catalog->rowCount() && !hasPictures; ++i)
        hasPictures = catalog->at(i).icon == "image";
    view()->doItemsLayout();
    select(selection, focus);
    for (auto *button : preview->findChildren<QToolButton *>())
        button->setEnabled(hasPictures);
    selectFirstPicture();
    if (owner->active == this)
        owner->updateSelection();
    else
        updateStatus();
}

void Explorer::FilePane::updateStatus(int selected) {
    const auto &current = location();
    const auto &filter = page().place().filter;
    QString message;
    if (scanPhase == ScanPhase::Scanning)
        message = current.searching() ? tr("Searching…") : tr("Reading folder…");
    else if (scanPhase == ScanPhase::Stopping)
        message = tr("Cancelling…");
    else if (scanPhase == ScanPhase::Stopped)
        message = tr("Search stopped.");
    else if (!catalog->rowCount()) {
        if (!filter.isEmpty())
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
    if (owner->active != this)
        return;
    owner->stop->setEnabled(current.searching() && scanPhase == ScanPhase::Scanning);
    if (scanPhase != ScanPhase::Ready) {
        owner->count->setText(message);
        return;
    }
    const int visible = catalog->rowCount();
    auto text = itemCount(visible);
    if (!filter.isEmpty())
        text = tr("%1 of %2 shown").arg(visible).arg(catalog->totalCount());
    if (selected)
        text += "    ·    " + tr("Selected: %1").arg(selected);
    owner->count->setText(text);
}

QList<Entry> Explorer::FilePane::selected() const {
    QList<Entry> result;
    for (const auto &range : icons->selectionModel()->selection()) {
        if (range.left() == Catalog::Name)
            for (int row = range.top(); row <= range.bottom(); ++row)
                result.append(catalog->at(row));
    }
    return result;
}

QStringList Explorer::FilePane::selectedPaths() const {
    QStringList paths;
    for (const auto &entry : selected())
        paths.append(entry.path());
    return paths;
}

void Explorer::FilePane::select(const QStringList &paths, const QString &focus) {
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
