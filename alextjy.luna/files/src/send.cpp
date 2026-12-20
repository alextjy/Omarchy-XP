#include "localsend.h"
#include "skin.h"
#include "language.h"

#include <QCryptographicHash>
#include <QDialog>
#include <QFileDialog>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QMimeDatabase>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QUrlQuery>
#include <QUuid>
#include <QVBoxLayout>

namespace {
QString certificateId(QNetworkReply *reply) {
    return QString::fromLatin1(reply->sslConfiguration().peerCertificate().digest(QCryptographicHash::Sha256).toHex());
}

struct Transfer {
    QString path;
    QString id;
    qint64 size;
    QString token;
};

class Sender final : public QDialog {
public:
    Sender(LocalSend *service, const QStringList &paths) : service(service) {
        setObjectName("localSend");
        setWindowTitle("LocalSend");
        setWindowIcon(art("networkdrive"));
        resizeForScreen(this, {560, 468});
        network.setProxy(QNetworkProxy::NoProxy);
        auto *layout = new QVBoxLayout(this);
        auto *identity = new QLabel;
        identity->setTextFormat(Qt::PlainText);
        identity->setWordWrap(true);
        identity->setTextInteractionFlags(Qt::TextSelectableByMouse);
        identity->setText(service->status());
        layout->addWidget(identity);
        auto *source = new QHBoxLayout;
        source->addWidget(new QLabel(tr("Files to send")), 1);
        source->addWidget(add);
        source->addWidget(remove);
        layout->addLayout(source);
        files->setSelectionMode(QAbstractItemView::ExtendedSelection);
        layout->addWidget(files, 1);
        auto *targets = new QHBoxLayout;
        targets->addWidget(new QLabel(tr("Nearby devices")), 1);
        targets->addWidget(manual);
        auto *reload = new QPushButton(tr("&Refresh"));
        targets->addWidget(reload);
        layout->addLayout(targets);
        layout->addWidget(devices, 1);
        layout->addWidget(progress);
        auto *actions = new QHBoxLayout;
        status->setWordWrap(true);
        status->setTextFormat(Qt::PlainText);
        actions->addWidget(status, 1);
        actions->addWidget(send);
        actions->addWidget(cancel);
        layout->addLayout(actions);
        progress->setRange(0, 1000);
        progress->setValue(0);
        connect(add, &QPushButton::clicked, this, [this] {
            addPaths(QFileDialog::getOpenFileNames(this, tr("Files to send")));
        });
        connect(remove, &QPushButton::clicked, this, [this] {
            qDeleteAll(files->selectedItems());
            controls();
        });
        connect(service, &LocalSend::peersChanged, this, &Sender::updateDevices);
        connect(service, &QObject::destroyed, this, &QObject::deleteLater);
        connect(reload, &QPushButton::clicked, this, [service] { service->discover(); });
        connect(devices, &QListWidget::currentRowChanged, this, &Sender::controls);
        connect(manual, &QPushButton::clicked, this, &Sender::enterAddress);
        connect(send, &QPushButton::clicked, this, [this] {
            if (!devices->currentItem())
                return;
            peer = choices.value(devices->currentItem()->data(Qt::UserRole).toString());
            prepare();
        });
        connect(cancel, &QPushButton::clicked, this, [this] {
            if (busy)
                stop(tr("Transfer cancelled."));
            else
                close();
        });
        connect(this, &QDialog::rejected, this, [this] {
            if (busy)
                stop(tr("Transfer cancelled."));
        });
        addPaths(paths);
        updateDevices();
        service->discover();
    }

private:
    void controls() {
        send->setEnabled(!busy && files->count() && devices->currentItem());
        files->setEnabled(!busy);
        devices->setEnabled(!busy);
        manual->setEnabled(!busy);
        add->setEnabled(!busy);
        remove->setEnabled(!busy && files->count());
        cancel->setText(busy ? tr("Cancel") : tr("&Close"));
    }

    void addPaths(const QStringList &paths) {
        for (const auto &path : paths) {
            const QFileInfo info(path);
            if (!info.isFile() || !info.isReadable()) {
                status->setText(tr("Select readable files to send."));
                continue;
            }
            auto *item = new QListWidgetItem(art("file"), info.fileName() + "  ·  " + prettySize(info.size()), files);
            item->setToolTip(path);
            item->setData(Qt::UserRole, path);
        }
        controls();
    }

