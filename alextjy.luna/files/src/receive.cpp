#include "control.h"
#include "k1.h"
#include "localsend.h"
#include "localsend_web.h"
#include "operations.h"
#include "skin.h"
#include "language.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QStorageInfo>
#include <QTemporaryFile>
#include <QTimer>
#include <QUrlQuery>
#include <QUuid>
#include <QVBoxLayout>
#include <llhttp.h>

class Request;

struct OfferedFile {
    QString name;
    qint64 size;
    QByteArray digest;
    QString token;
    QDateTime modified;
    Request *upload = nullptr;
};

class Receiver final : public QObject {
public:
    explicit Receiver(LocalSend *service) : QObject(service), service(service) {
        deadline.setSingleShot(true);
        connect(&deadline, &QTimer::timeout, this, [this] { reset(); });
    }
    ~Receiver() override {
        if (dialog)
            delete dialog;
    }
    int begin(Request *request);
    bool write(Request *request, const char *data, qsizetype size);
    void complete(Request *request);
    void disconnected(Request *request);

private:
    void prepare(Request *request, const QJsonObject &body);
    void accept(bool automatic = false);
    void beginTransfer(const QJsonObject &tokens);
    QTimer approval;
    void reset(const QString &result = {});
    void publish(Request *request);
    void displayProgress();
    void invite(bool quick);
    QListWidget *list = nullptr;
    QPushButton *browse = nullptr;
    QWidget *selectionTools = nullptr;
    QString alias;
    QString senderId;
    QString message;
    QHash<QHostAddress, int> attempts;
    QString activePin;
    QMetaObject::Connection linkClosed;
    QElapsedTimer elapsed;
    qint64 lastUpdate = 0;
    LocalSend *service;
    Request *waiting = nullptr;
    QPointer<QDialog> dialog;
    QLabel *label = nullptr;
    QLabel *destination = nullptr;
    QProgressBar *progress = nullptr;
    QDialogButtonBox *buttons = nullptr;
    QTimer deadline;
    QMap<QString, OfferedFile> files;
    QString session;
    QString folder;
    QHostAddress sender;
    qint64 total = 0;
    qint64 received = 0;
};

// A connection carries one request. llhttp decodes both fixed length and
// chunked uploads. File bodies go straight to a private temporary file.
class Request final : public QObject {
public:
    Request(QTcpSocket *socket, Receiver *receiver) : QObject(receiver), socket(socket), receiver(receiver) {
        socket->setParent(this);
        socket->setReadBufferSize(256 * 1024);
        timeout.setSingleShot(true);
        connect(&timeout, &QTimer::timeout, socket, &QSslSocket::abort);
        connect(socket, &QSslSocket::disconnected, this, [this] {
            this->receiver->disconnected(this);
            deleteLater();
        });
        llhttp_settings_init(&settings);
        settings.on_url = [](llhttp_t *parser, const char *data, size_t size) {
            auto &self = *static_cast<Request *>(parser->data);
            self.url.append(data, size);
            return self.url.size() > 8192 ? -1 : 0;
        };
        settings.on_headers_complete = [](llhttp_t *parser) {
            auto &self = *static_cast<Request *>(parser->data);
            self.headers = true;
            self.error = self.receiver->begin(&self);
            return self.error ? -1 : 0;
        };
        settings.on_body = [](llhttp_t *parser, const char *data, size_t size) {
            auto &self = *static_cast<Request *>(parser->data);
            if (self.file) {
                if (!self.receiver->write(&self, data, size)) {
                    self.error = 409;
                    return -1;
                }
            } else if (self.body.size() + qsizetype(size) <= 2 * 1024 * 1024) {
                self.body.append(data, size);
            } else {
                self.error = 413;
                return -1;
            }
            return 0;
        };
        settings.on_message_complete = [](llhttp_t *parser) -> int {
            static_cast<Request *>(parser->data)->done = true;
            return HPE_PAUSED;
        };
        llhttp_init(&parser, HTTP_REQUEST, &settings);
        parser.data = this;
        connect(socket, &QSslSocket::readyRead, this, &Request::read);
        timeout.start(15000);
        read();
    }

