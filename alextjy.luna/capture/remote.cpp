#include "remote.hpp"

#include <QBuffer>
#include <QFutureWatcher>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QProcess>
#include <QQuickItem>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QtConcurrentRun>

#include <arpa/inet.h>
#include <cstring>
#include <unistd.h>

namespace {
constexpr quint16 port = 47931;
constexpr int maxRequest = 8192;
constexpr int maxPacket = 4 * 1024 * 1024;
constexpr int maxSide = 1440;

bool tailAddress(const QHostAddress &address) {
    return address.protocol() == QAbstractSocket::IPv4Protocol
        && address.isInSubnet(QHostAddress("100.64.0.0"), 10);
}

// Status gives bare addresses, while WhoIs returns the node's host prefixes.
QHostAddress tailIPv4(const QJsonArray &addresses, bool prefixes = false) {
    for (const auto &entry : addresses) {
        auto text = entry.toString();
        if (prefixes) {
            if (!text.endsWith("/32")) continue;
            text.chop(3);
        }
        const QHostAddress address(text);
        if (tailAddress(address)) return address;
    }
    return {};
}

// The IP alone does not constrain Linux's ingress interface. Bind both
// before listen(), including when the service is used without a firewall.
bool listenOnTailnet(QTcpServer &server, const QNetworkInterface &device) {
    if (!(device.flags() & QNetworkInterface::IsUp)) return false;
    for (const auto &entry : device.addressEntries()) {
        if (!tailAddress(entry.ip())) continue;
        int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        if (fd < 0) return false;
        sockaddr_in local{};
        local.sin_family = AF_INET;
        local.sin_port = htons(port);
        local.sin_addr.s_addr = htonl(entry.ip().toIPv4Address());
        int enabled = 1;
        if (setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, "tailscale0", sizeof("tailscale0")) == 0
            && setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled)) == 0
            && bind(fd, reinterpret_cast<sockaddr *>(&local), sizeof(local)) == 0
            && listen(fd, 4) == 0 && server.setSocketDescriptor(fd)) return true;
        close(fd);
    }
    return false;
}

struct Patch {
    QImage image;
    QByteArray packet;
};

// Compare against the last transmitted image, not the last sampled image.
// A slow viewer can skip any number of captures without losing a change.
Patch encode(QImage image, int transform, const QImage &previous, int generation) {
    if (image.width() > maxSide || image.height() > maxSide)
        image = image.scaled(maxSide, maxSide, Qt::KeepAspectRatio, Qt::FastTransformation);
    if (transform & 4) image = image.flipped(Qt::Horizontal);
    if (transform & 3) image = image.transformed(QTransform().rotate(90 * (transform & 3)));
    // Never retain the compositor's writable memory as our reference image.
    image = image.format() == QImage::Format_RGB32 ? image.copy() : image.convertToFormat(QImage::Format_RGB32);
    QRect area = image.rect();
    if (image.size() == previous.size()) {
        area = {};
        constexpr int block = 32;
        for (int y = 0; y < image.height(); ++y) {
            const auto *row = image.constScanLine(y);
            const auto *old = previous.constScanLine(y);
            if (!memcmp(row, old, image.width() * 4)) continue;
            int left = 0;
            int right = image.width();
            while (left + block < right && !memcmp(row + left * 4, old + left * 4, block * 4))
                left += block;
            while (right - block > left && !memcmp(row + (right - block) * 4, old + (right - block) * 4, block * 4))
                right -= block;
            area |= QRect(left, y, right - left, 1);
        }
        if (area.isEmpty()) return {image, {}};
        area.setTop(area.top() & ~15);
        area.setBottom(qMin(image.height() - 1, area.bottom() | 15));
    }
    QBuffer output;
    output.open(QIODevice::WriteOnly);
    QDataStream header(&output);
    header << qint32(generation) << quint16(image.width()) << quint16(image.height())
           << quint16(area.x()) << quint16(area.y());
    const auto part = area == image.rect() ? image : image.copy(area);
    if (!part.save(&output, "JPEG", 78)) return {};
    return {image, output.data()};
}

QString sessionKey() {
    QByteArray bytes(24, Qt::Uninitialized);
    for (auto &byte : bytes) byte = char(QRandomGenerator::system()->bounded(256));
    return QString::fromLatin1(bytes.toHex());
}
}

class RemoteHost : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QVariantMap status READ status NOTIFY changed FINAL)
    Q_PROPERTY(bool powerSaving MEMBER powerSaving FINAL)
