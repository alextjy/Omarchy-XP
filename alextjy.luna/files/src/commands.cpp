#include "k1.h"
#include "explorer.h"
#include "language.h"
#include "fileprogress.h"
#include "archives.h"
#include "archive_dialog.h"
#include "preview.h"
#include "conversion_dialog.h"
#include "syncthing.h"
#include "localsend.h"
#include "components.h"

#include <QApplication>
#include <QClipboard>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusUnixFileDescriptor>
#include <QDialogButtonBox>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QDirListing>
#include <QTabWidget>
#include <QFormLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QImageReader>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPointer>
#include <QShortcut>
#include <QToolButton>
#include <QUrl>
#include <QtConcurrentRun>
#include <algorithm>
#include <sys/stat.h>
#include <utility>

using Files::Action;
using Files::Change;

QAction *Explorer::command(const QString &label, const QString &icon, const QKeySequence &key,
                           std::function<void()> handler) {
    auto *action = new QAction(label, this);
    if (!icon.isEmpty())
        action->setIcon(art(icon));
    if (!key.isEmpty())
        action->setShortcut(key);
    connect(action, &QAction::triggered, this, std::move(handler));
    addAction(action);
    return action;
}

void Explorer::buildMenus() {
    auto *file = menuBar->addMenu(tr("&File"));
    auto *edit = menuBar->addMenu(tr("&Edit"));
    auto *viewMenuBar = menuBar->addMenu(tr("&View"));
    auto *bookmarks = menuBar->addMenu(tr("F&avorites"));
    auto *tools = menuBar->addMenu(tr("&Tools"));
    toolsMenu = tools;
    auto *help = menuBar->addMenu(tr("&Help"));

    back = command(tr("Back"), "back", QKeySequence("Alt+Left"), [this] { travel(-1); });
    forward = command(tr("Forward"), "forward", QKeySequence("Alt+Right"), [this] { travel(1); });
    parentFolder = command(tr("Up"), "up", QKeySequence("Alt+Up"), [this] { up(); });
    search = command(tr("Search"), "search", QKeySequence("Ctrl+E"), [this] {
        setPane(search->isChecked() ? Search : Tasks);
    });
    folders = command(tr("Folders"), "folders", QKeySequence("Ctrl+Shift+E"), [this] {
        setPane(folders->isChecked() ? Folders : Tasks);
    });
    search->setCheckable(true);
    folders->setCheckable(true);
    openAction = command(tr("&Open"), "opened", {}, [this] { openSelected(); });
    quickView = command(tr("Quick View"), "find", {}, [this] { previewSelected(); });
    using Conversion::Mode;
    const auto fileTool = [this](Mode mode) {
        QStringList paths;
        if (current.folder()) {
            for (const auto &entry : selected())
                if (entry.file.isFile())
                    paths.append(entry.path());
        }
        showConversionDialog(this, paths, mode, current.folder() ? current.path : QDir::homePath());
    };
    compressAction = command(tr("Reduce File Size"), "pictures", {}, [fileTool] { fileTool(Mode::Compress); });
    formatConverter = command(tr("Format Converter"), "templates", {}, [fileTool] { fileTool(Mode::Convert); });
    imageUpload = command(tr("Image Hosting"), "network-places", {}, [fileTool] { fileTool(Mode::Upload); });
    createArchiveAction = command(tr("Create Archive…"), "archive", {}, [this] { createArchive(); });
    extractAction = command(tr("Extract to Separate Folders"), "archive", {}, [this] { extractArchives(false); });
    extractHereAction = command(tr("Extract Here"), "archive", {}, [this] { extractArchives(true); });
    archives = command(tr("Compress and Extract"), "archive", {}, [this] {
        if (current.folder() && view()->selectionModel()->hasSelection()) {
            createArchive();
            return;
        }
        const auto file = QFileDialog::getOpenFileName(this, tr("Open Archive"),
            current.folder() ? current.path : QDir::homePath(), tr("Archives") + " (" + Archives::patterns() + ")");
        if (!file.isEmpty())
            showArchive(file);
    });
    cutAction = command(tr("Cu&t"), "cut", QKeySequence::Cut, [this] { copy(true); });
    copyAction = command(tr("&Copy"), "copy", QKeySequence::Copy, [this] { copy(false); });
    pasteAction = command(tr("&Paste"), "paste", QKeySequence::Paste, [this] { paste(); });
    linkAction = command(tr("Paste &Shortcut"), "", {}, [this] { paste(true); });
    copyToAction = command(tr("Copy To Folder…"), "copyto", {}, [this] { copyTo(false); });
    moveToAction = command(tr("Move To Folder…"), "move", {}, [this] { copyTo(true); });
    deleteAction = command(tr("&Delete"), "remove", QKeySequence("Delete"), [this] { remove(false); });
    restoreAction = command(tr("&Restore"), "undo", {}, [this] { restore(); });
    emptyBinAction = command(tr("Empty Recycle Bin"), "trash", {}, [this] {
        if (!busy && current.path == recycleBin) {
            busy = true;
            emptyRecycleBin(this);
            busy = false;
            refresh();
        }
    });
    renameAction = command(tr("Rena&me"), "", QKeySequence("F2"), [this] {
        const auto entries = selected();
        if (entries.size() == 1)
            view()->edit(active->catalog->find(entries.first().path()));
    });
    undoAction = command(tr("&Undo"), "undo", QKeySequence::Undo, [this] { undo(); });
    propertyAction = command(tr("P&roperties"), "properties", QKeySequence("Alt+Return"), [this] { properties(); });
    shortcutAction = command(tr("Create &Shortcut"), "", {}, [this] {
        transfer(selectedPaths(), current.path, Action::Link);
    });

    newTab = command(tr("New Tab"), "", QKeySequence("Ctrl+T"), [this] { openTab(current.path); });
    reopenTab = command(tr("Reopen Closed Tab"), "", QKeySequence("Ctrl+Shift+T"), [this] {
        tabs.append(closedTabs.takeLast());
        reopenTab->setEnabled(!closedTabs.isEmpty());
        tabBar->setCurrentIndex(tabBar->addTab(QString()));
    });
    reopenTab->setEnabled(false);
    file->addActions({newTab, reopenTab});
    newMenu = file->addMenu(tr("Ne&w"));
    newFolder = command(tr("&Folder"), "newfolder", QKeySequence("Ctrl+Shift+N"), [this] { create(true); });
    newFolder->setIconText(tr("New Folder"));
    newFolder->setToolTip(tr("New Folder") + " (Ctrl+Shift+N)");
    newMenu->addAction(newFolder);
    newMenu->addAction(command(tr("&Text Document"), "text", {}, [this] { create(false); }));
    file->addAction(command(tr("New &Window"), "computer", QKeySequence::New, [this] { newWindow(current.path); }));
    file->addSeparator();
    file->addActions({openAction, quickView, restoreAction, emptyBinAction, shortcutAction, deleteAction, renameAction, propertyAction});
    file->addSeparator();
    file->addAction(command(tr("&Close"), "", QKeySequence("Ctrl+W"), [this] { closeTab(activeTab); }));
    edit->addAction(undoAction);
    edit->addSeparator();
    copyPath = command(tr("Copy path"), "", QKeySequence("Ctrl+Shift+C"), [this] {
        const auto paths = selectedPaths();
        QApplication::clipboard()->setText(paths.isEmpty() ? current.path : paths.join('\n'));
    });
    edit->addActions({cutAction, copyAction, copyPath, pasteAction, linkAction});
    edit->addSeparator();
    edit->addActions({copyToAction, moveToAction});
    edit->addSeparator();
    edit->addAction(command(tr("Select &All"), "", QKeySequence::SelectAll, [this] { view()->selectAll(); }));
    edit->addAction(tr("&Invert Selection"), this, [this] {
        const auto *catalog = active->catalog;
        if (catalog->rowCount()) {
            QItemSelection all(catalog->index(0, 0), catalog->index(catalog->rowCount() - 1, active->lastSelectionColumn()));
            view()->selectionModel()->select(all, QItemSelectionModel::Toggle);
        }
    });

    auto *bars = viewMenuBar->addMenu(tr("&Toolbars"));
    auto toggle = [this](QMenu *menu, const QString &text, QWidget *item, const QString &key) {
        auto *action = menu->addAction(text);
        action->setCheckable(true);
        action->setChecked(key == "toolbar" ? toolbarVisible(settings) : settings.value(key, true).toBool());
        item->setVisible(action->isChecked());
        connect(action, &QAction::toggled, this, [this, key, item](bool visible) {
            settings.setValue(key, visible);
            item->setVisible(visible);
        });
        return action;
    };
    toggleToolbar = toggle(bars, tr("Standard Buttons"), toolbar, "toolbar");
    toggleAddress = toggle(bars, tr("Address Bar"), addressBar, "addressBar");
    toggle(viewMenuBar, tr("Status &Bar"), status, "status");
    auto *side = viewMenuBar->addMenu(tr("Explorer Bar"));
    toggleSidebar = command(tr("Show sidebar"), "", QKeySequence("F9"), [this] {
        settings.setValue("tasks", toggleSidebar->isChecked());
        setPane(Tasks);
    });
    toggleSidebar->setCheckable(true);
    toggleSidebar->setChecked(settings.value("tasks", true).toBool());
    side->addActions({toggleSidebar, search, folders});
    viewMenuBar->addSeparator();

    viewMenu = new QMenu(tr("&View"), this);
    viewMenu->setIcon(art("views"));
    viewMenu->menuAction()->setIconText(tr("Views"));
    viewMenu->menuAction()->setToolTip(tr("Views"));
    buildLayoutMenu(viewMenuBar);
    auto *modeGroup = new QActionGroup(this);
    const QStringList names{tr("Filmstri&p"), tr("T&humbnails"), tr("Tile&s"), tr("Ico&ns"), tr("&List"), tr("&Details")};
    for (int i = 0; i < names.size(); ++i) {
        auto *action = modeGroup->addAction(names[i]);
        action->setCheckable(true);
        connect(action, &QAction::triggered, this, [this, i] {
            tab().columns = false;
            settings.setValue(active->viewKey(), i);
            active->setView(View(i));
            updateFileBar();
            view()->setFocus();
            updateSelection();
        });
        viewMenu->addAction(action);
        viewMenuBar->addAction(action);
        modes.append(action);
    }
    viewMenuBar->addSeparator();
    arrangeMenu = viewMenuBar->addMenu(tr("Arrange Icons &By"));
    const QStringList order{tr("Name"), tr("Size"), tr("Type"), tr("Date Modified")};
    auto *orderGroup = new QActionGroup(this);
    for (int i = 0; i < order.size(); ++i) {
        auto *action = orderGroup->addAction(order.at(i));
        action->setCheckable(true);
        arrangeMenu->addAction(action);
        connect(action, &QAction::triggered, this, [this, i] {
            const auto *header = active->details->header();
            const bool descending = header->sortIndicatorSection() == i && header->sortIndicatorOrder() == Qt::AscendingOrder;
            active->details->sortByColumn(i, descending ? Qt::DescendingOrder : Qt::AscendingOrder);
        });
    }
    connect(arrangeMenu, &QMenu::aboutToShow, this, [this, orderGroup] {
        if (auto *action = orderGroup->actions().value(active->details->header()->sortIndicatorSection()))
            action->setChecked(true);
    });
    viewMenu->addSeparator();
    viewMenu->addMenu(arrangeMenu);
    viewMenu->addMenu(layoutMenu);
    auto *go = viewMenuBar->addMenu(tr("&Go To"));
    go->addActions({back, forward, parentFolder});
    go->addSeparator();
    go->addAction(art("computer"), locationName(computer), this, [this] { navigate({computer}); });
    go->addAction(art("home"), locationName(QDir::homePath()).replace("&", "&&"), this, [this] { navigate({QDir::homePath()}); });
    go->addAction(art("trash"), locationName(recycleBin), this, [this] { navigate({recycleBin}); });
    showHidden = command(tr("Show &hidden files and folders"), "", QKeySequence("Ctrl+H"), [this] {
        settings.setValue("hidden", showHidden->isChecked());
        updateTree();
        active->updateColumns();
        for (auto *pane : std::as_const(panes))
            pane->refresh();
    });
    showHidden->setCheckable(true);
    showHidden->setChecked(settings.value("hidden", false).toBool());
    viewMenuBar->addAction(showHidden);
    viewMenu->addActions({showHidden, toggleSidebar});
    viewMenuBar->addAction(command(tr("&Refresh"), "", QKeySequence("F5"), [this] { updateDrives(); refresh(); }));
    connect(bookmarks, &QMenu::aboutToShow, this, [this, bookmarks] { favorites(bookmarks); });
    tools->addAction(search);
    tools->addAction(art("network-places"), tr("Connect to Server…"), this, &Explorer::connectServer);
    tools->addActions({archives, createArchiveAction, extractHereAction, extractAction});
    buildPrivacyMenu(tools);
    tools->addActions({compressAction, formatConverter, imageUpload});
    sendFiles = command("LocalSend", "networkdrive", {}, [this] {
        const auto paths = current.folder() ? selectedPaths() : QStringList{};
        LocalSend::show(this, paths);
    });
    manageSync = command("Syncthing", "shared", {}, [this] {
        const auto items = selected();
        const auto path = items.size() == 1 && items.first().file.isDir() ? items.first().path()
                           : current.folder() ? current.path : QDir::homePath();
        showSyncthing(this, path);
    });
    manageSync->setToolTip(tr("Syncthing Manager"));
    diskTree = command("DiskTree", "drive", {}, [this] { showDiskTree(analysisPath()); });
    diskTree->setToolTip(tr("Analyze disk usage with DiskTree"));
    moleMenu = buildMoleMenu();
    mole = command("Mole", "settings", {}, [this] {
        if (!requireComponent(this, Component::Mole))
            return;
        auto *button = toolbar->findChild<QToolButton *>("mole");
        if (button->isVisible())
            moleMenu->popup(button->mapToGlobal(QPoint(0, button->height())));
        else
            moleMenu->popup(QCursor::pos());
    });
    tools->addActions({sendFiles, manageSync, diskTree});
    auto *folderOptions = tools->addAction(art("settings"), tr("Folder &Options…"), this, &Explorer::options);
    connect(tools, &QMenu::aboutToShow, this, [this, tools, folderOptions] {
        tools->removeAction(mole);
        tools->removeAction(moleMenu->menuAction());
        tools->insertAction(folderOptions, moleMenuEntry());
    });
    help->addAction(command(tr("Keyboard Shortcuts"), "help", QKeySequence("F1"), [this] { shortcuts(); }));
    help->addAction(tr("About My Computer"), this, [this] {
        QMessageBox::about(this, tr("About My Computer"), tr("My Computer\nWindows XP Luna for Omarchy"));
    });

    for (int direction : {-1, 1}) {
        const auto key = direction < 0 ? QKeySequence("Ctrl+Shift+Tab") : QKeySequence("Ctrl+Tab");
        new QShortcut(key, this, [this, direction] {
            tabBar->setCurrentIndex((activeTab + direction + tabs.size()) % tabs.size());
        });
    }
    new QShortcut(QKeySequence("Ctrl+K"), this, [this] {
        filter->setFocus();
        filter->selectAll();
    });
    for (const auto &key : {"Ctrl+L", "Alt+D"})
        new QShortcut(QKeySequence(key), this, [this] {
            toggleAddress->setChecked(true);
            pathEdit->editPath();
        });
    new QShortcut(QKeySequence("F4"), this, [this] {
        toggleAddress->setChecked(true);
        address->showPopup();
    });
    for (const auto &key : {"F3", "Ctrl+F"})
        new QShortcut(QKeySequence(key), this, [this] { setPane(Search); });
    new QShortcut(QKeySequence("Ctrl+R"), this, [this] { updateDrives(); refresh(); });
    new QShortcut(QKeySequence("Shift+Delete"), this, [this] {
        if (deleteAction->isEnabled())
            remove(true);
    });
    new QShortcut(QKeySequence("Ctrl+Q"), this, [this] { close(); });
}

