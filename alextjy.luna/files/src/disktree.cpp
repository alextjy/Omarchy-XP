#include "explorer.h"
#include "language.h"
#include "treemap.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QHeaderView>
#include <QKeyEvent>
#include <QMessageBox>
#include <QPointer>
#include <QProgressBar>
#include <QSpinBox>
#include <QSplitter>
#include <QToolButton>
#include <QTreeWidget>
#include <QtConcurrentRun>

using namespace DiskUsage;

namespace {
class UsageList final : public QAbstractTableModel {
    const QJsonObject icons = folderIcons();
public:
    explicit UsageList(QObject *parent) : QAbstractTableModel(parent) {}

    Snapshot tree;
    QList<int> items;
    bool logical = false;
    Metric metric = Metric::Size;
    QSet<int> marks;

    int rowCount(const QModelIndex & = {}) const override { return items.size(); }
    int columnCount(const QModelIndex & = {}) const override { return 2; }

    QVariant headerData(int section, Qt::Orientation, int role) const override {
        if (role != Qt::DisplayRole)
            return {};
        if (section == 0)
            return tr("Name");
        return metric == Metric::Files ? tr("Files") : tr("Size");
    }

    QVariant data(const QModelIndex &index, int role) const override {
        if (!index.isValid())
            return {};
        const auto id = items.at(index.row());
        const auto &node = tree->nodes[id];
        if (role == Qt::ToolTipRole || (role == Qt::AccessibleDescriptionRole && index.column() == 0))
            return tree->path(id);
        if (role == Qt::ForegroundRole && tree->markedAncestor(id, marks) >= 0)
            return QColor("#bb2412");
        if (role == Qt::DecorationRole && !index.column())
            return art(node.directory() ? locationIcon(tree->path(id), icons) : "file");
        if (role == Qt::TextAlignmentRole && index.column())
            return int(Qt::AlignRight | Qt::AlignVCenter);
        if (role != Qt::DisplayRole)
            return {};
        if (index.column() == 0)
            return node.name;
        return metric == Metric::Files ? QLocale().toString(node.files) : prettySize(node.bytes(logical));
    }

    void display(Snapshot snapshot, int folder, Metric mode, bool apparent, const QString &filter, bool candidates) {
        beginResetModel();
        tree = std::move(snapshot);
        metric = mode;
        logical = apparent;
        items = rankedItems(*tree, folder, metric, logical, filter, candidates);
        endResetModel();
    }
};
}

