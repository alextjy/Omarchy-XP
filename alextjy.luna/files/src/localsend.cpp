#include "localsend.h"
#include "localsend_web.h"

#include <QApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QFile>
#include <QFileSystemWatcher>
#include <QHostInfo>
#include <QJsonDocument>
#include <QMessageBox>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QProcess>
#include <QStandardPaths>

namespace {
const QString busName = "org.alextjy.LunaFiles.LocalSend";
const QString busPath = "/org/alextjy/LunaFiles/LocalSend";
constexpr quint16 discoveryPort = 53317;

bool managed() {
    QFile desktop(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + "/luna-files.desktop");
    return desktop.open(QIODevice::ReadOnly) && desktop.readAll().split('\n').contains("X-Luna-Managed=true");
}

bool enabled(const QNetworkInterface &iface, const QString &filter) {
    return iface.flags().testFlag(QNetworkInterface::IsUp) && !iface.flags().testFlag(QNetworkInterface::IsLoopBack)
           && (filter.isEmpty() || filter == iface.name());
}
}

bool LocalSend::nearby(const QHostAddress &address) const {
    if (address.isLoopback())
        return true;
    if (address.isMulticast() || address.isBroadcast() || address.isNull() || address == QHostAddress::AnyIPv4)
        return false;
    for (const auto &iface : QNetworkInterface::allInterfaces()) {
        if (!enabled(iface, settings()["interface"].toString()))
            continue;
        for (const auto &local : iface.addressEntries())
            if (local.prefixLength() > 0 && address.isInSubnet(local.ip(), local.prefixLength()))
                return true;
    }
    return false;
}

QUrl Peer::url(const QString &route) const {
    QUrl url;
    url.setScheme(protocol);
    url.setHost(address.toString());
    url.setPort(port);
    url.setPath("/api/localsend/v2/" + route);
    return url;
}

QString Peer::endpoint() const {
    return address.toString() + ":" + QString::number(port);
}

Peer Peer::fromAddress(const QString &input, quint16 defaultPort, const QString &protocol) {
    const auto parts = input.trimmed().split(':');
    QHostAddress address(parts.first());
    const auto port = parts.size() > 1 ? parts.last().toUShort() : defaultPort;
    if (parts.size() > 2 || !port || address.protocol() != QAbstractSocket::IPv4Protocol ||
        address == QHostAddress::AnyIPv4 || address.isMulticast() || address.isBroadcast())
        return {};
    Peer peer;
    peer.address = address;
    peer.port = port;
    peer.protocol = protocol;
    return peer;
}

LocalSend::LocalSend(QObject *parent, const QString &profile) : QObject(parent), directory(profile) {
    if (directory.isEmpty())
        directory = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/alextjy.luna/localsend";
    network.setProxy(QNetworkProxy::NoProxy);
    server.setProxy(QNetworkProxy::NoProxy);
    plain.setProxy(QNetworkProxy::NoProxy);
    server.setHandshakeTimeout(8000);
    connect(&server, &QSslServer::startedEncryptionHandshake, this, [this](QSslSocket *socket) {
        if (!nearby(socket->peerAddress()))
            socket->abort();
    });
    connect(&server, &QTcpServer::pendingConnectionAvailable, this, &LocalSend::acceptConnections);
    connect(&plain, &QTcpServer::pendingConnectionAvailable, this, &LocalSend::acceptConnections);
    connect(&announcements, &QTimer::timeout, this, [this] { discover(); });
    historyTimer.setSingleShot(true);
    connect(&historyTimer, &QTimer::timeout, this, [this] { saveHistory(history()); });
    connect(&discovery, &QUdpSocket::readyRead, this, [this] {
        while (discovery.hasPendingDatagrams()) {
            const auto message = discovery.receiveDatagram(8192);
            const auto data = QJsonDocument::fromJson(message.data()).object();
            const auto id = data["fingerprint"].toString().toUpper();
            if (id.isEmpty() || id == fingerprint || !nearby(message.senderAddress()))
                continue;
            const auto port = data["port"].toInt(discoveryPort);
            if (port < 1 || port > 65535)
                continue;
            Peer target;
            target.address = message.senderAddress();
            target.port = port;
            target.protocol = data["protocol"].toString("https");
            target.fingerprint = id;
            if (target.protocol == "https") {
                // Announcements are hints. Only a matching certificate may update a saved address.
                registerPeer(target);
            } else if (target.protocol == "http" && !isFavorite(id)) {
                remember(target.address, data);
                if (data["announce"].toBool())
                    discover(false);
            }
        }
    });
}