    void respond(int code, const QJsonObject &data = {}) {
        if (answered)
            return;
        answered = true;
        const auto payload = data.isEmpty() ? QByteArray{} : QJsonDocument(data).toJson(QJsonDocument::Compact);
        socket->write("HTTP/1.1 " + QByteArray::number(code) + (code == 200 ? " OK" : " Error") +
                      "\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " +
                      QByteArray::number(payload.size()) + "\r\n\r\n" + payload);
        socket->disconnectFromHost();
    }

    QString fingerprint() const {
        auto *tls = qobject_cast<QSslSocket *>(socket);
        return tls ? LocalSend::certificateId(tls->peerCertificate()) : QString{};
    }

    void page(const QByteArray &html) {
        answered = true;
        socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\n"
                      "Cache-Control: no-store\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n"
                      "Content-Length: " + QByteArray::number(html.size()) + "\r\n\r\n" + html);
        socket->disconnectFromHost();
    }

    void sendFile(const SendItem &item, WebShare *share) {
        if (item.id.isEmpty())
            return respond(403);
        output.reset(item.open());
        if (!output)
            return respond(404);
        answered = true;
        connect(share, &QDialog::finished, socket, &QTcpSocket::abort);
        if (auto *tls = qobject_cast<QSslSocket *>(socket))
            connect(tls, &QSslSocket::encryptedBytesWritten, this, &Request::pump, Qt::QueuedConnection);
        else
            connect(socket, &QIODevice::bytesWritten, this, &Request::pump, Qt::QueuedConnection);
        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nConnection: close\r\n"
                      "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
                      "Content-Disposition: attachment; filename*=UTF-8''" +
                      QUrl::toPercentEncoding(item.name.section('/', -1)) +
                      "\r\nContent-Length: " + QByteArray::number(item.size) + "\r\n\r\n");
        remaining = item.size;
        pump();
    }

    QTcpSocket *socket;
    llhttp_t parser{};
    QByteArray url;
    QByteArray body;
    QString route;
    QUrlQuery query;
    QString id;
    std::unique_ptr<QTemporaryFile> file;
    QCryptographicHash hash{QCryptographicHash::Sha256};
    qint64 bytes = 0;

private:
    std::unique_ptr<QIODevice> output;
    qint64 remaining = 0;
    void pump() {
        if (!output || socket->state() != QAbstractSocket::ConnectedState)
            return;
        timeout.start(60000);
        auto *tls = qobject_cast<QSslSocket *>(socket);
        while (remaining && socket->bytesToWrite() + (tls ? tls->encryptedBytesToWrite() : 0) < 256 * 1024) {
            const auto chunk = output->read(qMin<qint64>(remaining, 65536));
            if (chunk.isEmpty() || socket->write(chunk) != chunk.size())
                return socket->abort();
            remaining -= chunk.size();
        }
        if (!remaining) {
            output.reset();
            socket->disconnectFromHost();
        }
    }

    void read() {
        while (!done && !answered && socket->bytesAvailable()) {
            timeout.start(60000);
            const auto data = socket->read(65536);
            if (data.isEmpty())
                return;
            const auto result = llhttp_execute(&parser, data.constData(), data.size());
            if (done) {
                timeout.start(130000);
                receiver->complete(this);
                return;
            }
            if (!headers)
                headerBytes += data.size();
            if (result != HPE_OK || headerBytes > 32768) {
                respond(error ? error : 400);
                return;
            }
        }
    }

    Receiver *receiver;
    llhttp_settings_t settings{};
    int error = 0;
    bool headers = false;
    bool answered = false;
    bool done = false;
    int headerBytes = 0;
    QTimer timeout;
};

void LocalSend::stopReceiving() {
    delete std::exchange(receiver, nullptr);
}

void LocalSend::acceptConnections() {
    if (!receiver)
        receiver = new Receiver(this);
    auto *source = qobject_cast<QTcpServer *>(sender());
    while (source->hasPendingConnections()) {
        auto *socket = source->nextPendingConnection();
        if (!socket)
            continue;
        if (activeServer != source || !online() || !nearby(socket->peerAddress()) || receiver->children().size() >= 48) {
            socket->abort();
            socket->deleteLater();
        } else {
            new Request(socket, receiver);
        }
    }
}

