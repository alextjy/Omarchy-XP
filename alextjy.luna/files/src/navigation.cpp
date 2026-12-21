#include "explorer.h"

#include <QHeaderView>
#include <QScrollBar>
#include <QSplitter>
#include <QToolButton>

namespace {
bool accessibleFolder(const QString &path) {
    const QFileInfo folder(path);
    return folder.isDir() && folder.isReadable() && folder.isExecutable();
}
}

void Explorer::openTab(const QString &path) {
    if (path != computer && path != recycleBin && !accessibleFolder(path)) {
        warning(tr("Cannot open %1.").arg(path));
        return;
    }
    Tab next;
    next.page().history.append(History{{path}});
    next.page().position = 0;
    tabs.append(std::move(next));
    tabBar->setCurrentIndex(tabBar->addTab(QString()));
}

void Explorer::saveTab() {
    saveForm();
    for (auto *pane : std::as_const(panes))
        pane->savePosition();
    auto *root = qobject_cast<QSplitter *>(paneLayout->itemAt(0)->widget());
    tab().splitters = {root->saveState()};
    for (int i = 0; i < root->count(); ++i)
        if (auto *row = qobject_cast<QSplitter *>(root->widget(i)))
            tab().splitters.append(row->saveState());
}

void Explorer::saveForm() {
    page().pane = Pane(sidebar->currentIndex());
    page().searchForm = {lookIn->text(), pattern->text(), contents->text(), recursive->isChecked()};
}

void Explorer::closeTab(int index) {
    if (index < 0 || index >= tabs.size())
        return;
    if (tabs.size() == 1) {
        close();
        return;
    }
    const bool switching = index == activeTab;
    if (switching)
        saveTab();
    const QSignalBlocker block(tabBar);
    tabBar->removeTab(index);
    closedTabs.append(tabs.takeAt(index));
    if (closedTabs.size() > 10)
        closedTabs.removeFirst();
    reopenTab->setEnabled(true);
    if (switching) {
        activeTab = -1;
        switchTab(tabBar->currentIndex());
    } else {
        activeTab = tabBar->currentIndex();
    }
}

void Explorer::switchTab(int index) {
    if (index < 0 || index == activeTab)
        return;
    if (activeTab >= 0)
        saveTab();
    activeTab = index;
    arrangePanes(true);
}

void Explorer::setGrid(QSize grid) {
    if (tab().grid == grid)
        return;
    saveTab();
    const int count = grid.width() * grid.height();
    // Keep the active location when reducing the number of visible panes.
    if (tab().active >= count) {
        tab().pages.swapItemsAt(0, tab().active);
        panes.swapItemsAt(0, tab().active);
        tab().active = 0;
    }
    while (tab().pages.size() < count) {
        Page next;
        next.history.append(page().place());
        next.position = 0;
        tab().pages.append(std::move(next));
    }
    tab().grid = grid;
    tab().splitters.clear();
    arrangePanes(false);
}

void Explorer::arrangePanes(bool switching) {
    arranging = true;
    const auto grid = tab().grid;
    const int count = grid.width() * grid.height();
    auto *old = paneLayout->itemAt(0)->widget();
    auto splitter = [](Qt::Orientation orientation) {
        auto *split = new QSplitter(orientation);
        split->setChildrenCollapsible(false);
        split->setHandleWidth(4);
        return split;
    };
    auto *root = splitter(grid.height() > 1 ? Qt::Vertical : Qt::Horizontal);
    const int kept = switching ? 0 : panes.size();
    panes.resize(count);
    auto *row = root;
    for (int i = 0; i < count; ++i) {
        if (grid.height() > 1 && grid.width() > 1 && i % grid.width() == 0) {
            row = splitter(Qt::Horizontal);
            root->addWidget(row);
        }
        auto *&pane = panes[i];
        if (!pane)
            pane = new FilePane(this, i);
        pane->index = i;
        row->addWidget(pane);
        pane->header->setVisible(count > 1);
        pane->show();
        if (row != root && row->count() == grid.width() && !row->restoreState(tab().splitters.value(root->count())))
            row->setSizes(QList<int>(grid.width(), 1000));
    }
    active = panes.at(tab().active);
    delete old;
    if (!root->restoreState(tab().splitters.value(0)))
        root->setSizes(QList<int>(root->count(), 1000));
    paneLayout->addWidget(root);
    root->show();
    QStringList missing;
    for (int i = 0; i < count; ++i) {
        if (i >= kept) {
            const auto path = panes.at(i)->restore();
            if (!path.isEmpty() && !missing.contains(path))
                missing.append(path);
        }
        panes.at(i)->updateHeader();
    }
    arranging = false;
    displayActive();
    view()->setFocus();
    if (!missing.isEmpty())
        warning(tr("Cannot open %1.").arg(missing.join('\n')));
}