static QStringList localPaths(const QMimeData *mime) {
    QStringList paths;
    auto urls = mime->urls();
    if (urls.isEmpty()) {
        const auto lines = mime->data("x-special/gnome-copied-files").split('\n');
        for (const auto &line : lines.mid(1))
            urls.append(QUrl::fromEncoded(line.trimmed()));
    }
    for (const auto &url : urls)
        if (url.isLocalFile() && (url.host().isEmpty() || url.host() == "localhost"))
            paths.append(QDir::cleanPath(url.toLocalFile()));
    paths.removeDuplicates();
    return paths;
}

static bool isCut(const QMimeData *mime) {
    return mime->data("application/x-kde-cutselection") == "1" ||
           mime->data("x-special/gnome-copied-files").startsWith("cut\n");
}

// A Wayland background seat delivers keys to the last focused child,
// but Qt skips WindowShortcut dispatch without an active window.
static bool backgroundKey(const QWidget *window, const QKeyEvent *event) {
    return !window->isActiveWindow() && !event->isAutoRepeat()
           && !QApplication::activePopupWidget() && !QApplication::activeModalWidget();
}

void Explorer::keyPressEvent(QKeyEvent *event) {
    // Use this window's bindings only for keys its children let bubble up.
    if (backgroundKey(this, event)) {
        const QKeySequence key(event->keyCombination());
        for (auto *shortcut : findChildren<QShortcut *>(Qt::FindDirectChildrenOnly)) {
            if (shortcut->isEnabled() && shortcut->context() == Qt::WindowShortcut
                    && shortcut->keys().contains(key)) {
                shortcut->activated();
                return;
            }
        }
    }
    QWidget::keyPressEvent(event);
}