    void updateDevices() {
        const auto selected = devices->currentItem() ? devices->currentItem()->data(Qt::UserRole).toString() : QString();
        QSignalBlocker block(devices);
        devices->clear();
        choices.clear();
        for (const auto &entry : service->neighbors()) {
            choices.insert(entry.fingerprint, entry);
            auto *item = new QListWidgetItem(art("computer"), entry.name + "   " + entry.address.toString()
                                              + "   " + entry.protocol.toUpper(), devices);
            item->setData(Qt::UserRole, entry.fingerprint);
            item->setToolTip(entry.fingerprint);
            if (entry.fingerprint == selected)
                devices->setCurrentItem(item);
        }
        if (!devices->currentItem() && devices->count() == 1)
            devices->setCurrentRow(0);
        controls();
    }

    void enterAddress() {
        const auto input = QInputDialog::getText(this, "LocalSend", tr("Device IP address (IP or IP:port)")).trimmed();
        if (input.isEmpty())
            return;
        QUrl url("https://" + input);
        const auto address = QHostAddress(url.host());
        if (address.protocol() != QAbstractSocket::IPv4Protocol || address.isMulticast() || address.isBroadcast() ||
            url.port(53317) < 1 || !url.isValid()) {
            status->setText(tr("Enter an IPv4 address."));
            return;
        }
        peer = Peer{};
        peer.address = address;
        peer.port = url.port(53317);
        begin(tr("Connecting…"));
        start(peer.url("info"), nullptr, {}, [this](const QJsonObject &data) {
            if (data["fingerprint"].toString().toLower() != peer.fingerprint || data["protocol"].toString("https") != "https")
                return stop(tr("Device certificate mismatch."));
            auto details = data;
            details["port"] = peer.port;
            service->remember(peer.address, details);
            for (int i = 0; i < devices->count(); ++i)
                if (devices->item(i)->data(Qt::UserRole).toString() == peer.fingerprint)
                    devices->setCurrentRow(i);
            stop({});
        });
    }

    QNetworkRequest request(const QUrl &url) const {
        QNetworkRequest request(url);
        request.setTransferTimeout(std::chrono::seconds(125));
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        auto config = service->credentials();
        config.setPeerVerifyMode(QSslSocket::VerifyPeer);
        request.setSslConfiguration(config);
        return request;
    }

    void verifyPeer(QNetworkReply *reply) {
        const auto fingerprint = peer.fingerprint;
        connect(reply, &QNetworkReply::sslErrors, reply, [reply, fingerprint](const QList<QSslError> &errors) {
            if (fingerprint.isEmpty() || certificateId(reply) == fingerprint)
                reply->ignoreSslErrors(errors);
        });
        connect(reply, &QNetworkReply::encrypted, reply, [reply, fingerprint] {
            if (!fingerprint.isEmpty() && certificateId(reply) != fingerprint)
                reply->abort();
        });
    }

    void start(const QUrl &url, QFile *file, const QJsonObject &data, std::function<void(QJsonObject)> done) {
        auto req = request(url);
        QNetworkReply *reply;
        if (file) {
            req.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
            req.setHeader(QNetworkRequest::ContentLengthHeader, file->size());
            req.setAttribute(QNetworkRequest::DoNotBufferUploadDataAttribute, true);
            reply = network.post(req, file);
            file->setParent(reply);
            connect(reply, &QNetworkReply::uploadProgress, this, [this](qint64 bytes, qint64) {
                if (total > 0 && busy)
                    progress->setValue(int(1000.0 * (sent + bytes) / total));
            });
        } else if (data.isEmpty()) {
            reply = network.get(req);
        } else {
            req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
            reply = network.post(req, QJsonDocument(data).toJson(QJsonDocument::Compact));
        }
        active = reply;
        verifyPeer(reply);
        connect(reply, &QNetworkReply::readyRead, reply, [reply] {
            if (reply->bytesAvailable() > 2 * 1024 * 1024)
                reply->abort();
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply, done] {
            reply->deleteLater();
            if (reply != active)
                return;
            active = nullptr;
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (code == 403)
                return stop(tr("Transfer declined."));
            if (code == 409)
                return stop(tr("The other device is busy."));
            if (code == 401 && reply->url().path().endsWith("/prepare-upload")) {
                const auto pin = QInputDialog::getText(this, "LocalSend", tr("The other device requires a PIN."),
                                                       QLineEdit::Password);
                if (!pin.isEmpty())
                    return prepare(pin);
                return stop(tr("Transfer cancelled."));
            }
            if (reply->error() || code != 200)
                return stop(reply->errorString());
            if (peer.protocol == "https" && peer.fingerprint.isEmpty())
                peer.fingerprint = certificateId(reply);
            done(QJsonDocument::fromJson(reply->readAll()).object());
        });
    }