void Explorer::activatePane(FilePane *pane) {
    if (arranging || pane == active)
        return;
    saveForm();
    active->header->setChecked(false);
    active = pane;
    tab().active = active->index;
    displayActive();
    view()->setFocus();
}

QString Explorer::FilePane::restore() {
    auto &place = page().place();
    QString missing;
    if (place.location.folder() && !accessibleFolder(place.location.path)) {
        missing = place.location.path;
        auto parent = missing;
        while (parent != "/" && !accessibleFolder(parent))
            parent = QFileInfo(parent).absolutePath();
        place = History{{parent}};
        page().searchForm = {};
    }
    load();
    if (owner->active == this && !owner->arranging)
        owner->displayActive();
    return missing;
}

void Explorer::FilePane::savePosition() {
    if (page().position < 0)
        return;
    auto &place = page().place();
    place.order = catalog->order();
    place.mode = mode;
    // A second navigation can arrive before the saved rows have loaded.
    if (scanner.isRunning() && catalog->totalCount() == 0)
        return;
    place.selection = selectedPaths();
    const auto index = view()->currentIndex();
    place.focus = index.isValid() ? catalog->at(index.row()).path() : QString();
    place.scroll = {view()->horizontalScrollBar()->value(), view()->verticalScrollBar()->value()};
}

void Explorer::navigate(Location location, int target, const QString &selectPath) {
    if (location.folder()) {
        location.path = QDir::cleanPath(location.path);
        if (!accessibleFolder(location.path)) {
            warning(tr("Cannot open %1.").arg(location.path));
            updateAddress();
            return;
        }
    }
    active->savePosition();
    auto &page = tab().page();
    if (page.position >= 0 && current != location)
        playSound("navigation-finished");
    if (target >= 0) {
        page.position = target;
    } else if (page.position < 0 || current != location) {
        page.history.resize(++page.position);
        History next{location};
        const auto order = active->catalog->order();
        if (location.folder() && current.folder() && order.column != Catalog::Folder)
            next.order = order;
        page.history.append(std::move(next));
    }
    saveForm();
    page.searchForm.path = location.folder() ? location.path : QDir::homePath();
    if (location.searching())
        page.searchForm = location;
    active->load(selectPath);
    displayActive();
    view()->setFocus();
}

void Explorer::updateTitle() {
    const auto name = active->displayName();
    setWindowTitle(name);
    tabBar->setTabText(activeTab, QString(name).replace("&", "&&"));
    tabBar->setTabToolTip(activeTab, Qt::convertFromPlainText(current.folder() ? current.path : name));
}

