#include "mihomo.h"
#include "k1.h"
#include "skin.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QTreeWidget>
#include <QMessageBox>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>

namespace {
QLabel *plainLabel(const QString &text = {}) {
    auto *label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

QIcon nodeIcon(const QString &name) {
    // Location badges are only used for names that explicitly identify the city.
    static const QList<QPair<QString, QString>> cities{
        {"Tokyo", "tokyo"}, {"东京", "tokyo"}, {"東京", "tokyo"},
        {"Hong Kong", "hk"}, {"香港", "hk"}, {"Osaka", "osaka"}, {"大阪", "osaka"},
        {"Singapore", "sg"}, {"新加坡", "sg"}, {"新加坡市", "sg"},
        {"Seattle", "sea"}, {"西雅图", "sea"}, {"西雅圖", "sea"},
        {"Frankfurt", "de"}, {"法兰克福", "de"}, {"法蘭克福", "de"}
    };
    for (const auto &[city, icon] : cities) {
        if (name.startsWith(city, Qt::CaseInsensitive) &&
            (name.size() == city.size() || !name[city.size()].isLetter()))
            return art(icon);
    }
    return art("network-places");
}

QFormLayout *section(QVBoxLayout *layout, const QString &title) {
    auto *box = new QGroupBox(title);
    layout->addWidget(box);
    auto *form = new QFormLayout(box);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setHorizontalSpacing(K1::group);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setVerticalSpacing(K1::row - K1::buttonHeight);
    return form;
}

}

MihomoWindow::MihomoWindow() {
    setWindowTitle(tr("Broadband Connection"));
    setWindowIcon(art("broadband"));
    resizeForScreen(this, {900, 610});
    network.setProxy(QNetworkProxy::NoProxy);
    auto *layout = K1::toolLayout(this);
    auto *banner = new QFrame;
    banner->setObjectName("dialup");
    banner->setAccessibleName(tr("Mihomo Control Panel"));
    auto *top = K1::header(banner);
    auto *title = plainLabel();
    title->setObjectName("title");
    K1::headingLabel(title);
    top->addWidget(title);
    status = plainLabel();
    status->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    top->addWidget(status, 1);
    refreshButton = new QPushButton(tr("&Refresh"));
    top->addWidget(refreshButton);
    tabs = K1::pages();
    K1::band(layout, banner, tabs, "Mihomo");
    groups = scrollPage(groupsPage());
    tabs->addTab(groups, art("broadband"), tr("Proxy groups"));
    tabs->addTab(scrollPage(generalPage()), art("settings"), tr("General"));
    ports = scrollPage(portsPage());
    tabs->addTab(ports, art("networkdrive"), tr("Ports"));
    tabs->addTab(scrollPage(tunPage()), art("network-places"), "TUN");
    controller = scrollPage(controllerPage());
    tabs->addTab(controller, art("computer"), tr("Controller"));
    tabs->addTab(advancedPage(), art("properties"), tr("Advanced"));
    activity = scrollPage(activityPage());
    tabs->addTab(activity, art("info"), tr("Activity"));
    for (const auto &[key, field] : fields.asKeyValueRange()) {
        field->setObjectName(key);
        field->setToolTip(key);
    }
    auto updateTitle = [this, title] {
        title->setText(K1::buttonLabel(tabs->tabText(tabs->currentIndex())));
    };
    connect(tabs->tabBar(), &QTabBar::currentChanged, title, updateTitle);
    updateTitle();
    layout->addWidget(tabs, 1);
    message = plainLabel();
    message->setObjectName("message");
    message->setContentsMargins(K1::pad, K1::tight, K1::pad, K1::tight);
    message->setProperty("k1", "caption");
    K1::band(layout, message, tabs);

    auto *actions = K1::footer(layout, tabs);
    actions->addStretch();
    okButton = new QPushButton(tr("OK"));
    okButton->setDefault(true);
    actions->addWidget(okButton);
    auto *cancel = new QPushButton(tr("Cancel"));
    actions->addWidget(cancel);
    applyButton = new QPushButton(tr("&Apply"));
    actions->addWidget(applyButton);
    const auto help = tr("Changes apply to the running core. Restarting Mihomo restores the configuration file.");
    applyButton->setToolTip(help);
    okButton->setToolTip(help);
    connect(okButton, &QPushButton::clicked, this, [this] { apply(true); });
    connect(applyButton, &QPushButton::clicked, this, [this] { apply(false); });
    connect(cancel, &QPushButton::clicked, this, &QWidget::close);
    connect(refreshButton, &QPushButton::clicked, this, &MihomoWindow::refresh);
    new QShortcut(QKeySequence::Refresh, this, [this] { refreshButton->click(); });
    new QShortcut(QKeySequence(Qt::Key_Escape), this, [this] {
        if (probeSettings->isVisible() && probeSettings->isChecked()) {
            probeSettings->setChecked(false);
            probeSettings->setFocus();
        } else {
            close();
        }
    });
    connect(tabs, &QTabWidget::currentChanged, this, [this] {
        controls();
        if (!ready())
            return;
        if (tabs->currentWidget() == groups)
            readGroups();
        else if (tabs->currentWidget() == activity)
            readActivity();
        else
            notice({});
    });
    controls();
}

QComboBox *MihomoWindow::choice(const QString &key, const QList<QPair<QString, QString>> &options) {
    auto *combo = new QComboBox;
    for (const auto &[value, text] : options)
        combo->addItem(text, value);
    fields.insert(key, combo);
    connect(combo, &QComboBox::currentIndexChanged, this, &MihomoWindow::controls);
    return combo;
}

QCheckBox *MihomoWindow::check(const QString &key, const QString &label) {
    auto *box = new QCheckBox(label);
    fields.insert(key, box);
    connect(box, &QCheckBox::toggled, this, &MihomoWindow::controls);
    return box;
}

QLineEdit *MihomoWindow::textField(const QString &key, const QString &hint) {
    auto *edit = new QLineEdit;
    edit->setPlaceholderText(hint);
    fields.insert(key, edit);
    connect(edit, &QLineEdit::textChanged, this, &MihomoWindow::controls);
    return edit;
}

QLineEdit *MihomoWindow::listField(const QString &key, const QString &hint) {
    defaults.insert(key, QJsonArray());
    return textField(key, hint.isEmpty() ? tr("Comma-separated values") : hint);
}

QSpinBox *MihomoWindow::number(const QString &key) {
    auto *spin = new QSpinBox;
    spin->setRange(0, 65535);
    fields.insert(key, spin);
    connect(spin, &QSpinBox::valueChanged, this, &MihomoWindow::controls);
    return spin;
}

QWidget *MihomoWindow::generalPage() {
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    auto *proxy = section(layout, tr("Proxy settings"));
    proxy->addRow(tr("Proxy mode"), choice("mode", {
        {"rule", tr("Rule")}, {"global", tr("Global")}, {"direct", tr("Direct")}}));
    proxy->addRow(tr("Log level"), choice("log-level", {
        {"silent", tr("Silent")}, {"error", tr("Error")}, {"warning", tr("Warning")},
        {"info", tr("Information")}, {"debug", tr("Debug")}}));
    proxy->addRow(tr("Process lookup"), choice("find-process-mode", {
        {"strict", tr("As needed")}, {"always", tr("Always")}, {"off", tr("Never")}}));
    proxy->addRow(tr("Outbound interface"), textField("interface-name", tr("Select automatically")));

    auto *options = section(layout, tr("Connection options"));
    options->addRow(check("ipv6", tr("Enable IPv6")));
    options->addRow(check("tcp-concurrent", tr("Connect to multiple IPs concurrently")));
    options->addRow(check("sniffing", tr("Sniff domain names")));
    layout->addStretch();
    return page;
}

QWidget *MihomoWindow::portsPage() {
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    auto *columns = new QHBoxLayout;
    auto *listeners = new QVBoxLayout;
    auto *access = new QVBoxLayout;
    columns->addLayout(listeners, 1);
    columns->addLayout(access, 1);
    layout->addLayout(columns);
    auto *ports = section(listeners, tr("Listening ports (0 to disable)"));
    const QStringList names{tr("Mixed (HTTP and SOCKS)"), "HTTP", "SOCKS", "Redir", "TProxy"};
    for (int i = 0; i < portKeys.size(); ++i)
        ports->addRow(names[i], number(portKeys[i]));
    listeners->addStretch();
    auto *lan = section(access, tr("Local network"));
    lan->addRow(check("allow-lan", tr("Allow connections from the LAN")));
    lan->addRow(tr("Bind address"), textField("bind-address", tr("* for all interfaces")));
    auto *ranges = section(access, tr("Access by IP range"));
    ranges->setRowWrapPolicy(QFormLayout::WrapAllRows);
    ranges->addRow(tr("Allow"), listField("lan-allowed-ips", "0.0.0.0/0, ::/0"));
    ranges->addRow(tr("Block"), listField("lan-disallowed-ips", "192.168.1.0/24"));
    ranges->addRow(tr("Skip authentication"), listField("skip-auth-prefixes", "127.0.0.1/32, ::1/128"));
    access->addStretch();
    layout->addStretch();
    return page;
}

QWidget *MihomoWindow::tunPage() {
    auto *page = new QWidget;
    auto *columns = new QHBoxLayout(page);
    auto *adapter = new QVBoxLayout;
    auto *routing = new QVBoxLayout;
    columns->addLayout(adapter, 1);
    columns->addLayout(routing, 1);
    auto *tun = section(adapter, tr("Virtual network adapter"));
    tun->addRow(check("tun.enable", tr("Enable TUN")));
    tun->addRow(tr("Network stack"), choice("tun.stack", {
        {"System", tr("System")}, {"gVisor", "gVisor"}, {"Mixed", tr("Mixed")}, {"Mips", "Mips"}}));
    tun->addRow(tr("Device"), textField("tun.device", tr("Select automatically")));
    tun->addRow(tr("MTU (0 for automatic)"), number("tun.mtu"));
    auto *dns = section(adapter, "DNS");
    dns->addRow(tr("DNS mode"), textField("tun.dns-mode", tr("Default")));
    dns->addRow(tr("DNS hijacking"), listField("tun.dns-hijack", "any:53, tcp://any:53"));
    adapter->addStretch();
    auto *route = section(routing, tr("Routing"));
    route->addRow(check("tun.auto-route", tr("Set up routes automatically")));
    route->addRow(check("tun.auto-detect-interface", tr("Detect the outbound interface")));
    route->addRow(check("tun.strict-route", tr("Use strict routing")));
    route->addRow(check("tun.auto-redirect", tr("Redirect traffic automatically")));
    defaults.insert("tun.mtu", 0);
    defaults.insert("tun.auto-redirect", false);
    defaults.insert("tun.strict-route", false);
    routing->addStretch();
    return page;
}

QWidget *MihomoWindow::groupsPage() {
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *form = new QFormLayout;
    form->setHorizontalSpacing(K1::gap);
    group = new QComboBox;
    group->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    form->addRow(tr("Proxy group"), group);
    nodeSearch = new QLineEdit;
    nodeSearch->addAction(art("find"), QLineEdit::LeadingPosition);
    nodeSearch->setAccessibleName(tr("Find a node"));
    nodeSearch->setPlaceholderText(tr("Find a node"));
    nodeSearch->setClearButtonEnabled(true);
    auto *filters = new QHBoxLayout;
    filters->setContentsMargins(K1::pad, K1::inset, K1::pad, K1::inset);
    filters->setSpacing(K1::inset);
    filters->addLayout(form, 3);
    filters->addWidget(nodeSearch, 2);
    layout->addLayout(filters);
    nodes = new QTreeWidget;
    K1::rows(nodes, K1::item);
    nodes->setAccessibleName(tr("Proxy nodes"));
    nodes->setHeaderLabels({tr("Proxy nodes"), tr("Latency")});
    nodes->setRootIsDecorated(false);
    nodes->setUniformRowHeights(true);
    nodes->header()->setStretchLastSection(false);
    nodes->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    nodes->header()->setSectionResizeMode(1, QHeaderView::Fixed);
    const QFontMetrics latencyFont(K1::monoFont(K1::small));
    const auto latencyWidth = qMax(latencyFont.horizontalAdvance(tr("Timeout")),
                                   latencyFont.horizontalAdvance(tr("%1 ms").arg(60000)));
    nodes->setColumnWidth(1, qMax(K1::touch * 2, latencyWidth) + K1::touch);
    nodes->headerItem()->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    auto *list = new QHBoxLayout;
    list->setContentsMargins(K1::pad, 0, K1::pad, 0);
    list->addWidget(nodes);
    layout->addLayout(list, 1);
    connect(nodeSearch, &QLineEdit::textChanged, this, [this] {
        for (int i = 0; i < nodes->topLevelItemCount(); ++i) {
            auto *item = nodes->topLevelItem(i);
            item->setHidden(!item->text(0).contains(nodeSearch->text().trimmed(), Qt::CaseInsensitive));
        }
        controls();
    });
    auto *options = new QWidget;
    auto *probe = new QHBoxLayout(options);
    probe->setContentsMargins(K1::pad, K1::inset, K1::pad, K1::inset);
    probe->setSpacing(K1::gap);
    testUrl = new QLineEdit("https://www.gstatic.com/generate_204");
    testUrl->setObjectName("probeUrl");
    testUrl->setAccessibleName(tr("Test URL"));
    testTimeout = new QSpinBox;
    testTimeout->setRange(100, 60000);
    testTimeout->setSingleStep(500);
    testTimeout->setValue(5000);
    testTimeout->setSuffix(tr(" ms"));
    testTimeout->setAccessibleName(tr("Timeout"));
    probe->addWidget(new QLabel(tr("Test URL")));
    probe->addWidget(testUrl, 1);
    probe->addWidget(testTimeout);
    layout->addWidget(options);
    options->hide();
    auto *actions = K1::footer(layout);
    selectedNode = new K1::ValueLabel;
    selectedNode->setProperty("k1", "caption");
    actions->addWidget(selectedNode, 1);
    probeSettings = new QToolButton;
    probeSettings->setObjectName("probeSettings");
    probeSettings->setIcon(art("settings"));
    probeSettings->setAccessibleName(tr("Test URL") + " · " + tr("Timeout"));
    probeSettings->setToolTip(probeSettings->accessibleName());
    probeSettings->setCheckable(true);
    probeSettings->setMinimumSize(K1::buttonHeight, K1::buttonHeight);
    actions->addWidget(probeSettings);
    connect(probeSettings, &QToolButton::toggled, this, [this, options](bool expanded) {
        options->setVisible(expanded);
        if (expanded) {
            testUrl->setFocus();
            testUrl->selectAll();
        }
    });
    testButton = new QPushButton(tr("Test latency"));
    testButton->setIcon(art("signal"));
    actions->addWidget(testButton);
    connect(testUrl, &QLineEdit::returnPressed, testButton, &QPushButton::click);
    unpinButton = new QPushButton(tr("Resume automatic selection"));
    actions->addWidget(unpinButton);
    connect(unpinButton, &QPushButton::clicked, this, [this] {
        notice(tr("Resuming automatic selection…"));
        request("DELETE", "/proxies/" + QUrl::toPercentEncoding(group->currentText()), {},
                [this](const auto &) { readGroups(QStringLiteral("")); });
    });
    switchButton = new QPushButton(tr("Switch node"));
    switchButton->setToolTip(tr("Switch node takes effect immediately for new connections."));
    actions->addWidget(switchButton);
    connect(group, &QComboBox::currentIndexChanged, this, &MihomoWindow::listNodes);
    connect(nodes, &QTreeWidget::itemSelectionChanged, this, &MihomoWindow::controls);
    connect(nodes, &QTreeWidget::itemActivated, this, [this] { switchButton->click(); });
    connect(testButton, &QPushButton::clicked, this, &MihomoWindow::testLatency);
    connect(switchButton, &QPushButton::clicked, this, &MihomoWindow::switchNode);
    return page;
}

QWidget *MihomoWindow::controllerPage() {
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    auto *form = section(layout, tr("Local Mihomo controller"));
    host = new QComboBox;
    host->addItems({"127.0.0.1", "[::1]"});
    port = new QSpinBox;
    port->setObjectName("controller-port");
    port->setRange(1, 65535);
    port->setValue(9090);
    secret = new QLineEdit;
    secret->setObjectName("secret");
    secret->setEchoMode(QLineEdit::Password);
    secret->setPlaceholderText(tr("Optional, for this window only"));
    form->addRow(tr("Address"), host);
    form->addRow(tr("Controller port"), port);
    form->addRow(tr("API secret"), secret);
    const auto help = tr("Use the external-controller address and secret from your Mihomo configuration.");
    for (auto *field : QList<QWidget *>{host, port, secret}) {
        field->setToolTip(help);
        field->setAccessibleDescription(help);
    }
    reloadButton = new QPushButton(tr("Reload configuration file…"));
    auto *files = section(layout, tr("Configuration"));
    yamlButton = new QPushButton(tr("Load YAML…"));
    auto *actions = new QHBoxLayout;
    actions->addWidget(reloadButton);
    actions->addWidget(yamlButton);
    files->addRow(actions);
    connect(yamlButton, &QPushButton::clicked, this, &MihomoWindow::loadYaml);

    layout->addStretch();
    connect(reloadButton, &QPushButton::clicked, this, &MihomoWindow::reloadFile);
    connect(secret, &QLineEdit::returnPressed, this, [this] { refreshButton->click(); });
    auto edited = [this] {
        connected = false;
        if (auto *previous = std::exchange(pending, nullptr))
            previous->abort();
        yamlDraft.clear();
        delays.clear();
        group->clear();
        status->setText(tr("Disconnected"));
        notice(tr("Click Connect to read the current settings."));
        controls();
    };
    auto endpointChanged = [this, edited] {
        const QSignalBlocker blocker(secret);
        secret->clear();
        edited();
    };
    connect(host, &QComboBox::currentIndexChanged, this, endpointChanged);
    connect(port, &QSpinBox::valueChanged, this, endpointChanged);
    connect(secret, &QLineEdit::textChanged, this, edited);
    return page;
}

void MihomoWindow::present() {
    const bool first = !isVisible();
    if (isMinimized())
        showNormal();
    show();
    raise();
    activateWindow();
    if (first)
        refresh();
}

void MihomoWindow::controls() {
    tabs->setEnabled(!pending);
    for (int i = 0; i < tabs->count(); ++i)
        tabs->setTabEnabled(i, connected || tabs->widget(i) == controller);
    refreshButton->setText(connected ? tr("&Refresh") : tr("Connect"));
    refreshButton->setEnabled(!pending);
    okButton->setEnabled(ready());
    const bool edited = connected && !values(true).isEmpty();
    applyButton->setEnabled(ready() && edited);
    applyButton->parentWidget()->setVisible(edited || tabs->currentWidget() != groups);
    reloadButton->setEnabled(ready());
    yamlButton->setEnabled(ready());
    const auto proxy = group->currentData().toJsonObject();
    const auto current = proxy.value("now").toString();
    const auto type = proxy.value("type").toString();
    const bool automatic = type == "URLTest" || type == "Fallback";
    unpinButton->setVisible(automatic);
    unpinButton->setEnabled(ready() && automatic && !proxy.value("fixed").toString().isEmpty());
    testButton->setEnabled(ready() && nodes->topLevelItemCount() > 0);
    const auto chosen = automatic ? proxy.value("fixed").toString() : current;
    const auto *node = nodes->selectedItems().value(0);
    switchButton->setEnabled(ready() && (type == "Selector" || automatic)
                            && node && !node->isHidden() && node->text(0) != chosen);
    activityControls();
}

void MihomoWindow::notice(const QString &text, bool error) {
    message->setStyleSheet(QString("color: %1").arg(error ? K1::danger : K1::railText));
    message->setText(text);
    message->setVisible(!text.isEmpty());
}

void MihomoWindow::request(const QByteArray &method, const QByteArray &path, const QJsonObject &body,
                           std::function<void(const QJsonObject &)> done) {
    if (pending)
        return;
    const auto address = host->currentText().toLatin1() + ":" + QByteArray::number(port->value());
    QNetworkRequest request(QUrl::fromEncoded("http://" + address + path));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    if (!secret->text().isEmpty())
        request.setRawHeader("Authorization", "Bearer " + secret->text().toUtf8());
    const auto data = method == "GET" ? QByteArray{} : QJsonDocument(body).toJson(QJsonDocument::Compact);
    auto *reply = network.sendCustomRequest(request, method, data);
    pending = reply;
    controls();
    const int timeout = path.startsWith("/group/") ? testTimeout->value() + 3000 : method == "GET" ? 12000 : 30000;
    QTimer::singleShot(timeout, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > 8 * 1024 * 1024)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, method, path, done] {
        reply->deleteLater();
        if (pending != reply)
            return;
        pending = nullptr;
        const auto code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto result = reply->isOpen() ? QJsonDocument::fromJson(reply->readAll()).object() : QJsonObject{};
        const bool auth = code == 401 || code == 403;
        const bool failed = reply->error() || code < 200 || code >= 300;
        const bool reading = method == "GET" && path == "/configs";
        const bool measuring = path.startsWith("/group/");
        if (auth || (!code && !measuring) || (reading && (failed || !result.value("mode").isString()))) {
            connected = false;
            status->setText(tr("Disconnected"));
            tabs->setCurrentWidget(controller);
            controls();
            if (auth) {
                notice(tr("Access denied. Check the API secret and reconnect."), true);
                secret->setFocus();
                secret->selectAll();
            } else {
                notice(tr("Cannot read the settings. Check that Mihomo is running and the controller port is correct."), true);
            }
            return;
        }
        if (measuring && (failed || result.isEmpty())) {
            notice(tr("Latency test failed. Try again."), true);
        } else if (code == 400 && method == "PUT" && path.startsWith("/configs") && !yamlDraft.isEmpty()) {
            notice(tr("Mihomo rejected this configuration. Open Load YAML to correct the draft."), true);
        } else if (failed) {
            notice(tr("Mihomo could not complete the request (HTTP %1). Refresh to check the current settings.").arg(code), true);
        } else if (path == "/group" && !result.value("proxies").isArray()) {
            notice(tr("Invalid proxy group list. Refresh to try again."), true);
        } else {
            done(result);
        }
        controls();
    });
}

