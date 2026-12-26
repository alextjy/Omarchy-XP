#include "tailscale.h"
#include "k1.h"
#include "skin.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHostAddress>
#include <QLabel>
#include <QMessageBox>
#include <QRegularExpression>
#include <QLineEdit>
#include <QPushButton>
#include <QTabWidget>
#include <algorithm>

// Older clients expose the daemon's field names instead of "tailscale get".
QJsonObject legacyTailscaleSettings(const QJsonObject &raw) {
    QJsonObject prefs{
        {"accept-dns", raw.value("CorpDNS")}, {"accept-routes", raw.value("RouteAll")},
        {"ssh", raw.value("RunSSH")}, {"webclient", raw.value("RunWebClient")},
        {"shields-up", raw.value("ShieldsUp")}, {"hostname", raw.value("Hostname")},
        {"nickname", raw.value("ProfileName")}, {"update-check", raw.value("AutoUpdate").toObject().value("Check")},
        {"exit-node-allow-lan-access", raw.value("ExitNodeAllowLANAccess")},
        {"advertise-connector", raw.value("AppConnector").toObject().value("Advertise")},
        {"auto-update", raw.value("AutoUpdate").toObject().value("Apply")},
        {"operator", raw.value("OperatorUser")}, {"report-posture", raw.value("PostureChecking")},
        {"relay-server-port", raw.value("RelayServerPort")}
    };
    for (const auto &[key, negative] : {qMakePair("snat-subnet-routes", "NoSNAT"),
                                        qMakePair("stateful-filtering", "NoStatefulFiltering")}) {
        if (raw.value(negative).isBool())
            prefs.insert(key, !raw.value(negative).toBool());
    }
    const QStringList modes{"off", "nodivert", "on"};
    const auto mode = raw.value("NetfilterMode");
    if (mode.isDouble() && mode.toInt(-1) >= 0 && mode.toInt() < modes.size())
        prefs.insert("netfilter-mode", modes.at(mode.toInt()));
    else if (modes.contains(mode.toString()))
        prefs.insert("netfilter-mode", mode);
    const auto endpoints = raw.value("RelayServerStaticEndpoints");
    if (endpoints.isArray() || endpoints.isNull())
        prefs.insert("relay-server-static-endpoints", endpoints.toVariant().toStringList().join(','));
    auto node = raw.value("ExitNodeID").toString();
    if (node.isEmpty()) node = raw.value("ExitNodeIP").toString();
    if (!raw.value("AutoExitNode").toString().isEmpty())
        node = "auto:" + raw.value("AutoExitNode").toString();
    if (raw.contains("ExitNodeID") || raw.contains("ExitNodeIP"))
        prefs.insert("exit-node", node);
    if (raw.value("AdvertiseRoutes").isArray() || raw.value("AdvertiseRoutes").isNull()) {
        const auto routes = raw.value("AdvertiseRoutes").toArray();
        QStringList subnets;
        bool advertise = false;
        for (const auto &route : routes) {
            if (route == "0.0.0.0/0" || route == "::/0")
                advertise = true;
            else
                subnets << route.toString();
        }
        prefs.insert("advertise-routes", subnets.join(','));
        prefs.insert("advertise-exit-node", advertise);
    }
    return prefs;
}

namespace {
void exitNodes(QComboBox *combo, const QJsonObject &status, const QString &current, bool automatic) {
    combo->addItem(QObject::tr("None"), "");
    if (automatic)
        combo->addItem(QObject::tr("Select automatically"), "auto:any");
    QList<QPair<QString, QString>> choices;
    const auto peers = status.value("Peer").toObject();
    for (const auto &value : peers) {
        const auto peer = value.toObject();
        if (!peer.value("ExitNodeOption").toBool() && !peer.value("ExitNode").toBool())
            continue;
        const auto ips = peer.value("TailscaleIPs").toArray();
        const auto address = ips.at(0).toString();
        if (QHostAddress(address).isNull()) continue;
        const bool selected = !current.isEmpty() && (peer.value("ID") == current || ips.contains(current));
        if (!selected && !peer.value("Online").toBool()) continue;
        const auto name = tailscaleDeviceName(peer);
        auto label = name == address ? address : QString("%1  (%2)").arg(name, address);
        if (peer.value("Online") == false)
            label += "  (" + QObject::tr("Offline") + ")";
        choices.append({label, selected ? current : address});
    }
    std::sort(choices.begin(), choices.end(), [](const auto &a, const auto &b) {
        return QString::localeAwareCompare(a.first, b.first) < 0;
    });
    for (const auto &[label, value] : choices)
        combo->addItem(label, value);
    // Preserve the selection even while the exit node is missing from the netmap.
    if (combo->findData(current) < 0)
        combo->addItem(QObject::tr("%1 (unavailable)").arg(current), current);
    for (int i = 0; i < combo->count(); ++i)
        combo->setItemData(i, combo->itemText(i), Qt::ToolTipRole);
    combo->setCurrentIndex(combo->findData(current));
}
}