void Explorer::displayActive() {
    ++locationRevision;
    current = active->location();
    active->updateHeader();
    updateTitle();
    modes.at(int(active->mode))->setChecked(true);
    for (auto *action : layoutMenu->actions())
        if (action->data().toSize() == tab().grid)
            action->setChecked(true);
    setWindowIcon(art(current.searching() ? "search" : locationIcon(current.path)));
    tabBar->setTabIcon(activeTab, windowIcon());
    back->setEnabled(page().position > 0);
    forward->setEnabled(page().position + 1 < page().history.size());
    parentFolder->setEnabled(current.path != computer);
    updateAddress();
    if (current.path == recycleBin && active->catalog->totalCount()) {
        const auto icon = art("full");
        setWindowIcon(icon);
        tabBar->setTabIcon(activeTab, icon);
        address->setItemIcon(0, icon);
    }
    const auto &form = page().searchForm;
    lookIn->setText(form.path.isEmpty() ? (current.folder() ? current.path : QDir::homePath()) : form.path);
    pattern->setText(form.pattern);
    contents->setText(form.contents);
    recursive->setChecked(form.recursive);
    stop->setEnabled(current.searching() && active->scanner.isRunning());
    const QSignalBlocker block(filter);
    filter->setText(page().place().filter);
    if (!filter->text().isEmpty())
        toggleAddress->setChecked(true);
    setPane(page().pane, false);
    updateSelection();
}

void Explorer::FilePane::load(const QString &selectPath) {
    const auto &place = page().place();
    const auto &current = place.location;
    hasPictures = false;
    pendingSelection.clear();
    if (!selectPath.isEmpty())
        pendingSelection.append(selectPath);
    pendingEdit.clear();
    pendingProperties = false;
    if (!monitor.directories().isEmpty())
        monitor.removePaths(monitor.directories());
    if (current.folder())
        monitor.addPath(current.path);

    catalog->resetLocation(current, place.filter, place.order);
    {
        const QSignalBlocker header(details->header());
        details->header()->setSortIndicator(place.order.column, place.order.direction);
    }
    const auto defaultMode = current.searching() || current.path == recycleBin ? View::Details : View::Tiles;
    const auto saved = owner->settings.value(viewKey(), owner->settings.value("view", int(defaultMode))).toInt();
    setView(place.mode.value_or(View(qBound(0, saved, int(View::Details)))));
    header->setIcon(art(current.searching() ? "search" : locationIcon(current.path)));
    updateHeader();
    refresh(true);
}

void Explorer::travel(int step) {
    const auto &history = page().history;
    const int next = page().position + step;
    if (next >= 0 && next < history.size())
        navigate(history.at(next).location, next);
}

void Explorer::up() {
    if (current.searching())
        navigate({current.path});
    else if (current.path == "/" || current.path == recycleBin)
        navigate({computer}, -1, current.path);
    else if (current.folder())
        navigate({QFileInfo(current.path).absolutePath()}, -1, current.path);
}

void Explorer::updateAddress() {
    QSignalBlocker block(address);
    address->clear();
    const auto label = current.folder() ? current.path : locationName(current.path);
    const auto placeIcons = folderIcons();
    address->addItem(art(locationIcon(current.path, placeIcons)), label, current.path);
    auto add = [this](const QString &path, const QString &icon, const QString &name) {
        if (address->findData(path) == -1)
            address->addItem(art(icon), name, path);
    };
    add(computer, "computer", locationName(computer));
    for (const auto &path : std::as_const(savedFavorites))
        add(path, locationIcon(path, placeIcons), locationName(path));
    add("/", "drive", locationName("/"));
    add(recycleBin, "trash", locationName(recycleBin));
    const auto &history = page().history;
    for (int i = page().position - 1; i >= 0 && address->count() < 24; --i)
        if (const auto &location = history.at(i).location; location.folder())
            add(location.path, locationIcon(location.path, placeIcons), location.path);
    address->setCurrentIndex(0);
    pathEdit->setLocation(current.path);
    address->lineEdit()->setCursorPosition(label.size());
}

QString Explorer::resolvePath(QString path) const {
    if (path.startsWith("file:"))
        path = QUrl(path).toLocalFile();
    if (path == "~" || path.startsWith("~/"))
        path.replace(0, 1, QDir::homePath());
    const QDir base(current.folder() ? current.path : QDir::homePath());
    return path.isEmpty() ? base.absolutePath() : base.absoluteFilePath(path);
}

void Explorer::addressEntered() {
    const auto path = address->currentText();
    if (path == locationName(computer) || path == computer)
        navigate({computer});
    else if (path == locationName(recycleBin) || path == recycleBin)
        navigate({recycleBin});
    else
        open(resolvePath(path));
}