int Receiver::begin(Request *request) {
    const auto url = QUrl::fromEncoded(request->url, QUrl::StrictMode);
    const QString prefix = "/api/localsend/v2/";
    if (!url.isValid())
        return 400;
    if (url.path() == "/api/localsend/v1/info")
        request->route = "info";
    else if (url.path() == "/" && service->share())
        request->route = "page";
    else if (url.path().startsWith(prefix))
        request->route = url.path().mid(prefix.size());
    else
        return 404;
    request->query = QUrlQuery(url);
    if (request->route == "info" || request->route == "page" || request->route == "download")
        return request->parser.method == HTTP_GET ? 0 : 405;
    if (request->parser.method != HTTP_POST)
        return 405;
    if (request->route == "register" || request->route == "prepare-upload" || request->route == "prepare-download")
        return 0;
    if (session.isEmpty() || request->query.queryItemValue("sessionId") != session ||
        request->socket->peerAddress() != sender || request->fingerprint() != senderId)
        return 403;
    if (request->route == "cancel")
        return 0;
    if (request->route != "upload")
        return 404;
    request->id = request->query.queryItemValue("fileId", QUrl::FullyDecoded);
    auto it = files.find(request->id);
    if (it == files.end() || it->upload || it->token != request->query.queryItemValue("token"))
        return 403;
    if ((request->parser.flags & F_CONTENT_LENGTH) && request->parser.content_length != quint64(it->size))
        return 400;
    request->file = std::make_unique<QTemporaryFile>(QDir(folder).filePath(".luna-receive-XXXXXX"));
    if (!request->file->open()) {
        request->file.reset();
        return 500;
    }
    it->upload = request;
    return 0;
}

bool Receiver::write(Request *request, const char *data, qsizetype size) {
    auto it = files.constFind(request->id);
    if (it == files.cend() || it->upload != request || size > it->size - request->bytes ||
        request->file->write(data, size) != size)
        return false;
    if (!it->digest.isEmpty())
        request->hash.addData(QByteArrayView(data, size));
    request->bytes += size;
    received += size;
    deadline.start(120000);
    displayProgress();
    return true;
}

void Receiver::displayProgress() {
    if (total <= 0 || !elapsed.isValid())
        return;
    const auto ms = elapsed.elapsed();
    if (ms - lastUpdate < 150 && received < total)
        return;
    lastUpdate = ms;
    if (service->headless) {
        controlProgress({{"value", received}, {"maximum", total}, {"phase", "receiving"}});
        return;
    }
    progress->setValue(int(1000.0 * received / total));
    const auto speed = qint64(received * 1000.0 / qMax<qint64>(ms, 1));
    if (speed > 0)
        label->setText(QString("%1 / %2  ·  %3/s  ·  %4").arg(prettySize(received), prettySize(total),
                        prettySize(speed), tr("%1 s left").arg((total - received) / speed)));
}

void Receiver::complete(Request *request) {
    const auto fingerprint = request->fingerprint();
    auto *share = service->share();
    if (request->route == "page" && share) {
        request->page(share->page());
    } else if (request->route == "prepare-download" && share) {
        connect(share, &QDialog::finished, request, [request] { request->respond(403); });
        share->prepare(request, request->socket->peerAddress(), request->query.queryItemValue("pin", QUrl::FullyDecoded),
                       [request](int code, const QJsonObject &data) { request->respond(code, data); });
    } else if (request->route == "download" && share) {
        request->sendFile(share->download(request->socket->peerAddress(), request->query.queryItemValue("sessionId"),
                                          request->query.queryItemValue("fileId")), share);
    } else if (request->route == "upload") {
        publish(request);
    } else if (request->route == "cancel") {
        if (session.isEmpty() || request->query.queryItemValue("sessionId") != session)
            return request->respond(403);
        reset();
        request->respond(200);
    } else if (request->route == "prepare-upload") {
        const auto body = QJsonDocument::fromJson(request->body).object();
        const auto claimed = body["info"].toObject()["fingerprint"].toString().toUpper();
        if (!fingerprint.isEmpty() && claimed != fingerprint)
            return request->respond(403);
        const auto pin = service->settings()["pin"].toString();
        const auto ip = request->socket->peerAddress();
        if (activePin != pin) {
            activePin = pin;
            attempts.clear();
        }
        if (!pin.isEmpty()) {
            if (attempts.value(ip) >= 3)
                return request->respond(429);
            if (request->query.queryItemValue("pin", QUrl::FullyDecoded) != pin) {
                if (request->query.hasQueryItem("pin") && attempts.size() < 256)
                    ++attempts[ip];
                return request->respond(401);
            }
            attempts.remove(ip);
        }
        prepare(request, body);
    } else if (request->route == "register" || request->route == "info") {
        if (request->route == "register") {
            const auto body = QJsonDocument::fromJson(request->body).object();
            const auto protocol = body["protocol"].toString("https");
            if ((!fingerprint.isEmpty() && protocol == "https" && body["fingerprint"].toString().toUpper() == fingerprint) ||
                (protocol == "http" && !qobject_cast<QSslSocket *>(request->socket)))
                service->remember(request->socket->peerAddress(), body);
        }
        request->respond(200, service->info());
    } else {
        request->respond(404);
    }
}

