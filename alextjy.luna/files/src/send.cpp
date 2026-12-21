#include "send.h"
#include "control.h"
#include "language.h"
#include "skin.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDirIterator>
#include <QInputDialog>
#include <QJsonDocument>
#include <QMimeDatabase>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QUrlQuery>
#include <QUuid>

QJsonObject SendItem::metadata(bool single) const {
    QJsonObject data{{"id", id}, {"fileName", name}, {"size", size},
                     {"fileType", QMimeDatabase().mimeTypeForFile(name, QMimeDatabase::MatchExtension).name()}};
    if (modified.isValid())
        data["metadata"] = QJsonObject{{"modified", modified.toUTC().toString(Qt::ISODateWithMs)}};
    if (!checksum.isEmpty())
        data["sha256"] = checksum;
    if (path.isEmpty() && single && data["fileType"] == "text/plain" && size <= 16384)
        data["preview"] = QString::fromUtf8(bytes);
    return data;
}

QIODevice *SendItem::open() const {
    if (path.isEmpty()) {
        auto *buffer = new QBuffer;
        buffer->setData(bytes);
        buffer->open(QIODevice::ReadOnly);
        return buffer;
    }
    const QFileInfo info(path);
    if (!info.isFile() || info.size() != size || info.lastModified() != modified)
        return nullptr;
    auto *file = new QFile(path);
    if (!file->open(QIODevice::ReadOnly) || file->size() != size) {
        delete file;
        return nullptr;
    }
    return file;
}

