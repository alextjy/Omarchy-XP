#include "localsend.h"
#include "language.h"
#include "send.h"
#include "skin.h"

#include <QApplication>
#include <QBuffer>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDropEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QGroupBox>
#include <QHeaderView>
#include <QHostInfo>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QNetworkInterface>
#include <QNetworkReply>
#include <QProgressBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTreeWidget>
#include <QUuid>
#include <QtConcurrentRun>

namespace {
QLabel *plain(const QString &text = {}) {
    auto *label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    return label;
}

void openFolder(QWidget *parent, const QString &path) {
    if (!QDir().mkpath(path) || !QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
        QMessageBox::warning(parent, "LocalSend", QObject::tr("Cannot open %1.").arg(path));
}

QWidget *receivePage(LocalSend *service) {
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    auto *banner = new QFrame;
    banner->setObjectName("computer");
    banner->setStyleSheet("QFrame#computer {border: 1px solid #8caede; border-radius: 4px;"
                          "background: qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 #d6e6ff,stop:1 #f5f9ff);}");
    auto *identity = new QHBoxLayout(banner);
    identity->setContentsMargins(14, 12, 14, 12);
    auto *icon = new QLabel;
    icon->setPixmap(art("computer").pixmap(48));
    identity->addWidget(icon);
    auto *details = new QVBoxLayout;
    auto *name = plain();
    auto font = lunaFont(19);
    font.setBold(true);
    name->setFont(font);
    name->setStyleSheet("color: #003c92");
    auto *state = plain();
    details->addWidget(name);
    details->addWidget(state);
    identity->addLayout(details, 1);
    auto *toggle = new QPushButton;
    auto *restart = new QPushButton(QObject::tr("Restart"));
    identity->addWidget(toggle);
    identity->addWidget(restart);
    layout->addWidget(banner);
    auto *connection = new QGroupBox(QObject::tr("This computer"));
    auto *form = new QFormLayout(connection);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setVerticalSpacing(10);
    auto *addresses = plain();
    form->addRow(QObject::tr("IP address"), addresses);
    auto *fingerprint = new QLineEdit;
    fingerprint->setReadOnly(true);
    form->addRow(QObject::tr("Fingerprint"), fingerprint);
    auto *copy = new QPushButton(QObject::tr("Copy address"));
    auto *link = new QPushButton(art("html"), QObject::tr("Receive via link"));
    auto *access = new QHBoxLayout;
    access->addWidget(copy);
    access->addWidget(link);
    access->addStretch();
    form->addRow(access);
    layout->addWidget(connection);
    auto *receiving = new QGroupBox(QObject::tr("Receiving"));
    auto *options = new QFormLayout(receiving);
    options->setVerticalSpacing(10);
    auto *folder = plain();
    auto *open = new QPushButton(art("folder"), QObject::tr("Open folder"));
    auto *row = new QHBoxLayout;
    row->addWidget(folder, 1);
    row->addWidget(open);
    options->addRow(QObject::tr("Save files in"), row);
    auto *policy = plain();
    options->addRow(QObject::tr("Quick save"), policy);
    layout->addWidget(receiving);
    layout->addStretch();
    auto refresh = [=] {
        const auto info = service->info();
        const auto online = service->online();
        const auto options = service->settings();
        name->setText(info["alias"].toString());
        state->setText(online ? QString("%1  ·  %2 %3").arg(QObject::tr("Listening in the background"),
                          info["protocol"].toString().toUpper()).arg(info["port"].toInt()) : QObject::tr("Offline"));
        toggle->setText(online ? QObject::tr("Stop") : QObject::tr("Start"));
        restart->setEnabled(online);
        const auto ips = service->addresses();
        QStringList lines;
        for (const auto &ip : ips)
            lines.append(ip + "   #" + ip.section('.', -1));
        addresses->setText(lines.isEmpty() ? QObject::tr("No local network address available.") : lines.join("\n"));
        copy->setEnabled(online && !ips.isEmpty());
        link->setEnabled(online && !ips.isEmpty());
        const auto id = info["fingerprint"].toString();
        if (fingerprint->text() != id) {
            fingerprint->setText(id);
            fingerprint->setCursorPosition(0);
        }
        folder->setText(service->destination());
        const auto mode = options["quick"].toString();
        const auto description = mode == "favorites" ? QObject::tr("Verified favorites only") :
                                 mode == "all" ? QObject::tr("Everyone") : QObject::tr("Ask every time");
        policy->setText(options["pin"].toString().isEmpty() ? description : description + "  ·  " + QObject::tr("PIN required"));
    };
    QObject::connect(service, &LocalSend::statusChanged, page, refresh);
    QObject::connect(toggle, &QPushButton::clicked, page, [service] {
        auto settings = service->settings();
        settings["paused"] = service->online();
        service->configure(settings);
    });
    QObject::connect(restart, &QPushButton::clicked, page, [service] { service->configure(service->settings(), true); });
    QObject::connect(copy, &QPushButton::clicked, page, [service] {
        QStringList endpoints;
        for (const auto &ip : service->addresses())
            endpoints.append(ip + ":" + QString::number(service->info()["port"].toInt()));
        QApplication::clipboard()->setText(endpoints.join("\n"));
    });
    QObject::connect(open, &QPushButton::clicked, page, [service, page] { openFolder(page, service->destination()); });
    QObject::connect(link, &QPushButton::clicked, page, [service, page] { service->showLink(page->window()); });
    refresh();
    return scrollPage(page);
}

QWidget *historyPage(LocalSend *service) {
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    auto *view = new QTreeWidget;
    view->setRootIsDecorated(false);
    view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    view->setAccessibleName(QObject::tr("Receive history"));
    view->setHeaderLabels({QObject::tr("File name"), QObject::tr("Sender"), QObject::tr("Size"), QObject::tr("Received")});
    view->header()->setStretchLastSection(false);
    view->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    view->setColumnWidth(3, 145);
    layout->addWidget(view, 1);
    auto *empty = plain(QObject::tr("No received files or messages yet."));
    layout->addWidget(empty);
    auto *buttons = new QHBoxLayout;
    auto *read = new QPushButton(QObject::tr("Open"));
    auto *open = new QPushButton(QObject::tr("Open folder"));
    auto *copy = new QPushButton(QObject::tr("Copy"));
    auto *remove = new QPushButton(QObject::tr("Remove"));
    auto *clear = new QPushButton(QObject::tr("Clear history"));
    buttons->addWidget(read);
    buttons->addWidget(open);
    buttons->addWidget(copy);
    buttons->addStretch();
    buttons->addWidget(remove);
    buttons->addWidget(clear);
    layout->addLayout(buttons);
    auto controls = [=] {
        auto *item = view->currentItem();
        read->setEnabled(item && view->selectedItems().size() == 1);
        open->setEnabled(read->isEnabled() && !item->data(0, Qt::UserRole).toString().isEmpty());
        remove->setEnabled(!view->selectedItems().isEmpty());
        copy->setEnabled(remove->isEnabled());
        clear->setEnabled(view->topLevelItemCount());
        empty->setVisible(!view->topLevelItemCount());
    };
    auto refresh = [=] {
        const QSignalBlocker blocker(view);
        view->clear();
        for (const auto &row : service->history()) {
            const auto entry = row.toObject();
            const auto path = entry["path"].toString();
            const auto name = path.isEmpty() ? entry["message"].toString() : QFileInfo(path).fileName();
            auto *item = new QTreeWidgetItem(view, {name.simplified().left(120), entry["sender"].toString(),
                 prettySize(entry["size"].toInteger()), displayTimestamp(QDateTime::fromMSecsSinceEpoch(entry["time"].toInteger()))});
            item->setIcon(0, art(path.isEmpty() ? "text" : "file"));
            item->setToolTip(0, path.isEmpty() ? name : path);
            item->setData(0, Qt::UserRole, path);
            item->setData(0, Qt::UserRole + 1, entry);
        }
        controls();
    };
    QObject::connect(service, &LocalSend::historyChanged, page, refresh);
    QObject::connect(view, &QTreeWidget::itemSelectionChanged, page, controls);
    QObject::connect(read, &QPushButton::clicked, page, [=] {
        const auto *item = view->currentItem();
        const auto path = item->data(0, Qt::UserRole).toString();
        if (path.isEmpty()) {
            QDialog dialog(page);
            dialog.setWindowTitle(QObject::tr("Text"));
            auto *layout = new QVBoxLayout(&dialog);
            auto *text = new QPlainTextEdit(item->toolTip(0));
            text->setReadOnly(true);
            layout->addWidget(text);
            auto *copyText = new QPushButton(QObject::tr("Copy text"));
            layout->addWidget(copyText, 0, Qt::AlignRight);
            QObject::connect(copyText, &QPushButton::clicked, text, [text] {
                QApplication::clipboard()->setText(text->toPlainText());
            });
            resizeForScreen(&dialog, {490, 340});
            dialog.exec();
        } else if (!QFileInfo(path).isFile() || !QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
            QMessageBox::warning(page, "LocalSend", QObject::tr("Cannot open %1.").arg(path));
        }
    });
    QObject::connect(open, &QPushButton::clicked, page, [=] {
        const auto path = view->currentItem()->data(0, Qt::UserRole).toString();
        if (!QFileInfo::exists(path)) {
            QMessageBox::warning(page, "LocalSend", QObject::tr("Cannot open %1.").arg(path));
            return;
        }
        openFolder(page, QFileInfo(path).absolutePath());
    });
    QObject::connect(copy, &QPushButton::clicked, page, [=] {
        QStringList rows;
        for (auto *item : view->selectedItems())
            rows << item->toolTip(0);
        QApplication::clipboard()->setText(rows.join("\n"));
    });
    QObject::connect(view, &QTreeWidget::itemActivated, read, &QPushButton::click);
    QObject::connect(remove, &QPushButton::clicked, page, [=] {
        auto entries = service->history();
        for (const auto *item : view->selectedItems()) {
            const auto entry = item->data(0, Qt::UserRole + 1).toJsonObject();
            auto it = std::find(entries.begin(), entries.end(), QJsonValue(entry));
            if (it != entries.end())
                entries.erase(it);
        }
        service->saveHistory(entries);
    });
    QObject::connect(clear, &QPushButton::clicked, page, [=] {
        if (QMessageBox::question(page, "LocalSend", QObject::tr("Clear receive history? Files will be kept."),
                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
            service->saveHistory({});
    });
    refresh();
    return page;
}

QWidget *settingsPage(LocalSend *service) {
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    auto *content = new QWidget;
    auto *groups = new QVBoxLayout(content);
    groups->setContentsMargins(4, 4, 4, 4);
    auto *receive = new QGroupBox(QObject::tr("Receive"));
    auto *in = new QFormLayout(receive);
    auto *folder = new QLineEdit;
    folder->setAccessibleName(QObject::tr("Save files in"));
    folder->setPlaceholderText(QObject::tr("Downloads"));
    auto *browse = new QPushButton(QObject::tr("Browse…"));
    auto *row = new QHBoxLayout;
    row->addWidget(folder, 1);
    row->addWidget(browse);
    in->addRow(QObject::tr("Save files in"), row);
    auto *quick = new QComboBox;
    quick->setAccessibleName(QObject::tr("Quick save"));
    quick->addItem(QObject::tr("Ask every time"), "ask");
    quick->addItem(QObject::tr("Verified favorites only"), "favorites");
    quick->addItem(QObject::tr("Everyone"), "all");
    in->addRow(QObject::tr("Quick save"), quick);
    auto *pin = new QLineEdit;
    pin->setEchoMode(QLineEdit::Password);
    pin->setMaxLength(12);
    pin->setPlaceholderText(QObject::tr("Leave blank to disable"));
    in->addRow(QObject::tr("Receive PIN"), pin);
    auto *finish = new QCheckBox(QObject::tr("Close after receiving files"));
    auto *history = new QCheckBox(QObject::tr("Save receive history"));
    auto *verify = new QCheckBox(QObject::tr("Verify SHA-256 checksums when provided"));
    auto *autoUpload = new QCheckBox(QObject::tr("Accept browser uploads automatically"));
    in->addRow(finish);
    in->addRow(history);
    in->addRow(verify);
    in->addRow(autoUpload);
    groups->addWidget(receive);
    auto *send = new QGroupBox(QObject::tr("Send"));
    auto *out = new QVBoxLayout(send);
    auto *checksum = new QCheckBox(QObject::tr("Create SHA-256 checksums"));
    auto *autoDownload = new QCheckBox(QObject::tr("Allow downloads without approval"));
    out->addWidget(checksum);
    out->addWidget(autoDownload);
    groups->addWidget(send);

    auto *network = new QGroupBox(QObject::tr("Network"));
    auto *form = new QFormLayout(network);
    auto *alias = new QLineEdit;
    alias->setMaxLength(100);
    alias->setPlaceholderText(QHostInfo::localHostName());
    auto *resetName = new QPushButton(QObject::tr("Use system name"));
    auto *generate = new QPushButton(QObject::tr("Random name"));
    auto *name = new QHBoxLayout;
    name->addWidget(alias, 1);
    name->addWidget(resetName);
    name->addWidget(generate);
    alias->setAccessibleName(QObject::tr("Device name"));
    form->addRow(QObject::tr("Device name"), name);
    auto *model = new QLineEdit;
    model->setMaxLength(80);
    model->setPlaceholderText(QObject::tr("My Computer"));
    form->addRow(QObject::tr("Device model"), model);
    auto *type = new QComboBox;
    type->addItem(QObject::tr("Desktop"), "desktop");
    type->addItem(QObject::tr("Mobile"), "mobile");
    type->addItem(QObject::tr("Server"), "server");
    type->addItem(QObject::tr("Headless"), "headless");
    form->addRow(QObject::tr("Device type"), type);
    auto *port = new QSpinBox;
    port->setRange(1, 65535);
    form->addRow(QObject::tr("Port"), port);
    auto *interfaces = new QComboBox;
    interfaces->addItem(QObject::tr("All interfaces"), "");
    for (const auto &iface : QNetworkInterface::allInterfaces())
        if (!iface.flags().testFlag(QNetworkInterface::IsLoopBack))
            interfaces->addItem(iface.humanReadableName(), iface.name());
    form->addRow(QObject::tr("Network interface"), interfaces);
    auto *timeout = new QSpinBox;
    timeout->setRange(1, 60);
    form->addRow(QObject::tr("Discovery timeout (seconds)"), timeout);
    auto *multicast = new QLineEdit;
    form->addRow(QObject::tr("Multicast group"), multicast);
    auto *https = new QCheckBox(QObject::tr("Encrypt transfers with HTTPS"));
    form->addRow(https);
    auto *notice = plain(QObject::tr("HTTP sends files and PINs in plain text. Verified favorites require HTTPS."));
    notice->setStyleSheet("color: #8b3600");
    form->addRow(notice);
    QObject::connect(https, &QCheckBox::toggled, notice, &QWidget::setHidden);
    groups->addWidget(network);
    groups->addStretch();
    layout->addWidget(scrollPage(content), 1);
    auto *buttons = new QHBoxLayout;
    auto *defaults = new QPushButton(QObject::tr("Restore defaults"));
    auto *feedback = plain();
    auto *apply = new QPushButton(QObject::tr("Apply"));
    buttons->addWidget(defaults);
    buttons->addWidget(feedback, 1);
    buttons->addWidget(apply);
    layout->addLayout(buttons);

    auto load = [=](const QJsonObject &options) {
        folder->setText(options["destination"].toString());
        quick->setCurrentIndex(qMax(0, quick->findData(options["quick"].toString())));
        pin->setText(options["pin"].toString());
        history->setChecked(options["history"].toBool(true));
        finish->setChecked(options["autoFinish"].toBool());
        verify->setChecked(options["verify"].toBool(true));
        checksum->setChecked(options["checksum"].toBool());
        autoDownload->setChecked(options["autoDownload"].toBool());
        autoUpload->setChecked(options["autoUpload"].toBool());
        alias->setText(options["alias"].toString());
        model->setText(options["model"].toString());
        type->setCurrentIndex(qMax(0, type->findData(options["type"].toString())));
        const auto filter = options["interface"].toString();
        if (interfaces->findData(filter) < 0)
            interfaces->addItem(filter, filter);
        interfaces->setCurrentIndex(interfaces->findData(filter));
        port->setValue(options["port"].toInt(53317));
        timeout->setValue(options["timeout"].toInt(5));
        multicast->setText(options["group"].toString("224.0.0.167"));
        https->setChecked(options["https"].toBool(true));
        notice->setHidden(https->isChecked());
        feedback->clear();
    };
    load(service->settings());
    QObject::connect(defaults, &QPushButton::clicked, page, [load] { load({}); });
    QObject::connect(resetName, &QPushButton::clicked, alias, &QLineEdit::clear);
    QObject::connect(generate, &QPushButton::clicked, page, [alias] {
        alias->setText("Luna-" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(6).toUpper());
    });
    QObject::connect(browse, &QPushButton::clicked, page, [=] {
        const auto path = QFileDialog::getExistingDirectory(page, QObject::tr("Save files in"), service->destination());
        if (!path.isEmpty())
            folder->setText(path);
    });
    QObject::connect(apply, &QPushButton::clicked, page, [=] {
        const auto path = folder->text().trimmed();
        if (!path.isEmpty() && (!QDir::isAbsolutePath(path) || !QFileInfo(path).isDir() || !QFileInfo(path).isWritable()))
            return feedback->setText(QObject::tr("Choose a writable destination."));
        if (!https->isChecked() && quick->currentData() == "favorites")
            return feedback->setText(QObject::tr("Verified favorites require HTTPS."));
        QJsonObject options{{"paused", service->settings()["paused"].toBool()}, {"destination", path},
                            {"quick", quick->currentData().toString()}, {"pin", pin->text()},
                            {"history", history->isChecked()}, {"autoFinish", finish->isChecked()},
                            {"verify", verify->isChecked()}, {"checksum", checksum->isChecked()},
                            {"autoDownload", autoDownload->isChecked()}, {"autoUpload", autoUpload->isChecked()},
                            {"alias", alias->text().simplified()}, {"type", type->currentData().toString()},
                            {"model", model->text().simplified()}, {"port", port->value()},
                            {"interface", interfaces->currentData().toString()}, {"timeout", timeout->value()},
                            {"group", multicast->text().trimmed()}, {"https", https->isChecked()}};
        if (service->configure(options))
            feedback->setText(QObject::tr("Settings saved."));
        else
            feedback->setText(service->errorString());
    });
    return page;
}

class LocalSendPanel final : public QDialog {
public:
    explicit LocalSendPanel(LocalSend *service) : service(service), outgoing(service, this) {
        setObjectName("localSend");
        setWindowTitle("LocalSend");
        setWindowIcon(art("networkdrive"));
        setAcceptDrops(true);
        setStyleSheet("QGroupBox { border: 1px solid #b6b5aa; border-radius: 3px; margin-top: 9px; padding-top: 7px; }"
                      "QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; color: #003c92; }");
        resizeForScreen(this, {680, 565});
        auto *layout = new QVBoxLayout(this);
        tabs->addTab(receivePage(service), art("shared"), tr("Receive"));
        tabs->addTab(sendPage(), art("networkdrive"), tr("Send"));
        tabs->addTab(historyPage(service), art("documents"), tr("History"));
        tabs->addTab(settingsPage(service), art("settings"), tr("Settings"));
        layout->addWidget(tabs, 1);
        auto *bottom = new QHBoxLayout;
        bottom->addWidget(status, 1);
        bottom->addWidget(cancel);
        layout->addLayout(bottom);
        status->setMaximumHeight(48);
        connect(cancel, &QPushButton::clicked, this, [this] {
            if (busy)
                stop();
            else
                close();
        });
        connect(this, &QDialog::finished, this, [this] {
            pending.clear();
            if (busy)
                stop();
        });
        connect(service, &LocalSend::stopping, this, [this] {
            pending.clear();
            if (busy)
                stop();
        });
        connect(service, &LocalSend::statusChanged, this, [this] {
            if (!busy && this->service->errorString().isEmpty())
                setStatus(tabs->currentIndex() == 1 ? this->service->status() : QString());
            controls();
        });
        connect(tabs, &QTabWidget::currentChanged, this, [this](int tab) {
            if (!busy && this->service->errorString().isEmpty())
                setStatus(tab == 1 ? this->service->status() : QString());
        });
        connect(service, &LocalSend::peersChanged, this, &LocalSendPanel::updateDevices);
        connect(service, &LocalSend::filesRequested, this, [this](const QStringList &paths) {
            if (!paths.isEmpty()) {
                tabs->setCurrentIndex(1);
                if (busy)
                    pending.append(paths);
                else
                    addPaths(paths);
            }
        });
        connect(&outgoing, &Outgoing::progress, this, [this](const QString &text, int value) {
            progress->setValue(value);
            setStatus(text);
        });
        connect(&outgoing, &Outgoing::finished, this, &LocalSendPanel::finish);
        updateDevices();
        service->discover();
    }

protected:
    void dragEnterEvent(QDragEnterEvent *event) override {
        if (!busy && event->mimeData()->hasUrls())
            event->acceptProposedAction();
    }

    void dropEvent(QDropEvent *event) override {
        if (!busy && event->mimeData()->hasUrls()) {
            tabs->setCurrentIndex(1);
            addUrls(event->mimeData()->urls());
            event->setDropAction(Qt::CopyAction);
            event->accept();
        }
    }

private:
    QWidget *sendPage() {
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        auto *source = new QHBoxLayout;
        auto *add = new QPushButton(art("file"), tr("Add files…"));
        auto *folder = new QPushButton(art("folder"), tr("Folder…"));
        auto *text = new QPushButton(art("text"), tr("Text…"));
        auto *paste = new QPushButton(art("paste"), tr("Paste"));
        source->addWidget(add);
        source->addWidget(folder);
        source->addWidget(text);
        source->addWidget(paste);
        source->addStretch();
        auto *content = new QVBoxLayout(selection);
        content->setContentsMargins(0, 0, 0, 0);
        content->addLayout(source);
        files->setSelectionMode(QAbstractItemView::ExtendedSelection);
        files->setAccessibleName(tr("Files to send"));
        files->setEditTriggers(QAbstractItemView::NoEditTriggers);
        content->addWidget(files, 1);
        auto *totals = new QHBoxLayout;
        summary->setWordWrap(false);
        totals->addWidget(summary, 1);
        totals->addWidget(remove);
        totals->addWidget(clear);
        content->addLayout(totals);
        files->setMinimumHeight(48);
        files->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
        layout->addWidget(selection, 1);
        auto *targets = new QHBoxLayout;
        auto *manual = new QPushButton(tr("Enter IP…"));
        auto *reload = new QPushButton(tr("&Refresh"));
        targets->addWidget(new QLabel(tr("Nearby devices")));
        targets->addStretch();
        targets->addWidget(multiple);
        targets->addWidget(manual);
        targets->addWidget(reload);
        auto *targetLayout = new QVBoxLayout(destinations);
        targetLayout->setContentsMargins(0, 0, 0, 0);
        targetLayout->addLayout(targets);
        devices->setRootIsDecorated(false);
        devices->setMinimumHeight(62);
        devices->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
        devices->setAccessibleName(tr("Nearby devices"));
        devices->setHeaderLabels({tr("Device name"), tr("Address"), tr("Protocol"), tr("Status")});
        devices->header()->setStretchLastSection(false);
        devices->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        devices->setColumnWidth(1, 145);
        devices->setColumnWidth(2, 68);
        devices->setColumnWidth(3, 68);
        targetLayout->addWidget(devices, 1);
        auto *actions = new QHBoxLayout;
        actions->addWidget(favorite);
        actions->addWidget(edit);
        actions->addStretch();
        actions->addWidget(link);
        actions->addWidget(send);
        targetLayout->addLayout(actions);
        layout->addWidget(destinations, 1);
        progress->setRange(0, 1000);
        progress->setValue(0);
        progress->setAccessibleName(tr("Transfer progress"));
        layout->addWidget(progress);
        connect(add, &QPushButton::clicked, this, [this] { addPaths(QFileDialog::getOpenFileNames(this, tr("Files to send"))); });
        connect(folder, &QPushButton::clicked, this, [this] {
            const auto path = QFileDialog::getExistingDirectory(this, tr("Folder…"));
            if (!path.isEmpty())
                addPaths({path});
        });
        connect(text, &QPushButton::clicked, this, [this] { editText(); });
        connect(paste, &QPushButton::clicked, this, &LocalSendPanel::pasteClipboard);
        connect(files, &QListWidget::itemSelectionChanged, this, &LocalSendPanel::controls);
        connect(files, &QListWidget::itemActivated, this, [this](QListWidgetItem *row) {
            const auto index = files->row(row);
            if (items[index].path.isEmpty() && items[index].name == "message.txt")
                editText(index);
        });
        connect(remove, &QPushButton::clicked, this, [this] {
            for (auto *row : files->selectedItems()) {
                items.removeAt(files->row(row));
                delete row;
            }
            updateSelection();
        });
        connect(clear, &QPushButton::clicked, this, [this] {
            items.clear();
            updateSelection();
        });
        connect(reload, &QPushButton::clicked, this, [this] {
            service->discover();
            setStatus(service->status());
        });
        connect(manual, &QPushButton::clicked, this, &LocalSendPanel::enterAddress);
        connect(multiple, &QCheckBox::toggled, this, [this](bool on) {
            devices->setSelectionMode(on ? QAbstractItemView::MultiSelection : QAbstractItemView::SingleSelection);
            if (!on) {
                auto *current = devices->currentItem();
                devices->clearSelection();
                if (current)
                    current->setSelected(true);
            }
            controls();
        });
        connect(devices, &QTreeWidget::itemSelectionChanged, this, &LocalSendPanel::controls);
        connect(devices, &QTreeWidget::itemActivated, this, [this] {
            if (!multiple->isChecked() && send->isEnabled())
                send->click();
        });
        connect(favorite, &QPushButton::clicked, this, [this] {
            const auto peer = selectedPeer();
            if (service->isFavorite(peer.fingerprint))
                service->setFavorite(peer, false);
            else
                verifyFavorite(peer);
        });
        connect(edit, &QPushButton::clicked, this, &LocalSendPanel::editFavorite);
        connect(link, &QPushButton::clicked, this, [this] { prepare(true); });
        connect(send, &QPushButton::clicked, this, [this] { prepare(false); });
        auto *shortcut = page->addAction(tr("Paste"));
        shortcut->setShortcut(QKeySequence::Paste);
        shortcut->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QAction::triggered, paste, &QPushButton::click);
        return scrollPage(page);
    }

    void controls() {
        selection->setEnabled(!busy);
        destinations->setEnabled(!busy);
        remove->setEnabled(!files->selectedItems().isEmpty());
        clear->setEnabled(!items.isEmpty());
        const auto peer = selectedPeer();
        const bool saved = service->isFavorite(peer.fingerprint);
        favorite->setText(saved ? tr("Remove favorite") : tr("Add favorite"));
        favorite->setEnabled(!peer.fingerprint.isEmpty() && peer.protocol == "https" && (saved || service->online()));
        edit->setEnabled(saved);
        link->setEnabled(service->online() && !items.isEmpty());
        send->setEnabled(service->online() && !items.isEmpty() && !devices->selectedItems().isEmpty());
        cancel->setText(busy ? tr("Cancel") : tr("&Close"));
        if (!service->online() || !service->errorString().isEmpty())
            setStatus(service->status());
    }

    void setStatus(const QString &text) {
        status->setText(text.section('\n', 0, 1));
        status->setToolTip(text.toHtmlEscaped().replace("\n", "<br>"));
    }

    void begin(const QString &text) {
        busy = true;
        progress->setValue(0);
        setStatus(text);
        controls();
    }

    void finish(const QString &text) {
        probe = nullptr;
        cancelWork.reset();
        busy = false;
        setStatus(text);
        controls();
        if (!pending.isEmpty())
            addPaths(std::exchange(pending, {}));
    }

    void stop() {
        ++operation;
        if (probe)
            probe->abort();
        if (cancelWork)
            *cancelWork = true;
        outgoing.cancel();
        finish(tr("Transfer cancelled."));
    }

    void work(std::function<Selection(const std::shared_ptr<std::atomic_bool> &)> run,
              std::function<void(QList<SendItem>)> done) {
        cancelWork = std::make_shared<std::atomic_bool>(false);
        auto *watcher = new QFutureWatcher<Selection>(this);
        connect(watcher, &QFutureWatcher<Selection>::finished, this, [this, watcher, done, id = ++operation] {
            watcher->deleteLater();
            if (id != operation)
                return;
            const auto result = watcher->result();
            if (!result.error.isEmpty())
                return finish(result.error);
            done(result.items);
        });
        watcher->setFuture(QtConcurrent::run(run, cancelWork));
    }

    void addPaths(const QStringList &paths) {
        if (paths.isEmpty())
            return;
        begin(tr("Reading files…"));
        work([paths](const auto &cancel) { return collectFiles(paths, cancel); }, [this](const auto &added) {
            QSet<QString> existing;
            for (const auto &item : std::as_const(items))
                existing.insert(item.path);
            auto next = items;
            for (const auto &file : added)
                if (!existing.contains(file.path)) {
                    existing.insert(file.path);
                    next.append(file);
                }
            if (next.size() > 4096)
                return finish(tr("Select up to 4096 files at a time."));
            items = next;
            updateSelection();
            finish(service->status());
        });
    }

    void addUrls(const QList<QUrl> &urls) {
        QStringList paths;
        for (const auto &url : urls)
            if (url.isLocalFile())
                paths.append(url.toLocalFile());
        if (paths.isEmpty())
            return setStatus(tr("Select readable files to send."));
        addPaths(paths);
    }

    void editText(int index = -1) {
        const auto original = index < 0 ? QString() : QString::fromUtf8(items[index].bytes);
        const auto text = QInputDialog::getMultiLineText(this, "LocalSend", tr("Text"), original);
        if (!text.isEmpty())
            addData(text.toUtf8(), "message.txt", index);
    }

    void addData(const QByteArray &data, const QString &name, int index = -1) {
        if (index < 0 && items.size() >= 4096)
            return setStatus(tr("Select up to 4096 files at a time."));
        SendItem item;
        item.name = name;
        item.size = data.size();
        item.bytes = data;
        item.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (index < 0)
            items.append(item);
        else
            items[index] = item;
        updateSelection();
    }

    void pasteClipboard() {
        const auto *data = QApplication::clipboard()->mimeData();
        if (data && !data->urls().isEmpty() && data->urls().first().isLocalFile())
            return addUrls(data->urls());
        if (data && data->hasImage()) {
            QBuffer buffer;
            buffer.open(QIODevice::WriteOnly);
            if (QApplication::clipboard()->image().save(&buffer, "PNG"))
                return addData(buffer.data(), "clipboard.png");
        }
        if (data && !data->text().isEmpty())
            return addData(data->text().toUtf8(), "message.txt");
        setStatus(tr("The clipboard is empty."));
    }

    void updateSelection() {
        files->clear();
        qint64 total = 0;
        for (const auto &item : std::as_const(items)) {
            const bool text = item.path.isEmpty() && item.name == "message.txt";
            const auto label = text ? QString::fromUtf8(item.bytes.left(250)).simplified() : item.name;
            auto *row = new QListWidgetItem(art(text ? "text" : "file"), label + "  ·  " + prettySize(item.size), files);
            row->setToolTip(item.path.isEmpty() ? label : item.path);
            row->setData(Qt::AccessibleDescriptionRole, row->toolTip());
            total += item.size;
        }
        summary->setText(items.isEmpty() ? tr("Drop files or folders here.") : fileCount(items.size()) + "  ·  " + prettySize(total));
        controls();
    }

    Peer selectedPeer() const {
        const auto selected = devices->selectedItems();
        if (selected.size() != 1)
            return {};
        return choices.value(selected.first()->data(0, Qt::UserRole).toString());
    }

    void updateDevices() {
        QSet<QString> selected;
        for (auto *row : devices->selectedItems())
            selected.insert(row->data(0, Qt::UserRole).toString());
        const QSignalBlocker blocker(devices);
        choices.clear();
        devices->clear();
        for (const auto &entry : service->neighbors()) {
            choices.insert(entry.fingerprint, entry);
            auto *row = new QTreeWidgetItem(devices, {entry.name, entry.endpoint(), entry.protocol.toUpper(),
                                                     entry.seen.isValid() ? tr("Online") : tr("Offline")});
            row->setIcon(0, art(service->isFavorite(entry.fingerprint) ? "favorite" : "computer"));
            row->setData(0, Qt::UserRole, entry.fingerprint);
            row->setToolTip(0, entry.name + "  " + entry.model + "\n" + entry.fingerprint);
            if (selected.contains(entry.fingerprint))
                row->setSelected(true);
        }
        if (devices->selectedItems().isEmpty() && devices->topLevelItemCount() == 1)
            devices->topLevelItem(0)->setSelected(true);
        controls();
    }

    void enterAddress() {
        auto input = QInputDialog::getText(this, "LocalSend", tr("Device address (IP, IP:port or #number)")).trimmed();
        if (input.isEmpty())
            return;
        if (input.startsWith('#')) {
            bool ok;
            const auto number = input.mid(1).toInt(&ok);
            if (!ok || number < 0 || number > 255)
                return setStatus(tr("Enter an IPv4 address."));
            QStringList candidates;
            for (const auto &ip : service->addresses())
                candidates.append(ip.section('.', 0, 2) + "." + QString::number(number));
            candidates.removeDuplicates();
            if (candidates.isEmpty())
                return setStatus(tr("No local network address available."));
            input = candidates.size() == 1 ? candidates.first() :
                    QInputDialog::getItem(this, "LocalSend", tr("IP address"), candidates, 0, false);
            if (input.isEmpty())
                return;
        }
        const auto target = Peer::fromAddress(input, service->settings()["port"].toInt(53317),
                                              service->info()["protocol"].toString());
        if (target.address.isNull())
            return setStatus(tr("Enter an IPv4 address."));
        begin(tr("Connecting…"));
        probe = service->probe(target, this, [this, id = ++operation](const Peer &peer, const QString &error) {
            if (operation != id)
                return;
            if (!error.isEmpty())
                return finish(error);
            if (!multiple->isChecked())
                devices->clearSelection();
            for (int i = 0; i < devices->topLevelItemCount(); ++i) {
                auto *row = devices->topLevelItem(i);
                if (row->data(0, Qt::UserRole).toString() == peer.fingerprint)
                    row->setSelected(true);
            }
            finish(service->status());
        }, true);
    }

    void verifyFavorite(const Peer &target) {
        begin(tr("Connecting…"));
        probe = service->probe(target, this, [this, target, id = ++operation](Peer verified, const QString &error) {
            if (operation != id)
                return;
            if (!error.isEmpty())
                return finish(error);
            verified.name = target.name;
            finish(service->setFavorite(verified, true) ? tr("Favorite saved.") : service->errorString());
        });
    }

    void editFavorite() {
        auto peer = selectedPeer();
        QDialog dialog(this);
        dialog.setWindowTitle(tr("Edit favorite"));
        auto *form = new QFormLayout(&dialog);
        auto *name = new QLineEdit(peer.name);
        name->setMaxLength(100);
        auto *address = new QLineEdit(peer.endpoint());
        form->addRow(tr("Device name"), name);
        form->addRow(tr("Address"), address);
        auto *id = new QLineEdit(peer.fingerprint);
        id->setReadOnly(true);
        id->setCursorPosition(0);
        form->addRow(tr("Fingerprint"), id);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        form->addRow(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        resizeForScreen(&dialog, {480, 164});
        if (dialog.exec() != QDialog::Accepted || name->text().trimmed().isEmpty())
            return;
        peer.name = name->text().simplified();
        if (address->text() == peer.endpoint()) {
            service->setFavorite(peer, true);
            return;
        }
        auto target = Peer::fromAddress(address->text(), peer.port, peer.protocol);
        if (target.address.isNull())
            return setStatus(tr("Enter an IPv4 address."));
        target.fingerprint = peer.fingerprint;
        target.name = peer.name;
        verifyFavorite(target);
    }

    void prepare(bool share) {
        QList<Peer> targets;
        for (const auto *row : devices->selectedItems())
            targets.append(choices.value(row->data(0, Qt::UserRole).toString()));
        if (!share && targets.isEmpty())
            return;
        auto ready = [this, share, targets](const QList<SendItem> &selection) {
            if (share) {
                finish(service->status());
                service->showLink(this, selection);
            } else {
                outgoing.start(selection, targets);
            }
        };
        begin(tr("Preparing files…"));
        if (service->settings()["checksum"].toBool()) {
            work([selection = items](const auto &cancel) { return checksums(selection, cancel); }, ready);
        } else {
            ready(items);
        }
    }

    LocalSend *service;
    Outgoing outgoing;
    QList<SendItem> items;
    QStringList pending;
    QMap<QString, Peer> choices;
    std::shared_ptr<std::atomic_bool> cancelWork;
    QPointer<QNetworkReply> probe;
    int operation = 0;
    bool busy = false;
    QTabWidget *tabs = new QTabWidget;
    QWidget *selection = new QWidget;
    QWidget *destinations = new QWidget;
    QListWidget *files = new QListWidget;
    QTreeWidget *devices = new QTreeWidget;
    QCheckBox *multiple = new QCheckBox(tr("Multiple devices"));
    QPushButton *remove = new QPushButton(tr("Remove"));
    QPushButton *clear = new QPushButton(tr("Clear"));
    QPushButton *favorite = new QPushButton(art("favorite"), tr("Add favorite"));
    QPushButton *edit = new QPushButton(tr("Edit…"));
    QPushButton *send = new QPushButton(tr("Send"));
    QPushButton *link = new QPushButton(tr("Share via link"));
    QProgressBar *progress = new QProgressBar;
    QLabel *summary = plain(tr("Drop files or folders here."));
    QLabel *status = plain();
    QPushButton *cancel = new QPushButton;
};
}

void LocalSend::Send(const QStringList &paths) {
    if (!panel) {
        panel = new LocalSendPanel(this);
        panel->setAttribute(Qt::WA_DeleteOnClose);
        connect(panel, &QDialog::finished, this, [this] { panel = nullptr; });
    }
    emit filesRequested(paths);
    if (panel->isMinimized())
        panel->showNormal();
    else
        panel->show();
    panel->raise();
    panel->activateWindow();
}