void Receiver::disconnected(Request *request) {
    if (waiting == request) {
        waiting = nullptr;
        reset();
    } else if (auto it = files.find(request->id); it != files.end() && it->upload == request) {
        received -= request->bytes;
        it->upload = nullptr;
        displayProgress();
    }
}


namespace {
bool validRelativeName(const QString &name) {
    if (name.size() > 4096 || name.contains('\\') || name.contains('\n') || name.contains('\r'))
        return false;
    for (const auto &part : name.split('/'))
        if (!Files::validName(part) || part.toUtf8().size() > 255)
            return false;
    return true;
}

// Keep partial data in the chosen folder. Create subdirectories only at publication,
// refusing links and non-directories at every level before resolving conflicts.
QString destinationPath(const QString &root, const QString &name) {
    auto parts = name.split('/');
    const auto base = parts.takeLast();
    QDir folder(root);
    for (const auto &part : parts) {
        const QFileInfo entry(folder.filePath(part));
        if (entry.isSymLink() || (!entry.isDir() && !folder.mkdir(part)) || !folder.cd(part))
            return {};
    }
    return Files::availableName(folder.filePath(base));
}
}

void Receiver::prepare(Request *request, const QJsonObject &body) {
    if (service->headless && service->receiveFolder.isEmpty())
        return request->respond(403);
    if (waiting || !session.isEmpty())
        return request->respond(409);
    const auto offer = body["files"].toObject();
    if (offer.isEmpty() || offer.size() > 4096)
        return request->respond(400);
    const auto info = body["info"].toObject();
    const bool browser = info["deviceType"].toString() == "web";
    if (browser && (!service->share() || service->share()->sending()))
        return request->respond(403);
    const auto options = service->settings();
    QMap<QString, OfferedFile> batch;
    qint64 size = 0;
    message = QString();
    bool hasPreview = false;
    for (auto it = offer.begin(); it != offer.end(); ++it) {
        const auto item = it.value().toObject();
        const auto name = item["fileName"].toString();
        const auto length = item["size"].toInteger(-1);
        if (it.key().isEmpty() || it.key().size() > 255 || it.key() != item["id"].toString() ||
            !validRelativeName(name) || length < 0 || length > std::numeric_limits<qint64>::max() - size)
            return request->respond(400);
        if (offer.size() == 1 && item["fileType"] == "text/plain" && item["preview"].isString()) {
            hasPreview = true;
            const auto text = item["preview"].toString();
            if (length <= 16384 && text.toUtf8().size() == length)
                message = text;
        }
        size += length;
        const auto digest = options["verify"].toBool(true) ? item["sha256"].toString().toLower().toLatin1() : QByteArray{};
        const auto modified = QDateTime::fromString(item["metadata"].toObject()["modified"].toString(), Qt::ISODateWithMs);
        batch.insert(it.key(), {name, length, digest, QUuid::createUuid().toString(QUuid::WithoutBraces), modified});
    }
    files = batch;
    total = size;
    sender = request->socket->peerAddress();
    senderId = request->fingerprint();
    const bool favorite = !browser && service->isFavorite(senderId);
    alias = favorite ? service->favoriteName(senderId) : info["alias"].toString().simplified().left(80);
    if (alias.isEmpty())
        alias = sender.toString();
    folder = service->destination();
    waiting = request;
    deadline.start(120000);
    if (service->headless) {
        const auto id = QUuid::createUuid().toString(QUuid::Id128);
        QJsonArray incoming;
        for (const auto &file : std::as_const(files))
            incoming.append(QJsonObject{{"name", file.name}, {"size", file.size}});
        controlProgress({{"offer", id}, {"files", incoming}, {"address", sender.toString()}, {"fingerprint", senderId.toLower()}});
        folder = service->receiveFolder;
        connect(&approval, &QTimer::timeout, this, [this, id] {
            QFile decision(controlJob() + ".accept");
            if (!decision.open(QIODevice::ReadOnly)) return;
            const auto reply = QJsonDocument::fromJson(decision.readAll()).object();
            if (reply.value("offer") != id) return;
            approval.stop();
            if (reply.value("decision").toString() != "accept" || !reply.value("confirm").toBool())
                return reset();
            folder = reply.value("destination").toString(folder);
            if (!QDir::isAbsolutePath(folder) || !QFileInfo(folder).isDir()
                || QFileInfo(folder).canonicalFilePath() != folder) return reset();
            const QStorageInfo storage(folder);
            if (!QFileInfo(folder).isWritable() || (storage.bytesAvailable() >= 0 && storage.bytesAvailable() < total))
                return reset();
            QJsonObject tokens;
            for (auto it = files.cbegin(); it != files.cend(); ++it)
                tokens.insert(it.key(), it->token);
            beginTransfer(tokens);
        });
        approval.start(100);
        return;
    }
    if (browser)
        linkClosed = connect(service->share(), &QDialog::finished, this, [this] { reset(); });
    const auto quick = options["quick"].toString();
    const bool automatic = browser ? service->share()->autoAccept()
                                   : quick == "all" || (quick == "favorites" && favorite);
    invite(automatic && !hasPreview);
}

