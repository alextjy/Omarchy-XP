#include "explorer.h"
#include "k1.h"
#include "language.h"

#include <QApplication>
#include <QDropEvent>
#include <QHeaderView>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QToolButton>
#include <QtConcurrentRun>

Explorer::FilePane::FilePane(Explorer *explorer, int slot)
    : owner(explorer), index(slot), header(new QToolButton), paneUp(new QToolButton) {
    setMinimumSize(72, 64);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    auto *column = K1::toolLayout(this);
    setStyleSheet(QString(R"(
        QWidget#paneTitle, QToolButton#columnTitle, QWidget#inspector {
            background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 %1,stop:1 %2);
            color: %3; border: none; border-bottom: 1px solid %4; border-radius: 0;
        }
        QToolButton#panePath, QToolButton#paneUp {
            border: none; background: transparent; color: %3; padding: 4px 8px;
        }
        QToolButton#panePath, QToolButton#columnTitle { font-weight: 600; text-align: left; }
        QToolButton#panePath:checked, QToolButton#columnTitle:checked, QToolButton#paneUp:checked {
            background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 %5,stop:1 %6); color: %7;
            border-bottom: 1px solid %8; border-radius: 0;
        }
        QToolButton#panePath:hover, QToolButton#paneUp:hover, QToolButton#columnTitle:hover { background: %5; }
        QToolButton#panePath:focus, QToolButton#paneUp:focus, QToolButton#columnTitle:focus { border: 1px dotted %8; }
    )").arg(K1::railStart, K1::railEnd, K1::muted, K1::line, K1::mist, K1::active, K1::activeText, K1::accent));
    setObjectName("fileArea");
    paneTitle->setObjectName("paneTitle");
    auto *title = new QHBoxLayout(paneTitle);
    title->setContentsMargins(0, 0, 0, 0);
    title->setSpacing(0);
    header->setObjectName("panePath");
    header->setFixedHeight(K1::navHeight - 2);
    header->setFocusPolicy(Qt::TabFocus);
    header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    header->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    header->setCheckable(true);
    header->setAcceptDrops(true);
    header->installEventFilter(this);
    connect(header, &QToolButton::clicked, this, [this] {
        owner->activatePane(this);
        header->setChecked(true);
        view()->setFocus();
    });
    title->addWidget(header, 1);
    paneUp->setObjectName("paneUp");
    paneUp->setIcon(art("up"));
    paneUp->setAccessibleName(tr("Up"));
    paneUp->setToolTip(paneUp->accessibleName());
    paneUp->setCheckable(true);
    paneUp->setFixedSize(K1::buttonHeight, header->height());
    connect(paneUp, &QToolButton::clicked, this, [this] {
        owner->activatePane(this);
        paneUp->setChecked(true);
        owner->up();
    });
    title->addWidget(paneUp);
    column->addWidget(paneTitle);
    paneTitle->hide();
    auto *previewLayout = new QHBoxLayout(preview);
    previewLayout->setContentsMargins(K1::gap, K1::tight, K1::gap, K1::tight);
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
    K1::rows(details, K1::navHeight);
    details->setRootIsDecorated(false);
    details->setUniformRowHeights(true);
    details->setItemsExpandable(false);
    details->setTextElideMode(Qt::ElideMiddle);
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
    details->setColumnWidth(Catalog::Modified, qMax(164, QFontMetrics(K1::font(K1::small)).horizontalAdvance(sample) + 28));
    details->setColumnWidth(Catalog::Folder, 185);
    bindView(icons);
    bindView(details);
    views->addWidget(icons);
    views->addWidget(details);
    column->addWidget(views, 1);
    installEventFilter(this);

    emptyState->setObjectName("emptyState");
    emptyState->setAttribute(Qt::WA_TransparentForMouseEvents);
    emptyState->setAlignment(Qt::AlignCenter);
    emptyState->setWordWrap(true);
    emptyState->setStyleSheet(QString("color: %1; padding: 8px;").arg(K1::muted));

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
        if (mode == View::Filmstrip && !inColumns()) {
            filmstrip->clear();
            filmstrip->setAccessibleName({});
            previewDelay.start(60);
        }
    });
}

