#include "mihomo.h"
#include "k1.h"
#include "skin.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTabWidget>
#include <algorithm>

namespace {
bool numericList(const QString &key) {
    return key == "tun.include-uid" || key == "tun.exclude-uid" || key == "tun.include-android-user";
}

QJsonValue parseField(const QString &key, const QString &text, QJsonValue defaultValue) {
    if (defaultValue.isObject()) {
        if (text.isEmpty())
            return QJsonObject{};
        const auto document = QJsonDocument::fromJson(text.toUtf8());
        if (!document.isObject())
            return QJsonValue::Null;
        const auto users = document.object();
        for (auto it = users.begin(); it != users.end(); ++it)
            if (it.key().isEmpty() || !it.value().isString())
                return QJsonValue::Null;
        return users;
    }
    if (defaultValue.isDouble()) {
        bool ok = true;
        const auto value = text.isEmpty() ? 0 : text.toLongLong(&ok);
        if (!ok || value < 0 || ((key.endsWith("-mark") || key == "tun.gso-max-size") && value > UINT32_MAX))
            return QJsonValue::Null;
        return value;
    }
    if (!defaultValue.isArray())
        return text;
    QJsonArray array;
    if (text.isEmpty())
        return array;
    static const QRegularExpression separator("[,，]");
    for (const auto &part : text.split(separator)) {
        const auto item = part.trimmed();
        if (item.isEmpty())
            return QJsonValue::Null;
        if (numericList(key)) {
            bool ok;
            const auto value = item.toUInt(&ok);
            if (!ok)
                return QJsonValue::Null;
            array.append(qint64(value));
        } else {
            if (key == "skip-auth-prefixes" || key.startsWith("lan-") || (key.endsWith("-address") &&
                !key.endsWith("mac-address") && key != "tun.loopback-address")) {
                const auto subnet = QHostAddress::parseSubnet(item);
                if (subnet.first.isNull() || !item.contains('/') || QHostAddress(item.section('/', 0, 0)).isNull())
                    return QJsonValue::Null;
            }
            if (key == "tun.loopback-address" && QHostAddress(item).isNull())
                return QJsonValue::Null;
            array.append(item);
        }
    }
    return array;
}
}