void Receiver::invite(bool quick) {
    if (dialog)
        delete dialog;
    dialog = new QDialog;
    dialog->setObjectName("localSend");
    dialog->setWindowIcon(art("shared"));
    dialog->setWindowTitle(tr("Receive with LocalSend"));
    const int height = message.isNull() ? qMin(385, 250 + 20 * int(files.size())) : 385;
    resizeForScreen(dialog, {530, height});
    auto *layout = K1::toolLayout(dialog);
    auto *banner = new QFrame;
    auto *header = K1::header(banner);
    auto *icon = new QLabel;
    icon->setPixmap(art("shared").pixmap(32));
    header->addWidget(icon);
    auto *details = new QVBoxLayout;
    auto *contact = new QLabel;
    contact->setTextFormat(Qt::PlainText);
    contact->setWordWrap(true);
    contact->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    K1::headingLabel(contact);
    contact->setText(QString("%1  (%2)").arg(alias, sender.toString()));
    details->addWidget(contact);
    if (!senderId.isEmpty()) {
        auto *identity = new QLabel;
        identity->setTextFormat(Qt::PlainText);
        identity->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        identity->setText((service->isFavorite(senderId) ? tr("Favorite") + " · " : QString()) +
                          senderId.left(12) + "…" + senderId.right(12));
        identity->setToolTip(senderId);
        details->addWidget(identity);
    }
    header->addLayout(details, 1);
    layout->addWidget(banner);
    label = new QLabel;
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setContentsMargins(K1::pad, K1::tight, K1::pad, K1::tight);
    label->setText(tr("Receive %1 · %2?").arg(fileCount(files.size()), prettySize(total)));
    layout->addWidget(label);
    if (!message.isNull()) {
        auto *text = new QPlainTextEdit(message);
        text->setReadOnly(true);
        text->setAccessibleName(tr("Text"));
        layout->addWidget(text);
    }
    list = new QListWidget;
    K1::rows(list, K1::row);
    list->setAccessibleName(tr("Incoming files"));
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        auto *item = new QListWidgetItem(art("file"), it->name + "  ·  " + prettySize(it->size), list);
        item->setCheckState(Qt::Checked);
        item->setData(Qt::UserRole, it.key());
        item->setToolTip(it->name);
    }
    list->setCurrentRow(0);
    layout->addWidget(list);
    selectionTools = new QWidget;
    auto *selection = new QHBoxLayout(selectionTools);
    selection->setContentsMargins(K1::pad, K1::tight, K1::pad, K1::tight);
    auto *all = new QPushButton(tr("Select all"));
    auto *none = new QPushButton(tr("Select none"));
    auto *rename = new QPushButton(tr("Rename…"));
    selection->addWidget(all);
    selection->addWidget(none);
    selection->addStretch();
    selection->addWidget(rename);
    layout->addWidget(selectionTools);
    auto check = [this](Qt::CheckState state) {
        for (int row = 0; row < list->count(); ++row)
            list->item(row)->setCheckState(state);
    };
    connect(all, &QPushButton::clicked, dialog, [check] { check(Qt::Checked); });
    connect(none, &QPushButton::clicked, dialog, [check] { check(Qt::Unchecked); });
    connect(rename, &QPushButton::clicked, dialog, [this] {
        auto *item = list->currentItem();
        if (!waiting || !item)
            return;
        const auto id = item->data(Qt::UserRole).toString();
        auto *editor = new QInputDialog(dialog);
        editor->setAttribute(Qt::WA_DeleteOnClose);
        editor->setLabelText(tr("File name"));
        editor->setTextValue(files.value(id).name);
        connect(editor, &QInputDialog::textValueSelected, dialog, [this, item, id](const QString &name) {
            if (!waiting)
                return;
            if (!validRelativeName(name))
                return label->setText(tr("Invalid file name."));
            files[id].name = name;
            item->setText(name + "  ·  " + prettySize(files[id].size));
            item->setToolTip(name);
        });
        editor->open();
    });
    auto *row = new QHBoxLayout;
    row->setContentsMargins(K1::pad, K1::tight, K1::pad, K1::tight);
    destination = new QLabel;
    destination->setTextFormat(Qt::PlainText);
    destination->setWordWrap(true);
    destination->setText(folder);
    destination->setToolTip(folder);
    destination->setMinimumWidth(0);
    destination->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    row->addWidget(destination, 1);
    browse = new QPushButton(tr("Browse…"));
    row->addWidget(browse);
    layout->addLayout(row);
    progress = new QProgressBar;
    progress->setAccessibleName(tr("Receive"));
    progress->setRange(0, 1000);
    progress->setValue(0);
    progress->hide();
    layout->addWidget(progress);
    buttons = new QDialogButtonBox(QDialogButtonBox::Yes | QDialogButtonBox::No);
    buttons->button(QDialogButtonBox::Yes)->setText(tr("Receive"));
    buttons->button(QDialogButtonBox::No)->setText(tr("Decline"));
    buttons->button(QDialogButtonBox::No)->setDefault(true);
    K1::footer(layout)->addWidget(buttons);
    if (!message.isNull()) {
        auto *copy = buttons->addButton(tr("Copy text"), QDialogButtonBox::ActionRole);
        connect(copy, &QPushButton::clicked, dialog, [this] {
            if (!waiting)
                return;
            QApplication::clipboard()->setText(message);
            service->record(alias, {}, total, message);
            std::exchange(waiting, nullptr)->respond(204);
            reset();
        });
    }
    connect(browse, &QPushButton::clicked, dialog, [this] {
        auto *chooser = new QFileDialog(dialog, tr("Save files in"), folder);
        chooser->setFileMode(QFileDialog::Directory);
        chooser->setAttribute(Qt::WA_DeleteOnClose);
        connect(chooser, &QFileDialog::fileSelected, dialog, [this](const QString &selected) {
            if (!selected.isEmpty() && waiting) {
                folder = selected;
                destination->setText(folder);
                destination->setToolTip(folder);
            }
        });
        chooser->open();
    });
    connect(buttons, &QDialogButtonBox::accepted, dialog, [this] { accept(); });
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(dialog, &QDialog::rejected, this, [this] { reset(); });
    if (quick)
        accept(true);
    // A failed quick save still needs a visible choice of destination.
    if (waiting) {
        dialog->show();
        dialog->raise();
        dialog->activateWindow();
        QApplication::alert(dialog);
    }
}

