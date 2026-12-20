#include "localsend.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QFile>
#include <QFileSystemWatcher>
#include <QHostInfo>
#include <QJsonDocument>
#include <QMessageBox>
#include <QSslKey>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QNetworkProxy>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <openssl/pem.h>
#include <memory>

namespace {
const QString busName = "org.alextjy.LunaFiles.LocalSend";
const QString busPath = "/org/alextjy/LunaFiles/LocalSend";
const QHostAddress group("224.0.0.167");
constexpr quint16 discoveryPort = 53317;

bool managed() {
    QFile desktop(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + "/luna-files.desktop");
    return desktop.open(QIODevice::ReadOnly) && desktop.readAll().split('\n').contains("X-Luna-Managed=true");
}

// The same short-lived identity is presented by the HTTPS client and server.
// Qt owns the TLS connections. Private key material stays in this process.
QSslConfiguration identity() {
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(
        EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "P-256"), EVP_PKEY_free);
    std::unique_ptr<X509, decltype(&X509_free)> cert(X509_new(), X509_free);
    std::unique_ptr<BIO, decltype(&BIO_free)> pem(BIO_new(BIO_s_mem()), BIO_free);
    if (!key || !cert || !pem)
        return {};
    auto *x = cert.get();
    std::unique_ptr<X509_NAME, decltype(&X509_NAME_free)> subject(X509_NAME_new(), X509_NAME_free);
    if (!subject || !X509_set_version(x, 2) || !ASN1_INTEGER_set(X509_get_serialNumber(x), 1) ||
        !X509_gmtime_adj(X509_getm_notBefore(x), -86400) || !X509_gmtime_adj(X509_getm_notAfter(x), 31536000) ||
        !X509_set_pubkey(x, key.get()) ||
        !X509_NAME_add_entry_by_txt(subject.get(), "CN", MBSTRING_ASC,
                                    reinterpret_cast<const unsigned char *>("LocalSend"), -1, -1, 0) ||
        !X509_set_subject_name(x, subject.get()) || !X509_set_issuer_name(x, subject.get()) ||
        !X509_sign(x, key.get(), EVP_sha256()) ||
        !PEM_write_bio_X509(pem.get(), x) ||
        !PEM_write_bio_PrivateKey(pem.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr))
        return {};
    char *buffer = nullptr;
    const auto length = BIO_get_mem_data(pem.get(), &buffer);
    const QByteArray data(buffer, length);
    auto config = QSslConfiguration::defaultConfiguration();
    config.setLocalCertificate(QSslCertificate(data));
    config.setPrivateKey(QSslKey(data.mid(data.indexOf("-----BEGIN PRIVATE KEY")), QSsl::Ec));
    config.setProtocol(QSsl::TlsV1_2OrLater);
    config.setPeerVerifyMode(QSslSocket::QueryPeer);
    return config;
}

bool nearby(const QHostAddress &address) {
    if (address.isLoopback())
        return true;
    if (address.isMulticast() || address.isBroadcast() || address.isNull())
        return false;
    for (const auto &iface : QNetworkInterface::allInterfaces())
        for (const auto &local : iface.addressEntries())
            if (local.prefixLength() > 0 && address.isInSubnet(local.ip(), local.prefixLength()))
                return true;
    return false;
}
}

QUrl Peer::url(const QString &route) const {
    QUrl url;
    url.setScheme(protocol);
    url.setHost(address.toString());
    url.setPort(port);
    url.setPath("/api/localsend/v2/" + route);
    return url;
}

LocalSend::LocalSend(QObject *parent) : QObject(parent) {
    server.setProxy(QNetworkProxy::NoProxy);
    server.setHandshakeTimeout(8000);
    connect(&server, &QSslServer::startedEncryptionHandshake, this, [](QSslSocket *socket) {
        if (!nearby(socket->peerAddress()))
            socket->abort();
    });
    connect(&server, &QTcpServer::pendingConnectionAvailable, this, &LocalSend::acceptConnections);
    connect(&discovery, &QUdpSocket::readyRead, this, [this] {
        while (discovery.hasPendingDatagrams()) {
            const auto message = discovery.receiveDatagram(8192);
            const auto data = QJsonDocument::fromJson(message.data()).object();
            if (data.isEmpty() || data["fingerprint"].toString() == fingerprint || !nearby(message.senderAddress()))
                continue;
            remember(message.senderAddress(), data);
            if (data["announce"].toBool())
                discover(false);
        }
    });
}