QWidget *MihomoWindow::advancedPage() {
    auto *page = new QWidget;
    auto *layout = new QHBoxLayout(page);
    categories = new QListWidget;
    K1::rows(categories, K1::navHeight);
    categories->setTextElideMode(Qt::ElideRight);
    sections = new QStackedWidget;
    layout->addWidget(categories);
    layout->addWidget(sections, 1);
    auto category = [&](const QString &name, const QString &icon) {
        auto *item = new QListWidgetItem(art(icon), name, categories);
        item->setToolTip(name);
        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        sections->addWidget(scroll);
        auto *content = new QWidget;
        auto *form = new QFormLayout(content);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        form->setContentsMargins(K1::gap, K1::tight, K1::gap, K1::gap);
        form->setVerticalSpacing(K1::row - K1::buttonHeight);
        scroll->setWidget(content);
        scroll->setBackgroundRole(QPalette::Base);
        content->setAutoFillBackground(false);
        return form;
    };
    auto *form = category(tr("TUN routes"), "networkdrive");
    auto list = [&](const QString &key, const QString &label, const QString &hint = {}) {
        form->addRow(label, listField("tun." + key, hint));
    };
    auto flag = [&](const QString &key, const QString &label) {
        defaults.insert("tun." + key, false);
        form->addRow(check("tun." + key, label));
    };
    auto integer = [&](const QString &key, const QString &label) {
        defaults.insert(key, 0);
        form->addRow(label, textField(key, "0"));
    };
    auto text = [&](const QString &key, const QString &label) {
        defaults.insert(key, "");
        form->addRow(label, textField(key, tr("Default")));
    };
    list("inet6-address", tr("IPv6 addresses"), "fd00::1/126");
    list("loopback-address", tr("Loopback addresses"), "10.7.0.1");
    list("route-address", tr("Route ranges"), "0.0.0.0/0, ::/0");
    list("route-exclude-address", tr("Excluded ranges"), "192.168.0.0/16");
    list("route-address-set", tr("Route rule sets"));
    list("route-exclude-address-set", tr("Excluded rule sets"));
    list("include-interface", tr("Include interfaces"), "eth0, wlan0");
    list("exclude-interface", tr("Exclude interfaces"), "docker0");

    form = category(tr("TUN filters"), "find");
    list("include-uid", tr("Include UIDs"), "1000, 1001");
    list("exclude-uid", tr("Exclude UIDs"), "1002");
    list("include-uid-range", tr("Include UID ranges"), "1000:2000");
    list("exclude-uid-range", tr("Exclude UID ranges"), "2001:3000");
    list("include-mac-address", tr("Include MAC addresses"));
    list("exclude-mac-address", tr("Exclude MAC addresses"));
    list("include-android-user", tr("Android user IDs"));
    list("include-package", tr("Include packages"));
    list("exclude-package", tr("Exclude packages"));

    form = category(tr("Linux routing"), "settings");
    integer("tun.iproute2-table-index", tr("Route table index"));
    integer("tun.iproute2-rule-index", tr("Routing rule index"));
    integer("tun.auto-redirect-input-mark", tr("Input mark"));
    integer("tun.auto-redirect-output-mark", tr("Output mark"));
    integer("tun.auto-redirect-iproute2-fallback-rule-index", tr("Fallback rule index"));
    flag("gso", tr("Generic segmentation offload (GSO)"));
    integer("tun.gso-max-size", tr("Maximum GSO size"));

    form = category(tr("TUN transport"), "broadband");
    flag("endpoint-independent-nat", tr("Endpoint-independent NAT"));
    integer("tun.udp-timeout", tr("UDP timeout"));
    integer("tun.icmp-timeout", tr("ICMP timeout"));
    text("tun.congestion-controller", tr("Congestion control"));
    integer("tun.file-descriptor", tr("File descriptor"));
    integer("tun.processors-per-channel", tr("Processors per channel"));
    flag("recvmsgx", "recvmsgx (macOS)");
    flag("sendmsgx", "sendmsgx (macOS)");

    form = category(tr("IP routes"), "network-places");
    list("inet4-route-address", tr("IPv4 routes"), "0.0.0.0/0");
    list("inet4-route-exclude-address", tr("IPv4 exclusions"), "192.168.0.0/16");
    list("inet6-route-address", tr("IPv6 routes"), "::/0");
    list("inet6-route-exclude-address", tr("IPv6 exclusions"), "fc00::/7");

    form = category(tr("Listeners"), "computer");
    auto masked = [&](const QString &key, const QString &label, const QString &hint) {
        auto *input = textField(key, hint);
        input->setEchoMode(QLineEdit::Password);
        form->addRow(label, input);
    };
    masked("ss-config", "Shadowsocks", "ss://…");
    masked("vmess-config", "VMess", "vmess://…");
    form->addRow(check("tuic-server.enable", tr("Enable TUIC server")));
    form->addRow(tr("Listen address"), textField("tuic-server.listen", "127.0.0.1:443"));
    form->addRow(tr("Certificate"), textField("tuic-server.certificate", tr("Certificate path")));
    masked("tuic-server.private-key", tr("Private key"), tr("Private key path"));
    defaults.insert("tuic-server.token", QJsonArray{});
    defaults.insert("tuic-server.users", QJsonObject{});
    masked("tuic-server.token", tr("Tokens"), tr("Comma-separated values"));
    masked("tuic-server.users", tr("Users"), tr("JSON object mapping UUIDs to passwords"));

    form = category("TUIC", "properties");
    text("tuic-server.congestion-controller", tr("Congestion control"));
    text("tuic-server.bbr-profile", tr("BBR profile"));
    form->addRow("ALPN", listField("tuic-server.alpn", "h3"));
    integer("tuic-server.max-idle-time", tr("Maximum idle time"));
    integer("tuic-server.authentication-timeout", tr("Authentication timeout"));
    integer("tuic-server.max-udp-relay-packet-size", tr("Maximum UDP packet size"));
    integer("tuic-server.cwnd", tr("Congestion window"));
    categories->setFixedWidth(qMin(K1::rail, categories->sizeHintForColumn(0) + 24));
    connect(categories, &QListWidget::currentRowChanged, sections, &QStackedWidget::setCurrentIndex);
    categories->setCurrentRow(0);
    return page;
}