bool Explorer::eventFilter(QObject *object, QEvent *event) {
    if (object == toolbar && event->type() == QEvent::Resize)
        fitToolbar();
    if (object == addressBar && event->type() == QEvent::Resize)
        addressBar->findChild<QToolButton *>("go")->setVisible(addressBar->width() >= 370);
    if (object == fileBar && event->type() == QEvent::Resize)
        fitFileBar();
    if (object == status && event->type() == QEvent::Resize)
        fitStatus();
    if (event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent *>(event);
        if (object == filter && key->modifiers() == Qt::NoModifier) {
            if (key->key() == Qt::Key_Escape) {
                filter->clear();
                view()->setFocus();
                return true;
            }
            if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter || key->key() == Qt::Key_Down) {
                if (active->catalog->rowCount()) {
                    if (!view()->selectionModel()->hasSelection())
                        view()->setCurrentIndex(active->catalog->index(0, 0));
                    view()->setFocus();
                }
                return true;
            }
        }
        // Return commits an inline rename on the next event-loop turn.
        // Do not open the old path while the editor is still submitting.
        if (object == view() && qobject_cast<QLineEdit *>(focusWidget()) && view()->isAncestorOf(focusWidget()))
            return QWidget::eventFilter(object, event);
        // Item views take priority over window clipboard shortcuts.
        // Keep plain text editing local to the address and rename fields.
        if (object == view()) {
            // Item views consume arrows even with Alt held. Resolve enabled
            // file actions here, before the view handles them as selection.
            if (backgroundKey(this, key)) {
                const QKeySequence sequence(key->keyCombination());
                for (auto *action : actions()) {
                    if (action->isEnabled() && action->isVisible() && action->shortcutContext() == Qt::WindowShortcut
                            && action->shortcuts().contains(sequence)) {
                        action->trigger();
                        return true;
                    }
                }
            }
            if (key->matches(QKeySequence::Copy) || key->matches(QKeySequence::Cut)) {
                copy(key->matches(QKeySequence::Cut));
                return true;
            }
            if (key->matches(QKeySequence::Paste)) {
                paste();
                return true;
            }
        }
        if (object == address || object == pathEdit) {
            if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
                addressEntered();
                return true;
            }
            if (key->key() == Qt::Key_Escape) {
                updateAddress();
                view()->setFocus();
                return true;
            }
        }
        if (object == view() && key->modifiers() == Qt::NoModifier) {
            switch (key->key()) {
            case Qt::Key_Slash:
                filter->setFocus();
                filter->selectAll();
                return true;
            case Qt::Key_Space:
                if (!key->isAutoRepeat())
                    previewSelected();
                return true;
            case Qt::Key_Enter:
            case Qt::Key_Return:
                if (current.path == recycleBin)
                    properties();
                else
                    openSelected();
                return true;
            case Qt::Key_Backspace: up(); return true;
            case Qt::Key_Left:
                if (active->inColumns()) {
                    if (!key->isAutoRepeat() && !active->parentColumn.isEmpty())
                        navigate({active->parentColumn}, -1, current.path);
                    return true;
                }
                break;
            case Qt::Key_Right:
                if (active->inColumns()) {
                    if (!key->isAutoRepeat())
                        active->browseColumn(view()->currentIndex());
                    return true;
                }
                break;
            case Qt::Key_Escape:
                if (cancelSearch())
                    return true;
                if (!filter->text().isEmpty())
                    filter->clear();
                else
                    view()->clearSelection();
                return true;
            }
        }
    }
    if (event->type() == QEvent::MouseButtonPress) {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        const auto button = mouse->button();
        if (button == Qt::MiddleButton) {
            const auto point = mouse->position().toPoint();
            if (object == tabBar) {
                closeTab(tabBar->tabAt(point));
                return true;
            }
            if (object == view()->viewport() && current.path != recycleBin) {
                const auto index = view()->indexAt(point);
                if (index.isValid() && active->catalog->at(index.row()).file.isDir()) {
                    openTab(active->catalog->at(index.row()).path());
                    return true;
                }
            }
            if (object == tree->viewport() && tree->indexAt(point).isValid()) {
                openTab(directories->filePath(tree->indexAt(point)));
                return true;
            }
            const auto path = object->property("locationPath").toString();
            if (!path.isEmpty()) {
                openTab(path);
                return true;
            }
        }
        if (button == Qt::BackButton || button == Qt::ForwardButton) {
            travel(button == Qt::BackButton ? -1 : 1);
            return true;
        }
    }
    if (event->type() == QEvent::DragLeave)
        dropIndicator->hide();
    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove || event->type() == QEvent::Drop)
        return fileDrop(static_cast<QWidget *>(object), static_cast<QDropEvent *>(event));
    return QWidget::eventFilter(object, event);
}

