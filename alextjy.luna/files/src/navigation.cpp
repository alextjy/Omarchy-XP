#include "explorer.h"

#include <QHeaderView>
#include <QScrollBar>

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
    next.history.append(History{{path}});
    next.position = 0;
    tabs.append(std::move(next));
    tabBar->setCurrentIndex(tabBar->addTab(QString()));
}

void Explorer::saveTab() {
    savePosition();
    tab().pane = Pane(sidebar->currentIndex());
    tab().searchForm = {lookIn->text(), pattern->text(), contents->text(), recursive->isChecked()};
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
    QString missing;
    auto &place = tab().place();
    if (place.location.folder() && !accessibleFolder(place.location.path)) {
        // Inactive tabs have no directory watcher. The folder may have moved.
        missing = place.location.path;
        auto parent = missing;
        while (parent != "/" && !accessibleFolder(parent))
            parent = QFileInfo(parent).absolutePath();
        place = History{{parent}};
    }
    showLocation();
    const auto &form = tab().searchForm;
    if (!form.path.isEmpty())
        lookIn->setText(form.path);
    pattern->setText(form.pattern);
    contents->setText(form.contents);
    recursive->setChecked(form.recursive);
    if (sidebar->currentIndex() != tab().pane)
        setPane(tab().pane);
    view()->setFocus();
    if (!missing.isEmpty())
        warning(tr("Cannot open %1.").arg(missing));
}

void Explorer::savePosition() {
    if (tab().position < 0)
        return;
    auto &place = tab().place();
    place.filter = filter->text();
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
    savePosition();
    auto &page = tab();
    if (page.position >= 0 && current != location)
        playSound("navigation-finished");
    if (target >= 0) {
        page.position = target;
    } else if (page.position < 0 || current != location) {
        page.history.resize(++page.position);
        History next{location};
        const auto order = catalog->order();
        if (location.folder() && current.folder() && order.column != Catalog::Folder)
            next.order = order;
        page.history.append(std::move(next));
    }
    showLocation(selectPath);
}

void Explorer::showLocation(const QString &selectPath) {
    ++locationRevision;
    const auto &place = tab().place();
    current = place.location;
    hasPictures = false;
    pendingSelection.clear();
    if (!selectPath.isEmpty())
        pendingSelection.append(selectPath);
    pendingEdit.clear();
    pendingProperties = false;
    auto name = locationName(current.path);
    if (current.searching())
        name = tr("Search Results") + " · " + name;
    setWindowTitle(name);
    setWindowIcon(art(current.searching() ? "search" : locationIcon(current.path)));
    tabBar->setTabText(activeTab, QString(name).replace("&", "&&"));
    tabBar->setTabIcon(activeTab, windowIcon());
    tabBar->setTabToolTip(activeTab, Qt::convertFromPlainText(current.folder() ? current.path : name));
    back->setEnabled(tab().position > 0);
    forward->setEnabled(tab().position + 1 < tab().history.size());
    parentFolder->setEnabled(current.path != computer);
    updateAddress();
    updateTree();
    lookIn->setText(current.folder() ? current.path : QDir::homePath());
    if (current.searching()) {
        pattern->setText(current.pattern);
        contents->setText(current.contents);
        recursive->setChecked(current.recursive);
    }

    if (!monitor.directories().isEmpty())
        monitor.removePaths(monitor.directories());
    if (current.folder())
        monitor.addPath(current.path);

    const QSignalBlocker block(filter);
    filter->setText(place.filter);
    if (!place.filter.isEmpty())
        toggleAddress->setChecked(true);
    catalog->resetLocation(current, place.filter, place.order);
    {
        const QSignalBlocker header(details->header());
        details->header()->setSortIndicator(place.order.column, place.order.direction);
    }
    const auto defaultMode = current.searching() || current.path == recycleBin ? View::Details : View::Tiles;
    const auto saved = settings.value(viewKey(), settings.value("view", int(defaultMode))).toInt();
    setView(place.mode.value_or(View(qBound(0, saved, int(View::Details)))));
    updatePlaces();
    refresh(true);
    updateSelection();
}

void Explorer::travel(int step) {
    const auto &history = tab().history;
    const int next = tab().position + step;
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
    const auto &history = tab().history;
    for (int i = tab().position - 1; i >= 0 && address->count() < 24; --i)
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