Selection collectFiles(const QStringList &paths, const std::shared_ptr<std::atomic_bool> &cancel) {
    Selection result;
    auto append = [&](const QFileInfo &file, const QString &name) {
        if (result.items.size() >= 4096)
            result.error = QObject::tr("Select up to 4096 files at a time.");
        else if (!file.isReadable() || !file.isFile() || name.contains('\\') || name.contains('\n') || name.contains('\r'))
            result.error = QObject::tr("Cannot open %1.").arg(file.filePath());
        else
            result.items.append({file.absoluteFilePath(), name, file.size(),
                                 QUuid::createUuid().toString(QUuid::WithoutBraces), {}, {}, file.lastModified()});
    };
    for (const auto &path : paths) {
        if (*cancel || !result.error.isEmpty())
            break;
        const QFileInfo root(path);
        if (!root.isDir()) {
            append(root, root.fileName());
            continue;
        }
        const auto initial = result.items.size();
        const auto base = root.absoluteDir();
        QDirIterator it(root.absoluteFilePath(), QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
        while (!*cancel && result.error.isEmpty() && it.hasNext()) {
            const auto file = it.nextFileInfo();
            append(file, base.relativeFilePath(file.absoluteFilePath()));
        }
        if (initial == result.items.size() && result.error.isEmpty())
            result.error = QObject::tr("No readable files in %1.").arg(path);
    }
    return result;
}

Selection checksums(QList<SendItem> items, const std::shared_ptr<std::atomic_bool> &cancel) {
    for (auto &item : items) {
        std::unique_ptr<QIODevice> source(item.open());
        if (!source)
            return {{}, QObject::tr("Cannot open %1.").arg(item.name)};
        QCryptographicHash hash(QCryptographicHash::Sha256);
        qint64 remaining = item.size;
        while (remaining && !*cancel) {
            const auto block = source->read(qMin<qint64>(remaining, 1024 * 1024));
            if (block.isEmpty())
                return {{}, QObject::tr("Cannot open %1.").arg(item.name)};
            hash.addData(block);
            remaining -= block.size();
        }
        if (*cancel)
            return {};
        item.checksum = QString::fromLatin1(hash.result().toHex());
    }
    return {items, {}};
}

Outgoing::Outgoing(LocalSend *service, QWidget *parent) : QObject(parent), service(service) {
    network.setProxy(QNetworkProxy::NoProxy);
}

void Outgoing::start(const QList<SendItem> &files, const QList<Peer> &devices) {
    items = files;
    targets = devices;
    results.clear();
    nextDevice();
}

void Outgoing::nextDevice() {
    if (targets.isEmpty()) {
        items.clear();
        queue.clear();
        emit finished(results.join("\n"));
        return;
    }
    network.clearConnectionCache();
    peer = targets.takeFirst();
    prepare();
}

void Outgoing::prepare(const QString &pin) {
    QJsonObject offer;
    for (const auto &item : std::as_const(items))
        offer[item.id] = item.metadata(items.size() == 1);
    const auto body = QJsonDocument(QJsonObject{{"info", service->info()}, {"files", offer}}).toJson(QJsonDocument::Compact);
    if (body.size() > 2 * 1024 * 1024)
        return endDevice(tr("Select fewer files."), true);
    emit progress(peer.name + "  ·  " + tr("Waiting for the other device…"), 0);
    auto url = peer.url("prepare-upload");
    if (!pin.isEmpty())
        url.setQuery(QUrlQuery{{"pin", pin}});
    request(url, nullptr, body, [this](const QJsonObject &response) {
        session = response["sessionId"].toString();
        tokens = response["files"].toObject();
        queue = items;
        queue.removeIf([this](const auto &item) { return tokens[item.id].toString().isEmpty(); });
        if (session.isEmpty() || queue.isEmpty())
            return endDevice(tr("Transfer declined."), true);
        accepted = queue.size();
        total = sent = 0;
        for (const auto &item : std::as_const(queue))
            total += item.size;
        elapsed.start();
        upload();
    });
}

void Outgoing::request(const QUrl &url, QIODevice *file, const QByteArray &json, std::function<void(QJsonObject)> done) {
    auto req = service->request(url);
    QNetworkReply *reply;
    if (file) {
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
        req.setHeader(QNetworkRequest::ContentLengthHeader, file->size());
        req.setAttribute(QNetworkRequest::DoNotBufferUploadDataAttribute, true);
        reply = network.post(req, file);
        file->setParent(reply);
        connect(reply, &QNetworkReply::uploadProgress, this, [this, reply](qint64 bytes, qint64) {
            if (active != reply || !total || queue.isEmpty())
                return;
            const auto completed = sent + bytes;
            const auto speed = qint64(completed * 1000.0 / qMax<qint64>(elapsed.elapsed(), 1));
            const auto eta = speed > 0 ? tr("%1 s left").arg((total - completed) / speed) : QString();
            emit progress(QString("%1  ·  %2  ·  %3/s  %4").arg(peer.name, queue.first().name, prettySize(speed), eta),
                          int(1000.0 * completed / total));
        });
    } else {
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        reply = network.post(req, json);
    }
    active = reply;
    LocalSend::verifyPeer(reply, peer.fingerprint);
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
        const auto actual = LocalSend::certificateId(reply->sslConfiguration().peerCertificate());
        if (peer.protocol == "https" && !actual.isEmpty() && actual != peer.fingerprint)
            return endDevice(tr("Device certificate mismatch."), true);
        if (code == 403)
            return endDevice(tr("Transfer declined."), true);
        if (code == 409)
            return endDevice(tr("The other device is busy."), true);
        if (code == 429)
            return endDevice(tr("Too many PIN attempts."), true);
        if (code == 401 && session.isEmpty()) {
            auto *input = new QInputDialog(qobject_cast<QWidget *>(parent()));
            prompt = input;
            input->setWindowTitle("LocalSend");
            input->setAttribute(Qt::WA_DeleteOnClose);
            input->setLabelText(tr("The other device requires a PIN."));
            input->setTextEchoMode(QLineEdit::Password);
            connect(input, &QDialog::finished, this, [this, input](int code) {
                if (prompt != input)
                    return;
                prompt = nullptr;
                if (code == QDialog::Accepted && !input->textValue().isEmpty())
                    prepare(input->textValue());
                else
                    endDevice(tr("Transfer cancelled."), true);
            });
            input->open();
            return;
        }
        if (code == 204 && session.isEmpty())
            return endDevice(tr("Finished"));
        if (reply->error() || code != 200)
            return endDevice(tr("Transfer failed.") + (code ? " HTTP " + QString::number(code) : QString()), true);
        done(QJsonDocument::fromJson(reply->readAll()).object());
    });
}