bool Explorer::fileDrop(QWidget *area, QDropEvent *drop, FilePane *pane) {
    const bool dropping = drop->type() == QEvent::Drop;
    if (!drop->mimeData()->hasUrls() || busy) {
        dropIndicator->hide();
        return false;
    }
    const auto point = drop->position().toPoint();
    QRect highlight;
    QString target;
    if (area == tabBar) {
        const int index = tabBar->tabAt(point);
        if (index >= 0) {
            const auto &location = tabs[index].page().place().location;
            if (location.folder() && !location.searching()) {
                target = location.path;
                highlight = tabBar->tabRect(index);
            }
        }
    } else if (area == tree->viewport()) {
        const auto index = tree->indexAt(point);
        if (index.isValid()) {
            target = directories->filePath(index);
            highlight = tree->visualRect(index);
        }
    } else if (pane) {
        const auto &location = pane->location();
        auto *dest = pane->view();
        const auto index = area == dest->viewport() ? dest->indexAt(point) : QModelIndex();
        if (index.isValid() && pane->catalog->at(index.row()).file.isDir() && location.path != recycleBin) {
            target = pane->catalog->at(index.row()).path();
            highlight = dest->visualRect(index);
            if (dest == pane->details) {
                highlight.setLeft(0);
                highlight.setWidth(area->width());
            }
        } else if (location.folder() && !location.searching()) {
            target = location.path;
            if (panes.size() > 1)
                highlight = area->rect();
        }
    } else {
        target = area->property("locationPath").toString();
        highlight = area->rect();
    }
    if (dropping || target.isEmpty() || !highlight.isValid()) {
        dropIndicator->hide();
    } else {
        highlight = highlight.intersected(area->rect());
        dropIndicator->setGeometry(QRect(area->mapTo(this, highlight.topLeft()), highlight.size()));
        dropIndicator->raise();
        dropIndicator->show();
    }
    if (target.isEmpty()) {
        // Entering over a gap must still allow moving onto a folder or tab.
        if (drop->type() == QEvent::DragEnter && (area == tabBar || area == tree->viewport() || pane)) {
            drop->acceptProposedAction();
            return true;
        }
        return false;
    }
    Qt::DropAction action = Qt::CopyAction;
    if (drop->modifiers().testFlag(Qt::AltModifier) ||
        drop->modifiers().testFlags(Qt::ControlModifier | Qt::ShiftModifier))
        action = Qt::LinkAction;
    else if (drop->modifiers().testFlag(Qt::ShiftModifier) ||
             (drop->source() && !drop->modifiers().testFlag(Qt::ControlModifier)))
        action = Qt::MoveAction;
    if (!drop->possibleActions().testFlag(action))
        action = drop->proposedAction();
    drop->setDropAction(action);
    drop->accept();
    if (dropping) {
        const auto operation = action == Qt::LinkAction ? Action::Link : action == Qt::MoveAction ? Action::Move : Action::Copy;
        transfer(localPaths(drop->mimeData()), target, operation);
    }
    return true;
}

void Explorer::contextMenu(QAbstractItemView *source, const QPoint &point) {
    const auto index = source->indexAt(point);
    const bool trash = current.path == recycleBin;
    QMenu menu(this);
    if (index.isValid()) {
        const auto entry = active->catalog->at(index.row());
        if (!source->selectionModel()->isSelected(index.siblingAtColumn(0)))
            source->setCurrentIndex(index.siblingAtColumn(0));
        updateSelection();
        if (trash) {
            menu.addAction(restoreAction);
        } else {
            menu.addAction(openAction);
            menu.setDefaultAction(openAction);
            if (quickView->isEnabled())
                menu.addAction(quickView);
            if (current.folder() && entry.file.isFile()) {
                const auto entries = selected();
                if (std::ranges::all_of(entries, [](const Entry &item) { return item.file.isFile(); })) {
                    menu.addActions({imageUpload, compressAction});
                    if (std::ranges::any_of(entries, [](const Entry &item) {
                            return Conversion::kind(item.path()) != Conversion::Kind::Other;
                        }))
                        menu.addAction(formatConverter);
                }
            }
            if (entry.file.isDir() && !entry.disk()) {
                menu.addAction(tr("Open in New Tab"), this, [this, entry] { openTab(entry.path()); });
                menu.addAction(tr("Open in New Window"), this, [this, entry] { newWindow(entry.path()); });
            } else if (entry.file.isFile() && selected().size() == 1)
                menu.addAction(tr("Open &With…"), this, [this, entry] { openWith(entry.path()); });
            if ((entry.disk() || entry.file.isDir()) && selected().size() == 1)
                menu.addActions({diskTree, moleMenuEntry()});
            if (current.folder() || entry.disk())
                menu.addMenu(privacyMenu);
            if (current.searching())
                menu.addAction(tr("Open Containing Folder"), this, [this, entry] {
                    navigate({entry.file.path()}, -1, entry.path());
                });
            if (current.folder()) {
                if (entry.file.isDir() && selected().size() == 1)
                    menu.addAction(art("shared"), tr("Syncthing Manager"), this,
                                   [this, entry] { showSyncthing(this, entry.path()); });
                menu.addSeparator();
                if (extractAction->isEnabled()) {
                    menu.addAction(art("archive"), tr("Extract Files…"), this,
                                   [this] { perform(ArchiveDialog::extractTo(this, selectedPaths())); });
                    menu.addActions({extractHereAction, extractAction});
                    menu.addAction(art("properties"), tr("Test Archive"), this,
                                   [this] { ArchiveDialog::test(this, selectedPaths()); });
                }
                menu.addAction(createArchiveAction);
                for (const auto &extension : {QString(".zip"), QString(".7z")}) {
                    const auto name = QFileInfo(ArchiveDialog::quick(selectedPaths(), extension).to).fileName();
                    const auto label = fontMetrics().elidedText(name, Qt::ElideMiddle, 220).replace("&", "&&");
                    menu.addAction(art("archive"), tr("Add to “%1”").arg(label), this,
                                   [this, extension] { createArchive(extension); });
                }
                auto *send = menu.addMenu(tr("Se&nd To"));
                if (entry.file.isFile() || entry.file.isDir())
                    send->addAction(sendFiles);
                const auto desktop = QDir::home().filePath("Desktop");
                send->addAction(art("desktop"), tr("%1 (create shortcut)").arg(locationName(desktop)), this,
                                [this, desktop] { transfer(selectedPaths(), desktop, Action::Link); });
                send->addAction(art("archive"), tr("Compressed (zipped) Folder"), this, [this] {
                    createArchive(".zip");
                });
                for (const auto &drive : std::as_const(disks)) {
                    // Encrypted destinations require a pinned mount. Use the
                    // dedicated Add actions instead of a path-only transfer.
                    if (!drive.encryptedDevice.isEmpty())
                        continue;
                    for (const auto &path : drive.mounts)
                        send->addAction(art(drive.icon), drive.name + " " + path, this,
                                        [this, path] { transfer(selectedPaths(), path, Action::Copy); });
                }
                menu.addSeparator();
                menu.addActions({cutAction, copyAction, copyPath});
                if (entry.file.isDir() && pasteAction->isEnabled())
                    menu.addAction(art("paste"), tr("&Paste"), this, [this, entry] {
                        const auto *data = QApplication::clipboard()->mimeData();
                        if (data)
                            transfer(localPaths(data), entry.path(), isCut(data) ? Action::Move : Action::Copy);
                    });
                menu.addSeparator();
                menu.addAction(shortcutAction);
            }
        }
        if (current.path != computer)
            menu.addActions({deleteAction, renameAction});
        menu.addSeparator();
        menu.addAction(propertyAction);
    } else {
        view()->clearSelection();
        updateSelection();
        menu.addMenu(viewMenu);
        menu.addAction(tr("&Refresh"), this, [this] { refresh(); });
        menu.addSeparator();
        if (trash)
            menu.addAction(emptyBinAction);
        else
            menu.addMenu(privacyMenu);
        if (current.folder()) {
            menu.addActions({diskTree, moleMenuEntry()});
            menu.addSeparator();
            menu.addActions({pasteAction, linkAction, undoAction});
            menu.addSeparator();
            menu.addMenu(newMenu);
            menu.addAction(propertyAction);
        }
    }
    menu.exec(source->viewport()->mapToGlobal(point));
}

