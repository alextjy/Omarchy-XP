#include "localsend.h"
#include "operations.h"
#include "skin.h"
#include "language.h"

#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QStandardPaths>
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
    void accept();
    void reset(const QString &result = {});
    void publish(Request *request);
    void displayProgress();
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
    Request(QSslSocket *socket, Receiver *receiver) : QObject(receiver), socket(socket), receiver(receiver) {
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

    QSslSocket *socket;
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

void LocalSend::acceptConnections() {
    if (!receiver)
        receiver = new Receiver(this);
    while (server.hasPendingConnections()) {
        auto *socket = qobject_cast<QSslSocket *>(server.nextPendingConnection());
        if (!socket)
            continue;
        if (receiver->children().size() >= 48) {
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
    if (!url.isValid() || !url.path().startsWith(prefix))
        return 404;
    request->route = url.path().mid(prefix.size());
    request->query = QUrlQuery(url);
    if (request->route == "info")
        return request->parser.method == HTTP_GET ? 0 : 405;
    if (request->parser.method != HTTP_POST)
        return 405;
    if (request->route == "register" || request->route == "prepare-upload")
        return 0;
    if (session.isEmpty() || request->query.queryItemValue("sessionId") != session ||
        request->socket->peerAddress() != sender)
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
    if (total > 0)
        progress->setValue(int(1000.0 * received / total));
}

void Receiver::complete(Request *request) {
    const auto cert = request->socket->peerCertificate();
    const auto fingerprint = cert.digest(QCryptographicHash::Sha256).toHex();
    if (request->route == "upload") {
        publish(request);
    } else if (request->route == "cancel") {
        if (session.isEmpty() || request->query.queryItemValue("sessionId") != session)
            return request->respond(403);
        reset();
        request->respond(200);
    } else if (request->route == "prepare-upload") {
        const auto body = QJsonDocument::fromJson(request->body).object();
        const auto claimed = body["info"].toObject()["fingerprint"].toString().toLower().toLatin1();
        if (!cert.isNull() && claimed != fingerprint)
            return request->respond(403);
        prepare(request, body);
    } else {
        if (request->route == "register") {
            const auto body = QJsonDocument::fromJson(request->body).object();
            if (!cert.isNull() && body["fingerprint"].toString().toLower().toLatin1() == fingerprint)
                service->remember(request->socket->peerAddress(), body);
        }
        request->respond(200, service->info());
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

void Receiver::prepare(Request *request, const QJsonObject &body) {
    if (waiting || !session.isEmpty())
        return request->respond(409);
    const auto offer = body["files"].toObject();
    if (offer.isEmpty() || offer.size() > 4096)
        return request->respond(400);
    QMap<QString, OfferedFile> batch;
    qint64 size = 0;
    for (auto it = offer.begin(); it != offer.end(); ++it) {
        const auto item = it.value().toObject();
        const QString relative = item["fileName"].toString();
        const QString name = relative.section('/', -1);
        const auto length = item["size"].toInteger(-1);
        if (it.key().isEmpty() || it.key().size() > 255 || it.key() != item["id"].toString() ||
            relative.startsWith('/') || relative.contains('\\') || relative.split('/').contains("..") ||
            !Files::validName(name) || name.toUtf8().size() > 255 || name.contains('\n') || name.contains('\r') ||
            length < 0 || length > std::numeric_limits<qint64>::max() - size)
            return request->respond(400);
        size += length;
        batch.insert(it.key(), {name, length, item["sha256"].toString().toLower().toLatin1(),
                               QUuid::createUuid().toString(QUuid::WithoutBraces)});
    }
    files = batch;
    total = size;
    sender = request->socket->peerAddress();
    waiting = request;
    deadline.start(120000);
    if (dialog)
        dialog->deleteLater();
    dialog = new QDialog;
    dialog->setObjectName("localSend");
    dialog->setWindowIcon(art("shared"));
    dialog->setWindowTitle(tr("Receive with LocalSend"));
    resizeForScreen(dialog, {475, 330});
    auto *layout = new QVBoxLayout(dialog);
    const auto alias = body["info"].toObject()["alias"].toString().simplified().left(80);
    label = new QLabel;
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setText(tr("%1 (%2) wants to send %3 · %4").arg(alias, sender.toString(),
                   fileCount(files.size()), prettySize(total)));
    layout->addWidget(label);
    auto *list = new QListWidget;
    for (const auto &file : std::as_const(files))
        list->addItem(file.name + "  ·  " + prettySize(file.size));
    layout->addWidget(list);
    folder = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (folder.isEmpty())
        folder = QDir::homePath();
    auto *row = new QHBoxLayout;
    destination = new QLabel;
    destination->setTextFormat(Qt::PlainText);
    destination->setWordWrap(true);
    destination->setText(folder);
    row->addWidget(destination, 1);
    auto *browse = new QPushButton(tr("Browse…"));
    row->addWidget(browse);
    layout->addLayout(row);
    progress = new QProgressBar;
    progress->setRange(0, 1000);
    progress->setValue(0);
    progress->hide();
    layout->addWidget(progress);
    buttons = new QDialogButtonBox(QDialogButtonBox::Yes | QDialogButtonBox::No);
    buttons->button(QDialogButtonBox::Yes)->setText(tr("Receive"));
    buttons->button(QDialogButtonBox::No)->setText(tr("Decline"));
    buttons->button(QDialogButtonBox::No)->setDefault(true);
    layout->addWidget(buttons);
    connect(browse, &QPushButton::clicked, dialog, [this] {
        const auto selected = QFileDialog::getExistingDirectory(dialog, tr("Save files in"), folder);
        if (!selected.isEmpty() && waiting) {
            folder = selected;
            destination->setText(folder);
        }
    });
    connect(buttons, &QDialogButtonBox::accepted, dialog, [this, browse] {
        browse->setEnabled(false);
        accept();
        browse->setEnabled(waiting != nullptr);
    });
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(dialog, &QDialog::rejected, this, [this] { reset(); });
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

void Receiver::accept() {
    if (!waiting)
        return;
    if (!QDir().mkpath(folder) || !QFileInfo(folder).isWritable()) {
        label->setText(tr("Choose a writable destination."));
        return;
    }
    const QStorageInfo storage(folder);
    if (storage.bytesAvailable() >= 0 && storage.bytesAvailable() < total) {
        label->setText(tr("Insufficient free space."));
        return;
    }
    session = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QJsonObject tokens;
    for (auto it = files.cbegin(); it != files.cend(); ++it)
        tokens.insert(it.key(), it->token);
    auto *reply = std::exchange(waiting, nullptr);
    reply->respond(200, {{"sessionId", session}, {"files", tokens}});
    deadline.start(120000);
    label->setText(tr("Receiving files…"));
    buttons->setStandardButtons(QDialogButtonBox::Cancel);
    progress->show();
}

void Receiver::publish(Request *request) {
    auto it = files.find(request->id);
    if (it == files.end() || it->upload != request)
        return request->respond(403);
    if (request->bytes != it->size || !request->file->flush())
        return request->respond(409);
    if (!it->digest.isEmpty() && request->hash.result().toHex() != it->digest)
        return request->respond(422);
    const auto path = Files::availableName(QDir(folder).filePath(it->name));
    if (!request->file->rename(path))
        return request->respond(500);
    request->file->setAutoRemove(false);
    files.erase(it);
    request->respond(200);
    if (files.isEmpty())
        reset(tr("Files received in %1").arg(folder));
}

void Receiver::reset(const QString &result) {
    deadline.stop();
    if (auto *reply = std::exchange(waiting, nullptr))
        reply->respond(403);
    const auto remaining = std::exchange(files, {});
    session.clear();
    received = total = 0;
    for (auto &item : remaining)
        if (item.upload)
            item.upload->respond(409);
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
    }
}