class DiskTreeWindow final : public QDialog {
    Q_OBJECT
public:
    DiskTreeWindow(QWidget *parent, const QString &path) : QDialog(parent) {
        setObjectName("diskTreeWindow");
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowIcon(art("drive"));
        setWindowTitle(tr("DiskTree — Disk usage"));
        resizeForScreen(this, {1000, 630});
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(7, 4, 7, 6);
        layout->setSpacing(5);

        auto *navigation = new QHBoxLayout;
        navigation->setSpacing(3);
        auto button = [navigation](const QString &icon, const QString &tip) {
            auto *item = new QToolButton;
            item->setIcon(art(icon));
            item->setIconSize({22, 22});
            item->setToolTip(tip);
            item->setAccessibleName(tip);
            navigation->addWidget(item);
            return item;
        };
        back = button("back", tr("Back"));
        forward = button("forward", tr("Forward"));
        up = button("up", tr("Up"));
        connect(back, &QToolButton::clicked, this, [this] { travel(-1); });
        connect(forward, &QToolButton::clicked, this, [this] { travel(1); });
        connect(up, &QToolButton::clicked, this, &DiskTreeWindow::ascend);
        address->setObjectName("diskTreeAddress");
        address->setAccessibleName(tr("Address"));
        navigation->addWidget(address, 1);
        connect(address, &QLineEdit::returnPressed, this, [this] {
            const auto path = QDir(tree ? tree->path(folder) : QDir::homePath()).absoluteFilePath(address->text());
            openFolder(QDir::cleanPath(path));
        });
        auto *browse = button("opened", tr("Browse…"));
        connect(browse, &QToolButton::clicked, this, [this] {
            const auto path = QFileDialog::getExistingDirectory(this, tr("Disk usage"), address->text());
            if (!path.isEmpty())
                openFolder(path);
        });
        navigation->addWidget(refresh);
        refresh->setObjectName("rescan");
        connect(refresh, &QPushButton::clicked, this, [this] {
            if (scanner.isRunning())
                scanner.cancel();
            else
                rescan();
        });
        layout->addLayout(navigation);

        auto *options = new QHBoxLayout;
        mode->setObjectName("diskMetric");
        mode->setAccessibleName(tr("View"));
        mode->addItems({tr("Size"), tr("Files"), tr("Age")});
        options->addWidget(mode);
        hidden->setChecked(true);
        options->addWidget(hidden);
        options->addWidget(apparent);
        candidates->setToolTip(tr("Find caches, sync history and project build folders"));
        options->addWidget(candidates);
        options->addWidget(new QLabel(tr("Depth")));
        depth->setAccessibleName(tr("Depth"));
        depth->setRange(1, 12);
        depth->setValue(4);
        options->addWidget(depth);
        filter->setObjectName("diskFilter");
        filter->setPlaceholderText(tr("Filter by name (/)"));
        filter->setAccessibleName(filter->placeholderText());
        filter->setClearButtonEnabled(true);
        options->addWidget(filter, 1);
        layout->addLayout(options);
        delay.setSingleShot(true);
        connect(&delay, &QTimer::timeout, this, &DiskTreeWindow::rebuild);
        connect(filter, &QLineEdit::textChanged, this, [this] { delay.start(180); });
        connect(filter, &QLineEdit::returnPressed, this, [this] {
            rebuild();
            if (!model->items.isEmpty())
                select(model->items.first());
            map->setFocus();
        });
        connect(mode, &QComboBox::currentIndexChanged, this, &DiskTreeWindow::rebuild);
        connect(depth, &QSpinBox::valueChanged, this, &DiskTreeWindow::redraw);
        connect(apparent, &QCheckBox::toggled, this, &DiskTreeWindow::rebuild);
        connect(hidden, &QCheckBox::toggled, this, &DiskTreeWindow::rescan);
        connect(candidates, &QCheckBox::toggled, this, &DiskTreeWindow::rebuild);

        auto *splitter = new QSplitter;
        splitter->setChildrenCollapsible(false);
        splitter->addWidget(map);
        connect(map, &Treemap::selected, this, &DiskTreeWindow::select);
        connect(map, &Treemap::activated, this, &DiskTreeWindow::activate);
        connect(map, &Treemap::showRequested, this, &DiskTreeWindow::showItem);
        connect(map, &Treemap::markRequested, this, &DiskTreeWindow::markItem);
        connect(map, &Treemap::upRequested, this, [this] {
            if (folder)
                ascend();
        });
        auto *right = new QWidget;
        right->setMinimumWidth(220);
        auto *side = new QVBoxLayout(right);
        side->setContentsMargins(3, 0, 0, 0);
        side->setSpacing(5);
        name->setStyleSheet("background: #245edb; color: white; font-weight: bold; padding: 5px;");
        name->setTextFormat(Qt::PlainText);
        name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        side->addWidget(name);
        size->setStyleSheet("color: #123d83; font-weight: bold; font-size: 21px;");
        side->addWidget(size);
        side->addWidget(info);
        auto *actions = new QHBoxLayout;
        mark->setObjectName("mark");
        reveal->setObjectName("reveal");
        actions->addWidget(mark);
        actions->addWidget(reveal);
        side->addLayout(actions);
        connect(mark, &QPushButton::clicked, this, [this] { markItem(selection); });
        connect(reveal, &QPushButton::clicked, this, [this] { showItem(selection); });

        list->setObjectName("diskItems");
        list->setAccessibleName(tr("Files and folders"));
        list->installEventFilter(this);
        list->setModel(model);
        list->setRootIsDecorated(false);
        list->setUniformRowHeights(true);
        list->setEditTriggers(QAbstractItemView::NoEditTriggers);
        list->setTextElideMode(Qt::ElideMiddle);
        list->header()->setStretchLastSection(false);
        list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        list->header()->resizeSection(1, 80);
        connect(list->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &index) {
            if (index.isValid())
                select(model->items.at(index.row()));
        });
        connect(list, &QTreeView::activated, this, [this](const QModelIndex &index) {
            if (index.isValid())
                activate(model->items.at(index.row()));
        });
        side->addWidget(list, 1);
        side->addWidget(space);
        meter->setTextVisible(false);
        meter->setAccessibleName(tr("Disk usage"));
        meter->setFixedHeight(13);
        meter->setStyleSheet("QProgressBar { border: 1px solid #7f9db9; background: white; padding: 1px; }"
                            "QProgressBar::chunk { background: #69b745; width: 7px; margin-right: 1px; }");
        side->addWidget(meter);
        splitter->addWidget(right);
        splitter->setSizes({720, 260});
        splitter->setStretchFactor(0, 1);
        layout->addWidget(splitter, 1);