void MihomoWindow::load(const QJsonObject &config) {
    for (const auto &[key, field] : fields.asKeyValueRange()) {
        const QSignalBlocker blocker(field);
        auto value = config.value(key);
        if (key.contains('.')) {
            const auto parent = config.value(key.section('.', 0, 0)).toObject();
            value = QJsonValue::Undefined;
            if (parent.value("enable").isBool()) {
                value = parent.value(key.section('.', 1));
                // The controller omits empty optional values in these sections.
                if (value.isUndefined() && defaults.contains(key))
                    value = defaults.value(key);
            }
        }
        if (auto *combo = qobject_cast<QComboBox *>(field)) {
            const int index = combo->findData(value.toString(), Qt::UserRole, Qt::MatchFixedString);
            combo->setCurrentIndex(index);
            combo->setEnabled(index >= 0);
        } else if (auto *box = qobject_cast<QCheckBox *>(field)) {
            box->setChecked(value.toBool());
            box->setEnabled(value.isBool());
        } else if (auto *spin = qobject_cast<QSpinBox *>(field)) {
            spin->setValue(value.toInt());
            spin->setEnabled(value.isDouble() && spin->value() == value.toInt(-1));
        } else if (auto *edit = qobject_cast<QLineEdit *>(field)) {
            const auto type = defaults.value(key);
            if (type.isArray()) {
                QStringList items;
                for (const auto &item : value.toArray())
                    items << item.toVariant().toString();
                edit->setText(items.join(", "));
                edit->setEnabled(value.isArray() || value.isNull());
            } else if (type.isObject()) {
                edit->setText(value.toObject().isEmpty() ? QString() :
                              QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact)));
                edit->setEnabled(value.isObject() || value.isNull());
            } else if (type.isDouble()) {
                edit->setText(value.toInteger() ? QString::number(value.toInteger()) : QString());
                edit->setEnabled(value.isDouble());
            } else {
                edit->setText(value.toString());
                edit->setEnabled(value.isString());
            }
        }
    }
    connected = true;
    original = values();
    status->setText(tr("Connected to %1").arg(host->currentText() + ":" + QString::number(port->value())));
    notice({});
    controls();
}

QJsonObject MihomoWindow::values(bool changedOnly) const {
    QJsonObject result;
    for (const auto &[key, field] : fields.asKeyValueRange()) {
        if (!field->isEnabledTo(field->parentWidget()))
            continue;
        QJsonValue value;
        if (auto *combo = qobject_cast<QComboBox *>(field))
            value = combo->currentData().toString();
        else if (auto *box = qobject_cast<QCheckBox *>(field))
            value = box->isChecked();
        else if (auto *spin = qobject_cast<QSpinBox *>(field))
            value = spin->value();
        else if (auto *edit = qobject_cast<QLineEdit *>(field))
            value = parseField(key, edit->text().trimmed(), defaults.value(key));
        if (!changedOnly || (original.contains(key) && original.value(key) != value))
            result.insert(key, value);
    }
    return result;
}

void MihomoWindow::apply(bool closeAfter) {
    const auto edits = values(true);
    if (edits.isEmpty()) {
        if (closeAfter)
            close();
        return;
    }
    const auto current = values();
    for (const auto &key : portKeys) {
        const auto value = edits.value(key).toInt();
        if (!value)
            continue;
        const bool duplicate = std::ranges::any_of(portKeys, [&](const QString &other) {
            return other != key && current.value(other).toInt() == value;
        });
        if (duplicate || value == port->value()) {
            tabs->setCurrentWidget(ports);
            fields[key]->setFocus();
            notice(tr("Port %1 is already in use by another listener or the controller.").arg(value), true);
            return;
        }
    }
    const auto address = current.value("bind-address").toString();
    if (edits.contains("bind-address") && address != "*" && QHostAddress(address).isNull()) {
        tabs->setCurrentWidget(ports);
        fields["bind-address"]->setFocus();
        notice(tr("Enter an IP address or * for all interfaces."), true);
        return;
    }
    QJsonObject patch;
    for (auto it = edits.begin(); it != edits.end(); ++it) {
        const auto key = it.key();
        if (it.value().isNull()) {
            auto *field = fields.value(key);
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->widget(i)->isAncestorOf(field))
                    tabs->setCurrentIndex(i);
            for (int i = 0; i < sections->count(); ++i)
                if (sections->widget(i)->isAncestorOf(field))
                    categories->setCurrentRow(i);
            field->setFocus();
            notice(tr("Check the value of %1.").arg(key), true);
            return;
        }
        if (key.contains('.')) {
            const auto section = key.section('.', 0, 0);
            auto object = patch.value(section).toObject();
            object.insert(key.section('.', 1), it.value());
            patch.insert(section, object);
        } else {
            patch.insert(key, it.value());
        }
    }
    notice(tr("Applying changes…"));
    // Both nested schemas treat an omitted enable as false. Read the latest
    // state once for both so a concurrent toggle is not silently overwritten.
    QStringList missing;
    for (const auto &name : {"tun", "tuic-server"})
        if (patch.contains(name) && !patch.value(name).toObject().contains("enable"))
            missing << name;
    if (!missing.isEmpty()) {
        request("GET", "/configs", {}, [this, edits, patch, missing, closeAfter](const QJsonObject &config) mutable {
            for (const auto &name : missing) {
                const auto enabled = config.value(name).toObject().value("enable");
                if (!enabled.isBool()) {
                    notice(tr("Settings changed for %1. Refresh before applying.").arg(name), true);
                    return;
                }
                auto object = patch.value(name).toObject();
                object.insert("enable", enabled);
                patch.insert(name, object);
            }
            sendChanges(edits, patch, closeAfter);
        });
        return;
    }
    sendChanges(edits, patch, closeAfter);
}

