#include "syncthing.h"
#include "components.h"
#include "skin.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSslConfiguration>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QUrlQuery>
#include <QUuid>
#include <QXmlStreamReader>

namespace {
QString configuration() {
    for (auto variable : {"STCONFDIR", "STHOMEDIR"})
        if (qEnvironmentVariableIsSet(variable))
            return qEnvironmentVariable(variable) + "/config.xml";
    for (auto id : {QStandardPaths::GenericStateLocation, QStandardPaths::GenericConfigLocation}) {
        const auto file = QStandardPaths::writableLocation(id) + "/syncthing/config.xml";
        if (QFile::exists(file))
            return file;
    }
    return {};
}

struct Endpoint {
    QUrl url;
    QByteArray key;
    QSslCertificate certificate = QSslCertificate();
};

Endpoint localApi() {
    QFile file(configuration());
    if (file.fileName().isEmpty() || !file.open(QIODevice::ReadOnly))
        return {};
    QXmlStreamReader xml(&file);
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement() || xml.name() != u"gui")
            continue;
        const bool tls = xml.attributes().value("tls") == u"true";
        QString address;
        QString key;
        while (xml.readNextStartElement()) {
            if (xml.name() == u"address")
                address = xml.readElementText().trimmed();
            else if (xml.name() == u"apikey")
                key = xml.readElementText().trimmed();
            else
                xml.skipCurrentElement();
        }
        const QUrl server((tls ? "https://" : "http://") + address);
        if (!server.isValid() || server.port() <= 0 || key.isEmpty())
            return {};
        // Keep the GUI key in memory and restrict requests to the local daemon.
        QUrl base;
        base.setScheme(server.scheme());
        base.setHost(server.host() == "::1" ? "::1" : "127.0.0.1");
        base.setPort(server.port());
        QSslCertificate cert;
        if (tls) {
            QFile pem(QFileInfo(file).dir().filePath("https-cert.pem"));
            if (pem.open(QIODevice::ReadOnly))
                cert = QSslCertificate(&pem);
        }
        return {base, key.toUtf8(), cert};
    }
    return {};
}