LocalSend::~LocalSend() {
    if (historyTimer.isActive())
        saveHistory(history());
    stop();
    delete panel.data();
}

bool LocalSend::start(QHostAddress address, int port) {
    if (online())
        return true;
    bindAddress = address;
    bindPort = port;
    const bool started = initialize() && ((!headless && settings()["paused"].toBool()) || listen(true));
    emit statusChanged();
    return started;
}

bool LocalSend::listen(bool fallback) {
    const auto options = settings();
    const int port = bindPort < 0 ? options["port"].toInt(discoveryPort) : bindPort;
    error.clear();
    activeServer = headless || options["https"].toBool(true) ? &server : &plain;
    if (!activeServer->listen(bindAddress, port) &&
        (!fallback || activeServer->serverError() != QAbstractSocket::AddressInUseError ||
         !activeServer->listen(bindAddress, 0))) {
        error = activeServer->errorString();
        return false;
    }
    if (bindAddress.isLoopback())
        return true;
    if (!discovery.bind(QHostAddress::AnyIPv4, port, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        error = discovery.errorString();
        return true;
    }
    discovery.setSocketOption(QAbstractSocket::MulticastTtlOption, 1);
    announcements.start(45000);
    discover();
    return true;
}

void LocalSend::stop() {
    ++generation;
    announcements.stop();
    activeServer->close();
    if (web)
        web->reject();
    emit stopping();
    probing.clear();
    discovery.close();
    multicastInterfaces.clear();
    stopReceiving();
    peers.clear();
    emit peersChanged();
    emit statusChanged();
}

bool LocalSend::configure(const QJsonObject &options, bool restart) {
    if (!initialize())
        return false;
    const auto old = settings();
    const QHostAddress group(options["group"].toString("224.0.0.167"));
    const int port = options["port"].toInt(discoveryPort);
    if (port < 1 || port > 65535 || group.protocol() != QAbstractSocket::IPv4Protocol || !group.isMulticast()) {
        error = tr("Enter a valid port and IPv4 multicast group.");
        return false;
    }
    const bool running = online();
    const bool paused = options["paused"].toBool();
    restart = restart || running == paused || port != old["port"].toInt(discoveryPort) ||
              options["https"].toBool(true) != old["https"].toBool(true) ||
              group != QHostAddress(old["group"].toString("224.0.0.167")) ||
              options["interface"].toString() != old["interface"].toString();
    if (restart)
        stop();
    error.clear();
    state["settings"] = options;
    if ((restart && !paused && !listen(false)) || !save("settings", options)) {
        const auto reason = error;
        state["settings"] = old;
        if (restart) {
            stop();
            if (running)
                listen(true);
        }
        error = reason;
        emit statusChanged();
        return false;
    }
    if (!restart)
        discover();
    emit statusChanged();
    return true;
}

QStringList LocalSend::addresses() const {
    if (bindAddress.isLoopback())
        return {bindAddress.toString()};
    QStringList result;
    for (const auto &iface : QNetworkInterface::allInterfaces())
        if (enabled(iface, settings()["interface"].toString()))
            for (const auto &entry : iface.addressEntries())
                if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol)
                    result.append(entry.ip().toString());
    return result;
}

QString LocalSend::status() const {
    if (!error.isEmpty())
        return tr("LocalSend — %1").arg(error);
    if (!online())
        return tr("Offline");
    return QString("%1   %2   ·   %3 %4").arg(info()["alias"].toString(), addresses().join(", "),
             info()["protocol"].toString().toUpper()).arg(activeServer->serverPort());
}

QJsonObject LocalSend::info() const {
    const auto options = settings();
    const bool secure = headless || options["https"].toBool(true);
    const auto alias = options["alias"].toString();
    const auto model = options["model"].toString();
    return {{"alias", alias.isEmpty() ? QHostInfo::localHostName() : alias}, {"version", "2.2"},
            {"deviceType", options["type"].toString("desktop")}, {"deviceModel", model.isEmpty() ? tr("My Computer") : model},
            {"protocol", secure ? "https" : "http"}, {"port", activeServer->serverPort()},
            {"fingerprint", fingerprint}, {"download", web && web->sending()}};
}