void Outgoing::upload() {
    if (queue.isEmpty())
        return endDevice(tr("Sent %1 of %2.").arg(accepted).arg(fileCount(items.size())));
    const auto &item = queue.first();
    auto *file = item.open();
    if (!file)
        return endDevice(tr("Cannot open %1.").arg(item.name), true);
    auto url = peer.url("upload");
    url.setQuery(QUrlQuery{{"sessionId", session}, {"fileId", item.id}, {"token", tokens[item.id].toString()}});
    request(url, file, {}, [this](const QJsonObject &) {
        sent += queue.takeFirst().size;
        upload();
    });
}

void Outgoing::cancelRemote() {
    if (session.isEmpty())
        return;
    auto url = peer.url("cancel");
    url.setQuery(QUrlQuery{{"sessionId", session}});
    auto *reply = network.post(service->request(url, 5), QByteArray{});
    LocalSend::verifyPeer(reply, peer.fingerprint);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    session.clear();
}

void Outgoing::endDevice(const QString &message, bool failed) {
    if (failed)
        cancelRemote();
    else {
        session.clear();
        emit progress(message, 1000);
    }
    results.append(peer.name + "  ·  " + message);
    nextDevice();
}

void Outgoing::cancel() {
    targets.clear();
    if (prompt) {
        auto *input = prompt.data();
        prompt = nullptr;
        input->reject();
    }
    if (active) {
        auto *reply = active.data();
        active = nullptr;
        reply->abort();
    }
    cancelRemote();
    items.clear();
    queue.clear();
}

