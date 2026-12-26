#include "mihomo.h"
#include "k1.h"
#include "skin.h"

#include <QComboBox>
#include <QDateTime>
#include <QHeaderView>
#include <QJsonArray>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
enum Report { Connections, Rules, ProxyProviders, RuleProviders };

QString sizeText(const QJsonValue &bytes) {
    return QLocale().formattedDataSize(bytes.toInteger());
}

QStringList columns(int report) {
    if (report == Connections)
        return {QObject::tr("Destination"), QObject::tr("Process"), QObject::tr("Rule"),
                QObject::tr("Proxy"), QObject::tr("Download"), QObject::tr("Upload")};
    if (report == Rules)
        return {QObject::tr("Match"), QObject::tr("Type"), QObject::tr("Proxy"), QObject::tr("Hits"), QObject::tr("Status")};
    return {QObject::tr("Name"), QObject::tr("Type"), QObject::tr("Items"), QObject::tr("Updated")};
}

QTreeWidgetItem *addRow(QTreeWidget *table, const QStringList &values, const QString &id) {
    auto *item = new QTreeWidgetItem(table, values);
    item->setData(0, Qt::UserRole, id);
    for (int i = 0; i < values.size(); ++i)
        item->setToolTip(i, Qt::convertFromPlainText(values.at(i)));
    return item;
}

void addConnection(QTreeWidget *table, const QJsonObject &connection) {
    const auto meta = connection.value("metadata").toObject();
    auto address = meta.value("host").toString();
    if (address.isEmpty())
        address = meta.value("destinationIP").toString();
    if (address.contains(':'))
        address = "[" + address + "]";
    address += ":" + meta.value("destinationPort").toVariant().toString();
    addRow(table, {address, meta.value("process").toString(), connection.value("rule").toString(),
                   connection.value("chains").toVariant().toStringList().join(" / "),
                   sizeText(connection.value("download")), sizeText(connection.value("upload"))},
           connection.value("id").toString());
}

void addRule(QTreeWidget *table, const QJsonObject &rule) {
    const auto extra = rule.value("extra").toObject();
    const auto disabled = extra.value("disabled");
    const auto state = disabled.toBool() ? QObject::tr("Disabled") : QObject::tr("Enabled");
    const auto payload = rule.value("payload").toString();
    auto *item = addRow(table, {payload.isEmpty() ? "*" : payload, rule.value("type").toString(),
                    rule.value("proxy").toString(), extra.value("hitCount").toVariant().toString(), state},
                    rule.value("index").toVariant().toString());
    if (disabled.isBool())
        item->setData(0, Qt::UserRole + 1, disabled.toBool());
}
}

QWidget *MihomoWindow::activityPage() {
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    auto *tools = new QHBoxLayout;
    report = new QComboBox;
    report->addItem(tr("Connections"), "/connections");
    report->addItem(tr("Rules"), "/rules");
    report->addItem(tr("Proxy providers"), "/providers/proxies");
    report->addItem(tr("Rule providers"), "/providers/rules");
    tools->addWidget(report);
    recordSearch = new QLineEdit;
    recordSearch->setAccessibleName(tr("Search"));
    recordSearch->setPlaceholderText(tr("Search"));
    recordSearch->setClearButtonEnabled(true);
    tools->addWidget(recordSearch, 1);
    auto *read = new QPushButton(tr("Refresh list"));
    tools->addWidget(read);
    layout->addLayout(tools);
    records = new QTreeWidget;
    K1::rows(records, K1::row);
    records->setAccessibleName(report->currentText());
    connect(report, &QComboBox::currentTextChanged, records, &QWidget::setAccessibleName);
    records->setRootIsDecorated(false);
    records->setUniformRowHeights(true);
    records->header()->setStretchLastSection(false);
    records->header()->setMinimumSectionSize(72);
    layout->addWidget(records, 1);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    otherAction = new QPushButton;
    recordAction = new QPushButton;
    buttons->addWidget(otherAction);
    buttons->addWidget(recordAction);
    layout->addLayout(buttons);
    connect(report, &QComboBox::currentIndexChanged, this, [this] {
        recordSearch->clear();
        readActivity();
    });
    connect(read, &QPushButton::clicked, this, &MihomoWindow::readActivity);
    connect(recordSearch, &QLineEdit::textChanged, this, &MihomoWindow::filterActivity);
    connect(records, &QTreeWidget::itemSelectionChanged, this, &MihomoWindow::activityControls);
    connect(recordAction, &QPushButton::clicked, this, [this] { runActivity(false); });
    connect(otherAction, &QPushButton::clicked, this, [this] { runActivity(true); });
    return page;
}