void LocalSend::discover(bool announce) {
    if (!online())
        return;
    const auto cutoff = QDateTime::currentDateTimeUtc().addSecs(-120);
    if (announce && peers.removeIf([cutoff](const auto &entry) { return entry.value().seen < cutoff; }))
        emit peersChanged();
    if (announce) {
        for (const auto &peer : neighbors())
            if (isFavorite(peer.fingerprint) && !peer.seen.isValid())
                registerPeer(peer);
    }
    if (discovery.state() != QAbstractSocket::BoundState)
        return;
    auto data = info();
    data.insert("announce", announce);
    const QHostAddress group(settings()["group"].toString("224.0.0.167"));
    QSet<int> available;
    for (const auto &iface : QNetworkInterface::allInterfaces()) {
        if (!enabled(iface, settings()["interface"].toString()) || !(iface.flags() & QNetworkInterface::CanMulticast))
            continue;
        const auto addresses = iface.addressEntries();
        if (std::none_of(addresses.begin(), addresses.end(), [](const auto &entry) {
                return entry.ip().protocol() == QAbstractSocket::IPv4Protocol;
            }))
            continue;
        available.insert(iface.index());
        if (!multicastInterfaces.contains(iface.index()) && discovery.joinMulticastGroup(group, iface))
            multicastInterfaces.insert(iface.index());
        discovery.setMulticastInterface(iface);
        discovery.writeDatagram(QJsonDocument(data).toJson(QJsonDocument::Compact), group, discovery.localPort());
    }
    multicastInterfaces.intersect(available);
    emit statusChanged();
}

void LocalSend::remember(const QHostAddress &address, const QJsonObject &data) {
    const auto id = data["fingerprint"].toString().toUpper();
    const auto protocol = data["protocol"].toString("https");
    const int port = data["port"].toInt(discoveryPort);
    const auto name = data["alias"].toString().simplified().left(100);
    if (name.isEmpty() || id.isEmpty() || id == fingerprint || id.size() > 256 ||
        (protocol != "http" && protocol != "https") || port < 1 || port > 65535 ||
        (protocol == "http" && isFavorite(id)) || (!peers.contains(id) && peers.size() >= 256))
        return;
    const auto old = peers.value(id);
    const Peer peer{name, address, quint16(port), protocol, id, QDateTime::currentDateTimeUtc(),
                    data["deviceModel"].toString().simplified().left(80), data["download"].toBool()};
    peers.insert(id, peer);
    if (isFavorite(id)) {
        auto saved = state["favorites"].toObject()[id].toObject();
        if (saved["address"].toString() != address.toString() || saved["port"].toInt() != port) {
            auto updated = peer;
            updated.name = favoriteName(id);
            setFavorite(updated, true);
        }
    }
    if (old.address != address || old.name != name || old.port != port || old.protocol != protocol ||
        old.model != peer.model || old.download != peer.download)
        emit peersChanged();
}

QNetworkRequest LocalSend::request(const QUrl &url, int seconds) const {
    QNetworkRequest request(url);
    request.setTransferTimeout(std::chrono::seconds(seconds));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    request.setRawHeader("Connection", "close");
    auto config = credentials();
    config.setPeerVerifyMode(QSslSocket::VerifyPeer);
    request.setSslConfiguration(config);
    return request;
}

void LocalSend::verifyPeer(QNetworkReply *reply, const QString &id) {
    if (reply->url().scheme() != "https")
        return;
    auto matches = [reply, id] {
        const auto actual = certificateId(reply->sslConfiguration().peerCertificate());
        return !actual.isEmpty() && (id.isEmpty() || actual == id);
    };
    connect(reply, &QNetworkReply::sslErrors, reply, [reply, matches](const QList<QSslError> &errors) {
        if (matches())
            reply->ignoreSslErrors(errors);
    });
    connect(reply, &QNetworkReply::encrypted, reply, [reply, matches] {
        if (!matches())
            reply->abort();
    });
}

void LocalSend::registerPeer(const Peer &target) {
    const auto id = target.fingerprint;
    if (id.size() != 64 || probing.size() >= 16 || probing.contains(id) || target.address.isNull())
        return;
    probing.insert(id);
    probe(target, this, [this, id](Peer, const QString &) { probing.remove(id); });
}