QJsonObject localSendControl(const QString &operation, const QJsonObject &args) {
    const bool receive = operation == "localsend.receive";
    const bool discover = operation == "localsend.discover";
    LocalSend service;
    service.headless = true;
    if (receive) {
        service.receiveFolder = args.value("destination").toString();
        if (controlJob().isEmpty() || !QFileInfo(service.receiveFolder).isDir() ||
            QFileInfo(service.receiveFolder).canonicalFilePath() != service.receiveFolder)
            return {{"error", "invalid"}};
    }
    const bool multicast = discover || (receive && !args.value("localOnly").toBool());
    if (!service.start(multicast ? QHostAddress::AnyIPv4 : QHostAddress::LocalHost, 0))
        return {{"error", "unavailable"}};
    if (receive || discover) {
        const int seconds = args.value("seconds").toInt(receive ? 120 : 3);
        if (seconds < 1 || seconds > (receive ? 600 : 30)) return {{"error", "invalid"}};
        QEventLoop loop;
        QJsonObject result{{"error", "timeout"}};
        QObject::connect(&service, &LocalSend::transferFinished, &loop, [&](bool success) {
            result = success ? QJsonObject{{"received", QJsonArray::fromStringList(service.receivedPaths)}}
                             : QJsonObject{{"error", "cancelled"}};
            loop.quit();
        });
        if (receive) {
            auto info = service.info();
            info["fingerprint"] = info["fingerprint"].toString().toLower();
            controlProgress(info);
        }
        QTimer::singleShot(seconds * 1000, &loop, &QEventLoop::quit);
        loop.exec();
        if (receive) return result;
        QJsonArray items;
        for (const auto &entry : service.neighbors())
            items.append(QJsonObject{{"name", entry.name}, {"address", entry.address.toString()}, {"port", entry.port},
                                     {"protocol", entry.protocol}, {"fingerprint", entry.fingerprint}});
        return {{"items", items}};
    }

    Peer peer;
    peer.address = QHostAddress(args.value("address").toString());
    const int port = args.value("port").toInt(53317);
    if (port < 1 || port > 65535 || peer.address.protocol() != QAbstractSocket::IPv4Protocol ||
        peer.address.isMulticast() || peer.address.isBroadcast() || peer.address == QHostAddress::AnyIPv4)
        return {{"error", "invalid"}};
    peer.port = port;
    peer.fingerprint = args.value("fingerprint").toString().toLower();
    QNetworkAccessManager network;
    network.setProxy(QNetworkProxy::NoProxy);
    auto exchange = [&](const QUrl &url, const QJsonObject &data, QFile *file = nullptr) -> QJsonObject {
        auto req = service.request(url);
        QNetworkReply *reply;
        if (file) {
            req.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
            req.setHeader(QNetworkRequest::ContentLengthHeader, file->size());
            req.setAttribute(QNetworkRequest::DoNotBufferUploadDataAttribute, true);
            reply = network.post(req, file);
        } else if (data.isEmpty()) {
            reply = network.get(req);
        } else {
            req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
            reply = network.post(req, QJsonDocument(data).toJson(QJsonDocument::Compact));
        }
        LocalSend::verifyPeer(reply, peer.fingerprint.toUpper());
        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::readyRead, reply, [reply] {
            if (reply->bytesAvailable() > 2 * 1024 * 1024) reply->abort();
        });
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        if (!reply->isFinished()) loop.exec();
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (reply->error() || status != 200) return {{"error", status == 403 || status == 401 ? "permission" : "failed"}};
        const auto fingerprint = LocalSend::certificateId(reply->sslConfiguration().peerCertificate()).toLower();
        if (peer.fingerprint.isEmpty()) peer.fingerprint = fingerprint;
        if (fingerprint != peer.fingerprint) return {{"error", "conflict"}};
        return QJsonDocument::fromJson(reply->readAll()).object();
    };
    if (operation == "localsend.info") {
        const auto info = exchange(peer.url("info"), {});
        if (info.contains("error")) return {{"error", "failed"}};
        if (info.value("fingerprint").toString().toLower() != peer.fingerprint || peer.fingerprint.isEmpty())
            return {{"error", "conflict"}};
        return {{"name", info.value("alias")}, {"fingerprint", peer.fingerprint}, {"port", port}};
    }
    if (!args.value("confirm").toBool() || peer.fingerprint.size() != 64) return {{"error", "invalid"}};
    QJsonObject offer;
    QList<SendItem> queue;
    const QMimeDatabase mime;
    for (const auto &item : args.value("paths").toArray()) {
        const QFileInfo file(item.toString());
        if (!file.isAbsolute() || !file.isReadable() || !file.isFile() || file.isSymLink())
            return {{"error", "invalid"}};
        const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        queue.append({file.filePath(), file.fileName(), file.size(), id, {}, {}, {}});
        offer.insert(id, QJsonObject{{"id", id}, {"fileName", file.fileName()}, {"size", file.size()},
                     {"fileType", mime.mimeTypeForFile(file, QMimeDatabase::MatchExtension).name()}});
    }
    if (queue.isEmpty() || queue.size() > 4096) return {{"error", "invalid"}};
    auto url = peer.url("prepare-upload");
    if (args.contains("pin")) url.setQuery(QUrlQuery{{"pin", args.value("pin").toString()}});
    const auto response = exchange(url, {{"info", service.info()}, {"files", offer}});
    const auto session = response.value("sessionId").toString();
    const auto accepted = response.value("files").toObject();
    if (session.isEmpty() || accepted.isEmpty()) return {{"error", "permission"}};
    QJsonArray sent;
    for (const auto &entry : std::as_const(queue)) {
        const auto token = accepted.value(entry.id).toString();
        if (token.isEmpty()) continue;
        auto target = peer.url("upload");
        target.setQuery(QUrlQuery{{"sessionId", session}, {"fileId", entry.id}, {"token", token}});
        QFile source(entry.path);
        if (!source.open(QIODevice::ReadOnly) || source.size() != entry.size || exchange(target, {}, &source).contains("error"))
            return {{"error", "failed"}, {"sent", sent}};
        sent.append(entry.path);
    }
    if (sent.isEmpty()) return {{"error", "permission"}};
    return {{"sent", sent}};
}
