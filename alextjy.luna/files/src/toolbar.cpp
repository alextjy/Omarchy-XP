#include "explorer.h"
#include "k1.h"
#include "reorderbuttons.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QPainter>
#include <QScrollBar>
#include <QShortcut>
#include <QSpinBox>
#include <QToolButton>

namespace {
class PathLabel final : public QLabel {
public:
    explicit PathLabel(int size) {
        setFont(K1::font(size));
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setTextFormat(Qt::PlainText);
    }

    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setPen(palette().windowText().color());
        painter.drawText(rect(), Qt::AlignVCenter | Qt::AlignLeading,
                         fontMetrics().elidedText(text(), Qt::ElideMiddle, width()));
    }
};

class SplitButton final : public QToolButton {
    void paintEvent(QPaintEvent *event) override {
        QToolButton::paintEvent(event);
        QPainter painter(this);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(K1::railText));
        painter.translate(width() - 9, height() / 2);
        painter.drawPolygon(QPolygon{{-4, -2}, {4, -2}, {0, 2}});
    }
};

QHBoxLayout *bar(QWidget *widget) {
    auto *layout = new QHBoxLayout(widget);
    layout->setContentsMargins(K1::gap, K1::tight, K1::gap, K1::tight);
    layout->setSpacing(K1::tight);
    return layout;
}

void separator(QHBoxLayout *row) {
    row->addSpacing(K1::tight);
    auto *line = new QFrame;
    line->setFixedSize(1, 18);
    line->setStyleSheet(QString("background: %1;").arg(K1::railBorder));
    row->addWidget(line);
    row->addSpacing(K1::tight);
}

QToolButton *tool(QHBoxLayout *row, QAction *action, int size = 20) {
    auto *button = new QToolButton;
    button->setDefaultAction(action);
    button->setAccessibleName(K1::buttonLabel(action->text()));
    button->setIconSize({size, size});
    button->setFixedHeight(K1::buttonHeight);
    button->setFocusPolicy(Qt::NoFocus);
    row->addWidget(button);
    return button;
}

QIcon layoutIcon(QSize grid) {
    return art(QString("layout-%1x%2").arg(grid.width()).arg(grid.height()));
}
}

void Explorer::buildLayoutMenu(QMenu *menu) {
    layoutMenu = menu->addMenu(layoutIcon({2, 2}), tr("Layout"));
    auto *group = new QActionGroup(layoutMenu);
    auto add = [this, group](QSize grid, const QString &title) {
        auto *action = layoutMenu->addAction(layoutIcon(grid), title, this, [this, grid] { setGrid(grid); });
        action->setData(grid);
        action->setCheckable(true);
        group->addAction(action);
    };
    add({1, 1}, tr("Single pane"));
    add({2, 1}, tr("Two columns"));
    add({3, 1}, tr("Three columns"));
    add({4, 1}, tr("Four columns"));
    add({1, 2}, tr("Two rows"));
    add({1, 3}, tr("Three rows"));
    add({1, 4}, tr("Four rows"));
    add({2, 2}, tr("Four panes (2 × 2)"));
    customLayout = layoutMenu->addAction(layoutIcon({3, 2}), tr("Custom split…"),
                                         this, &Explorer::customSplit);
    customLayout->setObjectName("customSplit");
    customLayout->setCheckable(true);
    layoutMenu->addSeparator();
    for (int step : {1, -1}) {
        const auto key = step == 1 ? QKeySequence("F6") : QKeySequence("Shift+F6");
        auto *action = command(step == 1 ? tr("Next pane") : tr("Previous pane"), "", key, [this, step] {
            activatePane(panes.at((tab().active + step + panes.size()) % panes.size()));
            view()->setFocus();
        });
        layoutMenu->addAction(action);
    }
}

void Explorer::customSplit() {
    // A cancelled dialog must leave the previous preset checked.
    customLayout->setChecked(!customLayout->isChecked());
    QDialog dialog(this);
    dialog.setWindowTitle(customLayout->text().chopped(1));
    auto *form = new QFormLayout(&dialog);
    form->setContentsMargins(K1::pad, K1::group, K1::pad, K1::group);
    form->setHorizontalSpacing(K1::group);
    form->setVerticalSpacing(K1::gap);
    auto *count = new QSpinBox;
    count->setRange(2, maxPanes);
    count->setValue(tab().paneCount > 1 ? tab().paneCount : 6);
    auto *across = new QSpinBox;
    across->setRange(1, count->value());
    across->setValue(tab().paneCount > 1 ? tab().grid.width() : 3);
    connect(count, &QSpinBox::valueChanged, across, &QSpinBox::setMaximum);
    form->addRow(tr("Panes") + QString(" (2–%1)").arg(maxPanes), count);
    form->addRow(tr("Per row"), across);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Apply | QDialogButtonBox::Cancel);
    connect(buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);
    if (dialog.exec() == QDialog::Accepted)
        splitPanes(count->value(), across->value());
}