void Explorer::FilePane::bindView(QAbstractItemView *area) {
    area->setAccessibleName(tr("Files and folders"));
    area->setDragEnabled(true);
    area->viewport()->setAcceptDrops(true);
    area->setDefaultDropAction(Qt::MoveAction);
    area->setContextMenuPolicy(Qt::CustomContextMenu);
    area->viewport()->installEventFilter(this);
    area->installEventFilter(this);
    connect(area, &QAbstractItemView::customContextMenuRequested, this, [this, area](QPoint point) {
        owner->activatePane(this);
        owner->contextMenu(area, point);
    });
    connect(area, &QAbstractItemView::doubleClicked, this, [this](const QModelIndex &index) {
        owner->activatePane(this);
        owner->open(catalog->at(index.row()).path());
    });
}

void Explorer::FilePane::buildColumns() {
    columns = new QScrollArea;
    columns->setObjectName("folderColumns");
    columns->setWidgetResizable(true);
    columns->setFrameShape(QFrame::NoFrame);
    columns->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *body = new QWidget;
    body->setObjectName("columnBody");
    body->setStyleSheet(QString("QWidget#columnBody { background: %1; }").arg(K1::line));
    auto *row = new QHBoxLayout(body);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(1); // A single rule separates adjacent navigation columns.
    row->setSizeConstraint(QLayout::SetMinimumSize);
    columns->setWidget(body);
    views->addWidget(columns);

    // The current column shares the live Catalog and selection with every
    // normal view. Parents are read-only navigation targets and load lazily.
    ancestors = new FolderModel(columns);
    ancestors->setReadOnly(true);
    ancestors->setOption(QFileSystemModel::DontUseCustomDirectoryIcons);
    ancestors->setRootPath("/");
    auto *leaf = new QWidget;
    auto *layout = K1::toolLayout(leaf);
    columnTitle = new QToolButton;
    columnTitle->setObjectName("columnTitle");
    columnTitle->setFixedHeight(K1::navHeight);
    columnTitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    columnTitle->setCheckable(true);
    columnTitle->setChecked(true);
    layout->addWidget(columnTitle);
    columnFiles = new QListView;
    columnFiles->setObjectName("columnFiles");
    columnFiles->setModel(catalog);
    columnFiles->setSelectionModel(icons->selectionModel());
    columnFiles->setSelectionMode(QAbstractItemView::ExtendedSelection);
    columnFiles->setEditTriggers(QAbstractItemView::EditKeyPressed);
    columnFiles->setTextElideMode(Qt::ElideMiddle);
    columnFiles->setUniformItemSizes(true);
    columnFiles->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    columnFiles->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    K1::rows(columnFiles, K1::navHeight);
    bindView(columnFiles);
    layout->addWidget(columnFiles, 1);
    row->addWidget(leaf, 1);
    connect(columnTitle, &QToolButton::clicked, this, [this] {
        columnTitle->setChecked(true);
        columnFiles->clearSelection();
        columnFiles->setFocus();
    });
    connect(columnFiles, &QListView::clicked, this, [this](const QModelIndex &index) {
        if (QApplication::keyboardModifiers() == Qt::NoModifier)
            browseColumn(index);
    });

    inspector = new QWidget;
    inspector->setObjectName("inspector");
    inspector->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    auto *info = new QVBoxLayout(inspector);
    info->setSpacing(K1::gap);
    info->setContentsMargins(K1::gap, K1::gap, K1::gap, K1::gap);
    inspectImage = new QLabel;
    inspectImage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    inspectImage->setAlignment(Qt::AlignCenter);
    inspectImage->installEventFilter(this);
    inspectImage->setCursor(Qt::PointingHandCursor);
    info->addWidget(inspectImage, 1);
    inspectName = new QLabel;
    inspectInfo = new QLabel;
    for (auto *label : {inspectName, inspectInfo}) {
        label->setTextFormat(Qt::PlainText);
        label->setAlignment(Qt::AlignCenter);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        label->setWordWrap(true);
        label->setMaximumHeight(2 * label->fontMetrics().lineSpacing() + 4);
        info->addWidget(label);
    }
    inspectInfo->setProperty("k1", "caption");
    auto *open = new QToolButton;
    open->setDefaultAction(owner->quickView);
    open->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    info->addWidget(open, 0, Qt::AlignHCenter);
    row->addWidget(inspector, 1);
    inspector->hide();

    // Keep the active end in view as the path grows or the preview appears.
    auto *scroll = columns->horizontalScrollBar();
    connect(scroll, &QScrollBar::rangeChanged, scroll, [scroll](int, int last) { scroll->setValue(last); });
}