QNetworkReply *LocalSend::probe(const Peer &target, QObject *context, std::function<void(Peer, QString)> done,
                                bool lookupOnly) {
    auto req = request(target.url(lookupOnly ? "info" : "register"), qBound(1, settings()["timeout"].toInt(5), 60));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    auto *reply = lookupOnly ? network.get(req) : network.post(req, QJsonDocument(info()).toJson(QJsonDocument::Compact));
    verifyPeer(reply, target.fingerprint);
    connect(reply, &QNetworkReply::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > 65536)
            reply->abort();
    });
    connect(this, &LocalSend::stopping, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, context, [this, reply, target, done, epoch = generation] {
        if (epoch != generation)
            return;
        const auto cert = certificateId(reply->sslConfiguration().peerCertificate());
        if (!target.fingerprint.isEmpty() && !cert.isEmpty() && cert != target.fingerprint)
            return done({}, tr("Device certificate mismatch."));
        if (reply->error() || reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200)
            return done({}, tr("Could not connect to %1.").arg(target.endpoint()));
        auto data = QJsonDocument::fromJson(reply->readAll()).object();
        const auto claimed = data["fingerprint"].toString().toUpper();
        const auto id = target.protocol == "https" ? cert : claimed;
        if (id.isEmpty() || (!claimed.isEmpty() && claimed != id) ||
            (!target.fingerprint.isEmpty() && id != target.fingerprint) ||
            data["protocol"].toString(target.protocol) != target.protocol)
            return done({}, tr("Device certificate mismatch."));
        if (id == fingerprint || data["alias"].toString().simplified().isEmpty())
            return done({}, tr("Choose another LocalSend device."));
        data["fingerprint"] = id;
        data["port"] = target.port;
        data["protocol"] = target.protocol;
        remember(target.address, data);
        if (!peers.contains(id))
            return done({}, tr("Could not connect to %1.").arg(target.endpoint()));
        done(peers.value(id), {});
    });
    return reply;
}

void LocalSend::watchBackground() {
    // The primary desktop watcher outlives file windows. A stopped listener
    // keeps its bus name, so only loss of the process needs a new launch.
    auto bus = QDBusConnection::sessionBus();
    auto *owner = new QDBusServiceWatcher(busName, bus, QDBusServiceWatcher::WatchForOwnerChange, qApp);
    auto *retry = new QTimer(owner);
    retry->setSingleShot(true);
    auto ensure = [bus, retry] {
        if (!managed() || !bus.isConnected())
            return;
        const auto registered = bus.interface()->isServiceRegistered(busName);
        if (registered.isValid() && registered.value())
            return;
        retry->start(15000);
        if (!registered.isValid())
            return;
        QProcess receiver;
        receiver.setProgram(QCoreApplication::applicationFilePath());
        receiver.setArguments({"--background"});
        receiver.setStandardOutputFile(QProcess::nullDevice());
        receiver.setStandardErrorFile(QProcess::nullDevice());
        receiver.startDetached();
    };
    connect(retry, &QTimer::timeout, owner, ensure);
    connect(owner, &QDBusServiceWatcher::serviceRegistered, retry, &QTimer::stop);
    connect(owner, &QDBusServiceWatcher::serviceUnregistered, retry, [retry] { retry->start(3000); });
    ensure();
}

bool LocalSend::startBackground() {
    auto bus = QDBusConnection::sessionBus();
    if (!managed() || !bus.registerService(busName))
        return false;
    auto *service = new LocalSend(qApp);
    // Watch before initializing the identity so switching themes during
    // first launch cannot leave an unowned listener behind.
    auto *watcher = new QFileSystemWatcher(service);
    watcher->addPath(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation));
    if (!managed() || !bus.registerObject(busPath, service, QDBusConnection::ExportAllSlots)) {
        bus.unregisterService(busName);
        delete service;
        return false;
    }
    qApp->setQuitOnLastWindowClosed(false);
    service->start();
    // The desktop entry also exists when a custom FileManager1 service has priority.
    connect(watcher, &QFileSystemWatcher::directoryChanged, service, [service] {
        if (managed())
            return;
        auto bus = QDBusConnection::sessionBus();
        bus.unregisterObject(busPath);
        bus.unregisterService(busName);
        service->deleteLater();
        qApp->setQuitOnLastWindowClosed(true);
        for (auto *window : QApplication::topLevelWidgets())
            if (window->isVisible() && window->isWindow() && window->objectName() != "localSend")
                return;
        QCoreApplication::quit();
    });
    return true;
}

void LocalSend::show(QWidget *parent, const QStringList &paths) {
    if (auto *service = qApp->findChild<LocalSend *>()) {
        service->Send(paths);
        return;
    }
    if (!managed()) {
        QMessageBox::information(parent, "LocalSend", tr("Activate Luna to use LocalSend."));
        return;
    }
    if (startBackground()) {
        qApp->findChild<LocalSend *>()->Send(paths);
        return;
    }
    auto call = QDBusMessage::createMethodCall(busName, busPath, busName, "Send");
    call << paths;
    auto *watch = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), parent);
    connect(watch, &QDBusPendingCallWatcher::finished, parent, [parent, watch] {
        if (watch->isError())
            QMessageBox::warning(parent, "LocalSend", watch->error().message());
        watch->deleteLater();
    });
}