public:
    RemoteHost() {
        deadline.setSingleShot(true);
        idle.setSingleShot(true);
        firstFrame.setSingleShot(true);
        connect(&deadline, &QTimer::timeout, this, [this] { stop("expired"); });
        connect(&networkCheck, &QTimer::timeout, this, [this] {
            if (probe) return stop("failed");
            if (!interfaceIndex) return checkUserspace();
            const auto device = QNetworkInterface::interfaceFromName("tailscale0");
            if (device.index() == interfaceIndex && device.flags().testFlag(QNetworkInterface::IsUp)) {
                for (const auto &entry : device.addressEntries())
                    if (entry.ip() == server.serverAddress()) return;
            }
            stop("failed");
        });
        connect(&idle, &QTimer::timeout, this, &RemoteHost::drop);
        connect(&firstFrame, &QTimer::timeout, this, &RemoteHost::captureFailed);
        connect(&server, &QTcpServer::newConnection, this, &RemoteHost::accept);
        connect(&keyboard, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
            if (code && keyboardGeneration == generation && display) error("unavailable");
        });
        connect(&keyboard, &QProcess::errorOccurred, this, [this](QProcess::ProcessError reason) {
            if (reason == QProcess::FailedToStart && keyboardGeneration == generation && display)
                error("unavailable");
        });
    }

    ~RemoteHost() override { stop(); }

    QVariantMap status() const {
        return {{"state", state}, {"address", address.toString()}, {"port", port},
                {"code", pin}, {"peer", peer}, {"viewing", bool(display)}, {"frame", generation}};
    }

    Q_INVOKABLE bool start() {
        if (server.isListening() || probe) return false;
        if (QStandardPaths::findExecutable("tailscale").isEmpty()) {
            stop("failed");
            return false;
        }
        const auto device = QNetworkInterface::interfaceFromName("tailscale0");
        interfaceIndex = device.index();
        networkCheck.start(5000);
        if (!device.isValid()) {
            state = "starting";
            checkUserspace();
            emit changed();
            return true;
        }
        if (!listenOnTailnet(server, device)) {
            stop("failed");
            return false;
        }
        beginPairing(server.serverAddress());
        return true;
    }

    Q_INVOKABLE void stop(const QString &reason = "off") {
        server.close();
        networkCheck.stop();
        cancel(probe);
        address.clear();
        localIdentity.clear();
        deadline.stop();
        state = reason;
        pin.clear();
        token.clear();
        peer.clear();
        identity.clear();
        drop();
        emit changed();
    }

    Q_INVOKABLE void publish(const QVariantMap &model) {
        if (state != "connected" || model == lastModel) return;
        lastModel = model;
        if (model.contains("error")) return reply(model);
        QJsonObject result;
        QJsonObject icons;
        for (const auto &key : {"windows", "apps"}) {
            QJsonArray rows;
            for (const auto &value : model.value(key).toList()) {
                auto row = QJsonObject::fromVariantMap(value.toMap());
                const auto source = row.take("icon").toString();
                if (!source.isEmpty()) {
                    if (!sent.contains(source)) {
                        const auto path = source.startsWith("file:") ? QUrl(source).toLocalFile() : source;
                        const auto icon = path.startsWith('/') ? QIcon(path) : QIcon::fromTheme(path);
                        QBuffer png;
                        png.open(QIODevice::WriteOnly);
                        auto id = QString::number(sent.size() + 1);
                        if (icon.pixmap(QSize(56, 56), 1.0).save(&png, "PNG"))
                            icons.insert(id, QString::fromLatin1(png.data().toBase64()));
                        sent.insert(source, id);
                    }
                    row.insert("icon", sent.value(source));
                }
                rows.append(row);
            }
            result.insert(key, rows);
        }
        if (!icons.empty()) result.insert("icons", icons);
        message(result);
    }

    Q_INVOKABLE void reply(const QVariantMap &result) {
        if (state == "connected") message(QJsonObject::fromVariantMap(result));
    }

    Q_INVOKABLE bool view(const QString &output, int revision = 0) {
        if (state != "connected") return false;
        clearDisplay();
        if (!output.isEmpty()) {
            firstFrame.start(5000);
            display = RemoteDisplay::open(output, [this](const QImage &image, int transform) {
                if (image.isNull()) {
                    // Leave the Wayland callback before deleting its owning connection.
                    firstFrame.start(0);
                    return;
                }
                pending = image;
                orientation = transform;
                submit();
            });
        }
        emit changed();
        message({{"viewing", bool(display)}, {"frame", generation}, {"revision", revision}});
        return true;
    }

    Q_INVOKABLE bool point(int frame, const QString &kind, int x, int y) {
        return display && generation == frame && !previous.isNull() && display->point(kind, x, y);
    }

    Q_INVOKABLE bool type(int frame, const QString &key, const QString &text) {
        if (!display || frame != generation || previous.isNull() || keyboard.state() != QProcess::NotRunning)
            return false;
        const auto executable = QStandardPaths::findExecutable("wtype");
        if (executable.isEmpty()) return false;
        keyboardGeneration = generation;
        if (!key.isEmpty()) keyboard.start(executable, {"-k", key});
        else {
            keyboard.start(executable, {"-"});
            keyboard.write(text.toUtf8());
            keyboard.closeWriteChannel();
        }
        return true;
    }