void Explorer::FilePane::updateColumns() {
    if (!inColumns())
        return;
    auto *row = static_cast<QHBoxLayout *>(columns->widget()->layout());
    while (row->count() > 2) {
        auto *previous = row->itemAt(0)->widget();
        row->removeWidget(previous);
        previous->hide();
        previous->deleteLater();
    }
    const auto &current = location();
    const auto title = displayName();
    columnTitle->setText(QString(title).replace("&", "&&"));
    columnTitle->setAccessibleName(title);
    columnTitle->setToolTip(Qt::convertFromPlainText(current.folder() ? current.path : title));
    ancestors->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot |
                         (owner->showHidden->isChecked() ? QDir::Hidden : QDir::Filters{}));
    QStringList roots = owner->savedFavorites;
    roots.append("/");
    for (const auto &entry : std::as_const(owner->disks))
        if (entry.encryptedDevice.isEmpty())
            roots.append(entry.mounts);
    for (const auto &drive : std::as_const(owner->networkDrives))
        roots.append(drive.path);
    roots.append(recycleBin);
    roots.removeDuplicates();

    QStringList chain{current.path};
    if (current.folder()) {
        while (!roots.contains(chain.first()))
            chain.prepend(QFileInfo(chain.first()).absolutePath());
    }
    if (current.path != computer)
        chain.prepend(computer);
    parentColumn = chain.value(chain.size() - 2);
    const auto icons = folderIcons();
    for (int i = 0; i + 1 < chain.size(); ++i) {
        const auto path = chain.at(i);
        const auto next = chain.at(i + 1);
        auto *panel = new QWidget;
        auto *layout = K1::toolLayout(panel);
        auto *heading = new QToolButton;
        heading->setObjectName("columnTitle");
        heading->setFixedHeight(columnTitle->height());
        heading->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        heading->setText(locationName(path).replace("&", "&&"));
        heading->setAccessibleName(locationName(path));
        heading->setAccessibleDescription(path);
        heading->setToolTip(Qt::convertFromPlainText(path));
        connect(heading, &QToolButton::clicked, this, [this, path, next] { owner->navigate({path}, -1, next); });
        layout->addWidget(heading);
        QListView *list;
        if (path == computer) {
            auto *places = new QListWidget;
            for (const auto &root : std::as_const(roots)) {
                auto *item = new QListWidgetItem(art(locationIcon(root, icons)), locationName(root), places);
                item->setData(Qt::UserRole, root);
                item->setToolTip(Qt::convertFromPlainText(root));
                if (root == next)
                    places->setCurrentItem(item);
            }
            connect(places, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
                owner->navigate({item->data(Qt::UserRole).toString()});
            });
            list = places;
        } else {
            list = new QListView;
            list->setModel(ancestors);
            list->setRootIndex(ancestors->index(path));
            const auto reveal = [list, model = ancestors, next] {
                const auto index = model->index(next);
                if (index.isValid() && index.parent() == list->rootIndex()) {
                    list->setCurrentIndex(index);
                    list->scrollTo(index, QAbstractItemView::PositionAtCenter);
                }
            };
            connect(ancestors, &QFileSystemModel::directoryLoaded, list, [path, reveal](const QString &folder) {
                if (folder == path)
                    reveal();
            });
            reveal();
            connect(list, &QListView::clicked, this, [this, path](const QModelIndex &index) {
                const auto entry = ancestors->fileInfo(index);
                if (entry.isDir())
                    owner->open(entry.filePath());
                else
                    owner->navigate({path}, -1, entry.filePath());
            });
        }
        list->setAccessibleName(locationName(path));
        list->setAccessibleDescription(path);
        list->setFocusPolicy(Qt::NoFocus);
        list->setEditTriggers(QAbstractItemView::NoEditTriggers);
        list->setTextElideMode(Qt::ElideMiddle);
        list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        K1::rows(list, K1::navHeight);
        layout->addWidget(list, 1);
        row->insertWidget(i, panel, 1);
    }
    fitView();
    columns->horizontalScrollBar()->setValue(columns->horizontalScrollBar()->maximum());
}