void Explorer::openWith(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        warning(file.errorString());
        return;
    }
    auto request = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop",
        "/org/freedesktop/portal/desktop", "org.freedesktop.portal.OpenURI", "OpenFile");
    request << QString() << QVariant::fromValue(QDBusUnixFileDescriptor(file.handle()))
            << QVariantMap{{"ask", true}, {"writable", QFileInfo(file).isWritable()}};
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(request), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call] {
        call->deleteLater();
        if (call->isError())
            warning(call->error().message());
    });
}

void Explorer::create(bool folder) {
    if (!current.folder() || current.searching() || busy)
        return;
    const QString base = folder ? tr("New Folder") : tr("New Text Document.txt");
    const auto path = Files::availableName(QDir(current.path).filePath(base));
    perform({{folder ? Action::NewFolder : Action::NewFile, {}, path}});
}

void Explorer::rename(const QString &path, const QString &name) {
    if (!Files::validName(name)) {
        warning(tr("Enter a name without slashes."));
        return;
    }
    perform({{Action::Move, path, QFileInfo(path).dir().filePath(name)}});
}

static void putFilesOnClipboard(const QStringList &paths, bool cut) {
    auto *mime = new QMimeData;
    QList<QUrl> urls;
    QByteArray data(cut ? "cut" : "copy");
    for (const auto &path : paths) {
        urls.append(QUrl::fromLocalFile(path));
        data += '\n' + urls.last().toEncoded();
    }
    mime->setUrls(urls);
    mime->setData("x-special/gnome-copied-files", data);
    mime->setData("application/x-kde-cutselection", cut ? "1" : "0");
    QApplication::clipboard()->setMimeData(mime);
}

void Explorer::copy(bool cut) {
    if (!current.folder())
        return;
    const auto paths = selectedPaths();
    if (!paths.isEmpty())
        putFilesOnClipboard(paths, cut);
}

static void removeMovedPaths(const QMimeData *original, const QList<Change> &changes, int completed) {
    auto *clipboard = QApplication::clipboard();
    if (!original || original != clipboard->mimeData() || !completed || !isCut(original))
        return;
    QSet<QString> moved;
    for (int i = 0; i < completed; ++i)
        moved.insert(changes.at(i).from);
    auto remaining = localPaths(original);
    if (!remaining.removeIf([&](const QString &path) { return moved.contains(path); }))
        return;
    if (remaining.isEmpty())
        clipboard->clear();
    else
        putFilesOnClipboard(remaining, true);
}

void Explorer::paste(bool link) {
    const auto *mime = QApplication::clipboard()->mimeData();
    if (!mime || !current.folder() || current.searching() || busy)
        return;
    transfer(localPaths(mime), current.path, link ? Action::Link : isCut(mime) ? Action::Move : Action::Copy);
}

void Explorer::copyTo(bool moving) {
    QDialog dialog(this);
    dialog.setWindowTitle(moving ? tr("Move Items") : tr("Copy Items"));
    auto *body = K1::dialogLayout(&dialog);
    auto *layout = K1::controlGroup(body);
    layout->addWidget(new QLabel(tr("Select a destination folder.")));
    auto *picker = new FolderTree(directories);
    picker->setCurrentIndex(directories->index(current.path));
    layout->addWidget(picker);
    auto *input = new QLineEdit(current.path);
    input->setAccessibleName(tr("Destination"));
    const auto chooseFolder = [this, input](const QModelIndex &index) {
        if (index.isValid())
            input->setText(directories->filePath(index));
    };
    connect(picker->selectionModel(), &QItemSelectionModel::selectionChanged, &dialog,
            [chooseFolder](const QItemSelection &selected) {
                if (!selected.isEmpty())
                    chooseFolder(selected.first().topLeft());
            });
    connect(picker, &QTreeView::clicked, &dialog, chooseFolder);
    layout->addWidget(input);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    body->addWidget(buttons);
    resizeForScreen(&dialog, {350, 400});
    if (dialog.exec())
        transfer(selectedPaths(), input->text(), moving ? Action::Move : Action::Copy);
}

int Explorer::runPrivacy(Privacy::Action action, const QString &folder, const QStringList &paths) {
    auto target = Privacy::show(nullptr, action, folder, paths);
    if (target.folder.isEmpty())
        return 0;
    auto *window = new Explorer(target.folder);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->show();
    window->useVolume(target);
    target.directory.reset();
    return QApplication::exec();
}

void Explorer::managePrivacy(Privacy::Action action, const QStringList &paths) {
    if (busy)
        return;
    const auto folder = current.folder() ? current.path : QDir::homePath();
    useVolume(Privacy::show(this, action, folder, paths));
    updateDrives();
}

void Explorer::useVolume(const Files::MountedDestination &target) {
    if (target.folder.isEmpty())
        return;
    if (current.path != target.folder || current.searching())
        navigate({target.folder});
    if (!target.sources.isEmpty())
        transfer(target.sources, target.folder, Action::Copy, &target);
}