void Explorer::buildToolbar(QVBoxLayout *layout) {
    auto *menu = new QWidget;
    menu->setObjectName("menu");
    menu->setStyleSheet(QString("QWidget#menu { background: %1; border-bottom: 1px solid %2; }"
                               "#menu QToolButton { color: %3; }").arg(K1::railStart, K1::rule, K1::railText));
    auto *top = bar(menu);
    top->setSpacing(K1::gap);

    // Keep the native menu actions and mnemonics, including dynamically
    // populated menus. Only the entry point changes when the bar folds.
    menuBar->setNativeMenuBar(false);
    menuBar->setParent(menu);
    menuBar->hide();
    auto *launcher = new QToolButton;
    launcher->setObjectName("mainMenu");
    launcher->setText(tr("Menu"));
    launcher->setAccessibleName(launcher->text());
    launcher->setToolTip(launcher->text() + " (F10)");
    launcher->setIcon(art("applications"));
    launcher->setIconSize({20, 20});
    launcher->setFixedSize(K1::buttonHeight, K1::buttonHeight);
    auto *commandsMenu = new QMenu(launcher);
    commandsMenu->addActions(menuBar->actions());
    launcher->setMenu(commandsMenu);
    launcher->setPopupMode(QToolButton::InstantPopup);
    top->addWidget(launcher);
    new QShortcut(QKeySequence(Qt::Key_F10), this, [launcher, commandsMenu] {
        commandsMenu->popup(launcher->mapToGlobal(launcher->rect().bottomLeft()));
        commandsMenu->setActiveAction(commandsMenu->actions().first());
    });
    for (auto *action : menuBar->actions()) {
        const auto mnemonic = QKeySequence::mnemonic(action->text());
        if (!mnemonic.isEmpty())
            new QShortcut(mnemonic, this, [launcher, action] {
                action->menu()->popup(launcher->mapToGlobal(launcher->rect().bottomLeft()));
            });
    }
    addressBar->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    addressBar->setMinimumWidth(216);
    top->addWidget(addressBar, 1);
    top->addStretch();
    auto *plus = tool(top, newTab);
    plus->setObjectName("newTab");
    plus->setText("+");
    plus->setFixedWidth(K1::buttonHeight);
    plus->setFocusPolicy(Qt::TabFocus);
    plus->setToolTip(tr("New Tab") + " (Ctrl+T)");
    auto *toolsButton = tool(top, toggleToolbar);
    toolsButton->setObjectName("toggleToolbar");
    toggleToolbar->setIcon(art("settings"));
    toolsButton->setFixedWidth(K1::buttonHeight);
    toolsButton->setFocusPolicy(Qt::TabFocus);
    layout->addWidget(menu);

    tabBar->setObjectName("locations");
    tabBar->setAccessibleName(tr("Tabs and windows"));
    tabBar->setAutoHide(true);
    tabBar->setTabsClosable(true);
    tabBar->setMovable(true);
    tabBar->setAcceptDrops(true);
    tabBar->setExpanding(false);
    tabBar->setDrawBase(false);
    tabBar->setElideMode(Qt::ElideMiddle);
    tabBar->setUsesScrollButtons(true);
    tabBar->setSelectionBehaviorOnRemove(QTabBar::SelectPreviousTab);
    tabBar->setStyleSheet(QString(R"(
        QTabBar { background: %1; }
        QTabBar::tab { padding: 4px 8px; min-width: 80px; max-width: 180px; margin: 4px 0 0 4px;
                        background: %2; color: %3; border-top-left-radius: %4px; border-top-right-radius: %4px; }
        QTabBar::tab:hover { background: %5; }
        QTabBar::tab:selected { background: %6; color: %7; border-top: 2px solid %8; }
        QTabBar::close-button { image: url(:/k1/controls/x.png); width: 16px; height: 16px; }
        QTabBar::close-button:hover { image: url(:/k1/controls/x-hot.png); }
        QTabBar::close-button:pressed { image: url(:/k1/controls/x-down.png); }
    )").arg(K1::tools, K1::railEnd, K1::muted, QString::number(K1::radius), K1::hover,
             K1::paper, K1::activeText, K1::accent));
    tabBar->addTab(QString());
    tabBar->installEventFilter(this);
    connect(tabBar, &QTabBar::tabCloseRequested, this, &Explorer::closeTab);
    connect(tabBar, &QTabBar::currentChanged, this, &Explorer::switchTab);
    connect(tabBar, &QTabBar::tabMoved, this, [this](int from, int to) {
        tabs.move(from, to);
        activeTab = tabBar->currentIndex();
    });
    layout->addWidget(tabBar);

    auto *row = bar(addressBar);
    addressBar->setObjectName("navigation");
    addressBar->setAccessibleName(tr("Address Bar"));
    row->setContentsMargins(0, 0, 0, 0);
    addressBar->setStyleSheet(QString(R"(
        QComboBox#address { border: 1px solid %1; border-radius: %2px; padding: 4px; color: %3; }
        QComboBox#address:focus { border-color: %4; }
        QComboBox#address QLineEdit { font-family: "%5"; }
    )").arg(K1::railBorder, QString::number(K1::radius), K1::text, K1::accent, K1::mono));
    for (int direction : {-1, 1}) {
        auto *action = direction < 0 ? back : forward;
        auto *button = tool(row, action);
        auto *historyMenu = new QMenu(button);
        connect(historyMenu, &QMenu::aboutToShow, this, [this, historyMenu, direction] {
            historyMenu->clear();
            const auto icons = folderIcons();
            const auto &history = page().history;
            for (int i = page().position + direction; i >= 0 && i < history.size(); i += direction) {
                const auto &location = history.at(i).location;
                const auto label = location.searching() ? tr("Search Results") : locationName(location.path);
                const auto icon = location.searching() ? art("search") : art(locationIcon(location.path, icons));
                historyMenu->addAction(icon, QString(label).replace("&", "&&"), this,
                                       [this, i] { navigate(page().history.at(i).location, i); })
                    ->setToolTip(location.path);
            }
        });
        button->setMenu(historyMenu);
        button->setPopupMode(QToolButton::MenuButtonPopup);
        button->setStyleSheet(R"(
            QToolButton { padding-right: 12px; }
            QToolButton::menu-button { width: 12px; border: none; }
        )");
    }
    address->setObjectName("address");
    address->setAccessibleName(tr("Go to folder"));
    pathEdit->setAccessibleName(tr("Address"));
    address->setLineEdit(pathEdit);
    connect(pathEdit, &AddressEdit::navigate, this, [this](const QString &path) { navigate({path}); });
    connect(pathEdit, &AddressEdit::openTab, this, &Explorer::openTab);
    address->setInsertPolicy(QComboBox::NoInsert);
    address->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    address->setCompleter(nullptr);
    address->installEventFilter(this);
    pathEdit->installEventFilter(this);
    row->addWidget(address, 4);
    connect(address, &QComboBox::activated, this, [this](int index) {
        const auto path = address->itemData(index).toString();
        if (!path.isEmpty())
            navigate({path});
    });
    auto *go = new QToolButton;
    go->setObjectName("go");
    go->setFocusPolicy(Qt::NoFocus);
    go->setIcon(art("go"));
    go->setIconSize({20, 20});
    go->setToolTip(tr("Go"));
    go->setAccessibleName(tr("Go"));
    connect(go, &QToolButton::clicked, this, &Explorer::addressEntered);
    row->addWidget(go);
    addressBar->installEventFilter(this);

    toolbar->setObjectName("commands");
    toolbar->setAccessibleName(tr("Standard Buttons"));
    toolbar->setStyleSheet(QString(R"(
        QWidget#commands { background: %1; border-top: 1px solid %2; border-bottom: 1px solid %3; }
        QToolButton { color: %4; padding: 4px; }
        QToolButton:disabled { color: %5; }
    )").arg(K1::railStart, K1::rule, K1::line, K1::railText, K1::disabled));
    auto *tools = bar(toolbar);
    tool(tools, newFolder);
    for (auto *action : {cutAction, copyAction, pasteAction, undoAction})
        tool(tools, action, 16);
    separator(tools);
    tool(tools, folders);
    tool(tools, search);
    auto *viewsButton = tool(tools, viewMenu->menuAction());
    viewsButton->setObjectName("viewsButton");
    viewsButton->setPopupMode(QToolButton::InstantPopup);
    tools->addStretch();
    separator(tools);
    auto *commands = new QHBoxLayout;
    commands->setSpacing(K1::tight);
    tools->addLayout(commands);
    const QList<QPair<QString, QAction *>> actions{
        {"archives", archives}, {"compressor", compressAction}, {"formatConverter", formatConverter},
        {"imageUpload", imageUpload}, {"localSend", sendFiles}, {"syncthing", manageSync},
        {"diskTree", diskTree}, {"mole", mole}, {"privacy", privacy}};
    auto order = toolbarOrder(settings);
    QMap<QString, QAction *> available;
    for (const auto &[id, action] : actions)
        available.insert(id, action);
    QList<QToolButton *> buttons;
    for (const auto &id : std::as_const(order)) {
        auto *button = tool(commands, available.value(id));
        button->setObjectName(id);
        if (button->defaultAction() == mole)
            button->setMenu(moleMenu);
        if (button->defaultAction() == privacy)
            button->setMenu(privacyMenu);
        buttons.append(button);
    }
    new ReorderButtons(commands, buttons, [this, order](int from, int to) mutable {
        order.move(from, to);
        settings.setValue("toolOrder", order);
        settings.sync();
    });
    toolbar->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    toolbar->installEventFilter(this);
    layout->addWidget(toolbar);
}

// Collapse labels a whole group at a time, keeping every command reachable.
void Explorer::fitToolbar() {
    const auto buttons = toolbar->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly);
    const auto style = [&buttons](const QList<QAction *> &actions, Qt::ToolButtonStyle value) {
        for (auto *button : buttons)
            if (actions.contains(button->defaultAction()))
                button->setToolButtonStyle(value);
    };
    const QList<QAction *> fileTools{compressAction, formatConverter, imageUpload};
    const QList<QAction *> extras{sendFiles, manageSync, diskTree, mole, privacy};
    const QList<QAction *> navigation{folders, search, viewMenu->menuAction()};
    const bool compact = toolbar->width() < 640;
    for (auto *button : buttons) {
        auto *action = button->defaultAction();
        const bool edit = action == cutAction || action == copyAction || action == pasteAction || action == undoAction;
        button->setIconSize(compact || edit ? QSize(16, 16) : QSize(20, 20));
        if (edit)
            button->setVisible(!compact);
    }
    style(fileTools, Qt::ToolButtonTextBesideIcon);
    style({archives}, Qt::ToolButtonTextBesideIcon);
    style(extras, Qt::ToolButtonTextBesideIcon);
    style(navigation, Qt::ToolButtonTextBesideIcon);
    style({newFolder}, Qt::ToolButtonTextBesideIcon);
    auto crowded = [this] {
        return toolbar->layout()->sizeHint().width() > toolbar->width();
    };
    if (crowded())
        style(extras, Qt::ToolButtonIconOnly);
    if (crowded())
        style({archives}, Qt::ToolButtonIconOnly);
    if (crowded())
        style(fileTools, Qt::ToolButtonIconOnly);
    if (crowded())
        style(navigation, Qt::ToolButtonIconOnly);
    if (crowded())
        style({newFolder}, Qt::ToolButtonIconOnly);
}