bool Explorer::FilePane::browseColumn(const QModelIndex &index) {
    if (!index.isValid() || location().path == recycleBin)
        return false;
    const auto &entry = catalog->at(index.row());
    if (!entry.disk() && !entry.file.isDir())
        return false;
    owner->open(entry.path());
    return true;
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
    if (columnFiles)
        columnFiles->setAccessibleDescription(description);
    fitView();
    if (paneTitle->isHidden())
        return;
    paneUp->setVisible(where.path != computer);
    paneUp->setChecked(owner->active == this);
    paneUp->setAccessibleDescription(description);
    const auto available = qMax(0, header->width() - 44);
    const auto metrics = header->fontMetrics();
    const auto text = !where.searching() && metrics.horizontalAdvance(path) <= available ?
                      path : metrics.elidedText(title, Qt::ElideMiddle, available);
    header->setChecked(owner->active == this);
    header->setAccessibleName(title);
    header->setAccessibleDescription(path);
    header->setToolTip(Qt::convertFromPlainText(path));
    header->setText(QString(text).replace("&", "&&"));
    update();
}

void Explorer::FilePane::paintEvent(QPaintEvent *) {
    if (owner->active == this && !paneTitle->isHidden()) {
        QPainter painter(this);
        painter.setPen(QColor(K1::accent));
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
    }
}

void Explorer::FilePane::fitView() {
    const bool split = !paneTitle->isHidden();
    const int border = split ? 1 : 0;
    layout()->setContentsMargins(border, border, border, border);
    const int pad = split ? K1::tight : width() < 490 ? K1::gap : width() < 650 ? K1::group : K1::pad;
    if (inColumns() || mode == View::Details)
        views->setContentsMargins(0, 0, 0, 0);
    else
        views->setContentsMargins(pad, K1::gap, pad, 0);
    if (inColumns()) {
        auto *row = columns->widget()->layout();
        const int across = width() < 490 ? 2 : width() < 650 ? 3 : 4;
        const int cell = qMax(134, (width() + 1) / across - 1);
        for (int i = 0; i < row->count(); ++i)
            row->itemAt(i)->widget()->setMinimumWidth(cell);
    }
}