void MihomoWindow::refresh() {
    if (pending)
        return;
    if (!values(true).isEmpty() && QMessageBox::question(this, windowTitle(),
            tr("Discard pending edits and refresh the settings?"), QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes)
        return;
    const bool reconnect = !connected;
    status->setText(tr("Connecting…"));
    notice(tr("Reading Mihomo settings…"));
    request("GET", "/configs", {}, [this, reconnect](const auto &config) {
        load(config);
        if (reconnect) {
            const QSignalBlocker blocker(tabs);
            tabs->setCurrentWidget(groups);
            group->setFocus();
        }
        if (tabs->currentWidget() == groups)
            readGroups();
        else if (tabs->currentWidget() == activity)
            readActivity();
    });
}

void MihomoWindow::readGroups(const QString &expected) {
    const auto previous = group->currentText();
    group->clear();
    notice(tr("Reading proxy groups…"));
    request("GET", "/group", {}, [this, previous, expected](const auto &result) {
        const QSignalBlocker blocker(group);
        for (const auto &item : result.value("proxies").toArray()) {
            const auto proxy = item.toObject();
            const auto name = proxy.value("name").toString();
            if (name.isEmpty() || !proxy.value("all").isArray())
                continue;
            group->addItem(name, proxy);
        }
        const int index = group->findText(previous);
        if (index >= 0)
            group->setCurrentIndex(index);
        listNodes();
        // An automatic group may still be using a fallback for a pinned node.
        const auto proxy = group->currentData().toJsonObject();
        const auto selection = proxy.value("fixed").toString(proxy.value("now").toString());
        if (!expected.isNull() && (index < 0 || selection != expected))
            notice(tr("Mihomo did not switch to the selected node."), true);
        else if (!group->count())
            notice(tr("This configuration has no proxy groups."));
        else
            notice({});
    });
}

void MihomoWindow::listNodes() {
    const QSignalBlocker blocker(nodes);
    nodeSearch->clear();
    nodes->clear();
    const auto proxy = group->currentData().toJsonObject();
    const auto current = proxy.value("now").toString();
    const auto pinned = proxy.value("fixed").toString();
    const auto type = proxy.value("type").toString();
    const QHash<QString, QString> groupTypes{
        {"Selector", tr("Manual selection")}, {"URLTest", tr("Latency test")},
        {"Fallback", tr("Failover")}, {"LoadBalance", tr("Load balancing")}, {"Relay", tr("Proxy chain")}
    };
    auto summary = groupTypes.value(type, type) + "    " +
                   tr("Current node: %1").arg(current.isEmpty() ? tr("Select automatically") : current);
    if (!pinned.isEmpty())
        summary += "    " + tr("Pinned node") + " " + pinned;
    selectedNode->display(proxy.isEmpty() ? QString() : summary);
    for (const auto &value : proxy.value("all").toArray()) {
        const auto name = value.toString();
        if (name.isEmpty())
            continue;
        auto *item = new QTreeWidgetItem(nodes, {name});
        item->setToolTip(0, Qt::convertFromPlainText(name));
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        item->setFont(1, K1::monoFont(K1::small));
        item->setIcon(0, nodeIcon(name));
        if (name == current) {
            item->setIcon(1, art("check"));
            item->setToolTip(1, Qt::convertFromPlainText(tr("Current node: %1").arg(current)));
            nodes->setCurrentItem(item);
        }
    }
    showLatency();
    controls();
}

void MihomoWindow::testLatency() {
    const auto name = group->currentText();
    if (!ready() || name.isEmpty())
        return;
    const QUrl url(testUrl->text().trimmed(), QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || (url.scheme() != "https" && url.scheme() != "http")) {
        notice(tr("Enter an HTTP or HTTPS URL."), true);
        probeSettings->setChecked(true);
        testUrl->setFocus();
        return;
    }
    const auto path = "/group/" + QUrl::toPercentEncoding(name) + "/delay?url="
                      + QUrl::toPercentEncoding(url.toString()) + "&timeout=" + QByteArray::number(testTimeout->value());
    probeSettings->setChecked(false);
    notice(tr("Testing latency…"));
    request("GET", path, {}, [this, name](const auto &result) {
        delays.insert(name, result);
        showLatency();
        notice({});
    });
}

void MihomoWindow::showLatency() {
    const auto result = delays.value(group->currentText());
    for (int i = 0; i < nodes->topLevelItemCount(); ++i) {
        auto *item = nodes->topLevelItem(i);
        const int delay = result.value(item->text(0)).toInt();
        const bool valid = delay > 0 && delay < 65535;
        item->setText(1, result.isEmpty() ? QStringLiteral("–") : valid ? tr("%1 ms").arg(delay) : tr("Timeout"));
        item->setForeground(1, !valid && !result.isEmpty() ? QBrush(QColor(K1::danger)) : QBrush());
    }
}

void MihomoWindow::switchNode() {
    const auto *node = nodes->selectedItems().value(0);
    if (!node)
        return;
    const auto selected = node->text(0);
    const auto path = "/proxies/" + QUrl::toPercentEncoding(group->currentText());
    notice(tr("Switching proxy node…"));
    request("PUT", path, {{"name", selected}}, [this, selected](const auto &) { readGroups(selected); });
}

int runMihomo() {
    QApplication::setDesktopFileName("luna-mihomo");
    const QString service = "org.alextjy.LunaMihomo";
    auto bus = QDBusConnection::sessionBus();
    MihomoWindow window;
    QApplication::setApplicationDisplayName(window.windowTitle());
    if (bus.isConnected()) {
        bus.registerObject("/", &window, QDBusConnection::ExportScriptableSlots);
        if (!bus.registerService(service)) {
            auto message = QDBusMessage::createMethodCall(service, "/", service, "present");
            return bus.call(message).type() == QDBusMessage::ErrorMessage ? 1 : 0;
        }
    }
    window.present();
    return QApplication::exec();
}
