#include "language.h"
#include "tailscale.h"
#include "skin.h"
#include "terminal.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFile>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QStyle>
#include <QTextDocument>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <algorithm>
#include <utility>

// Keep long DNS names and addresses on one line without changing the height
// of the device list. The tooltip and accessible name retain the full value.
class NetworkField final : public QLabel {
public:
    explicit NetworkField(Qt::TextElideMode mode = Qt::ElideMiddle) : mode(mode) {
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    }

    void display(const QString &value) {
        if (!text().isEmpty() && full == value) return;
        full = value;
        setAccessibleName(full);
        setToolTip(Qt::convertFromPlainText(full));
        updateText();
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QLabel::resizeEvent(event);
        updateText();
    }

private:
    void updateText() {
        auto line = full;
        line.replace('\n', ' ');
        setText(line.isEmpty() ? QStringLiteral("—") : fontMetrics().elidedText(line, mode, width()));
    }
    Qt::TextElideMode mode;
    QString full;
};

namespace {
QStringList strings(const QJsonValue &array) {
    QStringList values;
    for (const auto &value : array.toArray())
        if (!value.toString().isEmpty())
            values << value.toString();
    return values;
}

QString dnsName(const QJsonObject &device) {
    auto name = device.value("DNSName").toString().trimmed();
    if (name.endsWith('.'))
        name.chop(1);
    return name;
}

QString owner(const QJsonObject &status, const QJsonObject &device) {
    const auto userID = device.value("UserID").toVariant().toString();
    const auto user = status.value("User").toObject().value(userID).toObject();
    const auto login = user.value("LoginName").toString();
    return login.isEmpty() ? strings(device.value("Tags")).join(", ") : login;
}

QString localTime(const QJsonValue &value) {
    const auto time = QDateTime::fromString(value.toString(), Qt::ISODate);
    return time.isValid() && time.date().year() > 1 ? QLocale().toString(time.toLocalTime(), QLocale::ShortFormat) : QString();
}

QString connectionState(const QString &state) {
    if (state == "Running") return QObject::tr("Connected");
    if (state == "Stopped") return QObject::tr("Disconnected");
    if (state == "NeedsLogin") return QObject::tr("Sign in required");
    if (state == "NeedsMachineAuth") return QObject::tr("Awaiting device approval");
    if (state == "Starting") return QObject::tr("Connecting…");
    if (state == "NoState" || state == "InUseOtherUser") return QObject::tr("Unavailable");
    return state;
}

QLabel *iconLabel(const QString &name, int size) {
    auto *label = new QLabel;
    label->setPixmap(art(name).pixmap(size));
    return label;
}

QToolButton *actionButton(const QString &text, const QString &icon) {
    auto *button = new QToolButton;
    button->setText(text);
    button->setIcon(art(icon));
    button->setIconSize({16, 16});
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

constexpr int DeviceRole = Qt::UserRole + 2;
const QString SelfKey = QStringLiteral("Self");

QStringList localIPs(const QJsonObject &status) {
    const auto addresses = strings(status.value("Self").toObject().value("TailscaleIPs"));
    return addresses.isEmpty() ? strings(status.value("TailscaleIPs")) : addresses;
}

bool loginCommand(const QStringList &args) {
    const auto command = args.value(args.value(0) == "/usr/bin/tailscale" ? 1 : 0);
    return command == "up" || command == "login";
}

bool signedIn(const QJsonObject &status) {
    const auto state = status.value("BackendState").toString();
    return state == "Running" || state == "Stopped" || state == "NeedsMachineAuth";
}

bool sameDevice(const QJsonObject &before, const QJsonObject &now) {
    const auto oldDevice = before.value("Self").toObject();
    const auto device = now.value("Self").toObject();
    return oldDevice.value("ID") == device.value("ID")
        && oldDevice.value("UserID") == device.value("UserID")
        && before.value("CurrentTailnet") == now.value("CurrentTailnet")
        && before.value("BackendState") == now.value("BackendState");
}
}

QString tailscaleDeviceName(const QJsonObject &device) {
    // The first DNS label follows console renames. OS hostnames can repeat.
    const auto name = dnsName(device).section('.', 0, 0);
    if (!name.isEmpty()) return name;
    const auto host = device.value("HostName").toString().trimmed();
    return host.isEmpty() ? strings(device.value("TailscaleIPs")).value(0) : host;
}

NetworkPlaces::NetworkPlaces() {
    setWindowTitle(tr("My Network Places"));
    setWindowIcon(art("network-places"));
    setMinimumSize(480, 270);
    resizeForScreen(this, {900, 552});
    setStyleSheet(QString(R"(
        QLabel, QTreeView, QHeaderView, QAbstractButton, QComboBox, QLineEdit, QGroupBox, QTabBar, QMenu {
            font-size: %1px;
        }
        QLabel#section { color: #003399; font-weight: bold; font-size: 13px; }
        QLabel#key { color: #405b86; }
        QTreeView { border: 1px solid #91a9c5; }
        QTreeView::item { padding: 3px 2px; }
    )").arg(QApplication::font().pixelSize()));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(connectionBar());
    auto *body = new QHBoxLayout;
    body->setSpacing(0);
    taskPanel = taskPane();
    devicePanel = devicePane();
    body->addWidget(taskPanel);
    body->addWidget(devicePanel, 1);
    layout->addLayout(body, 1);
    layout->addWidget(statusBar());
    connect(paneSwitch, &QToolButton::toggled, this, &NetworkPlaces::fitPanes);
    connect(reload, &QPushButton::clicked, this, &NetworkPlaces::refresh);
    connect(new QShortcut(Qt::Key_F5, this), &QShortcut::activated, this, &NetworkPlaces::refresh);
    connect(toggle, &QPushButton::clicked, this, [this] {
        if (process.state() != QProcess::NotRunning)
            interrupt(Interruption::Cancelled);
        else
            start({status.value("BackendState") == "Running" ? "down" : "up"});
    });
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, this, [this] { interrupt(Interruption::TimedOut); });
    connect(&process, &QProcess::readyReadStandardError, this, &NetworkPlaces::loginOutput);
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError problem) {
        if (problem == QProcess::FailedToStart)
            finish(false);
    });
    connect(&process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus state) {
        finish(state == QProcess::NormalExit && code == 0);
    });
    auto *poll = new QTimer(this);
    connect(poll, &QTimer::timeout, this, &NetworkPlaces::refreshIfVisible);
    poll->start(5000);
    controls();
}

void NetworkPlaces::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    fitPanes();
}