class Manager final : public QDialog {
public:
    Manager(QWidget *parent, const QString &folder) : QDialog(parent), folder(folder) {
        setObjectName("syncthing");
        setWindowTitle(tr("Syncthing Manager"));
        setWindowIcon(art("shared"));
        resizeForScreen(this, {720, 428});
        network.setProxy(QNetworkProxy::NoProxy);
        auto *layout = new QVBoxLayout(this);
        auto *head = new QHBoxLayout;
        layout->addLayout(head);
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        head->addWidget(status, 1);
        head->addWidget(start);
        connect(start, &QPushButton::clicked, this, [this] {
            auto *process = new QProcess(this);
            start->setEnabled(false);
            connect(process, &QProcess::finished, this, [this, process](int code) {
                start->setEnabled(true);
                if (code)
                    status->setText(QString::fromLocal8Bit(process->readAllStandardError()).trimmed());
                else
                    QTimer::singleShot(800, this, &Manager::refresh);
                process->deleteLater();
            });
            connect(process, &QProcess::errorOccurred, this, [this, process] {
                start->setEnabled(true);
                status->setText(process->errorString());
            });
            process->start("systemctl", {"--user", "start", "syncthing.service"});
        });
        auto *reload = new QPushButton(tr("&Refresh"));
        head->addWidget(reload);
        connect(reload, &QPushButton::clicked, this, &Manager::refresh);
        identity->setTextInteractionFlags(Qt::TextSelectableByMouse);
        identity->setTextFormat(Qt::PlainText);
        layout->addWidget(identity);
        layout->addWidget(tabs, 1);
        tabs->addTab(folders, art("folder"), tr("Sync folders"));
        tabs->addTab(devices, art("computer"), tr("Devices"));
        folders->setHeaderLabels({tr("Name"), tr("Status"), tr("Location"), tr("Folder ID")});
        devices->setHeaderLabels({tr("Name"), tr("Status"), tr("Device ID")});
        for (auto *view : {folders, devices}) {
            view->setRootIsDecorated(false);
            view->setAlternatingRowColors(true);
            view->setColumnWidth(0, 150);
            view->setColumnWidth(1, 108);
            view->setColumnWidth(2, 285);
            connect(view, &QTreeWidget::itemSelectionChanged, this, &Manager::controls);
        }
        connect(tabs, &QTabWidget::currentChanged, this, &Manager::controls);
        auto *row = new QHBoxLayout;
        layout->addLayout(row);
        for (auto *control : {add, share, pause, scan, remove}) {
            row->addWidget(control);
            control->setAutoDefault(false);
        }
        row->addStretch();
        auto *close = new QPushButton(tr("&Close"));
        row->addWidget(close);
        connect(close, &QPushButton::clicked, this, &QDialog::close);
        connect(add, &QPushButton::clicked, this, [this] {
            if (isFolder())
                editFolder({});
            else
                addDevice();
        });
        connect(share, &QPushButton::clicked, this, [this] { editFolder(selected()); });
        connect(scan, &QPushButton::clicked, this, [this] {
            change("POST", "db/scan?folder=" + QUrl::toPercentEncoding(selected()["id"].toString()));
        });
        connect(pause, &QPushButton::clicked, this, [this] {
            change("PATCH", resource(), {{"paused", !selected()["paused"].toBool()}});
        });
        connect(remove, &QPushButton::clicked, this, [this] {
            const QString path = resource();
            if (QMessageBox::question(this, windowTitle(), tr("Remove this item from Syncthing and keep local files?"),
                                      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
                change("DELETE", path);
        });
        timer.setInterval(10000);
        connect(&timer, &QTimer::timeout, this, &Manager::refresh);
        timer.start();
        refresh();
    }

private:
    using Handler = std::function<void(const QJsonDocument &)>;
    void request(const QByteArray &method, const QString &path, const QJsonObject &data, Handler done) {
        ++pending;
        QNetworkRequest request(QUrl(api.url.toString() + "/rest/" + path));
        request.setTransferTimeout(std::chrono::seconds(10));
        request.setRawHeader("X-API-Key", api.key);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        auto *reply = network.sendCustomRequest(request, method,
            data.isEmpty() ? QByteArray{} : QJsonDocument(data).toJson(QJsonDocument::Compact));
        connect(reply, &QNetworkReply::sslErrors, this, [this, reply](const QList<QSslError> &errors) {
            if (!api.certificate.isNull() && reply->sslConfiguration().peerCertificate() == api.certificate)
                reply->ignoreSslErrors(errors);
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply, done] {
            --pending;
            reply->deleteLater();
            const auto body = reply->readAll();
            const auto code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (reply->error() || code < 200 || code >= 300) {
                if (!online)
                    start->setEnabled(true);
                status->setText(tr("Syncthing — %1").arg(body.isEmpty() ? reply->errorString()
                                                         : QString::fromUtf8(body.left(300)).trimmed()));
                changing = false;
                controls();
            } else {
                done(QJsonDocument::fromJson(body));
            }
            if (!pending && reloadAfterChange) {
                reloadAfterChange = false;
                refresh();
            }
        });
    }

    void change(const QByteArray &method, const QString &path, const QJsonObject &data = {}) {
        if (changing)
            return;
        changing = true;
        controls();
        request(method, path, data, [this](const auto &) {
            changing = false;
            reloadAfterChange = true;
        });
    }

    void refresh() {
        if (pending || changing || editing)
            return;
        online = false;
        controls();
        api = localApi();
        if (api.key.isEmpty()) {
            start->setEnabled(true);
            status->setText(QStandardPaths::findExecutable("syncthing").isEmpty()
                ? tr("Install Syncthing to manage synchronization.")
                : tr("Start the user service to create a local Syncthing configuration."));
            return;
        }
        status->setText(tr("Connecting to Syncthing…"));
        request("GET", "system/status", {}, [this](const QJsonDocument &doc) {
            localId = doc.object()["myID"].toString();
            if (localId.isEmpty())
                return;
            identity->setText(tr("This device — %1").arg(localId));
            start->setEnabled(false);
            status->setText(tr("Connected to Syncthing"));
            request("GET", "system/connections", {}, [this](const QJsonDocument &doc) {
                const auto connections = doc.object()["connections"].toObject();
                request("GET", "config/devices", {}, [this, connections](const QJsonDocument &doc) {
                    const auto previous = selectedId(devices);
                    devices->clear();
                    for (const auto &item : doc.array()) {
                        const auto entry = item.toObject();
                        const auto id = entry["deviceID"].toString();
                        if (id == localId)
                            continue;
                        const bool connected = connections[id].toObject()["connected"].toBool();
                        addRow(devices, entry, {entry["name"].toString(), entry["paused"].toBool() ? tr("Paused")
                               : connected ? tr("Connected") : tr("Offline"), id}, id == previous);
                    }
                    request("GET", "config/folders", {}, [this](const QJsonDocument &doc) { listFolders(doc.array()); });
                });
            });
        });
    }

    void listFolders(const QJsonArray &items) {
        const auto previous = selectedId(folders);
        folders->clear();
        for (const auto &item : items) {
            const auto entry = item.toObject();
            const auto id = entry["id"].toString();
            const bool paused = entry["paused"].toBool();
            auto *row = addRow(folders, entry, {entry["label"].toString(), paused ? tr("Paused") : "…",
                               entry["path"].toString(), id}, id == previous);
            if (!paused)
                request("GET", "db/status?folder=" + QUrl::toPercentEncoding(id), {}, [row](const QJsonDocument &doc) {
                    const auto data = doc.object();
                    const auto state = data["state"].toString();
                    const auto bytes = data["needBytes"].toInteger();
                    const QHash<QString, QString> states{{"idle", tr("Up to date")}, {"scanning", tr("Scanning")},
                        {"syncing", tr("Syncing")}, {"error", tr("Error")}, {"sync-waiting", tr("Waiting")},
                        {"scan-waiting", tr("Waiting")}};
                    const auto text = bytes > 0 && state == "idle" ? tr("Waiting") : states.value(state, state);
                    row->setText(1, text + (bytes > 0 ? " · " + prettySize(bytes) : ""));
                    row->setToolTip(1, data["error"].toString(row->text(1)));
                });
        }
        online = true;
        controls();
    }

    static QTreeWidgetItem *addRow(QTreeWidget *table, const QJsonObject &entry, const QStringList &values, bool select) {
        auto *item = new QTreeWidgetItem(table, values);
        item->setData(0, Qt::UserRole, entry);
        item->setIcon(0, art(values.size() == 4 ? locationIcon(values.at(2)) : "computer"));
        for (int i = 0; i < values.size(); ++i)
            item->setToolTip(i, values.at(i));
        if (select)
            table->setCurrentItem(item);
        return item;
    }
    bool isFolder() const { return tabs->currentWidget() == folders; }
    QJsonObject selected() const {
        auto *item = (isFolder() ? folders : devices)->currentItem();
        return item ? item->data(0, Qt::UserRole).toJsonObject() : QJsonObject{};
    }
    QString selectedId(QTreeWidget *table) const {
        auto *item = table->currentItem();
        return item ? item->text(table == folders ? 3 : 2) : QString();
    }
    QString resource() const {
        return (isFolder() ? "config/folders/" : "config/devices/") +
               QUrl::toPercentEncoding(selectedId(isFolder() ? folders : devices));
    }
    void controls() {
        const bool enabled = online && !changing && !selected().isEmpty();
        const bool paused = selected()["paused"].toBool();
        add->setText(isFolder() ? tr("Add folder…") : tr("Add device…"));
        add->setEnabled(online && !changing);
        pause->setText(paused ? tr("Resume") : tr("Pause"));
        pause->setEnabled(enabled);
        remove->setEnabled(enabled);
        scan->setEnabled(enabled && !paused);
        scan->setVisible(isFolder());
        share->setVisible(isFolder());
        share->setEnabled(enabled);
    }

    bool edit(QDialog &dialog, QFormLayout *form) {
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        form->addRow(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        editing = true;
        const bool accepted = dialog.exec();
        editing = false;
        return accepted;
    }

    void addDevice() {
        QDialog dialog(this);
        dialog.setWindowTitle(add->text());
        auto *form = new QFormLayout(&dialog);
        auto *name = new QLineEdit;
        auto *device = new QLineEdit;
        device->setMinimumWidth(380);
        form->addRow(tr("Device ID"), device);
        form->addRow(tr("Name"), name);
        if (!edit(dialog, form))
            return;
        const auto id = device->text().simplified().remove(' ').toUpper();
        static const QRegularExpression pattern("^[A-Z2-7]{7}(-[A-Z2-7]{7}){7}$");
        if (!pattern.match(id).hasMatch() || id == localId || !devices->findItems(id, Qt::MatchExactly, 2).isEmpty()) {
            QMessageBox::warning(this, windowTitle(), tr("Enter a new remote device ID."));
            return;
        }
        change("POST", "config/devices", {{"deviceID", id}, {"name", name->text().trimmed()},
                                          {"addresses", QJsonArray{"dynamic"}}});
    }

    void editFolder(const QJsonObject &existing) {
        const bool creating = existing.isEmpty();
        QDialog dialog(this);
        dialog.setWindowTitle(creating ? add->text() : share->text());
        auto *form = new QFormLayout(&dialog);
        auto *label = new QLineEdit(creating ? QFileInfo(folder).fileName() : existing["label"].toString());
        auto *id = new QLineEdit(creating ? QUuid::createUuid().toString(QUuid::WithoutBraces).left(13)
                                         : existing["id"].toString());
        id->setReadOnly(!creating);
        auto *path = new QLineEdit(creating ? folder : existing["path"].toString());
        path->setReadOnly(true);
        auto *browse = new QPushButton(tr("Browse…"));
        browse->setEnabled(creating);
        auto *line = new QHBoxLayout;
        line->addWidget(path);
        line->addWidget(browse);
        connect(browse, &QPushButton::clicked, &dialog, [=, this] {
            const auto result = QFileDialog::getExistingDirectory(this, tr("Sync folders"), path->text());
            if (!result.isEmpty()) {
                path->setText(result);
                label->setText(QFileInfo(result).fileName());
            }
        });
        form->addRow(tr("Name"), label);
        form->addRow(tr("Folder ID"), id);
        form->addRow(tr("Location"), line);
        auto *list = new QListWidget;
        list->setMinimumWidth(405);
        QHash<QString, QJsonObject> shared;
        for (const auto &value : existing["devices"].toArray())
            shared.insert(value.toObject()["deviceID"].toString(), value.toObject());
        for (int i = 0; i < devices->topLevelItemCount(); ++i) {
            auto *device = devices->topLevelItem(i);
            const auto key = device->text(2);
            auto *item = new QListWidgetItem(device->text(0) + "  " + key, list);
            item->setData(Qt::UserRole, key);
            item->setCheckState(shared.contains(key) ? Qt::Checked : Qt::Unchecked);
        }
        form->addRow(tr("Share with"), list);
        if (!edit(dialog, form))
            return;
        const auto key = id->text().trimmed();
        static const QRegularExpression pattern("^[A-Za-z0-9_.-]+$");
        if (creating && (!pattern.match(key).hasMatch() || !QFileInfo(path->text()).isDir()
                         || !folders->findItems(key, Qt::MatchExactly, 3).isEmpty())) {
            QMessageBox::warning(this, windowTitle(), tr("Choose a directory and a unique folder ID."));
            return;
        }
        QJsonArray peers{QJsonObject{{"deviceID", localId}}};
        for (int i = 0; i < list->count(); ++i) {
            auto *item = list->item(i);
            if (item->checkState() == Qt::Checked) {
                const auto device = item->data(Qt::UserRole).toString();
                peers.append(shared.value(device, QJsonObject{{"deviceID", device}}));
            }
        }
        QJsonObject changes{{"label", label->text()}, {"devices", peers}};
        if (creating) {
            changes.insert("id", key);
            changes.insert("path", path->text());
            change("POST", "config/folders", changes);
        } else {
            change("PATCH", resource(), changes);
        }
    }

    QString folder;
    QString localId;
    Endpoint api;
    QNetworkAccessManager network;
    QTimer timer;
    int pending = 0;
    bool online = false, changing = false, editing = false;
    bool reloadAfterChange = false;
    QPushButton *start = new QPushButton(tr("Start Syncthing"));
    QLabel *status = new QLabel;
    QLabel *identity = new QLabel;
    QTabWidget *tabs = new QTabWidget;
    QTreeWidget *folders = new QTreeWidget;
    QTreeWidget *devices = new QTreeWidget;
    QPushButton *add = new QPushButton;
    QPushButton *share = new QPushButton(tr("Sharing…"));
    QPushButton *pause = new QPushButton;
    QPushButton *scan = new QPushButton(tr("Rescan"));
    QPushButton *remove = new QPushButton(tr("Remove"));
};
}

void showSyncthing(QWidget *parent, const QString &folder) {
    if (!requireComponent(parent, Component::Syncthing))
        return;
    auto *dialog = new Manager(parent, folder);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->show();
}