bool LocalSend::start(QHostAddress address, quint16 port) {
    auto config = identity();
    if (config.localCertificate().isNull() || config.privateKey().isNull()) {
        error = tr("Could not initialize TLS.");
        return false;
    }
    fingerprint = QString::fromLatin1(config.localCertificate().digest(QCryptographicHash::Sha256).toHex());
    server.setSslConfiguration(config);
    if (!server.listen(address, port) &&
        (server.serverError() != QAbstractSocket::AddressInUseError || !server.listen(address, 0))) {
        error = server.errorString();
        return false;
    }
    if (address.isLoopback())
        return true;
    if (!discovery.bind(QHostAddress::AnyIPv4, discoveryPort, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        error = discovery.errorString();
        return true;
    }
    discovery.setSocketOption(QAbstractSocket::MulticastTtlOption, 1);
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] { discover(); });
    timer->start(45000);
    discover();
    return true;
}

QString LocalSend::status() const {
    if (!error.isEmpty())
        return tr("LocalSend — %1").arg(error);
    QStringList addresses;
    for (const auto &ip : QNetworkInterface::allAddresses())
        if (!ip.isLoopback() && ip.protocol() == QAbstractSocket::IPv4Protocol)
            addresses.append(ip.toString());
    return QString("%1   %2   ·   HTTPS %3").arg(info()["alias"].toString(), addresses.join(", ")).arg(server.serverPort());
}

QJsonObject LocalSend::info() const {
    return {{"alias", QHostInfo::localHostName()}, {"version", "2.2"}, {"deviceType", "desktop"},
            {"deviceModel", tr("My Computer")}, {"protocol", "https"}, {"port", server.serverPort()},
            {"fingerprint", fingerprint}, {"download", false}};
}

void LocalSend::discover(bool announce) {
    if (discovery.state() != QAbstractSocket::BoundState)
        return;
    const auto cutoff = QDateTime::currentDateTimeUtc().addSecs(-120);
    if (announce && peers.removeIf([cutoff](const auto &entry) { return entry.value().seen < cutoff; }))
        emit peersChanged();
    auto data = info();
    data.insert("announce", announce);
    QSet<int> available;
    for (const auto &iface : QNetworkInterface::allInterfaces()) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::CanMulticast) ||
            flags & QNetworkInterface::IsLoopBack)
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
        discovery.writeDatagram(QJsonDocument(data).toJson(QJsonDocument::Compact), group, discoveryPort);
    }
    multicastInterfaces.intersect(available);
}

void LocalSend::remember(const QHostAddress &address, const QJsonObject &data) {
    const auto id = data["fingerprint"].toString().toLower();
    const auto protocol = data["protocol"].toString("https");
    const int port = data["port"].toInt(discoveryPort);
    const auto name = data["alias"].toString().simplified().left(100);
    if (name.isEmpty() || id.isEmpty() || id == fingerprint || id.size() > 256 ||
        (protocol != "http" && protocol != "https") || port < 1 || port > 65535 ||
        (!peers.contains(id) && peers.size() >= 256))
        return;
    const auto old = peers.value(id);
    peers.insert(id, {name, address, quint16(port), protocol, id, QDateTime::currentDateTimeUtc()});
    if (old.address != address || old.name != name || old.port != port || old.protocol != protocol)
        emit peersChanged();
}

bool LocalSend::startBackground() {
    auto bus = QDBusConnection::sessionBus();
    if (!managed() || !bus.registerService(busName))
        return false;
    auto *service = new LocalSend(qApp);
    if (!bus.registerObject(busPath, service, QDBusConnection::ExportAllSlots)) {
        bus.unregisterService(busName);
        delete service;
        return false;
    }
    qApp->setQuitOnLastWindowClosed(false);
    service->start();
    // The desktop entry also exists when a custom FileManager1 service has priority.
    auto *watcher = new QFileSystemWatcher(service);
    watcher->addPath(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation));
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