void Explorer::buildFileBar(QVBoxLayout *layout) {
    fileBar->setObjectName("fileBar");
    fileBar->setProperty("k1", "header");
    fileBar->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    fileBar->setStyleSheet(QString(R"(
        QToolButton { color: %1; padding: 4px 8px; }
        QToolButton:checked, QToolButton:pressed {
            color: %2; border-color: %3;
            background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 %4,stop:1 %5);
        }
        QLineEdit#filter { border-color: %3; color: %6; placeholder-text-color: %7; }
        QLineEdit#filter:focus { border-color: %8; }
    )").arg(K1::railText, K1::activeText, K1::railBorder, K1::active, K1::mist, K1::text, K1::muted, K1::accent));
    auto *grid = new QGridLayout(fileBar);
    grid->setColumnStretch(0, 1);
    auto *path = new QHBoxLayout;
    path->setSpacing(K1::tight);
    auto *up = tool(path, parentFolder, 18);
    up->setFocusPolicy(Qt::TabFocus);
    up->setFixedWidth(K1::buttonHeight);
    connect(parentFolder, &QAction::enabledChanged, up, &QToolButton::setVisible);
    folderName = new PathLabel(K1::heading);
    K1::headingLabel(folderName);
    path->addWidget(folderName, 1);
    grid->addLayout(path, 0, 0);

    auto *buttons = new QHBoxLayout(viewButtons);
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(K1::tight);
    viewButtons->setAccessibleName(tr("Views"));
    auto addMode = [this, buttons](QToolButton *button, const QString &name, const QIcon &icon) {
        button->setCheckable(true);
        button->setText(name);
        button->setIcon(icon);
        button->setIconSize({18, 18});
        button->setAccessibleName(name);
        button->setToolTip(name);
        button->setFixedHeight(K1::navHeight);
        buttons->addWidget(button);
        displayModes.append(button);
    };
    for (const auto mode : {View::List, View::Tiles}) {
        auto *button = new QToolButton;
        auto *action = modes.at(int(mode));
        addMode(button, K1::buttonLabel(action->text()), art(mode == View::List ? "list" : "tiles"));
        connect(button, &QToolButton::clicked, this, [this, action] {
            setGrid({1, 1});
            action->trigger();
        });
    }
    auto *columns = new QToolButton;
    columns->setObjectName("columnButton");
    addMode(columns, tr("Columns"), layoutIcon({3, 1}));
    connect(columns, &QToolButton::clicked, this, &Explorer::setColumns);
    auto *split = new SplitButton;
    split->setObjectName("layoutButton");
    split->setDefaultAction(layoutMenu->menuAction());
    split->setPopupMode(QToolButton::InstantPopup);
    addMode(split, tr("Split"), layoutIcon({2, 1}));
    split->setStyleSheet("QToolButton { padding-right: 16px; }");
    buttons->addSpacing(K1::tight);
    auto *sort = new QToolButton;
    sort->setObjectName("sortButton");
    sort->setMenu(arrangeMenu);
    sort->setPopupMode(QToolButton::InstantPopup);
    sort->setIcon(art("sort"));
    sort->setIconSize({20, 20});
    sort->setAccessibleName(K1::buttonLabel(arrangeMenu->title()));
    sort->setToolTip(sort->accessibleName());
    sort->setFixedSize(K1::navHeight, K1::navHeight);
    buttons->addWidget(sort);
    grid->addWidget(viewButtons, 0, 1);

    filter->setObjectName("filter");
    filter->setAccessibleName(tr("Filter by name (/)"));
    filter->setToolTip(filter->accessibleName() + "   Ctrl+K");
    filter->setClearButtonEnabled(true);
    filter->setFixedHeight(K1::navHeight);
    auto *find = filter->addAction(art("find"), QLineEdit::LeadingPosition);
    find->setText(tr("Filter"));
    connect(find, &QAction::triggered, filter, [this] { filter->setFocus(); });
    filter->installEventFilter(this);
    connect(filter, &QLineEdit::textChanged, this, &Explorer::filterChanged);
    grid->addWidget(filter, 0, 2);
    fileBar->installEventFilter(this);
    layout->addWidget(fileBar);
}