        auto *bottom = new QHBoxLayout;
        status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        status->setTextFormat(Qt::PlainText);
        bottom->addWidget(status, 1);
        review->setObjectName("reviewMarks");
        bottom->addWidget(review);
        connect(review, &QPushButton::clicked, this, &DiskTreeWindow::reviewMarks);
        layout->addLayout(bottom);
        for (auto *button : findChildren<QPushButton *>())
            button->setAutoDefault(false);
        map->setFocus();
        scanFolder(path);
    }

    void rescan() {
        scanFolder(root);
    }

signals:
    void showInExplorer(const QString &path);
    void removeItems(const QList<Files::Change> &changes);

private:
    Snapshot tree;
    QString root;
    int folder = 0;
    int selection = 0;
    QList<int> history;
    int position = -1;
    enum class ScanIntent { Refresh, ChangeRoot, Superseded };
    ScanJob scanner;
    ScanIntent scanIntent = ScanIntent::Refresh;
    QTimer delay;
    UsageList *model = new UsageList(this);
    Treemap *map = new Treemap;
    QTreeView *list = new QTreeView;
    QComboBox *mode = new QComboBox;
    QLineEdit *address = new QLineEdit;
    QLineEdit *filter = new QLineEdit;
    QCheckBox *hidden = new QCheckBox(tr("Hidden files"));
    QCheckBox *apparent = new QCheckBox(tr("Apparent size"));
    QCheckBox *candidates = new QCheckBox(tr("Worth a look"));
    QSpinBox *depth = new QSpinBox;
    QToolButton *back;
    QToolButton *forward;
    QToolButton *up;
    QLabel *name = new QLabel;
    QLabel *size = new QLabel;
    QLabel *info = new QLabel;
    QLabel *status = new QLabel;
    QLabel *space = new QLabel;
    QProgressBar *meter = new QProgressBar;
    QPushButton *refresh = new QPushButton;
    QPushButton *mark = new QPushButton;
    QPushButton *reveal = new QPushButton(tr("Show in File Manager"));
    QPushButton *review = new QPushButton;

    void scanFolder(const QString &path) {
        scanIntent = tree && root == path ? ScanIntent::Refresh : ScanIntent::ChangeRoot;
        if (!tree) {
            root = path;
            address->setText(root);
        }
        auto read = [path, includeHidden = hidden->isChecked()](QPromise<Snapshot> &promise) {
            auto result = DiskUsage::scan(path, includeHidden, &promise);
            if (result)
                promise.addResult(result);
        };
        auto progress = [this](const QString &text) {
            if (scanIntent != ScanIntent::Superseded)
                status->setText(text);
        };
        scanner.start(QtConcurrent::run(read), progress, [this](std::optional<Snapshot> result) {
            applyScan(result.value_or(nullptr));
        });
        status->setText(tr("Scanning"));
        refresh->setText(tr("Stop"));
        updateButtons();
    }

    void applyScan(const Snapshot &result) {
        refresh->setText(tr("Rescan"));
        const bool superseded = scanIntent == ScanIntent::Superseded;
        if (superseded || !result || !result->error.isEmpty()) {
            if (!superseded)
                status->setText(result ? result->error : tr("Scan stopped."));
            if (tree) {
                const QSignalBlocker block(hidden);
                hidden->setChecked(tree->hidden);
                if (!superseded)
                    address->setText(tree->path(folder));
            }
            updateButtons();
            return;
        }
        const QString previous = tree ? tree->path(folder) : QString();
        const auto old = tree;
        tree = result;
        root = tree->nodes.front().name;
        QSet<int> restored;
        if (old && old->nodes.front().name == root) {
            for (const int id : std::as_const(model->marks)) {
                const auto next = tree->find(old->path(id));
                if (next > 0 && old->unchanged(id))
                    restored.insert(next);
            }
        }
        model->marks = restored;
        history.clear();
        position = -1;
        const int target = old && old->nodes.front().name == root ? tree->find(previous) : 0;
        navigate(target >= 0 && tree->nodes[target].directory() ? target : 0);
    }

    void openFolder(const QString &path) {
        const int id = tree ? tree->find(path) : -1;
        if (id >= 0 && tree->nodes[id].directory())
            navigate(id);
        else
            scanFolder(path);
    }

    void navigate(int id, int step = -1) {
        // A refresh can follow navigation within this snapshot. A different
        // root must be discarded even if its result is already queued.
        if (scanner.isRunning() && scanIntent == ScanIntent::ChangeRoot) {
            scanIntent = ScanIntent::Superseded;
            scanner.cancel();
        }
        if (step < 0) {
            history.resize(++position);
            history.append(id);
        } else {
            position = step;
        }
        folder = selection = id;
        address->setText(tree->path(id));
        filter->clear();
        const QSignalBlocker block(candidates);
        candidates->setChecked(false);
        rebuild();
        map->setFocus();
    }

    void travel(int step) {
        const int next = position + step;
        if (next >= 0 && next < history.size())
            navigate(history[next], next);
    }

    void ascend() {
        if (folder)
            navigate(tree->nodes[folder].parent);
        else if (tree && root != "/")
            scanFolder(QFileInfo(root).absolutePath());
    }

    void activate(int id) {
        if (tree->nodes[id].directory())
            navigate(id);
        else
            showItem(id);
    }

    void showItem(int id) {
        const auto path = tree->path(id);
        if (Files::exists(path)) {
            emit showInExplorer(path);
        } else {
            status->setText(tr("The source no longer exists."));
        }
    }

    void rebuild() {
        delay.stop();
        if (!tree)
            return;
        model->display(tree, folder, Metric(mode->currentIndex()), apparent->isChecked(), filter->text(),
                       candidates->isChecked());
        if (selection != folder && !model->items.contains(selection))
            selection = folder;
        redraw();
        select(selection);
        const auto &node = tree->nodes[folder];
        QString summary = tr("%1 · %2 · %3").arg(prettySize(node.bytes(model->logical)),
            fileCount(node.files), folderCount(node.folders));
        if (candidates->isChecked() || !filter->text().isEmpty()) {
            qint64 bytes = 0;
            for (int id : std::as_const(model->items))
                bytes += tree->nodes[id].bytes(model->logical);
            summary = (model->items.size() == 1 ? tr("%1 match · %2") : tr("%1 matches · %2"))
                .arg(QLocale().toString(model->items.size()), prettySize(bytes));
        }
        if (tree->unreadable || tree->skipped)
            summary += tr(" · Unreadable: %1 · Mounts skipped: %2").arg(tree->unreadable).arg(tree->skipped);
        status->setText(summary);
        status->setToolTip(summary);
        const auto &volume = tree->volume;
        const bool ready = volume.isReady() && volume.bytesTotal() > 0;
        space->setVisible(ready);
        meter->setVisible(ready);
        if (ready) {
            meter->setValue(qRound(100.0 * (1.0 - double(volume.bytesAvailable()) / volume.bytesTotal())));
            space->setText(tr("%1 free of %2").arg(prettySize(volume.bytesAvailable()), prettySize(volume.bytesTotal())));
            space->setToolTip(volume.rootPath());
        }
    }

    void redraw() {
        map->display(tree, model->items, model->metric, model->logical, depth->value());
    }

    void select(int id) {
        selection = id;
        const auto &node = tree->nodes[id];
        map->highlight(id, model->marks);
        const QSignalBlocker block(list->selectionModel());
        const int row = model->items.indexOf(id);
        if (row >= 0)
            list->setCurrentIndex(model->index(row, 0));
        else
            list->selectionModel()->clear();
        const QString title = !id && root != "/" ? QFileInfo(root).fileName() : node.name;
        name->setText(name->fontMetrics().elidedText(title, Qt::ElideMiddle, list->width() - 16));
        name->setToolTip(tree->path(id));
        name->setAccessibleName(title);
        size->setText(prettySize(node.bytes(model->logical)));
        map->setAccessibleDescription(tree->path(id) + "\n" + size->text());
        const auto total = tree->nodes[folder].bytes(model->logical);
        const auto percent = total ? 100.0 * node.bytes(model->logical) / total : 0.0;
        info->setText(tr("%1% of folder · %2").arg(QLocale().toString(percent, 'f', 1), fileCount(node.files)) + "\n" + tr("Date Modified") + "  "
            + QLocale().toString(QDateTime::fromSecsSinceEpoch(node.modified), QLocale::ShortFormat));
        updateButtons();
    }

    void updateButtons() {
        back->setEnabled(position > 0);
        forward->setEnabled(position + 1 < history.size());
        up->setEnabled(tree && (folder || root != "/"));
        mark->setEnabled(selection > 0 && !scanner.isRunning());
        const bool marked = tree && tree->markedAncestor(selection, model->marks) >= 0;
        mark->setText(marked ? tr("Unmark") : tr("Mark"));
        reveal->setEnabled(bool(tree));
        review->setEnabled(!model->marks.isEmpty() && !scanner.isRunning());
        qint64 bytes = 0;
        for (const auto id : std::as_const(model->marks))
            bytes += tree->nodes[id].allocated;
        review->setText(model->marks.isEmpty() ? tr("Review marks…")
            : tr("Review %1 · %2…").arg(model->marks.size()).arg(prettySize(bytes)));
    }

    void markItem(int id) {
        if (scanner.isRunning() || id <= 0)
            return;
        if (tree->markedAncestor(id, model->marks) < 0 && !tree->canRemove(id)) {
            QMessageBox::information(this, windowTitle(), tr("This location is protected or contains a mount point."));
            return;
        }
        toggleMark(*tree, model->marks, id);
        list->viewport()->update();
        select(id);
    }

    void reviewMarks() {
        if (scanner.isRunning() || model->marks.isEmpty())
            return;
        QDialog dialog(this);
        dialog.setWindowTitle(tr("Review marked items"));
        resizeForScreen(&dialog, {610, 340});
        auto *layout = new QVBoxLayout(&dialog);
        auto *rows = new QTreeWidget;
        rows->setAccessibleName(dialog.windowTitle());
        rows->setHeaderLabels({tr("Location"), tr("Size")});
        rows->setRootIsDecorated(false);
        rows->header()->setStretchLastSection(false);
        rows->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        rows->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        rows->setTextElideMode(Qt::ElideMiddle);
        for (int id : std::as_const(model->marks)) {
            const auto path = tree->path(id);
            auto *item = new QTreeWidgetItem(rows, {path, prettySize(tree->nodes[id].allocated)});
            item->setToolTip(0, path);
            item->setData(0, Qt::UserRole, id);
            item->setCheckState(0, Qt::Checked);
        }
        rows->sortItems(0, Qt::AscendingOrder);
        layout->addWidget(rows);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
        auto *trash = buttons->addButton(tr("Move to Recycle Bin"), QDialogButtonBox::ActionRole);
        auto *erase = buttons->addButton(tr("Delete permanently…"), QDialogButtonBox::DestructiveRole);
        auto *clear = buttons->addButton(tr("Clear marks"), QDialogButtonBox::ResetRole);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        connect(clear, &QPushButton::clicked, &dialog, [&] {
            model->marks.clear();
            select(selection);
            list->viewport()->update();
            dialog.reject();
        });
        connect(trash, &QPushButton::clicked, &dialog, &QDialog::accept);
        connect(erase, &QPushButton::clicked, &dialog, [&dialog] { dialog.done(2); });
        const int choice = dialog.exec();
        if (!choice)
            return;
        QStringList paths;
        QList<int> ids;
        for (int i = 0; i < rows->topLevelItemCount(); ++i) {
            const auto *item = rows->topLevelItem(i);
            if (item->checkState(0) == Qt::Checked) {
                ids.append(item->data(0, Qt::UserRole).toInt());
                paths.append(tree->path(ids.last()));
            }
        }
        if (paths.isEmpty())
            return;
        const auto changes = confirmDelete(this, paths, choice == 2);
        if (changes.isEmpty())
            return;
        for (int id : std::as_const(ids)) {
            if (!tree->unchanged(id) || !tree->canRemove(id)) {
                QMessageBox::warning(this, windowTitle(),
                                     tr("A marked item changed or is protected. Rescan before continuing."));
                return;
            }
        }
        emit removeItems(changes);
    }

    bool eventFilter(QObject *object, QEvent *event) override {
        if (object == list && event->type() == QEvent::KeyPress) {
            auto *key = static_cast<QKeyEvent *>(event);
            if (key->modifiers() == Qt::NoModifier && tree) {
                switch (key->key()) {
                case Qt::Key_Space: case Qt::Key_Backspace: case Qt::Key_Slash:
                case Qt::Key_C: case Qt::Key_X: case Qt::Key_R: case Qt::Key_T:
                case Qt::Key_BracketLeft: case Qt::Key_BracketRight:
                    keyPressEvent(key);
                    return true;
                }
            }
        }
        return QDialog::eventFilter(object, event);
    }

    void keyPressEvent(QKeyEvent *event) override {
        const auto key = event->key();
        if (event->modifiers() == Qt::ControlModifier && key == Qt::Key_0) {
            map->zoomBy(0, {});
            return;
        }
        if (event->modifiers() == Qt::ControlModifier && key == Qt::Key_L) {
            address->setFocus();
            address->selectAll();
            return;
        }
        if (event->modifiers() == Qt::AltModifier && (key == Qt::Key_Left || key == Qt::Key_Right)) {
            travel(key == Qt::Key_Left ? -1 : 1);
            return;
        }
        if (key == Qt::Key_Escape && (!filter->text().isEmpty() || filter->hasFocus() || address->hasFocus())) {
            filter->clear();
            if (tree)
                address->setText(tree->path(folder));
            map->setFocus();
            return;
        }
        if (tree && !filter->hasFocus() && !address->hasFocus() && !depth->hasFocus()
            && event->modifiers() == Qt::NoModifier) {
            switch (key) {
            case Qt::Key_Left: case Qt::Key_Right: case Qt::Key_Up: case Qt::Key_Down:
                map->moveSelection(key);
                return;
            case Qt::Key_Slash: filter->setFocus(); filter->selectAll(); return;
            case Qt::Key_Backspace: ascend(); return;
            case Qt::Key_Enter: case Qt::Key_Return:
                if (selection != folder)
                    activate(selection);
                return;
            case Qt::Key_Space: case Qt::Key_X: markItem(selection); return;
            case Qt::Key_C: reviewMarks(); return;
            case Qt::Key_R: case Qt::Key_F5: rescan(); return;
            case Qt::Key_BracketLeft: depth->stepDown(); return;
            case Qt::Key_BracketRight: depth->stepUp(); return;
            case Qt::Key_T: mode->setCurrentIndex((mode->currentIndex() + 1) % mode->count()); return;
            }
        }
        QDialog::keyPressEvent(event);
    }
};

void Explorer::showDiskTree(const QString &path) {
    if (path.isEmpty())
        return;
    auto *window = new DiskTreeWindow(this, path);
    connect(window, &DiskTreeWindow::showInExplorer, this, [this](const QString &path) {
        const QFileInfo item(path);
        if (item.isHidden())
            showHidden->setChecked(true);
        navigate({item.absolutePath()}, -1, path);
        raise();
        activateWindow();
    });
    connect(window, &DiskTreeWindow::removeItems, this, [this, window](const QList<Files::Change> &changes) {
        if (busy) {
            warning(tr("An operation is already in progress."));
            return;
        }
        window->setEnabled(false);
        perform(changes, false, [guard = QPointer(window)] {
            if (guard) {
                guard->setEnabled(true);
                guard->rescan();
            }
        });
    });
    window->show();
}

#include "disktree.moc"