void NetworkPlaces::fitPanes() {
    const bool narrow = width() < 660;
    const bool tasks = narrow && paneSwitch->isChecked();
    logo->setVisible(!narrow);
    paneSwitch->setVisible(narrow);
    paneSwitch->setText(tasks ? tr("Back to list") : tr("Network Tasks"));
    paneSwitch->setToolTip(paneSwitch->text() + " (F9)");
    taskPanel->setMaximumWidth(narrow ? QWIDGETSIZE_MAX : taskPanel->minimumWidth());
    taskPanel->setVisible(!narrow || tasks);
    devicePanel->setVisible(!tasks);
    const bool shortView = height() < 350;
    overview->layout()->setContentsMargins(0, shortView ? 3 : 10, 0, shortView ? 4 : 11);
    devicePanel->layout()->setContentsMargins(10, 0, 10, shortView ? 3 : 10);
}

QWidget *NetworkPlaces::connectionBar() {
    auto *banner = new QFrame;
    banner->setObjectName("banner");
    banner->setStyleSheet(R"(
        QFrame#banner { background: qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 white,stop:0.5 white,stop:1 #d6e7ff);
                        border-bottom: 1px solid #7ba2e7; }
        QLabel { color: #215dc6; }
        QLabel#title { color: #003399; font-size: 19px; font-weight: bold; }
        QLabel#state { font-size: 13px; font-weight: bold; }
    )");
    auto *top = new QHBoxLayout(banner);
    top->setContentsMargins(14, 7, 14, 7);
    top->setSpacing(9);
    logo = iconLabel("network-places", 48);
    top->addWidget(logo);
    paneSwitch = new QToolButton;
    paneSwitch->setCheckable(true);
    paneSwitch->setIcon(art("network-places"));
    paneSwitch->setIconSize({24, 24});
    paneSwitch->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    auto *switchPane = new QShortcut(Qt::Key_F9, paneSwitch, paneSwitch, &QToolButton::toggle);
    switchPane->setAutoRepeat(false);
    top->addWidget(paneSwitch);
    auto *title = new QVBoxLayout;
    title->setSpacing(3);
    auto *line = new QHBoxLayout;
    line->setSpacing(12);
    auto *brand = new QLabel("Tailscale");
    brand->setObjectName("title");
    line->addWidget(brand);
    headline = new QLabel;
    headline->setTextFormat(Qt::PlainText);
    headline->setWordWrap(true);
    headline->setObjectName("state");
    line->addWidget(headline, 1, Qt::AlignBaseline);
    title->addLayout(line);
    identity = new NetworkField;
    identity->display(tr("Reading network status…"));
    title->addWidget(identity);
    top->addLayout(title, 1);
    toggle = new QPushButton(tr("Connect"));
    reload = new QPushButton(tr("&Refresh"));
    reload->setToolTip(tr("Refresh") + " (F5)");
    top->addWidget(toggle);
    top->addWidget(reload);
    return banner;
}

QWidget *NetworkPlaces::taskPane() {
    auto *sidebar = Sidebar::bluePane();
    sidebar->setParent(this);
    auto *panel = Sidebar::panel(sidebar);
    auto *tasks = Sidebar::groupBox(panel, tr("Network Tasks"), nullptr, true);
    properties = Sidebar::link(tasks, tr("Change settings…"), "settings", [this] {
        requestedPage = SettingsPage::General;
        refresh();
    });
    Sidebar::link(tasks, tr("Admin console"), "network-places", [this] {
        if (!QDesktopServices::openUrl(QUrl("https://console.tailscale.com/admin")))
            message->display(tr("Could not open the browser."));
    });
    tools = Sidebar::link(tasks, tr("Tailscale tools…"), "properties", [this] { showTools(); });
    auto *account = Sidebar::groupBox(panel, tr("Accounts"));
    accounts = Sidebar::link(account, tr("Switch account…"), "shared", [this] {
        if (profilesDenied)
            start({"switch", "--list", "--json"}, true);
        else
            switchAccount();
    });
    add = Sidebar::link(account, tr("Add account…"), "add", [this] { start({"login"}); });
    logout = Sidebar::link(account, tr("Sign out…"), "remove", [this] {
        if (QMessageBox::question(this, "Tailscale",
                tr("Sign out and expire this device’s key? You will need to sign in again."),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
            start({"logout"});
    });
    for (auto *link : sidebar->findChildren<QToolButton *>("link")) {
        link->ensurePolished();
        link->setMinimumHeight(23);
        link->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    }
    networkDetails = new QWidget;
    auto *group = new QVBoxLayout(networkDetails);
    group->setContentsMargins(0, 0, 0, 0);
    auto *info = Sidebar::groupBox(group, tr("Network details"));
    panel->addWidget(networkDetails);
    auto detail = [info](QLabel *caption) {
        if (info->count()) info->addSpacing(4);
        caption->setObjectName("key");
        info->addWidget(caption);
        auto *value = new NetworkField;
        info->addWidget(value);
        return value;
    };
    tailnet = detail(new QLabel(tr("Tailnet")));
    dnsTitle = new QLabel("MagicDNS");
    dns = detail(dnsTitle);
    expiry = detail(new QLabel(tr("Key expiry")));
    panel->addStretch();
    sidebar->setFixedWidth(qMax(184, panel->minimumSize().width() + sidebar->verticalScrollBar()->sizeHint().width()));
    networkDetails->hide();
    return sidebar;
}

QWidget *NetworkPlaces::selectionBar() {
    auto *frame = new QFrame;
    frame->setObjectName("deviceActions");
    auto *actions = new QHBoxLayout(frame);
    actions->setContentsMargins(8, 3, 4, 3);
    actions->setSpacing(5);
    selection = new NetworkField;
    selection->setObjectName("key");
    actions->addWidget(selection, 1);
    copyDevice = actionButton(tr("Copy IP address"), "copy");
    copyDevice->setToolTip(tr("Copy IP address") + " (Ctrl+C)");
    test = actionButton(tr("Test connection"), "broadband");
    details = actionButton(tr("Properties"), "properties");
    actions->addWidget(copyDevice);
    actions->addWidget(test);
    actions->addWidget(details);
    connect(copyDevice, &QToolButton::clicked, this, [this] {
        if (auto *item = selectedDevice()) copyAddress(item->text(2));
    });
    connect(test, &QToolButton::clicked, this, &NetworkPlaces::testConnection);
    connect(details, &QToolButton::clicked, this, &NetworkPlaces::showDevice);
    return frame;
}

QWidget *NetworkPlaces::localOverview() {
    auto *frame = new QFrame;
    frame->setObjectName("overview");
    auto *info = new QGridLayout(frame);
    info->setContentsMargins(0, 10, 0, 11);
    info->setHorizontalSpacing(8);
    info->setVerticalSpacing(1);
    info->addWidget(iconLabel("computer", 32), 0, 0, 2, 1);
    computer = new NetworkField;
    computer->setObjectName("section");
    info->addWidget(computer, 0, 1);
    addresses = new NetworkField(Qt::ElideRight);
    info->addWidget(addresses, 1, 1, 1, 2);
    copy = actionButton(tr("Copy IP"), "copy");
    copy->setToolTip(tr("Copy my IP"));
    auto *menu = new QMenu(copy);
    copy->setMenu(menu);
    copy->setPopupMode(QToolButton::MenuButtonPopup);
    connect(menu, &QMenu::aboutToShow, this, [this, menu] {
        menu->clear();
        auto values = localIPs(status);
        const auto name = dnsName(status.value("Self").toObject());
        if (!name.isEmpty()) values.append(name);
        for (const auto &value : values)
            menu->addAction(tr("Copy %1").arg(value), this, [this, value] { copyAddress(value); });
    });
    connect(copy, &QToolButton::clicked, this, [this] { copyAddress(localIPs(status).value(0)); });
    info->addWidget(copy, 0, 2);
    auto *separator = new QFrame;
    separator->setStyleSheet("background: #c8daef;");
    separator->setFixedWidth(1);
    info->addWidget(separator, 0, 3, 2, 1);
    info->addWidget(iconLabel("networkdrive", 32), 0, 4, 2, 1);
    auto *caption = new QLabel(tr("Exit node"));
    caption->setObjectName("section");
    info->addWidget(caption, 0, 5);
    exitNode = new NetworkField;
    info->addWidget(exitNode, 1, 5, 1, 2);
    routing = actionButton(tr("Choose…"), "network-places");
    routing->setToolTip(tr("Choose exit node…"));
    connect(routing, &QToolButton::clicked, this, [this] {
        requestedPage = SettingsPage::Routing;
        refresh();
    });
    info->addWidget(routing, 0, 6);
    info->setColumnStretch(1, 2);
    info->setColumnStretch(5, 1);
    return frame;
}

QWidget *NetworkPlaces::devicePane() {
    auto *main = new QFrame(this);
    main->setObjectName("network");
    main->setStyleSheet(R"(
        QFrame#network { background: white; }
        QFrame#overview { border: none; border-bottom: 1px solid #b5cceb; }
        QToolButton { color: #144ca2; }
        QToolButton:disabled { color: #7a8798; }
        QToolButton::menu-button { width: 16px; border-left: 1px solid #c8daef; }
        QToolButton::menu-arrow { image: url(:/art/dropdown.png); width: 15px; height: 17px; }
        QFrame#deviceActions { background: #f1f6ff; border: 1px solid #91a9c5; border-top: none; }
    )");
    auto *right = new QVBoxLayout(main);
    right->setContentsMargins(12, 0, 12, 10);
    right->setSpacing(0);
    overview = localOverview();
    right->addWidget(overview);

    auto *filters = new QHBoxLayout;
    filters->setContentsMargins(0, 6, 0, 5);
    filters->setSpacing(7);
    count = new QLabel(tr("Network devices"));
    count->setObjectName("section");
    totals = new QLabel;
    totals->setObjectName("key");
    filters->addWidget(count);
    filters->addWidget(totals);
    filters->addStretch(1);
    deviceFilter = new QComboBox;
    deviceFilter->setAccessibleName(tr("Filter devices"));
    deviceFilter->addItems({tr("All devices"), tr("Online"), tr("Offline"), tr("Exit nodes")});
    connect(deviceFilter, &QComboBox::currentIndexChanged, this, &NetworkPlaces::filter);
    filters->addWidget(deviceFilter);
    search = new QLineEdit;
    search->setPlaceholderText(tr("Find a device or user"));
    search->setToolTip(tr("Find a device or user") + " (Ctrl+F)");
    search->setAccessibleName(tr("Find a device or user"));
    search->setClearButtonEnabled(true);
    search->setMaximumWidth(245);
    search->setMinimumWidth(112);
    filters->addWidget(search, 2);
    right->addLayout(filters);
    connect(new QShortcut(QKeySequence::Find, this), &QShortcut::activated, this, [this] {
        paneSwitch->setChecked(false);
        if (search->isVisible()) {
            search->setFocus();
            search->selectAll();
        }
    });
    connect(search, &QLineEdit::textChanged, this, &NetworkPlaces::filter);
    connect(search, &QLineEdit::returnPressed, this, [this] {
        if (!devices->isVisible()) return;
        devices->setFocus();
        if (!selectedDevice()) {
            for (int row = 0; row < devices->topLevelItemCount(); ++row) {
                auto *item = devices->topLevelItem(row);
                if (!item->isHidden()) {
                    devices->setCurrentItem(item, 0, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                    break;
                }
            }
        }
        devices->scrollToItem(devices->currentItem());
    });

    devices = new QTreeWidget(main);
    devices->setRootIsDecorated(false);
    devices->setUniformRowHeights(true);
    devices->setTextElideMode(Qt::ElideMiddle);
    devices->setAccessibleName(tr("Network devices"));
    devices->setHeaderLabels({tr("Device"), tr("Status"), tr("IP address"), tr("OS"), tr("Owner")});
    devices->header()->setStretchLastSection(false);
    for (int column : {0, 4})
        devices->header()->setSectionResizeMode(column, QHeaderView::Stretch);
    right->addWidget(devices, 1);
    devices->ensurePolished();
    const auto metrics = devices->fontMetrics();
    const auto headerWidth = [this, metrics](int column) {
        return metrics.horizontalAdvance(devices->headerItem()->text(column)) + 28;
    };
    const int longestState = std::max({metrics.horizontalAdvance(tr("Online")), metrics.horizontalAdvance(tr("Offline")),
                                       metrics.horizontalAdvance(tr("Unknown"))});
    devices->setColumnWidth(1, qMax(headerWidth(1), longestState + 14));
    devices->setColumnWidth(2, qMax(headerWidth(2), metrics.horizontalAdvance("100.127.255.255") + 14));
    devices->setColumnWidth(3, qMax(headerWidth(3), metrics.horizontalAdvance("windows") + 16));
    devices->sortByColumn(0, Qt::AscendingOrder);
    devices->setSortingEnabled(true);
    connect(devices, &QTreeWidget::itemActivated, this, &NetworkPlaces::showDevice);
    connect(devices, &QTreeWidget::itemSelectionChanged, this, &NetworkPlaces::updateSelection);
    auto *copyKey = new QShortcut(QKeySequence::Copy, devices);
    copyKey->setContext(Qt::WidgetShortcut);
    connect(copyKey, &QShortcut::activated, this, [this] { copyDevice->click(); });
    devices->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(devices, &QWidget::customContextMenuRequested, this, [this](QPoint point) {
        auto *item = devices->itemAt(point);
        if (!item || process.state() != QProcess::NotRunning) return;
        devices->setCurrentItem(item, 0, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        const auto peer = item->data(0, DeviceRole).toJsonObject();
        QMenu menu(this);
        menu.setDefaultAction(menu.addAction(art("properties"), tr("Properties"), this, &NetworkPlaces::showDevice));
        if (copyDevice->isEnabled()) {
            menu.addSeparator();
            menu.addAction(art("copy"), tr("Copy IP address"), copyDevice, &QToolButton::click);
            for (const auto &ip : strings(peer.value("TailscaleIPs")).mid(1))
                menu.addAction(tr("Copy %1").arg(ip), this, [this, ip] { copyAddress(ip); });
            if (test->isEnabled())
                menu.addAction(art("broadband"), tr("Test connection"), this, &NetworkPlaces::testConnection);
        }
        menu.exec(devices->viewport()->mapToGlobal(point));
    });

    deviceActions = selectionBar();
    right->addWidget(deviceActions);

    placeholder = new QWidget;
    auto *center = new QVBoxLayout(placeholder);
    center->setSpacing(10);
    center->addStretch();
    empty = new QLabel(tr("Reading network status…"));
    empty->setObjectName("key");
    empty->setAlignment(Qt::AlignCenter);
    empty->setWordWrap(true);
    center->addWidget(empty);
    resetFilter = new QPushButton(tr("Show all devices"));
    center->addWidget(resetFilter, 0, Qt::AlignHCenter);
    center->addStretch();
    connect(resetFilter, &QPushButton::clicked, this, [this] {
        const QSignalBlocker blocker(deviceFilter);
        const QSignalBlocker blockSearch(search);
        deviceFilter->setCurrentIndex(0);
        search->clear();
        filter();
        search->setFocus();
    });
    auto *escape = new QShortcut(Qt::Key_Escape, search);
    escape->setContext(Qt::WidgetShortcut);
    connect(escape, &QShortcut::activated, search, &QLineEdit::clear);
    right->addWidget(placeholder, 1);
    for (QWidget *widget : QList<QWidget *>{overview, count, totals, deviceFilter, search, devices, deviceActions, resetFilter})
        widget->hide();
    return main;
}

QWidget *NetworkPlaces::statusBar() {
    auto *bar = new QWidget;
    auto *footer = new QHBoxLayout(bar);
    footer->setContentsMargins(10, 6, 10, 6);
    footer->setSpacing(8);
    hint = iconLabel("info", 16);
    footer->addWidget(hint);
    message = new NetworkField(Qt::ElideRight);
    footer->addWidget(message, 1);
    showNotice = new QPushButton(tr("&Details"));
    footer->addWidget(showNotice);
    connect(showNotice, &QPushButton::clicked, this, [this] {
        QMessageBox box(QMessageBox::Warning, "Tailscale", notice, QMessageBox::Ok, this);
        box.setTextFormat(Qt::PlainText);
        box.setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        box.exec();
    });
    version = new QLabel;
    version->setTextFormat(Qt::PlainText);
    footer->addWidget(version);
    auto *close = new QPushButton(tr("&Close"));
    footer->addWidget(close);
    connect(close, &QPushButton::clicked, this, &QWidget::close);
    copied.setSingleShot(true);
    connect(&copied, &QTimer::timeout, this, &NetworkPlaces::controls);
    return bar;
}

NetworkPlaces::~NetworkPlaces() {
    for (auto *query : {pollQuery, profileQuery}) {
        if (!query) continue;
        query->disconnect(this);
        query->kill();
        query->waitForFinished(1000);
    }
    process.disconnect(this);
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(1000);
    }
}

void NetworkPlaces::present(bool settings) {
    if (isMinimized())
        showNormal();
    show();
    raise();
    activateWindow();
    if (auto *dialog = QApplication::activeModalWidget()) {
        dialog->raise();
        dialog->activateWindow();
        return;
    }
    if (settings && requestedPage == SettingsPage::None)
        requestedPage = SettingsPage::General;
    refresh();
}

void NetworkPlaces::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::ActivationChange && isActiveWindow() && lastRefresh.isValid())
        QTimer::singleShot(0, this, &NetworkPlaces::refreshIfVisible);
}

void NetworkPlaces::readBackground(QProcess *&active, const QStringList &args,
                                   std::function<void(bool, const QJsonDocument &, const QString &)> complete) {
    auto *query = new QProcess(this);
    active = query;
    auto done = [query, &active, complete](bool success) {
        query->deleteLater();
        if (active != query) return;
        active = nullptr;
        complete(success, QJsonDocument::fromJson(query->readAllStandardOutput()),
                 QString::fromUtf8(query->readAllStandardError()));
    };
    connect(query, &QProcess::errorOccurred, this, [done](QProcess::ProcessError problem) {
        if (problem == QProcess::FailedToStart) done(false);
    });
    connect(query, &QProcess::finished, this, [done](int code, QProcess::ExitStatus state) {
        done(state == QProcess::NormalExit && code == 0);
    });
    QTimer::singleShot(10000, query, &QProcess::kill);
    query->start("tailscale", args, QIODevice::ReadOnly);
}

void NetworkPlaces::refreshIfVisible() {
    if (!isVisible() || isMinimized() || QApplication::activeModalWidget() || QApplication::activePopupWidget()
            || process.state() != QProcess::NotRunning || pollQuery)
        return;
    // A periodic read must not disable the focused control or interrupt a click.
    readBackground(pollQuery, {"status", "--json"}, [this](bool success, const QJsonDocument &json, const QString &) {
        if (QApplication::activeModalWidget() || QApplication::activePopupWidget()) return;
        const auto next = json.object();
        if (!success || next.value("BackendState").toString().isEmpty()) {
            refresh();
            return;
        }
        error.clear();
        setStatus(next);
        controls();
    });
}

void NetworkPlaces::refresh() {
    if (process.state() == QProcess::NotRunning) {
        error.clear();
        start({"status", "--json"});
    } else if (process.arguments().value(0) == "status" && pendingChanges.isEmpty()) {
        refreshPending = true;
    }
}

void NetworkPlaces::clearProfiles() {
    profileAge.invalidate();
    profiles = {};
    profilesDenied = false;
    if (auto *previous = std::exchange(profileQuery, nullptr))
        previous->kill();
}

void NetworkPlaces::refreshProfiles() {
    // The optional account list can be slow or require operator permissions.
    // Keep it off the device refresh path, including on the first load.
    if (profileQuery || (profileAge.isValid() && !profileAge.hasExpired(30000)))
        return;
    profileAge.start();
    readBackground(profileQuery, {"switch", "--list", "--json"},
                   [this](bool success, const QJsonDocument &json, const QString &problem) {
        profilesDenied = !success && problem.contains("access denied", Qt::CaseInsensitive)
            && QStandardPaths::findExecutable("tailscale") == "/usr/bin/tailscale" && QFile::exists("/usr/bin/pkexec");
        profiles = success ? json.array() : QJsonArray();
        populateIdentity();
        controls();
    });
}

void NetworkPlaces::start(const QStringList &args, bool elevated) {
    if (auto *poll = std::exchange(pollQuery, nullptr))
        poll->kill();
    copied.stop();
    loginMessage.clear();
    loginBuffer.clear();
    if (loginCommand(args))
        error.clear();
    if (elevated) {
        authorize = QStringList{"/usr/bin/tailscale"} + args;
        timeout.start(2000);
        process.start("omarchy-shell", {"-q", "omarchy.polkit", "expect", authorize.join(' '),
                      tr("My Network Places needs permission to manage Tailscale.")}, QIODevice::ReadOnly);
    } else {
        timeout.start(loginCommand(args) ? 120000 : 10000);
        process.start("tailscale", args, QIODevice::ReadOnly);
    }
    controls();
}

void NetworkPlaces::interrupt(Interruption reason) {
    timeout.stop();
    interruption = reason;
    process.kill();
    controls();
}

void NetworkPlaces::loginOutput() {
    // A bare "up" preserves the current profile's non-default settings.
    // The CLI prints a separate login URL line before waiting for the browser.
    if (interruption != Interruption::None || !loginCommand(process.arguments()))
        return;
    loginBuffer += process.readAllStandardError();
    while (loginBuffer.contains('\n')) {
        int end = loginBuffer.indexOf('\n') + 1;
        const auto line = loginBuffer.left(end).trimmed();
        loginBuffer.remove(0, end);
        const auto url = QUrl::fromEncoded(line, QUrl::StrictMode);
        if (url.scheme() == "https" && url.host() == "login.tailscale.com" && url.userInfo().isEmpty()
                && url.port(443) == 443 && loginMessage.isEmpty()) {
            loginMessage = QDesktopServices::openUrl(url) ? tr("Complete sign-in in your browser.")
                                                          : tr("Could not open the browser.");
            controls();
        } else if (line.startsWith("Access denied") ||
                   (error.isEmpty() && !line.isEmpty() && !line.contains("://") && !line.endsWith(':'))) {
            error = QString::fromUtf8(line);
        }
    }
}

void NetworkPlaces::finish(bool success) {
    const auto stopped = std::exchange(interruption, Interruption::None);
    timeout.stop();
    if (!authorize.isEmpty()) {
        timeout.start(120000);
        process.start("/usr/bin/pkexec", std::exchange(authorize, {}), QIODevice::ReadOnly);
        controls();
        return;
    }
    const bool elevated = process.program() == "/usr/bin/pkexec";
    success = success && stopped == Interruption::None;
    const auto args = process.arguments().mid(elevated ? 1 : 0);
    const auto command = args.first();
    const bool list = args.contains("--list");
    const bool settings = command == "get" || command == "debug";
    const auto json = QJsonDocument::fromJson(process.readAllStandardOutput());
    auto problem = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (!success) {
        if (stopped == Interruption::TimedOut)
            problem = tr("Tailscale timed out. Refresh to try again.");
        else if (process.error() == QProcess::FailedToStart)
            problem = elevated ? process.errorString() : tr("Install Tailscale for Linux, then refresh.");
        else if (loginCommand(args) && !error.isEmpty())
            problem = error;
        else if (problem.isEmpty() || problem.contains("https://login.tailscale.com/"))
            problem = tr("Tailscale could not complete the request.");
        // An ordinary Linux user may have read-only access to tailscaled.
        // Only the requested operation is retried, never a permanent operator change.
        if (!elevated && stopped == Interruption::None && command != "status" && problem.contains("access denied", Qt::CaseInsensitive)
                && QStandardPaths::findExecutable("tailscale") == "/usr/bin/tailscale" && QFile::exists("/usr/bin/pkexec")) {
            start(args, true);
            return;
        }
    }
    if (command == "status") {
        const auto next = json.object();
        if (std::exchange(refreshPending, false)) {
            refresh();
            return;
        }
        if (!success || next.value("BackendState").toString().isEmpty()) {
            status = {};
            clearProfiles();
            pendingChanges.clear();
            requestedPage = SettingsPage::None;
            error = success ? tr("Invalid Tailscale status. Refresh to try again.") : problem;
        } else if (!pendingChanges.isEmpty()) {
            // A profile can change outside this window while the editor is open.
            const auto changes = std::exchange(pendingChanges, {});
            if (sameDevice(status, next)) {
                start(changes);
                return;
            }
            error = tr("The active network changed. Reopen settings to review this account.");
            start({"status", "--json"});
            return;
        } else {
            setStatus(next);
            controls();
            if (!signedIn(status))
                requestedPage = SettingsPage::None;
            else if (requestedPage != SettingsPage::None)
                start({"get", "--json"});
            return;
        }
    } else if (list) {
        profiles = success ? json.array() : QJsonArray();
        profilesDenied = !success;
        error = success ? QString() : problem;
        controls();
        if (!profiles.isEmpty()) switchAccount();
        return;
    } else if (settings) {
        if (!success && command == "get" && problem.contains("unknown", Qt::CaseInsensitive)) {
            start({"debug", "prefs"});
            return;
        }
        const auto page = std::exchange(requestedPage, SettingsPage::None);
        if (success && !json.object().isEmpty()) {
            controls();
            editSettings(json.object(), page);
            return;
        }
        error = success ? tr("Tailscale returned invalid settings.") : problem;
    } else {
        error = success || stopped == Interruption::Cancelled ? QString() : problem;
        profileAge.invalidate();
        start({"status", "--json"});
        return;
    }
    populate();
    controls();
}

void NetworkPlaces::setStatus(const QJsonObject &next) {
    if (!sameDevice(status, next)) {
        clearProfiles();
        devices->clearSelection();
    }
    lastRefresh = QTime::currentTime();
    refreshProfiles();
    if (status == next) return;
    status = next;
    populate();
}

void NetworkPlaces::controls() {
    const auto state = status.value("BackendState").toString();
    const bool busy = process.state() != QProcess::NotRunning;
    const bool login = busy && loginCommand(process.arguments());
    const bool running = state == "Running";
    const bool canManage = !busy && signedIn(status);
    reload->setEnabled(!busy);
    properties->setEnabled(canManage);
    routing->setEnabled(canManage);
    tools->setEnabled(!busy && !QStandardPaths::findExecutable("tailscale").isEmpty());
    copy->setEnabled(!busy && !localIPs(status).isEmpty());
    const bool otherAccount = std::any_of(profiles.cbegin(), profiles.cend(), [](const QJsonValue &value) {
        const auto profile = value.toObject();
        return !profile.value("id").toString().isEmpty() && !profile.value("selected").toBool();
    });
    accounts->setEnabled(!busy && !profileQuery && (profilesDenied || otherAccount));
    add->setEnabled(canManage);
    logout->setEnabled(canManage);
    toggle->setEnabled(busy ? login && interruption == Interruption::None
                            : running || state == "Stopped" || state == "NeedsLogin");
    if (login)
        toggle->setText(tr("Cancel"));
    else if (state == "NeedsLogin")
        toggle->setText(tr("Sign in"));
    else
        toggle->setText(running ? tr("Disconnect") : tr("Connect"));
    updateSelection();
    notice = error.isEmpty() ? strings(status.value("Health")).join("\n") : error;
    const bool warning = !notice.isEmpty() && !busy;
    showNotice->setVisible(warning);
    if (copied.isActive())
        hint->setPixmap(art("copy").pixmap(16));
    else
        hint->setPixmap(warning ? style()->standardIcon(QStyle::SP_MessageBoxWarning).pixmap(16) : art("info").pixmap(16));
    message->setStyleSheet(warning && !copied.isActive() ? "color: #9e3900;" : "");
    if (copied.isActive()) return;
    if (busy)
        message->display(loginMessage.isEmpty() ? tr("Working…") : loginMessage);
    else if (warning)
        message->display(notice);
    else
        message->display(lastRefresh.isValid() ? tr("Local Tailscale status at %1").arg(displayTime(lastRefresh))
                                              : tr("Reading network status…"));
}

void NetworkPlaces::copyAddress(const QString &address) {
    if (address.isEmpty()) return;
    QApplication::clipboard()->setText(address);
    copied.start(2000);
    controls();
    message->display(tr("Copied %1").arg(address));
}

QTreeWidgetItem *NetworkPlaces::selectedDevice() const {
    auto *item = devices->currentItem();
    return item && !item->isHidden() && item->isSelected() ? item : nullptr;
}

void NetworkPlaces::updateSelection() {
    const auto *item = selectedDevice();
    const bool available = item && !QHostAddress(item->text(2)).isNull();
    selection->display(item ? item->text(0) : tr("Select a device"));
    copyDevice->setEnabled(available);
    test->setEnabled(available && item->data(0, Qt::UserRole) != SelfKey && process.state() == QProcess::NotRunning);
    details->setEnabled(item && process.state() == QProcess::NotRunning);
}

void NetworkPlaces::testConnection() {
    if (const auto *item = selectedDevice(); item && test->isEnabled())
        showTools("ping", "--c=3 " + item->text(2));
}

void NetworkPlaces::populateIdentity() {
    const auto state = status.value("BackendState").toString();
    const auto self = status.value("Self").toObject();
    const auto network = status.value("CurrentTailnet").toObject();
    const auto user = status.value("User").toObject().value(self.value("UserID").toVariant().toString()).toObject();
    auto login = owner(status, self);
    auto networkName = network.value("Name").toString();
    for (const auto &value : profiles) {
        const auto profile = value.toObject();
        if (profile.value("selected").toBool()) {
            if (login.isEmpty()) login = profile.value("account").toString();
            if (networkName.isEmpty()) networkName = profile.value("tailnet").toString();
        }
    }
    const auto name = user.value("DisplayName").toString();
    if (!name.isEmpty() && name != login)
        login = login.isEmpty() ? name : QString("%1  (%2)").arg(name, login);
    headline->setText(state.isEmpty() ? tr("Unavailable") : connectionState(state));
    headline->setStyleSheet(state == "Running" ? "color: #13731e;" : "color: #74511b;");
    identity->display(login.isEmpty() ? networkName : login);
    identity->setVisible(!login.isEmpty() || !networkName.isEmpty());
    tailnet->display(networkName);
}

void NetworkPlaces::populate() {
    populateIdentity();
    const auto state = status.value("BackendState").toString();
    const auto self = status.value("Self").toObject();
    const auto network = status.value("CurrentTailnet").toObject();
    version->setText(status.value("Version").toString().section('-', 0, 0).left(20));
    const auto localAddresses = localIPs(status);
    const auto localName = tailscaleDeviceName(self);
    overview->setVisible(state == "Running" || state == "Stopped" || !localName.isEmpty() || !localAddresses.isEmpty());
    computer->display(localName.isEmpty() ? tr("This computer") : localName);
    addresses->display(localAddresses.join("    "));
    networkDetails->setVisible(!overview->isHidden() || !network.isEmpty());
    QString dnsText = dnsName(self);
    if (dnsText.isEmpty())
        dnsText = network.value("MagicDNSSuffix").toString(status.value("MagicDNSSuffix").toString());
    dnsTitle->setText("MagicDNS");
    if (network.value("MagicDNSEnabled").isBool()) {
        const auto mode = network.value("MagicDNSEnabled").toBool() ? tr("Enabled") : tr("Disabled");
        if (dnsText.isEmpty())
            dnsText = mode;
        else
            dnsTitle->setText("MagicDNS  ·  " + mode);
    }
    dns->display(dnsText);
    expiry->display(self.value("Expired").toBool() ? tr("Expired") : localTime(self.value("KeyExpiry")));

    const auto exit = status.value("ExitNodeStatus").toObject();
    QString via = strings(exit.value("TailscaleIPs")).value(0).section('/', 0, 0);
    if (via.isEmpty()) via = exit.value("ID").toString();
    const QSignalBlocker blocker(devices);
    const auto *current = selectedDevice();
    const auto selected = current ? current->data(0, Qt::UserRole) : QVariant();
    const int scroll = devices->verticalScrollBar()->value();
    const int horizontal = devices->horizontalScrollBar()->value();
    devices->setSortingEnabled(false);
    devices->clear();
    online = 0;
    const auto addDevice = [&](const QString &key, const QJsonObject &peer) {
        if (peer.isEmpty()) return;
        const auto availability = peer.value("Online");
        const bool connected = availability.toBool();
        const bool active = peer.value("ExitNode").toBool() ||
            (!exit.isEmpty() && exit.value("ID").isString() && exit.value("ID") == peer.value("ID"));
        auto name = tailscaleDeviceName(peer);
        if (key == SelfKey)
            name = name.isEmpty() ? tr("This computer") : name + " (" + tr("This computer") + ")";
        if (active && !name.isEmpty()) via = name;
        if (connected) ++online;
        const auto address = strings(peer.value("TailscaleIPs")).value(0);
        auto stateText = tr("Unknown");
        if (availability.isBool())
            stateText = connected ? tr("Online") : tr("Offline");
        auto *item = new QTreeWidgetItem(devices, {name, stateText, address, peer.value("OS").toString(),
                                                  owner(status, peer)});
        const bool option = peer.value("ExitNodeOption").toBool();
        item->setIcon(0, art(active ? "network-places" : (option ? "networkdrive" : "computer")));
        item->setForeground(1, QColor(connected ? "#14711e" : "#636b78"));
        if (active)
            item->setForeground(0, QColor("#003399"));
        item->setData(0, Qt::UserRole, key);
        item->setData(0, DeviceRole, peer);
        item->setData(0, Qt::UserRole + 1, active || option);
        for (int col = 0; col < devices->columnCount(); ++col)
            item->setToolTip(col, Qt::convertFromPlainText(item->text(col)));
        if (selected == key) devices->setCurrentItem(item);
    };
    if (state == "Running") {
        if (!self.isEmpty() || !localAddresses.isEmpty()) {
            auto local = self;
            local.insert("TailscaleIPs", QJsonArray::fromStringList(localAddresses));
            if (!local.value("Online").isBool()) local.insert("Online", true);
            addDevice(SelfKey, local);
        }
        const auto peers = status.value("Peer").toObject();
        for (auto it = peers.begin(); it != peers.end(); ++it)
            addDevice(it.key(), it.value().toObject());
    }
    if (exit.value("Online") == false)
        via += " (" + tr("Offline") + ")";
    exitNode->display(via.isEmpty() ? tr("None") : via);
    devices->setSortingEnabled(true);
    const bool hasDevices = devices->topLevelItemCount() > 0;
    totals->setVisible(hasDevices);
    search->setVisible(hasDevices);
    deviceFilter->setVisible(hasDevices);
    count->setVisible(hasDevices);
    filter();
    devices->doItemsLayout();
    devices->verticalScrollBar()->setValue(scroll);
    devices->horizontalScrollBar()->setValue(horizontal);
}

void NetworkPlaces::filter() {
    const auto query = search->text().trimmed();
    const int type = deviceFilter->currentIndex();
    int visible = 0;
    for (int i = 0; i < devices->topLevelItemCount(); ++i) {
        auto *item = devices->topLevelItem(i);
        const auto peer = item->data(0, DeviceRole).toJsonObject();
        const auto text = QStringList{item->text(0), item->text(3), item->text(4), dnsName(peer),
                                      peer.value("HostName").toString(), strings(peer.value("TailscaleIPs")).join(' ')}.join(' ');
        const auto availability = peer.value("Online");
        const bool match = text.contains(query, Qt::CaseInsensitive) &&
            (type == 0 || (type == 1 && availability == true) || (type == 2 && availability == false) ||
             (type == 3 && item->data(0, Qt::UserRole + 1).toBool()));
        item->setHidden(!match);
        if (match) ++visible;
    }
    const auto total = devices->topLevelItemCount();
    totals->setText(type || !query.isEmpty() ? tr("%1 of %2 shown").arg(visible).arg(total)
                                             : tr("%1 of %2 online").arg(online).arg(total));
    devices->setVisible(visible > 0);
    deviceActions->setVisible(visible > 0);
    placeholder->setVisible(!visible);
    resetFilter->setVisible(!visible && devices->topLevelItemCount() > 0);
    updateSelection();
    const auto state = status.value("BackendState").toString();
    if (state.isEmpty())
        empty->setText(tr("Check that Tailscale is installed and tailscaled is running."));
    else if (state == "NeedsMachineAuth")
        empty->setText(tr("Ask your network administrator to approve this device."));
    else if (state == "NeedsLogin")
        empty->setText(tr("Sign in to see devices in your network."));
    else if (state != "Running")
        empty->setText(tr("Connect to see other devices in this network."));
    else
        empty->setText(devices->topLevelItemCount() ? tr("No matching devices.") : tr("No other devices are visible."));
}

void NetworkPlaces::showTools(const QString &command, const QString &arguments) {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Tailscale tools"));
    dialog.setWindowIcon(art("properties"));
    resizeForScreen(&dialog, {720, 448});
    auto *layout = new QVBoxLayout(&dialog);
    auto *row = new QHBoxLayout;
    auto *commands = new QComboBox;
    commands->setAccessibleName(tr("Tailscale tools"));
    commands->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    commands->addItems({"netcheck", "dns", "status", "ip", "exit-node", "ping", "file", "serve", "funnel"});
    commands->insertItem(0, tr("Custom command"));
    if (!command.isEmpty())
        commands->setCurrentText(command);
    auto *args = new QLineEdit(arguments);
    args->setMinimumWidth(155);
    args->setClearButtonEnabled(true);
    args->setAccessibleName(tr("Arguments and options"));
    args->setPlaceholderText(tr("Arguments and options"));
    auto *help = new QPushButton(tr("Help"));
    auto *run = new QPushButton(tr("Run"));
    row->addWidget(new QLabel("tailscale"));
    row->addWidget(commands);
    row->addWidget(args, 1);
    row->addWidget(help);
    row->addWidget(run);
    layout->addLayout(row);
    auto *description = new NetworkField(Qt::ElideRight);
    description->setObjectName("key");
    description->hide();
    layout->addWidget(description);
    auto describe = [commands, description] {
        const auto usage = commands->currentData(Qt::ToolTipRole).toString();
        description->setVisible(!usage.isEmpty());
        description->display(usage);
    };
    connect(commands, &QComboBox::currentIndexChanged, &dialog, describe);
    auto *output = new QVBoxLayout;
    layout->addLayout(output, 1);
    auto *footer = new QHBoxLayout;
    auto *state = new QLabel;
    auto *close = new QPushButton(tr("&Close"));
    footer->addWidget(state, 1);
    footer->addWidget(close);
    layout->addLayout(footer);
    connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);

    // The available commands and help follow the installed client. Run it
    // directly as the current user, with the same interactive tty as Updates.
    QProcess catalog;
    catalog.setProcessChannelMode(QProcess::MergedChannels);
    connect(&catalog, &QProcess::finished, &dialog, [&] {
        const auto text = QString::fromUtf8(catalog.readAll()).section("SUBCOMMANDS", 1).section("\n\n", 0, 0);
        static const QRegularExpression line("^  ([a-z][a-z0-9-]*) +(.+)$", QRegularExpression::MultilineOption);
        for (const auto &match : line.globalMatch(text)) {
            auto name = match.captured(1);
            if (commands->findText(name) < 0)
                commands->addItem(name);
            commands->setItemData(commands->findText(name), match.captured(2), Qt::ToolTipRole);
        }
        describe();
    });
    catalog.start("tailscale", {"--help"}, QIODevice::ReadOnly);
    auto execute = [&](bool usage) {
        if (output->count()) {
            auto *old = output->takeAt(0);
            delete old->widget();
            delete old;
        }
        auto *terminal = new UpdateTerminal;
        output->addWidget(terminal);
        QStringList params;
        if (commands->currentIndex() > 0)
            params << commands->currentText();
        if (usage)
            params << "--help";
        else
            params << QProcess::splitCommand(args->text());
        auto busy = [=](bool running) {
            commands->setEnabled(!running);
            args->setEnabled(!running);
            run->setEnabled(!running);
            help->setEnabled(!running);
        };
        busy(true);
        state->setText(tr("Working…"));
        connect(terminal, &UpdateTerminal::completed, &dialog, [=](int code) {
            busy(false);
            state->setText(tr("Exit code %1").arg(code));
            if (usage) args->setFocus();
        });
        terminal->run("tailscale", params);
    };
    connect(commands, &QComboBox::activated, &dialog, [&] {
        args->clear();
        execute(true);
    });
    connect(help, &QPushButton::clicked, &dialog, [&] { execute(true); });
    connect(run, &QPushButton::clicked, &dialog, [&] { execute(false); });
    run->setDefault(true);
    execute(command.isEmpty());
    dialog.exec();
    if (catalog.state() != QProcess::NotRunning) {
        catalog.disconnect(&dialog);
        catalog.kill();
        catalog.waitForFinished(1000);
    }
    refresh();
}

void NetworkPlaces::showDevice() {
    const auto *item = selectedDevice();
    if (!item || process.state() != QProcess::NotRunning) return;
    const auto peer = item->data(0, DeviceRole).toJsonObject();
    QDialog dialog(this);
    const auto name = item->text(0);
    dialog.setWindowTitle(tr("%1 Properties").arg(name));
    dialog.setWindowIcon(art("computer"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *header = new QHBoxLayout;
    header->setSpacing(10);
    header->addWidget(iconLabel("computer", 32));
    auto *title = new NetworkField;
    title->setObjectName("section");
    title->display(name);
    header->addWidget(title, 1);
    auto *state = new QLabel(item->text(1));
    state->setStyleSheet(peer.value("Online") == true ? "color: #14711e;" : "color: #505a6b;");
    header->addWidget(state);
    layout->addLayout(header);
    auto *content = new QWidget;
    auto *groups = new QVBoxLayout(content);
    groups->setContentsMargins(0, 0, 0, 0);
    auto form = [groups](const QString &title) {
        auto *box = new QGroupBox(title);
        box->setStyleSheet("QGroupBox { color: #0046d5; }");
        groups->addWidget(box);
        auto *rows = new QFormLayout(box);
        rows->setHorizontalSpacing(14);
        rows->setVerticalSpacing(6);
        return rows;
    };
    auto row = [](QFormLayout *form, const QString &key, const QString &value) {
        if (value.isEmpty()) return;
        auto *label = new NetworkField;
        label->display(value);
        form->addRow(key, label);
    };
    auto *device = form(tr("Device"));
    const auto host = peer.value("HostName").toString();
    if (host != tailscaleDeviceName(peer))
        row(device, tr("System hostname"), host);
    row(device, tr("Owner"), item->text(4));
    row(device, tr("OS"), item->text(3));
    row(device, tr("Key expiry"), localTime(peer.value("KeyExpiry")));
    auto *network = form(tr("Network details"));
    auto *feedback = new NetworkField;
    feedback->hide();
    feedback->setObjectName("key");
    auto addressRow = [&](const QString &key, const QString &value) {
        if (value.isEmpty()) return;
        auto *line = new QHBoxLayout;
        auto *label = new NetworkField;
        label->display(value);
        line->addWidget(label, 1);
        auto *button = actionButton(tr("Copy"), "copy");
        button->setToolTip(tr("Copy %1").arg(value));
        line->addWidget(button);
        connect(button, &QToolButton::clicked, &dialog, [feedback, value] {
            QApplication::clipboard()->setText(value);
            feedback->display(tr("Copied %1").arg(value));
            feedback->show();
        });
        network->addRow(key, line);
    };
    for (const auto &address : strings(peer.value("TailscaleIPs")))
        addressRow(address.contains(':') ? "IPv6" : "IPv4", address);
    addressRow("MagicDNS", dnsName(peer));
    if (peer.value("Online") != true)
        row(network, tr("Last seen"), localTime(peer.value("LastSeen")));
    if (item->data(0, Qt::UserRole) != SelfKey) {
        row(network, tr("Last handshake"), localTime(peer.value("LastHandshake")));
        if (peer.value("Active").toBool())
            row(network, tr("Connection"), peer.value("CurAddr").toString().isEmpty()
                ? tr("Relay via %1").arg(peer.value("Relay").toString()) : tr("Direct"));
        row(network, tr("Received / sent"), QLocale().formattedDataSize(peer.value("RxBytes").toInteger()) + " / " +
                                             QLocale().formattedDataSize(peer.value("TxBytes").toInteger()));
    }
    groups->addStretch();
    layout->addWidget(scrollPage(content), 1);
    auto *footer = new QHBoxLayout;
    footer->addWidget(feedback, 1);
    auto *close = new QPushButton(tr("&Close"));
    connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);
    close->setDefault(true);
    footer->addWidget(close, 0, Qt::AlignRight);
    layout->addLayout(footer);
    dialog.setMinimumWidth(420);
    resizeForScreen(&dialog, {474, dialog.sizeHint().height()});
    dialog.exec();
}

void NetworkPlaces::switchAccount() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Switch account…"));
    dialog.setWindowIcon(art("shared"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *list = new QTreeWidget;
    list->setRootIsDecorated(false);
    list->setTextElideMode(Qt::ElideMiddle);
    list->setHeaderLabels({tr("Account"), tr("Tailnet"), tr("Account nickname"), "ID"});
    list->header()->setStretchLastSection(false);
    list->setColumnWidth(0, 262);
    list->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    list->setColumnWidth(2, 116);
    list->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    layout->addWidget(list);
    QTreeWidgetItem *current = nullptr;
    for (const auto &value : profiles) {
        const auto profile = value.toObject();
        const auto id = profile.value("id").toString();
        if (id.isEmpty() || id.startsWith('-')) continue;
        auto *item = new QTreeWidgetItem(list, {profile.value("account").toString(), profile.value("tailnet").toString(),
                                               profile.value("nickname").toString(), id});
        if (profile.value("selected").toBool()) {
            current = item;
            item->setIcon(0, art("network-places"));
            auto font = list->font();
            font.setBold(true);
            item->setFont(0, font);
            list->setCurrentItem(item);
        }
        for (int col = 0; col < list->columnCount(); ++col)
            item->setToolTip(col, Qt::convertFromPlainText(item->text(col)));
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *confirm = buttons->button(QDialogButtonBox::Ok);
    confirm->setText(tr("Switch account"));
    layout->addWidget(buttons);
    auto enable = [=] {
        confirm->setEnabled(list->currentItem() && list->currentItem()->isSelected() && list->currentItem() != current);
    };
    connect(list, &QTreeWidget::itemSelectionChanged, &dialog, enable);
    connect(list, &QTreeWidget::itemActivated, confirm, &QPushButton::click);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    enable();
    resizeForScreen(&dialog, {622, 82 + qBound(3, list->topLevelItemCount(), 10) * 26});
    if (dialog.exec() == QDialog::Accepted && confirm->isEnabled())
        start({"switch", list->currentItem()->text(3)});
}

int runTailscale(bool settings) {
    QApplication::setDesktopFileName("luna-tailscale");
    const QString service = "org.alextjy.LunaTailscale";
    auto bus = QDBusConnection::sessionBus();
    NetworkPlaces window;
    QApplication::setApplicationDisplayName(window.windowTitle());
    if (bus.isConnected()) {
        bus.registerObject("/", &window, QDBusConnection::ExportScriptableSlots);
        if (!bus.registerService(service)) {
            auto message = QDBusMessage::createMethodCall(service, "/", service, "present");
            message << settings;
            return bus.call(message).type() == QDBusMessage::ErrorMessage ? 1 : 0;
        }
    }
    window.present(settings);
    return QApplication::exec();
}