void Explorer::updateFileBar() {
    const bool split = tab().paneCount > 1;
    const bool single = !split && !tab().columns;
    displayModes.at(0)->setChecked(single && active->mode == View::List);
    displayModes.at(1)->setChecked(single && active->mode == View::Tiles);
    displayModes.at(2)->setChecked(tab().columns);
    displayModes.at(3)->setChecked(split);
    fitFileBar();
}

void Explorer::fitFileBar() {
    const int width = fileBar->width();
    const bool stacked = width < 490;
    auto *grid = static_cast<QGridLayout *>(fileBar->layout());
    const int pad = width < 650 ? K1::gap : K1::pad;
    const int vertical = stacked ? K1::tight : width < 650 ? K1::gap : K1::inset;
    grid->setContentsMargins(pad, vertical, pad, vertical);
    grid->setSpacing(width < 650 ? K1::tight : K1::gap);
    const bool wasStacked = grid->itemAtPosition(1, 0) != nullptr;
    if (wasStacked != stacked) {
        grid->removeWidget(viewButtons);
        if (stacked)
            grid->addWidget(viewButtons, 1, 0, 1, 3, Qt::AlignLeading);
        else
            grid->addWidget(viewButtons, 0, 1);
    }
    const int searchWidth = qBound(100, width / 4, 155);
    filter->setFixedWidth(searchWidth);
    filter->setPlaceholderText(searchWidth < 140 ? tr("Filter") : filter->accessibleName());
    const int available = width - 2 * pad - searchWidth - 116;
    for (auto *button : std::as_const(displayModes))
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    if (stacked || viewButtons->sizeHint().width() > available) {
        for (auto *button : std::as_const(displayModes))
            if (stacked || !button->isChecked())
                button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    }
    if (!stacked && viewButtons->sizeHint().width() > available)
        for (auto *button : std::as_const(displayModes))
            button->setToolButtonStyle(Qt::ToolButtonIconOnly);
}

