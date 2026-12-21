#include "explorer.h"
#include "reorderbuttons.h"

#include <QHeaderView>
#include <QPainter>
#include <QScrollBar>
#include <QShortcut>
#include <QToolButton>

namespace {
QHBoxLayout *bar(QWidget *widget) {
    auto *layout = new QHBoxLayout(widget);
    layout->setContentsMargins(7, 3, 7, 3);
    layout->setSpacing(2);
    return layout;
}

void separator(QHBoxLayout *row) {
    row->addSpacing(4);
    auto *line = new QFrame;
    line->setFixedSize(1, 18);
    line->setStyleSheet("background: #bdc9db;");
    row->addWidget(line);
    row->addSpacing(4);
}

QToolButton *tool(QHBoxLayout *row, QAction *action, int size = 20) {
    auto *button = new QToolButton;
    button->setDefaultAction(action);
    button->setAccessibleName(action->iconText());
    button->setIconSize({size, size});
    button->setFixedHeight(30);
    button->setFocusPolicy(Qt::NoFocus);
    row->addWidget(button);
    return button;
}

QIcon layoutIcon(QSize grid) {
    QPixmap icon(20, 20);
    icon.fill(Qt::transparent);
    QPainter painter(&icon);
    painter.setPen(QColor("#24599f"));
    painter.setBrush(QColor("#dbeaff"));
    painter.drawRect(1, 2, 17, 15);
    painter.fillRect(2, 3, 16, 3, QColor("#4282ce"));
    for (int i = 1; i < grid.width(); ++i) {
        const int x = 1 + 17 * i / grid.width();
        painter.drawLine(x, 2, x, 17);
    }
    for (int i = 1; i < grid.height(); ++i) {
        const int y = 2 + 15 * i / grid.height();
        painter.drawLine(1, y, 18, y);
    }
    return icon;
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

void Explorer::buildToolbar(QVBoxLayout *layout) {
    auto *menu = new QWidget;
    menu->setObjectName("menu");
    menu->setStyleSheet(R"(
        QWidget#menu, QMenuBar { background: #e3edfb; color: #213f62; }
        QMenuBar::item { padding: 3px 5px; }
        QMenuBar::item:selected { color: white; background: #2666b8; }
    )");
    auto *top = bar(menu);
    top->setContentsMargins(0, 0, 6, 0);
    menuBar->setNativeMenuBar(false);
    top->addWidget(menuBar, 1);
    auto *plus = tool(top, newTab);
    plus->setObjectName("newTab");
    plus->setFixedHeight(24);
    plus->setText("+  " + newTab->text());
    plus->setToolTip(tr("New Tab") + " (Ctrl+T)");
    plus->setStyleSheet("color: #174887;");
    menu->installEventFilter(this);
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
    tabBar->setStyleSheet(R"(
        QTabBar { background: #e2eaf6; }
        QTabBar::tab { padding: 5px 9px; min-width: 78px; max-width: 180px; margin: 3px 1px 0 2px;
                        background: #eff4fb; color: #425c7c; border-top-left-radius: 4px; border-top-right-radius: 4px; }
        QTabBar::tab:hover { background: #f8fbff; }
        QTabBar::tab:selected { background: white; color: #164990; }
        QTabBar::close-button { image: url(:/art/x.png); width: 16px; height: 16px; }
        QTabBar::close-button:hover { image: url(:/art/x-hot.png); }
        QTabBar::close-button:pressed { image: url(:/art/x-down.png); }
    )");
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
    addressBar->setStyleSheet(R"(
        QWidget#navigation { background: #fff; }
        QComboBox#address, QLineEdit#filter { border: 1px solid #a9bdd6; border-radius: 4px;
                                             padding: 2px 4px; min-height: 21px; color: #1b334f; }
        QComboBox#address:focus, QLineEdit#filter:focus { border-color: #3579cc; }
        QComboBox#address QLineEdit { border: none; padding: 0; }
        QComboBox#address::drop-down { width: 21px; }
        QLineEdit#filter { placeholder-text-color: #58718f; }
    )");
    for (int direction : {-1, 1}) {
        auto *action = direction < 0 ? back : forward;
        auto *button = tool(row, action, 24);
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
            QToolButton { padding-right: 10px; }
            QToolButton::menu-button { width: 12px; border: none; }
        )");
    }
    tool(row, parentFolder, 24);
    row->addSpacing(4);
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
    row->addSpacing(4);
    filter->setObjectName("filter");
    filter->setPlaceholderText(tr("Filter by name (/)"));
    filter->setAccessibleName(tr("Filter by name (/)"));
    filter->setToolTip(tr("Filter by name (/)") + "   Ctrl+K");
    filter->setClearButtonEnabled(true);
    filter->setMinimumWidth(142);
    filter->setMaximumWidth(300);
    filter->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    filter->installEventFilter(this);
    connect(filter, &QLineEdit::textChanged, this, &Explorer::filterChanged);
    row->addWidget(filter, 1);
    addressBar->installEventFilter(this);
    layout->addWidget(addressBar);

    toolbar->setObjectName("commands");
    toolbar->setAccessibleName(tr("Standard Buttons"));
    toolbar->setStyleSheet(R"(
        QWidget#commands { background: #f0f5fc; border-top: 1px solid #d9e4f0; border-bottom: 1px solid #c1d2e7; }
        QToolButton { color: #173a64; padding: 2px; }
        QToolButton:disabled { color: #78889e; }
    )");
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
    auto *layouts = tool(tools, layoutMenu->menuAction());
    layouts->setObjectName("layoutButton");
    layouts->setPopupMode(QToolButton::InstantPopup);
    tools->addStretch();
    separator(tools);
    auto *commands = new QHBoxLayout;
    commands->setSpacing(2);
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
    const QList<QAction *> navigation{folders, search, viewMenu->menuAction(), layoutMenu->menuAction()};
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
    auto crowded = [this, &buttons] {
        int width = 14 + 2 * 13 + 2 * (buttons.size() - 1);
        for (auto *button : buttons)
            if (!button->isHidden())
                width += button->sizeHint().width();
        return width > toolbar->width();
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