void Explorer::transfer(const QStringList &paths, const QString &target, Action action,
                        const Files::MountedDestination *volume) {
    if (!QFileInfo(target).isDir()) {
        warning(tr("Invalid destination."));
        return;
    }
    QList<Change> changes;
    QStringList reserved;
    for (qsizetype index = 0; index < paths.size(); ++index) {
        const auto &path = paths.at(index);
        const QFileInfo source(path);
        const auto expected = volume ? volume->identities.at(index) : QByteArray();
        if (volume && (expected.isEmpty() || expected != Files::identity(path))) {
            warning(tr("This item has changed since the operation."));
            return;
        }
        QByteArray replacement;
        QString dest = QDir(target).filePath(source.fileName());
        if (action == Action::Link)
            dest = QDir(target).filePath(tr("Shortcut to %1").arg(source.fileName()));
        if (dest == path && action == Action::Move)
            continue;
        if (dest != path && action != Action::Link && (Files::exists(dest) || reserved.contains(dest))) {
            QMessageBox box(QMessageBox::Question, tr("Confirm File Transfer"),
                            tr("%1 already exists.").arg(dest), QMessageBox::Cancel, this);
            box.setTextFormat(Qt::PlainText);
            auto *both = box.addButton(tr("Keep Both"), QMessageBox::AcceptRole);
            auto *skip = box.addButton(tr("Skip"), QMessageBox::ActionRole);
            QPushButton *replace = nullptr;
            const auto original = Files::identity(dest);
            if (!volume && !original.isEmpty() && !reserved.contains(dest) && !QFileInfo(dest).isDir() && !source.isDir()
                && original != Files::identity(path))
                replace = box.addButton(tr("Replace"), QMessageBox::DestructiveRole);
            box.setDefaultButton(both);
            playSound("dialog-question");
            box.exec();
            if (box.clickedButton() == skip)
                continue;
            if (replace && box.clickedButton() == replace)
                replacement = original;
            else if (box.clickedButton() != both)
                return;
            else
                dest = Files::availableName(dest, reserved);
        } else {
            dest = Files::availableName(dest, reserved);
        }
        reserved.append(dest);
        changes.append({action, path, dest, expected, replacement});
        if (volume)
            changes.last().directory = volume->directory;
    }
    perform(changes);
}

void Explorer::remove(bool permanently) {
    const auto paths = selectedPaths();
    if (paths.isEmpty() || current.path == computer)
        return;
    permanently |= current.path == recycleBin;
    const auto changes = confirmDelete(this, paths, permanently);
    if (!changes.isEmpty())
        perform(changes);
}

QList<Change> confirmDelete(QWidget *parent, const QStringList &paths, bool permanently) {
    QList<Change> changes;
    for (const auto &path : paths) {
        const auto stamp = Files::identity(path);
        if (stamp.isEmpty()) {
            QMessageBox::warning(parent, QObject::tr("Confirm Delete"), QObject::tr("The source no longer exists."));
            return {};
        }
        changes.append({permanently ? Action::Erase : Action::Trash, path, {}, stamp});
    }
    const auto question = permanently ? QObject::tr("Permanently delete %1?")
                                      : QObject::tr("Move %1 to the Recycle Bin?");
    QMessageBox box(QMessageBox::Question, QObject::tr("Confirm Delete"), question.arg(itemCount(paths.size())),
                    QMessageBox::Yes | QMessageBox::No, parent);
    box.setTextFormat(Qt::PlainText);
    if (paths.size() == 1)
        box.setInformativeText(paths.first());
    else
        box.setDetailedText(paths.join('\n'));
    box.setDefaultButton(QMessageBox::No);
    playSound("dialog-question");
    return box.exec() == QMessageBox::Yes ? changes : QList<Change>{};
}

void Explorer::restore() {
    QList<Change> changes;
    for (const auto &entry : selected()) {
        if (entry.original.isEmpty()) {
            warning(tr("The original location is unknown."));
            return;
        }
        changes.append({Action::Restore, entry.path(), entry.original});
    }
    perform(changes);
}

static bool affectsSearch(const Location &search, const QList<Change> &changes, const Files::Result &result) {
    const auto prefix = search.path == "/" ? search.path : search.path + "/";
    const auto includes = [&](const QString &path) {
        return search.recursive ? path.startsWith(prefix) : QFileInfo(path).absolutePath() == search.path;
    };
    if (std::ranges::any_of(result.created, includes))
        return true;
    // A move or deletion can remove matches even if nothing was created here.
    for (int i = 0; i < result.completed; ++i) {
        const auto &change = changes.at(i);
        if ((change.action == Action::Move || change.action == Action::Restore ||
             change.action == Action::Trash || change.action == Action::Erase) && includes(change.from))
            return true;
    }
    return false;
}

void Explorer::perform(const QList<Change> &changes, bool undoing, std::function<void()> finished) {
    if (busy || changes.isEmpty())
        return;
    busy = true;
    updateSelection();
    const bool singleArchive = changes.size() == 1 && changes.first().isArchive();
    const auto origin = locationRevision;
    auto *progress = new FileProgress(this, changes);
    auto *task = &progress->job;
    QPointer<const QMimeData> clipboard;
    if (!undoing && changes.first().action == Action::Move)
        clipboard = QApplication::clipboard()->mimeData();
    connect(task, &QFutureWatcherBase::finished, this, [=, this] {
        busy = false;
        if (progress->isVisible()) {
            progress->hide();
            activateWindow();
        }
        progress->deleteLater();
        Files::Result result;
        if (!task->isCanceled()) {
            result = task->result();
            if (undoing) {
                undoStack.last().remove(0, result.completed);
                if (undoStack.last().isEmpty())
                    undoStack.removeLast();
                if (!result.restored.isEmpty()) {
                    for (auto &step : undoStack)
                        for (auto &change : step)
                            change.expected = result.restored.value(change.expected, change.expected);
                }
            } else if (!result.undo.isEmpty()) {
                undoStack.append(result.undo);
                if (undoStack.size() > 32)
                    undoStack.removeFirst();
            }
            if (origin == locationRevision && !active->searchStopped()) {
                auto &pendingSelection = page().place().pendingSelection;
                pendingSelection = result.created;
                if (result.error.isEmpty() && (changes.first().action == Action::NewFolder ||
                                               changes.first().action == Action::NewFile))
                    active->pendingEdit = changes.first().to;
                // Keep the source selection and scroll position on a copy to
                // another folder, including drops on an inactive tab.
                if (!singleArchive && !current.searching())
                    pendingSelection.removeIf([this](const QString &path) {
                        return QFileInfo(path).absolutePath() != current.path;
                    });
            }
            if (clipboard)
                removeMovedPaths(clipboard, changes, result.completed);
            if (!result.error.isEmpty()) {
                if (result.passwordRequired) {
                    auto retry = changes.mid(result.completed);
                    if (!retry.isEmpty() && ArchiveDialog::askPassword(this, retry.first())) {
                        perform(retry, false, finished);
                        return;
                    }
                } else
                    warning(result.error);
            }
        }
        // FUSE and network filesystems may not publish directory changes.
        // Refresh both ends of a transfer, even after switching panes.
        QSet<QString> touched;
        for (const auto &change : changes) {
            if (!change.from.isEmpty())
                touched.insert(QFileInfo(change.from).absolutePath());
            if (!change.to.isEmpty())
                touched.insert(QFileInfo(change.to).absolutePath());
        }
        for (auto *pane : std::as_const(panes)) {
            if (pane == active && origin == locationRevision)
                continue;
            const auto &where = pane->location();
            if (where.searching() ? affectsSearch(where, changes, result) : touched.contains(where.path))
                pane->reload.start();
        }

        auto &pendingSelection = page().place().pendingSelection;
        if (origin != locationRevision || active->searchStopped()) {
            updateSelection();
        } else if (singleArchive && !pendingSelection.isEmpty() &&
                   QFileInfo(pendingSelection.first()).absolutePath() != current.path) {
            const auto created = std::exchange(pendingSelection, {});
            navigate({QFileInfo(created.first()).absolutePath()}, -1, created.first());
            page().place().pendingSelection = created;
        } else {
            refresh();
        }
        if (finished)
            finished();
    });
    progress->start();
}