void Explorer::buildStatus(QVBoxLayout *layout) {
    status->setObjectName("status");
    status->setProperty("k1", "footer");
    status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    status->setStyleSheet(QString(R"(
        QWidget#status { background: %1; border-top: 1px solid %2; }
        QLabel, QCheckBox { color: %3; }
        QLabel#currentPath, QLabel#selectionSize { font-family: "%4"; }
        QToolButton { color: %5; padding: 4px; }
    )").arg(K1::railStart, K1::line, K1::muted, K1::mono, K1::link));
    auto *line = new QHBoxLayout(status);
    statusPath = new PathLabel(K1::caption);
    statusPath->setObjectName("currentPath");
    line->addWidget(statusPath, 1);
    count->setObjectName("itemCount");
    count->setTextFormat(Qt::PlainText);
    count->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    count->setMinimumWidth(0);
    line->addWidget(count);
    total->setObjectName("selectionSize");
    line->addWidget(total);
    hiddenItems = new QCheckBox(tr("Hidden items"));
    hiddenItems->setToolTip(showHidden->toolTip() + " (Ctrl+H)");
    hiddenItems->setChecked(showHidden->isChecked());
    connect(hiddenItems, &QCheckBox::clicked, showHidden, &QAction::trigger);
    connect(showHidden, &QAction::toggled, hiddenItems, &QCheckBox::setChecked);
    line->addWidget(hiddenItems);

    auto *actions = new QHBoxLayout(selectionBar);
    actions->setContentsMargins(0, 0, 0, 0);
    actions->setSpacing(K1::tight);
    actions->addStretch();
    for (auto *action : {quickView, copyAction, renameAction, deleteAction, restoreAction}) {
        auto *button = tool(actions, action, 18);
        button->setFocusPolicy(Qt::TabFocus);
        if (action == renameAction)
            button->setIcon(art("text"));
        const auto title = K1::buttonLabel(action->text());
        button->setAccessibleName(title);
        button->setToolTip(title);
        button->setText(title);
        connect(action, &QAction::changed, button, [button, title] { button->setText(title); });
    }
    auto *more = new QToolButton;
    more->setText(tr("More"));
    more->setAccessibleName(more->text());
    more->setToolTip(more->text());
    more->setFixedHeight(K1::buttonHeight);
    auto *menu = new QMenu(more);
    menu->addActions({openAction, quickView, cutAction, copyAction, copyPath, copyToAction, moveToAction,
                      renameAction, deleteAction, restoreAction, propertyAction});
    menu->addSeparator();
    menu->addMenu(toolsMenu);
    menu->addAction(showHidden);
    more->setMenu(menu);
    more->setPopupMode(QToolButton::InstantPopup);
    actions->addWidget(more);
    auto *clear = new QToolButton;
    clear->setText("×");
    clear->setFixedSize(K1::buttonHeight, K1::buttonHeight);
    clear->setAccessibleName(tr("Select none"));
    clear->setToolTip(clear->accessibleName() + " (Esc)");
    connect(clear, &QToolButton::clicked, this, [this] {
        view()->clearSelection();
        view()->setFocus();
    });
    actions->addWidget(clear);
    line->addWidget(selectionBar, 1);
    selectionBar->hide();
    status->installEventFilter(this);
    layout->addWidget(status);
}

void Explorer::fitStatus() {
    const bool selected = !selectionBar->isHidden();
    const int width = status->width();
    const int pad = width < 550 ? K1::gap : K1::inset;
    status->setFixedHeight(width < 550 ? K1::row : K1::touch);
    status->layout()->setContentsMargins(pad, K1::tight, pad, K1::tight);
    status->layout()->setSpacing(width < 550 ? K1::tight : K1::inset);
    statusPath->setVisible(!selected);
    hiddenItems->setVisible(!selected);
    total->setVisible(selected && width >= 690 && !total->text().isEmpty());
    if (!selected)
        return;
    const auto buttons = selectionBar->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly);
    for (auto *button : buttons) {
        auto *action = button->defaultAction();
        if (!action)
            continue;
        button->setVisible(action->isVisible() && action->isEnabled());
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    }
    if (status->layout()->sizeHint().width() > width) {
        for (auto *button : buttons)
            if (button->defaultAction())
                button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    }
}