void Receiver::accept(bool automatic) {
    if (!waiting)
        return;
    QJsonObject tokens;
    qint64 selectedSize = 0;
    for (int row = 0; row < list->count(); ++row) {
        auto *item = list->item(row);
        if (item->checkState() != Qt::Checked)
            continue;
        const auto id = item->data(Qt::UserRole).toString();
        const auto &file = files[id];
        tokens.insert(id, file.token);
        selectedSize += file.size;
    }
    if (tokens.isEmpty())
        return label->setText(tr("Select at least one file."));
    if (!QDir().mkpath(folder) || !QFileInfo(folder).isWritable())
        return label->setText(tr("Choose a writable destination."));
    const QStorageInfo storage(folder);
    if (storage.bytesAvailable() >= 0 && storage.bytesAvailable() < selectedSize)
        return label->setText(tr("Insufficient free space."));
    total = selectedSize;
    files.removeIf([&tokens](const auto &it) { return !tokens.contains(it.key()); });
    list->clearSelection();
    list->setSelectionMode(QAbstractItemView::NoSelection);
    for (int row = list->count() - 1; row >= 0; --row) {
        auto *item = list->item(row);
        if (item->checkState() == Qt::Unchecked) {
            delete list->takeItem(row);
            continue;
        }
        item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
        item->setData(Qt::CheckStateRole, {});
    }
    browse->hide();
    selectionTools->hide();
    label->setText((automatic ? tr("Receiving automatically…") : tr("Receiving files…")) +
                   "  ·  " + fileCount(files.size()) + "  ·  " + prettySize(total));
    buttons->clear();
    buttons->setStandardButtons(QDialogButtonBox::Cancel);
    progress->show();
    if (automatic) {
        dialog->setAttribute(Qt::WA_ShowWithoutActivating);
        dialog->show();
        dialog->raise();
    }
    beginTransfer(tokens);
}