void MihomoWindow::sendChanges(const QJsonObject &edits, const QJsonObject &patch, bool closeAfter) {
    request("PATCH", "/configs", patch, [this, edits, closeAfter](const auto &) {
        request("GET", "/configs", {}, [this, edits, closeAfter](const auto &config) {
            load(config);
            QStringList missed;
            for (const auto &key : edits.keys())
                if (original.value(key) != edits.value(key))
                    missed.append(key);
            if (!missed.isEmpty()) {
                notice(tr("Mihomo did not apply these settings: %1").arg(missed.join(", ")), true);
            } else if (closeAfter) {
                close();
            } else if (tabs->currentWidget() == groups) {
                readGroups();
            } else {
                notice(tr("Running settings updated."));
            }
        });
    });
}

void MihomoWindow::reloadFile() {
    if (QMessageBox::question(this, windowTitle(),
            tr("Reload the configuration file? This replaces runtime settings and discards pending edits."),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    replaceConfig({});
}

void MihomoWindow::loadYaml() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Load YAML…"));
    resizeForScreen(&dialog, {620, 460});
    auto *body = K1::dialogLayout(&dialog);
    auto *layout = K1::controlGroup(body);
    auto *description = new QLabel(tr("Open or paste a complete Mihomo configuration. Applying replaces runtime settings and pending edits. The original file stays on disk."));
    description->setWordWrap(true);
    layout->addWidget(description);
    auto *editor = new QPlainTextEdit;
    editor->setAccessibleName(tr("Configuration"));
    editor->setLineWrapMode(QPlainTextEdit::NoWrap);
    editor->setFont(K1::monoFont());
    editor->setPlaceholderText(tr("Paste the complete YAML configuration here"));
    layout->addWidget(editor, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Replace configuration"));
    buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    auto *open = buttons->addButton(tr("Open file…"), QDialogButtonBox::ActionRole);
    connect(open, &QPushButton::clicked, &dialog, [&] {
        const auto path = QFileDialog::getOpenFileName(&dialog, dialog.windowTitle(), {}, "YAML (*.yaml *.yml);;*");
        if (path.isEmpty())
            return;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            QMessageBox::warning(&dialog, dialog.windowTitle(), file.errorString());
            return;
        }
        const auto data = file.readAll();
        if (file.error() != QFileDevice::NoError || !data.isValidUtf8()) {
            QMessageBox::warning(&dialog, dialog.windowTitle(), tr("Cannot read the file as UTF-8."));
            return;
        }
        editor->setPlainText(QString::fromUtf8(data));
    });
    connect(editor, &QPlainTextEdit::textChanged, &dialog, [=] {
        buttons->button(QDialogButtonBox::Ok)->setEnabled(!editor->toPlainText().trimmed().isEmpty());
    });
    editor->setPlainText(yamlDraft);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    body->addWidget(buttons);
    if (dialog.exec() == QDialog::Accepted) {
        yamlDraft = editor->toPlainText();
        replaceConfig({{"payload", yamlDraft}});
    } else {
        yamlDraft.clear();
    }
}

void MihomoWindow::replaceConfig(const QJsonObject &body) {
    notice(tr("Reloading configuration…"));
    // Without force, Mihomo keeps the current listening ports.
    request("PUT", "/configs?force=true", body, [this](const auto &) {
        yamlDraft.clear();
        delays.clear();
        request("GET", "/configs", {}, [this](const auto &config) {
            load(config);
            notice(tr("Configuration file reloaded."));
        });
    });
}