void MihomoWindow::readActivity() {
    if (!ready())
        return;
    records->clear();
    const auto type = report->currentIndex();
    const auto names = columns(type);
    records->setColumnCount(names.size());
    records->setHeaderLabels(names);
    records->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int i = 1; i < names.size(); ++i)
        records->setColumnWidth(i, type == Connections ? 90 : 114);
    notice(tr("Reading %1…").arg(report->currentText()));
    request("GET", report->currentData().toByteArray(), {}, [this, type](const auto &data) {
        const QSignalBlocker blocker(records);
        QString summary;
        if (type == Connections && (data.value("connections").isArray() || data.value("connections").isNull())) {
            for (const auto &entry : data.value("connections").toArray())
                addConnection(records, entry.toObject());
            summary = tr("Downloaded %1    Uploaded %2").arg(sizeText(data.value("downloadTotal")), sizeText(data.value("uploadTotal")));
        } else if (type == Rules && data.value("rules").isArray()) {
            for (const auto &entry : data.value("rules").toArray())
                addRule(records, entry.toObject());
        } else if (type >= ProxyProviders && data.value("providers").isObject()) {
            const auto sources = data.value("providers").toObject();
            for (auto it = sources.begin(); it != sources.end(); ++it) {
                const auto source = it.value().toObject();
                const auto count = type == ProxyProviders ? source.value("proxies").toArray().size() : source.value("ruleCount").toInt();
                const auto updated = QDateTime::fromString(source.value("updatedAt").toString(), Qt::ISODate);
                addRow(records, {it.key(), source.value("vehicleType").toString(), QString::number(count),
                       updated.isValid() && updated.date().year() > 1 ? QLocale().toString(updated.toLocalTime(), QLocale::ShortFormat) : QString()}, it.key());
            }
        } else {
            notice(tr("Invalid response from Mihomo."), true);
            return;
        }
        filterActivity();
        notice(tr("%1 (%2)").arg(report->currentText()).arg(records->topLevelItemCount()) + "    " + summary);
    });
}

void MihomoWindow::filterActivity() {
    const auto search = recordSearch->text().trimmed();
    for (int i = 0; i < records->topLevelItemCount(); ++i) {
        auto *item = records->topLevelItem(i);
        bool matches = false;
        for (int col = 0; col < records->columnCount() && !matches; ++col)
            matches = item->text(col).contains(search, Qt::CaseInsensitive);
        item->setHidden(!matches);
    }
    activityControls();
}

void MihomoWindow::activityControls() {
    const auto type = report->currentIndex();
    const auto *item = records->selectedItems().value(0);
    const bool selected = ready() && item && !item->isHidden() && !item->data(0, Qt::UserRole).toString().isEmpty();
    otherAction->setVisible(type == Connections || type == ProxyProviders);
    otherAction->setText(type == Connections ? tr("Close all connections…") : tr("Health check"));
    otherAction->setEnabled(type == Connections ? ready() && records->topLevelItemCount() > 0 : selected);
    const auto disabled = item ? item->data(0, Qt::UserRole + 1) : QVariant();
    recordAction->setEnabled(selected && (type != Rules || disabled.isValid()));
    if (type == Rules)
        recordAction->setText(disabled.toBool() ? tr("Enable rule") : tr("Disable rule"));
    else
        recordAction->setText(type == Connections ? tr("Close connection") : tr("Update provider"));
}

void MihomoWindow::runActivity(bool secondary) {
    const auto type = report->currentIndex();
    const auto *item = records->selectedItems().value(0);
    const auto path = report->currentData().toByteArray();
    const auto id = item ? item->data(0, Qt::UserRole).toString() : QString();
    const auto target = path + "/" + QUrl::toPercentEncoding(id);
    auto refresh = [this](const auto &) { readActivity(); };
    if (type == Connections) {
        if (secondary && QMessageBox::question(this, windowTitle(), tr("Close every connection, including hidden rows?"),
                                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;
        request("DELETE", secondary ? path : target, {}, refresh);
    } else if (type == Rules) {
        const auto disabled = item->data(0, Qt::UserRole + 1).toBool();
        // A profile reload can assign this index to a completely different rule.
        const auto label = item->text(0);
        const auto kind = item->text(1);
        const auto proxy = item->text(2);
        request("GET", path, {}, [=, this](const QJsonObject &data) {
            const auto current = data.value("rules").toArray().at(id.toInt()).toObject();
            const auto payload = current.value("payload").toString();
            if (current.value("type") != kind || current.value("proxy") != proxy ||
                (payload.isEmpty() ? "*" : payload) != label || current.value("extra").toObject().value("disabled") != disabled) {
                notice(tr("Rules changed. Refresh the list and try again."), true);
                return;
            }
            request("PATCH", "/rules/disable", {{id, !disabled}}, refresh);
        });
    } else if (secondary) {
        request("GET", target + "/healthcheck", {}, refresh);
    } else {
        request("PUT", target, {}, refresh);
    }
}