signals:
    void changed();
    void request(const QString &action, const QVariantMap &args);

private:
    QTcpServer server;
    QTcpSocket *client = nullptr;
    QProcess *whois = nullptr;
    QProcess *probe = nullptr;
    QHostAddress address;
    QString localIdentity;
    QTimer deadline, idle, firstFrame, networkCheck;
    QString state = "off", pin, token, peer, identity;
    int attempts = 0, interfaceIndex = 0;
    QVariantMap lastModel;
    QHash<QString, QString> sent;

    std::unique_ptr<RemoteDisplay> display;
    QProcess keyboard;
    bool powerSaving = false, encoding = false;
    QImage previous, pending;
    int orientation = 0, generation = 0, keyboardGeneration = 0, outstanding = 0;

    void beginPairing(const QHostAddress &ip) {
        address = ip;
        state = "waiting";
        attempts = 5;
        pin = QString::number(QRandomGenerator::system()->bounded(10000000, 100000000));
        deadline.start(120000);
        emit changed();
    }

    // With --tun=userspace-networking tailscaled forwards to the same
    // loopback port and records the original peer against the source port.
    // Never advertise the loopback address or use it for a missing kernel TUN.
    void checkUserspace() {
        probe = new QProcess(this);
        connect(probe, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exit) {
            const auto data = QJsonDocument::fromJson(probe->readAllStandardOutput()).object();
            probe->deleteLater();
            probe = nullptr;
            const auto self = data["Self"].toObject();
            const auto ip = tailIPv4(self["TailscaleIPs"].toArray());
            const auto id = self["ID"].toString();
            if (code || exit != QProcess::NormalExit || data["TUN"] != QJsonValue(false)
                || data["BackendState"] != "Running" || !self["Online"].toBool()
                || id.isEmpty() || ip.isNull()) return stop("failed");
            if (state == "starting") {
                if (!server.listen(QHostAddress::LocalHost, port)) return stop("failed");
                localIdentity = id;
                beginPairing(ip);
            } else if (ip != address || id != localIdentity) {
                stop("failed");
            }
        });
        connect(probe, &QProcess::errorOccurred, this, [this] { stop("failed"); });
        probe->start("tailscale", {"status", "--json", "--peers=false"});
    }

    void clearDisplay() {
        firstFrame.stop();
        ++generation;
        display.reset();
        if (keyboard.state() != QProcess::NotRunning) keyboard.kill();
        previous = pending = {};
        outstanding = 0;
    }

    void submit() {
        if (!display || outstanding >= 2 || encoding) return;
        if (pending.isNull()) {
            display->next(powerSaving ? 66 : 33);
            return;
        }
        encoding = true;
        auto *job = new QFutureWatcher<Patch>(this);
        connect(job, &QFutureWatcher<Patch>::finished, this, [this, job, frame = generation] {
            job->deleteLater();
            encoding = false;
            if (display && frame == generation) {
                const auto patch = job->result();
                if (patch.image.isNull()) return captureFailed();
                previous = patch.image;
                if (!patch.packet.isEmpty()) {
                    firstFrame.stop();
                    ++outstanding;
                    send(patch.packet, true);
                }
            }
            submit();
        });
        job->setFuture(QtConcurrent::run(encode, std::exchange(pending, {}), orientation, previous, generation));
    }

    void captureFailed() {
        if (!display) return;
        view({});
        error("capture");
    }

    void send(const QByteArray &payload, bool pixels = false) {
        if (!client) return;
        if (payload.size() > maxPacket || client->bytesToWrite() > maxPacket) return drop();
        QDataStream stream(client);
        stream << qint32(pixels ? -payload.size() : payload.size());
        client->write(payload);
    }

    void message(const QJsonObject &object) {
        send(QJsonDocument(object).toJson(QJsonDocument::Compact));
    }

    void error(const QString &code) { message({{"error", code}}); }

    void cancel(QProcess *&process) {
        if (!process) return;
        process->disconnect(this);
        if (process->state() == QProcess::NotRunning) {
            process->deleteLater();
        } else {
            connect(process, &QProcess::finished, process, &QObject::deleteLater);
            connect(process, &QProcess::errorOccurred, process, [process](QProcess::ProcessError reason) {
                if (reason == QProcess::FailedToStart) process->deleteLater();
            });
            process->kill();
        }
        process = nullptr;
    }

    void drop() {
        cancel(whois);
        if (client) {
            client->disconnect(this);
            client->abort();
            client->deleteLater();
            client = nullptr;
        }
        idle.stop();
        lastModel.clear();
        sent.clear();
        clearDisplay();
        if (state == "connected") {
            state = "paused";
            deadline.start(300000);
            emit changed();
        }
    }

    void accept() {
        while (server.hasPendingConnections()) {
            auto *socket = server.nextPendingConnection();
            const auto source = socket->peerAddress();
            const bool allowed = interfaceIndex ? tailAddress(source) : source == QHostAddress::LocalHost;
            if (client || !allowed) {
                socket->abort();
                socket->deleteLater();
                continue;
            }
            client = socket;
            client->setReadBufferSize(maxRequest);
            client->setSocketOption(QAbstractSocket::LowDelayOption, 1);
            connect(client, &QTcpSocket::readyRead, this, &RemoteHost::read);
            connect(client, &QTcpSocket::disconnected, this, &RemoteHost::drop);
            idle.start(6000);
        }
    }

    void reject() {
        if (--attempts <= 0) stop("expired");
        else drop();
    }

    void authenticate(const QJsonObject &hello) {
        const QString secret = state == "waiting" ? pin : token;
        if (hello.value("version").toInt() != 1 || secret.isEmpty() || hello.value("code").toString() != secret)
            return reject();
        whois = new QProcess(this);
        const auto ip = client->peerAddress().toString();
        connect(whois, &QProcess::finished, this, [this, ip](int code, QProcess::ExitStatus exit) {
            const auto node = QJsonDocument::fromJson(whois->readAllStandardOutput()).object()["Node"].toObject();
            const auto id = node["StableID"].toString();
            const auto addresses = node["Addresses"].toArray();
            const auto remote = interfaceIndex ? QHostAddress(ip) : tailIPv4(addresses, true);
            if (code || exit != QProcess::NormalExit || id.isEmpty() || id == localIdentity
                || (!identity.isEmpty() && id != identity) || remote.isNull() || remote == address
                || !addresses.contains(remote.toString() + "/32")) return reject();
            whois->deleteLater();
            whois = nullptr;
            peer = remote.toString();
            identity = id;
            pin.clear();
            if (token.isEmpty()) token = sessionKey();
            state = "connected";
            deadline.stop();
            idle.start(20000);
            message({{"version", 1}, {"token", token}});
            emit changed();
            read();
        });
        connect(whois, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) { stop("failed"); });
        whois->start("tailscale", {"whois", "--json", "--proto=tcp", ip + ":" + QString::number(client->peerPort())});
    }

    void read() {
        while (client && !whois && client->canReadLine()) {
            auto request = QJsonDocument::fromJson(client->readLine(maxRequest)).object();
            if (state != "connected") return authenticate(request);
            idle.start(20000);
            const auto action = request.take("op").toString();
            if (action == "ping") message({{"pong", true}});
            else if (action == "close") return stop();
            else if (action == "ack") {
                if (request["frame"].toInt() == generation && outstanding > 0) --outstanding;
                submit();
            } else if (action == "focus" || action == "launch" || action == "view"
                       || action == "pointer" || action == "type") {
                emit this->request(action, request.toVariantMap());
            } else error("invalid");
        }
        if (client && client->bytesAvailable() >= maxRequest) drop();
    }
};

void registerRemote(const char *uri) {
    qmlRegisterType<RemoteHost>(uri, 1, 0, "RemoteHost");
}

#include "remote.moc"