void Explorer::undo() {
    if (!undoStack.isEmpty())
        perform(undoStack.last(), true);
}

void Explorer::favorites(QMenu *menu) {
    menu->clear();
    const auto saved = favoritePaths();
    menu->addAction(art("add"), tr("&Add to Favorites"), this, [this] {
        auto paths = favoritePaths();
        if (!paths.contains(current.path))
            saveFavorites(paths + QStringList{current.path});
    })->setEnabled(current.folder() && !saved.contains(current.path));
    auto *organize = menu->addMenu(art("favorite"), tr("Remove from Favorites"));
    organize->setEnabled(!saved.isEmpty());
    menu->addSeparator();
    const auto placeIcons = folderIcons();
    for (const auto &path : saved) {
        const QString label = locationName(path).replace("&", "&&");
        const auto icon = art(locationIcon(path, placeIcons));
        menu->addAction(icon, label, this, [this, path] { navigate({path}); })->setToolTip(path);
        organize->addAction(icon, label, this, [this, path] {
            auto entries = favoritePaths();
            entries.removeAll(path);
            saveFavorites(entries);
        });
    }
}

static QPixmap driveUsage(const Entry &drive) {
    const int side = 2 * K1::touch;
    const int weight = K1::inset;
    QPixmap chart(side * 2, side * 2);
    chart.setDevicePixelRatio(2);
    chart.fill(Qt::transparent);
    QPainter painter(&chart);
    painter.setRenderHint(QPainter::Antialiasing);
    const qreal used = drive.size > 0 ? qBound(0.0, 1.0 - double(drive.free) / drive.size, 1.0) : 0;
    const QRect ring(weight, weight, side - 2 * weight, side - 2 * weight);
    painter.setPen(QPen(QColor(K1::line), weight));
    painter.drawEllipse(ring);
    painter.setPen(QPen(QColor(K1::accent), weight, Qt::SolidLine, Qt::FlatCap));
    painter.drawArc(ring, 90 * 16, -qRound(used * 360 * 16));
    painter.setFont(K1::monoFont(K1::small));
    painter.setPen(QColor(K1::ink));
    painter.drawText(ring, Qt::AlignCenter, QLocale().toString(qRound(used * 100)) + QLocale().percent());
    return chart;
}

void Explorer::properties() {
    auto entries = selected();
    if (entries.isEmpty() && current.folder())
        entries.append({QFileInfo(current.path), locationName(current.path), locationIcon(current.path), tr("File Folder"), {}, {}});
    showFileProperties(this, entries);
}

void measureFiles(QPromise<FileTotals> &job, const QList<Entry> &entries) {
    FileTotals totals;
    QSet<QPair<quint64, quint64>> links;
    QElapsedTimer update;
    update.start();
    auto count = [&](const QString &path) {
        struct stat info;
        if (::lstat(QFile::encodeName(path), &info) != 0)
            return;
        if (S_ISDIR(info.st_mode)) {
            ++totals.folders;
            return;
        }
        ++totals.files;
        if (!S_ISREG(info.st_mode) && !S_ISLNK(info.st_mode))
            return;
        totals.bytes += info.st_size;
        totals.largestFile = std::max<qint64>(totals.largestFile, info.st_size);
        // Each hard link is a separate name, but shares its disk blocks.
        if (info.st_nlink > 1) {
            const QPair<quint64, quint64> key{info.st_dev, info.st_ino};
            if (links.contains(key))
                return;
            links.insert(key);
        }
        totals.allocated += info.st_blocks * 512;
    };
    for (const auto &entry : entries) {
        if (job.isCanceled())
            return;
        const bool folder = !entry.file.isSymLink() && entry.file.isDir();
        if (!folder || entries.size() > 1)
            count(entry.path());
        if (folder) {
            using Flag = QDirListing::IteratorFlag;
            for (const auto &item : QDirListing(entry.path(), Flag::Recursive | Flag::IncludeHidden
                                                | Flag::IncludeBrokenSymlinks)) {
                if (job.isCanceled())
                    return;
                count(item.filePath());
                if (update.elapsed() >= 200) {
                    job.addResult(totals);
                    update.restart();
                }
            }
        } else if (entries.size() == 1 && entry.icon == "image" && entry.file.isFile()) {
            QImageReader image(entry.path());
            totals.dimensions = image.size();
            if (image.transformation() & QImageIOHandler::TransformationRotate90)
                totals.dimensions.transpose();
        }
    }
    job.addResult(totals);
}

static QString exactSize(qint64 bytes) {
    if (bytes < 1024)
        return prettySize(bytes);
    const auto text = bytes == 1 ? QObject::tr("%1 (%2 byte)") : QObject::tr("%1 (%2 bytes)");
    return text.arg(prettySize(bytes), QLocale().toString(bytes));
}