    void begin(const QString &message) {
        network.clearConnectionCache();
        busy = true;
        status->setText(message);
        progress->setValue(0);
        controls();
    }

    void prepare(const QString &pin = {}) {
        queue.clear();
        total = sent = 0;
        const QMimeDatabase mime;
        QJsonObject offer;
        for (int i = 0; i < files->count(); ++i) {
            const auto path = files->item(i)->data(Qt::UserRole).toString();
            const QFileInfo file(path);
            if (!file.isFile() || !file.isReadable())
                return stop(tr("Cannot open %1.").arg(path));
            const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            queue.append({path, id, file.size(), {}});
            total += file.size();
            offer.insert(id, QJsonObject{{"id", id}, {"fileName", file.fileName()}, {"size", file.size()},
                         {"fileType", mime.mimeTypeForFile(file, QMimeDatabase::MatchExtension).name()}});
        }
        begin(tr("Waiting for the other device…"));
        auto target = peer.url("prepare-upload");
        if (!pin.isEmpty())
            target.setQuery(QUrlQuery{{"pin", pin}});
        start(target, nullptr, {{"info", service->info()}, {"files", offer}},
              [this](const QJsonObject &response) {
            session = response["sessionId"].toString();
            const auto accepted = response["files"].toObject();
            for (auto &file : queue)
                file.token = accepted[file.id].toString();
            queue.removeIf([](const auto &file) { return file.token.isEmpty(); });
            if (session.isEmpty() || queue.isEmpty())
                return stop(tr("Transfer declined."));
            total = 0;
            for (const auto &file : std::as_const(queue))
                total += file.size;
            acceptedCount = queue.size();
            next();
        });
    }

    void next() {
        if (queue.isEmpty()) {
            session.clear();
            progress->setValue(1000);
            return stop(tr("Sent %1 of %2.").arg(acceptedCount).arg(fileCount(files->count())));
        }
        const auto item = queue.takeFirst();
        auto *file = new QFile(item.path);
        if (!QFileInfo(item.path).isFile() || !file->open(QIODevice::ReadOnly) || file->size() != item.size) {
            delete file;
            return stop(tr("Cannot open %1.").arg(item.path));
        }
        auto url = peer.url("upload");
        url.setQuery(QUrlQuery{{"sessionId", session}, {"fileId", item.id}, {"token", item.token}});
        status->setText(QFileInfo(item.path).fileName());
        start(url, file, {}, [this, item](const QJsonObject &) {
            sent += item.size;
            next();
        });
    }

    void stop(const QString &message) {
        if (active) {
            auto *reply = active.data();
            active = nullptr;
            reply->abort();
        }
        if (!session.isEmpty()) {
            auto url = peer.url("cancel");
            url.setQuery(QUrlQuery{{"sessionId", session}});
            auto *reply = network.post(request(url), QByteArray{});
            verifyPeer(reply);
            connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
            session.clear();
        }
        status->setText(message);
        busy = false;
        controls();
    }

    LocalSend *service;
    QNetworkAccessManager network;
    QPointer<QNetworkReply> active;
    QMap<QString, Peer> choices;
    Peer peer;
    QString session;
    QList<Transfer> queue;
    bool busy = false;
    int acceptedCount = 0;
    qint64 total = 0, sent = 0;
    QPushButton *add = new QPushButton(tr("Add files…"));
    QPushButton *remove = new QPushButton(tr("Remove"));
    QPushButton *manual = new QPushButton(tr("Enter IP…"));
    QListWidget *files = new QListWidget;
    QListWidget *devices = new QListWidget;
    QProgressBar *progress = new QProgressBar;
    QLabel *status = new QLabel;
    QPushButton *send = new QPushButton(tr("Send"));
    QPushButton *cancel = new QPushButton;
};
}

void LocalSend::Send(const QStringList &paths) {
    auto *sender = new Sender(this, paths);
    sender->setAttribute(Qt::WA_DeleteOnClose);
    sender->show();
    sender->raise();
    sender->activateWindow();
}