void NetworkPlaces::editSettings(const QJsonObject &raw, SettingsPage page) {
    const bool legacy = process.arguments().contains("debug");
    auto prefs = legacy ? legacyTailscaleSettings(raw) : raw;
    const auto relayPort = prefs.value("relay-server-port");
    if (relayPort.isDouble() || relayPort.isNull())
        prefs.insert("relay-server-port", relayPort.toVariant().toString());
    QDialog dialog(this);
    dialog.setWindowIcon(art("settings"));
    dialog.setWindowTitle(tr("Tailscale Properties"));
    resizeForScreen(&dialog, {800, 520});
    auto *layout = K1::toolLayout(&dialog);
    auto *tabs = K1::pages();
    layout->addWidget(tabs);
    auto *general = new QWidget;
    auto *routing = new QWidget;
    auto *security = new QWidget;
    auto *advanced = new QWidget;
    auto explanation = [](const QString &text) {
        auto *label = new QLabel(text);
        label->setObjectName("help");
        label->setProperty("k1", "caption");
        label->setWordWrap(true);
        return label;
    };
    auto formRow = [](QFormLayout *form, const QString &caption, QWidget *control) {
        auto *label = new QLabel(caption);
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        form->setVerticalSpacing(K1::row - K1::buttonHeight);
        label->setMinimumWidth(92);
        label->setBuddy(control);
        form->addRow(label, control);
    };
    QMap<QString, QCheckBox *> switches;
    QMap<QString, QLineEdit *> fields;
    auto option = [&](QVBoxLayout *box, const QString &key, const QString &text) {
        auto *check = new QCheckBox(text);
        check->setObjectName(key);
        check->setToolTip("--" + key);
        check->setChecked(prefs.value(key).toBool());
        check->setEnabled(prefs.value(key).isBool());
        box->addWidget(check);
        switches.insert(key, check);
        return check;
    };
    auto entry = [&](const QString &key, const QString &placeholder) {
        auto *edit = new QLineEdit(prefs.value(key).toString());
        edit->setObjectName(key);
        edit->setToolTip("--" + key);
        edit->setEnabled(prefs.value(key).isString());
        edit->setPlaceholderText(placeholder);
        fields.insert(key, edit);
        return edit;
    };

    auto *main = new QVBoxLayout(general);
    auto *device = new QGroupBox(tr("This computer"));
    main->addWidget(device);
    auto *names = new QFormLayout(device);
    formRow(names, tr("Computer name"), entry("hostname", tr("Use system hostname")));
    formRow(names, tr("Account nickname"), entry("nickname", tr("Default account name")));
    auto *access = new QGroupBox(tr("Network access"));
    main->addWidget(access);
    auto *options = new QVBoxLayout(access);
    option(options, "accept-dns", tr("Use Tailscale DNS settings"));
    option(options, "accept-routes", tr("Accept subnet routes from other devices"));
    auto *updates = new QGroupBox(tr("Updates"));
    main->addWidget(updates);
    auto *updateOptions = new QVBoxLayout(updates);
    option(updateOptions, "update-check", tr("Check for Tailscale updates"));
    option(updateOptions, "auto-update", tr("Install Tailscale updates automatically"));
    main->addStretch();

    auto *routes = new QVBoxLayout(routing);
    auto *internet = new QGroupBox(tr("Exit node"));
    routes->addWidget(internet);
    auto *exit = new QVBoxLayout(internet);
    auto *viaLabel = new QLabel(tr("Route internet traffic through"));
    exit->addWidget(viaLabel);
    auto *node = new QComboBox;
    viaLabel->setBuddy(node);
    node->setObjectName("exit-node");
    node->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    exitNodes(node, status, prefs.value("exit-node").toString(), !legacy);
    exit->addWidget(node);
    auto *lan = option(exit, "exit-node-allow-lan-access", tr("Allow direct access to the local network"));
    auto *server = new QGroupBox(tr("Share this computer’s connection"));
    routes->addWidget(server);
    auto *sharing = new QVBoxLayout(server);
    auto *advertise = option(sharing, "advertise-exit-node", tr("Offer this computer as an exit node"));
    option(sharing, "advertise-connector", tr("Offer this computer as an app connector"));
    sharing->addWidget(new QLabel(tr("Advertised subnets (comma-separated CIDR ranges)")));
    sharing->addWidget(entry("advertise-routes", "192.168.1.0/24,10.1.0.0/16"));
    auto *note = explanation(tr("Shared routes may need administrator approval in the Tailscale console."));
    sharing->addWidget(note);
    routes->addStretch();

    auto *permissions = new QVBoxLayout(security);
    auto *remote = new QGroupBox(tr("Remote access"));
    permissions->addWidget(remote);
    auto *services = new QVBoxLayout(remote);
    option(services, "shields-up", tr("Block incoming connections over Tailscale"));
    option(services, "ssh", tr("Enable Tailscale SSH on this computer"));
    option(services, "webclient", tr("Allow web management over Tailscale"));
    option(services, "report-posture", tr("Share device posture with the network administrator"));
    auto *local = new QGroupBox(tr("Local administration"));
    permissions->addWidget(local);
    auto *admin = new QFormLayout(local);
    formRow(admin, tr("Operator"), entry("operator", tr("Local Unix username")));
    auto *hint = explanation(tr("The operator can manage Tailscale without sudo. Clear the name to remove this permission."));
    admin->addRow(hint);
    permissions->addStretch();

    auto *network = new QVBoxLayout(advanced);
    auto *forwarding = new QGroupBox(tr("Forwarding"));
    network->addWidget(forwarding);
    auto *firewall = new QVBoxLayout(forwarding);
    auto *mode = new QComboBox;
    mode->setObjectName("netfilter-mode");
    mode->addItem(tr("Manage firewall rules (on)"), "on");
    mode->addItem(tr("Create chains without hooks (nodivert)"), "nodivert");
    mode->addItem(tr("Leave firewall rules to me (off)"), "off");
    mode->setCurrentIndex(mode->findData(prefs.value("netfilter-mode").toString()));
    mode->setEnabled(mode->currentIndex() >= 0);
    auto *filter = new QFormLayout;
    filter->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    formRow(filter, "Netfilter", mode);
    firewall->addLayout(filter);
    option(firewall, "snat-subnet-routes", tr("Use source NAT for subnet routes"));
    option(firewall, "stateful-filtering", tr("Apply stateful filtering to forwarded traffic"));
    auto *relay = new QGroupBox(tr("Peer relay server"));
    network->addWidget(relay);
    auto *serverForm = new QFormLayout(relay);
    auto *port = entry("relay-server-port", {});
    port->setMaximumWidth(72);
    auto *portRow = new QWidget;
    auto *portLayout = new QHBoxLayout(portRow);
    portLayout->setContentsMargins(0, 0, 0, 0);
    portLayout->addWidget(port);
    portLayout->addWidget(explanation(tr("Blank disables the relay, 0 selects a free port")), 1);
    formRow(serverForm, tr("UDP port"), portRow);
    auto *endpoints = entry("relay-server-static-endpoints", "192.0.2.1:40000, [2001:db8::1]:40000");
    formRow(serverForm, tr("Static endpoints"), endpoints);
    auto *help = explanation(tr("Separate IP:port pairs with commas. Enclose IPv6 addresses in brackets."));
    serverForm->addRow(help);
    network->addStretch();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    K1::footer(layout, tabs)->addWidget(buttons);
    auto update = [&] {
        const bool via = !node->currentData().toString().isEmpty();
        node->setEnabled(prefs.value("exit-node").isString() && !advertise->isChecked());
        node->setToolTip(advertise->isChecked() ? tr("Stop offering this computer as an exit node to choose another device.")
                                               : node->currentText());
        lan->setEnabled(via && prefs.value("exit-node-allow-lan-access").isBool());
        advertise->setEnabled(!via && prefs.value("advertise-exit-node").isBool());
        advertise->setToolTip(via ? tr("Select None above to offer this computer as an exit node.")
                                  : "--advertise-exit-node");
    };
    connect(node, &QComboBox::currentIndexChanged, &dialog, update);
    connect(advertise, &QCheckBox::toggled, &dialog, update);
    update();
    tabs->addTab(scrollPage(general), art("computer"), tr("General"));
    const int routingPage = tabs->addTab(scrollPage(routing), art("network-places"), tr("Routing"));
    tabs->addTab(scrollPage(security), art("properties"), tr("Access"));
    const int advancedPage = tabs->addTab(scrollPage(advanced), art("settings"), tr("Advanced"));
    if (page == SettingsPage::Routing) {
        tabs->setCurrentIndex(routingPage);
        if (advertise->isChecked())
            advertise->setFocus();
        else
            node->setFocus();
    }
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        auto invalid = [&](int page, QLineEdit *input, const QString &description) {
            tabs->setCurrentIndex(page);
            input->setFocus();
            input->selectAll();
            QMessageBox::warning(&dialog, dialog.windowTitle(), description);
        };
        const auto validPort = [](const QString &value) {
            static const QRegularExpression digits("^[0-9]{1,5}$");
            return digits.match(value).hasMatch() && value.toUInt() <= 65535;
        };
        const auto value = port->text().trimmed();
        if (!value.isEmpty() && !validPort(value))
            return invalid(advancedPage, port, tr("Enter a UDP port from 0 to 65535, or leave it blank."));
        for (auto *input : {fields.value("advertise-routes"), endpoints}) {
            if (!input->isModified() || input->text().trimmed().isEmpty())
                continue;
            QStringList list;
            for (const auto &part : input->text().split(QRegularExpression("[,，]"))) {
                const auto text = part.trimmed();
                if (input == endpoints) {
                    const int colon = text.lastIndexOf(':');
                    auto address = text.left(colon);
                    if (address.startsWith('[') && address.endsWith(']'))
                        address = address.mid(1, address.size() - 2);
                    else if (address.contains(':'))
                        address.clear();
                    if (colon < 1 || QHostAddress(address).isNull() || !validPort(text.mid(colon + 1)))
                        return invalid(advancedPage, input, help->text());
                } else {
                    const auto subnet = QHostAddress::parseSubnet(text);
                    if (!text.contains('/') || subnet.first.isNull() || subnet.first != QHostAddress(text.section('/', 0, 0)))
                        return invalid(routingPage, input, tr("Enter network addresses in CIDR notation, such as 192.168.1.0/24."));
                }
                list << text;
            }
            input->setText(list.join(','));
        }
        dialog.accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;

    QStringList changes{"set"};
    for (const auto &[key, edit] : fields.asKeyValueRange()) {
        const auto value = edit->text().trimmed();
        if (edit->isEnabled() && value != prefs.value(key).toString().trimmed())
            changes << "--" + key + "=" + value;
    }
    for (const auto &[key, check] : switches.asKeyValueRange()) {
        if (check->isEnabled() && check->isChecked() != prefs.value(key).toBool())
            changes << "--" + key + (check->isChecked() ? "=true" : "=false");
    }
    if (mode->isEnabled() && mode->currentData().toString() != prefs.value("netfilter-mode").toString())
        changes << "--netfilter-mode=" + mode->currentData().toString();
    const auto target = node->currentData().toString();
    if (prefs.value("exit-node").isString() && target != prefs.value("exit-node").toString()) {
        changes << "--exit-node=" + target;
        if (target.isEmpty() && prefs.value("exit-node-allow-lan-access").toBool())
            changes << "--exit-node-allow-lan-access=false";
    }
    if (changes.size() > 1) {
        pendingChanges = changes;
        start({"status", "--json", "--peers=false"});
    }
}