void Receiver::beginTransfer(const QJsonObject &tokens) {
    session = QUuid::createUuid().toString(QUuid::WithoutBraces);
    deadline.start(120000);
    elapsed.start();
    lastUpdate = 0;
    auto *reply = std::exchange(waiting, nullptr);
    reply->respond(200, {{"sessionId", session}, {"files", tokens}});
}

void Receiver::publish(Request *request) {
    auto it = files.find(request->id);
    if (it == files.end() || it->upload != request)
        return request->respond(403);
    if (request->bytes != it->size || !request->file->flush())
        return request->respond(409);
    if (!it->digest.isEmpty() && request->hash.result().toHex() != it->digest)
        return request->respond(422);
    const auto path = destinationPath(folder, it->name);
    if (it->modified.isValid())
        request->file->setFileTime(it->modified, QFileDevice::FileModificationTime);
    if (path.isEmpty() || !request->file->rename(path))
        return request->respond(500);
    request->file->setAutoRemove(false);
    if (service->headless)
        service->receivedPaths.append(path);
    else
        service->record(alias, path, it->size);
    QPointer<QTcpSocket> socket = request->socket;
    files.erase(it);
    request->respond(200);
    // The command worker exits on completion. Flush the final HTTPS response first.
    if (service->headless && files.isEmpty() && socket && socket->state() != QAbstractSocket::UnconnectedState)
        socket->waitForDisconnected(2000);
    if (files.isEmpty())
        reset(tr("Files received."));
}

void Receiver::reset(const QString &result) {
    deadline.stop();
    approval.stop();
    disconnect(linkClosed);
    linkClosed = {};
    if (auto *reply = std::exchange(waiting, nullptr))
        reply->respond(403);
    const auto remaining = std::exchange(files, {});
    session.clear();
    received = total = 0;
    for (auto &item : remaining)
        if (item.upload)
            item.upload->respond(409);
    if (service->headless) {
        emit service->transferFinished(!result.isEmpty());
        return;
    }
    if (!dialog)
        return;
    if (result.isEmpty()) {
        dialog->hide();
        dialog->deleteLater();
        dialog = nullptr;
    } else {
        label->setText(result);
        progress->setValue(1000);
        buttons->setStandardButtons(QDialogButtonBox::Close);
        auto *open = buttons->addButton(tr("Open folder"), QDialogButtonBox::ActionRole);
        connect(open, &QPushButton::clicked, dialog, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(folder)); });
        if (service->settings()["autoFinish"].toBool()) {
            // Keep small transfers visible. A new offer replaces the dialog
            // and cancels this timer without blocking the next sender.
            const int delay = int(qMax<qint64>(0, 1800 - elapsed.elapsed()));
            QTimer::singleShot(delay, dialog, &QDialog::close);
        }
    }
}