bool Explorer::FilePane::eventFilter(QObject *object, QEvent *event) {
    if (object == inspectImage && event->type() == QEvent::MouseButtonRelease
        && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
        owner->quickView->trigger();
        return true;
    }
    if (event->type() == QEvent::Resize) {
        if (object == header && !owner->arranging)
            updateHeader();
        if (object == details->viewport())
            fitNameColumn();
        if (object == emptyState->parentWidget())
            emptyState->setGeometry(emptyState->parentWidget()->rect());
        if (object == this) {
            fitView();
            if (mode == View::Filmstrip && !inColumns())
                views->setMaximumHeight(qMin(135 + 2 * fontMetrics().height(), height() / 2));
        }
        if (object == filmstrip || object == inspectImage)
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
    if (inColumns())
        return columnFiles;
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
    const bool wasDetails = view() == details;
    mode = value;
    const bool browse = owner->tab().columns;
    const bool film = !browse && mode == View::Filmstrip;
    const auto &current = location();
    preview->setVisible(film);
    views->setMaximumHeight(film ? qMin(135 + 2 * fontMetrics().height(), views->parentWidget()->height() / 2)
                                 : QWIDGETSIZE_MAX);
    if (browse) {
        if (!columns)
            buildColumns();
        views->setCurrentWidget(columns);
        updateColumns();
    } else {
        views->setCurrentWidget(mode == View::Details ? static_cast<QWidget *>(details) : icons);
    }
    fitView();
    emptyState->setParent(view()->viewport());
    if (!browse && columns) {
        views->removeWidget(columns);
        columns->deleteLater();
        columns = nullptr;
        ancestors = nullptr;
        columnFiles = nullptr;
        columnTitle = nullptr;
        inspector = nullptr;
        inspectImage = nullptr;
        inspectName = nullptr;
        inspectInfo = nullptr;
        inspected = QModelIndex();
    }
    emptyState->setGeometry(view()->viewport()->rect());
    updateStatus(selected().size());
    details->setColumnHidden(Catalog::Folder, !current.searching() && current.path != recycleBin);
    auto *selection = view()->selectionModel();
    if (view() == details) {
        fitNameColumn();
    } else {
        if (selection->currentIndex().column() > Catalog::Name)
            selection->setCurrentIndex(selection->currentIndex().siblingAtColumn(Catalog::Name), QItemSelectionModel::NoUpdate);
        if (!browse)
            icons->configure(mode, current.path == computer);
    }
    if (wasDetails != (view() == details) && selection->hasSelection()) {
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
    if (inColumns() || mode != View::Filmstrip || icons->selectionModel()->hasSelection())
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

void Explorer::FilePane::updateInspector(const QList<Entry> &entries) {
    if (!inColumns())
        return;
    const bool show = entries.size() == 1 && entries.first().file.isFile() && location().folder();
    inspector->setVisible(show);
    const auto index = show ? catalog->find(entries.first().path()) : QModelIndex();
    if (inspected == index && show)
        return;
    inspected = index;
    inspectImage->clear();
    if (!show)
        return;
    const auto &item = entries.first();
    inspectName->setText(item.name);
    inspectName->setToolTip(Qt::convertFromPlainText(item.path()));
    inspectInfo->setText(prettySize(item.size) + "\n" + QLocale().toString(item.file.lastModified(), QLocale::ShortFormat));
    previewDelay.start(60);
}

void Explorer::FilePane::updateFilmstrip() {
    previewDelay.stop();
    auto *picture = inColumns() ? inspectImage : filmstrip;
    const QModelIndex index = inColumns() ? QModelIndex(inspected) : icons->currentIndex();
    if ((!inColumns() && mode != View::Filmstrip) || !index.isValid()) {
        picture->clear();
        picture->setAccessibleName({});
        return;
    }
    const auto &entry = catalog->at(index.row());
    picture->setAccessibleName(entry.name);
    if (entry.icon != "image") {
        picture->setPixmap(fileIcon(entry).pixmap(48));
        return;
    }
    // QImageReader cannot cancel an active decode. Keep at most one in
    // flight and load the newest selection when that job finishes.
    if (previewJob)
        return;
    auto *job = new QFutureWatcher<QImage>(this);
    previewJob = job;
    const auto target = picture->size();
    if (target.isEmpty()) {
        previewJob = nullptr;
        job->deleteLater();
        return;
    }
    connect(job, &QFutureWatcher<QImage>::finished, this, [this, job, target, item = QPersistentModelIndex(index)] {
        job->deleteLater();
        previewJob = nullptr;
        if (!inColumns() && mode != View::Filmstrip)
            return;
        auto *picture = inColumns() ? inspectImage : filmstrip;
        const QModelIndex current = inColumns() ? QModelIndex(inspected) : icons->currentIndex();
        if (!item.isValid() || item != current || target != picture->size()) {
            if (!previewDelay.isActive())
                updateFilmstrip();
            return;
        }
        const auto image = job->future().takeResult();
        picture->setPixmap(image.isNull() ? art("image").pixmap(48) : QPixmap::fromImage(image));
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
    if (selected) {
        owner->count->setToolTip(text);
        text = tr("Selected: %1").arg(selected);
    } else {
        owner->count->setToolTip({});
    }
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