void showFileProperties(QWidget *parent, const QList<Entry> &entries) {
    if (entries.isEmpty())
        return;
    const auto &entry = entries.first();
    QDialog dialog(parent);
    dialog.setWindowIcon(fileIcon(entry));
    dialog.setWindowTitle(QObject::tr("%1 Properties").arg(entries.size() == 1 ? entry.name : QObject::tr("Multiple Items")));
    auto *layout = K1::toolLayout(&dialog);
    auto *tabs = K1::pages();
    auto *page = new QWidget;
    auto *form = new QFormLayout(page);
    form->setVerticalSpacing(K1::gap);
    form->setContentsMargins(K1::group, K1::group, K1::group, K1::group);
    auto *icon = new QLabel;
    icon->setPixmap(fileIcon(entry).pixmap(32));
    auto row = [form](const QString &label, const QString &value) {
        auto *field = new QLabel;
        field->setTextFormat(Qt::PlainText);
        field->setTextInteractionFlags(Qt::TextSelectableByMouse);
        field->setWordWrap(true);
        field->setText(value);
        form->addRow(label, field);
        return field;
    };
    auto *name = new QLineEdit(entries.size() == 1 ? entry.name : objectCount(entries.size()));
    name->setAccessibleName(QObject::tr("Name"));
    name->setReadOnly(true);
    form->addRow(icon, name);
    const bool drive = entries.size() == 1 && entry.disk();
    if (entries.size() == 1 && !drive) {
        row(QObject::tr("Type"), entry.type);
        row(QObject::tr("Location"), entry.path());
        if (!entry.original.isEmpty())
            row(QObject::tr("Original Location"), entry.original);
        if (entry.file.isSymLink())
            row(QObject::tr("Target"), entry.file.symLinkTarget());
        row(QObject::tr("Owner"), entry.file.owner());
        row(QObject::tr("Created"), QLocale().toString(entry.file.birthTime(), QLocale::ShortFormat));
        row(QObject::tr("Date Modified"), QLocale().toString(entry.file.lastModified(), QLocale::ShortFormat));
        row(QObject::tr("Accessed"), QLocale().toString(entry.file.lastRead(), QLocale::ShortFormat));
    }
    if (drive) {
        row(QObject::tr("Device"), entry.path());
        row(QObject::tr("Capacity"), prettySize(entry.capacity));
        row(QObject::tr("Mount point"), entry.mounts.isEmpty() ? QObject::tr("Not mounted") : entry.mounts.join("\n"));
    }
    if (drive && entry.free >= 0) {
        row(QObject::tr("File system"), entry.type);
        auto usage = [form](const QString &label, qint64 bytes, const QColor &color) {
            auto *key = new QWidget;
            auto *legend = new QHBoxLayout(key);
            legend->setContentsMargins(0, 0, 0, 0);
            legend->setSpacing(K1::gap);
            QPixmap square(K1::inset, K1::inset);
            square.fill(color);
            auto *swatch = new QLabel;
            swatch->setPixmap(square);
            legend->addWidget(swatch);
            legend->addWidget(new QLabel(label));
            form->addRow(key, new QLabel(prettySize(bytes)));
        };
        usage(QObject::tr("Used space"), entry.size - entry.free, K1::accent);
        usage(QObject::tr("Free space"), entry.free, K1::line);
        row(QObject::tr("Total Size: %1").arg(prettySize(entry.size)), entry.mounts.first());
        auto *chart = new QLabel;
        chart->setPixmap(driveUsage(entry));
        chart->setAlignment(Qt::AlignCenter);
        form->addRow(chart);
    } else if (!drive) {
        const auto calculating = QObject::tr("Calculating…");
        auto *size = row(QObject::tr("Size"), calculating);
        auto *allocated = row(QObject::tr("Size on disk"), calculating);
        QLabel *contents = nullptr;
        if (entries.size() > 1 || (!entry.file.isSymLink() && entry.file.isDir()))
            contents = row(QObject::tr("Contains"), calculating);
        auto *job = new QFutureWatcher<FileTotals>(&dialog);
        QObject::connect(job, &QFutureWatcherBase::resultReadyAt, size, [=](int index) {
            if (job->isCanceled())
                return;
            const auto totals = job->resultAt(index);
            size->setText(exactSize(totals.bytes));
            allocated->setText(exactSize(totals.allocated));
            if (contents)
                contents->setText(QObject::tr("%1, %2").arg(fileCount(totals.files), folderCount(totals.folders)));
            if (!totals.dimensions.isEmpty())
                row(QObject::tr("Dimensions"), QString("%1 × %2").arg(totals.dimensions.width()).arg(totals.dimensions.height()));
        });
        job->setFuture(QtConcurrent::run(measureFiles, entries));
        QObject::connect(&dialog, &QDialog::finished, job, &QFutureWatcherBase::cancel);
    }
    tabs->addTab(scrollPage(page), QObject::tr("General"));
    layout->addWidget(tabs);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    K1::footer(layout, tabs)->addWidget(buttons);
    resizeForScreen(&dialog, {386, 385});
    dialog.exec();
}

void Explorer::options() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Folder Options"));
    auto *body = K1::dialogLayout(&dialog);
    auto *layout = K1::controlGroup(body);
    auto *hidden = new QCheckBox(showHidden->text());
    hidden->setChecked(showHidden->isChecked());
    layout->addWidget(hidden);
    auto *side = new QCheckBox(tr("Show common tasks in folders"));
    side->setChecked(settings.value("tasks", true).toBool());
    layout->addWidget(side);
    auto *remember = new QCheckBox(tr("Remember each folder's view settings"));
    remember->setChecked(settings.value("rememberViews", true).toBool());
    layout->addWidget(remember);
    auto *apply = new QCheckBox(tr("Apply the current view to all folders"));
    layout->addWidget(apply);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    body->addWidget(buttons);
    if (dialog.exec()) {
        if (hidden->isChecked() != showHidden->isChecked())
            showHidden->trigger();
        settings.setValue("tasks", side->isChecked());
        toggleSidebar->setChecked(side->isChecked());
        settings.setValue("rememberViews", remember->isChecked());
        if (!remember->isChecked() || apply->isChecked()) {
            settings.setValue("view", int(active->mode));
            settings.remove("folderViews");
        }
        setPane(Tasks);
    }
}

void Explorer::shortcuts() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Keyboard Shortcuts"));
    dialog.setWindowIcon(art("help"));
    auto *layout = K1::toolLayout(&dialog);
    auto *tabs = K1::pages();
    layout->addWidget(tabs, 1);
    for (const auto &[title, rows] : shortcutGroups()) {
        auto *page = new QWidget;
        auto *grid = new QGridLayout(page);
        grid->setContentsMargins(K1::group, K1::group, K1::group, K1::group);
        grid->setHorizontalSpacing(K1::group);
        grid->setVerticalSpacing(K1::gap);
        grid->setColumnStretch(0, 1);
        for (const auto &[action, keys] : rows) {
            const int row = grid->count() / 2;
            auto *label = new QLabel(action);
            label->setWordWrap(true);
            grid->addWidget(label, row, 0);
            auto *key = new QLabel(keys);
            key->setStyleSheet(QString("color: %1; font-weight: bold").arg(K1::link));
            grid->addWidget(key, row, 1, Qt::AlignRight);
        }
        grid->setRowStretch(rows.size(), 1);
        tabs->addTab(scrollPage(page), title);
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    K1::footer(layout, tabs)->addWidget(buttons);
    resizeForScreen(&dialog, {660, 480});
    dialog.exec();
}

QList<Explorer::ShortcutGroup> Explorer::shortcutGroups() {
    return {
        {tr("Navigation"), {
            {tr("Back"), "Alt+Left"}, {tr("Forward"), "Alt+Right"}, {tr("Up"), "Alt+Up / Backspace"},
            {tr("Address Bar"), "Ctrl+L / Alt+D"}, {tr("Search"), "Ctrl+F / F3"},
            {tr("Filter by name"), tr("/ or Ctrl+K")}, {tr("Clear filter"), "Esc"},
            {tr("Folders"), "Ctrl+Shift+E"}, {tr("Show sidebar"), "F9"}, {tr("Menu"), "F10"},
            {tr("Hidden files"), "Ctrl+H"}, {tr("Refresh"), "F5 / Ctrl+R"}
        }},
        {tr("Files and folders"), {
            {tr("Quick View"), tr("Space")}, {tr("New Folder"), "Ctrl+Shift+N"},
            {tr("Rename"), "F2"}, {tr("Select all"), "Ctrl+A"},
            {tr("Cut / Copy / Paste"), "Ctrl+X / Ctrl+C / Ctrl+V"},
            {tr("Copy path"), "Ctrl+Shift+C"}, {tr("Undo"), "Ctrl+Z"},
            {tr("Move to Recycle Bin"), "Delete"}, {tr("Delete permanently"), "Shift+Delete"},
            {tr("Properties"), "Alt+Enter"}
        }},
        {tr("Tabs and windows"), {
            {tr("Next pane"), "F6"}, {tr("Previous pane"), "Shift+F6"},
            {tr("New Tab"), "Ctrl+T"}, {tr("Close tab"), "Ctrl+W"},
            {tr("Reopen Closed Tab"), "Ctrl+Shift+T"}, {tr("Next tab"), "Ctrl+Tab"},
            {tr("Previous tab"), "Ctrl+Shift+Tab"}, {tr("New window"), "Ctrl+N"},
            {tr("Close window"), "Ctrl+Q"}
        }}
    };
}
