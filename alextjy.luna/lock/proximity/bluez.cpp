#include "proof.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTimer>
#include <QtDBus>
#include <ctime>

namespace {
using Interfaces = QMap<QString, QVariantMap>;
using Objects = QMap<QDBusObjectPath, Interfaces>;

const QString bluez = "org.bluez";
const QString properties = "org.freedesktop.DBus.Properties";
const QString manager = "org.freedesktop.DBus.ObjectManager";
const QString advertising = "org.bluez.LEAdvertisingManager1";
const QString advertisement = "org.bluez.LEAdvertisement1";
const QString gatt = "org.bluez.GattManager1";
const QString characteristic = "org.bluez.GattCharacteristic1";
const QString login = "org.freedesktop.login1";
const QString loginPath = "/org/freedesktop/login1";
const QString loginManager = login + ".Manager";
const QString serviceUuid = "f5bdbba7-19ea-4ebc-b096-5dcc26b6dd60";
const QString proofUuid = "210e714d-bced-430f-8a25-47714502c8b2";
const QString app = "/house/luna/nearby";
const QString advert = app + "/advert";
const QString service = app + "/service";
const QString proof = service + "/proof";

qint64 bootTime() {
    timespec time{};
    clock_gettime(CLOCK_BOOTTIME, &time);
    return time.tv_sec * 1000 + time.tv_nsec / 1000000;
}

void report(QJsonObject data) {
    data.insert("at", QDateTime::currentMSecsSinceEpoch());
    puts(QJsonDocument(data).toJson(QJsonDocument::Compact).constData());
    fflush(stdout);
}

// Lid events must keep working while BlueZ is off or restarting after suspend.
class LidMonitor final : public QObject {
    Q_OBJECT
public:
    bool start() {
        connect(&watch, &QDBusServiceWatcher::serviceUnregistered, this, [] { QCoreApplication::exit(1); });
        if (!bus.connect(login, loginPath, properties, "PropertiesChanged",
                         this, SLOT(changed(QString,QVariantMap,QStringList)))
                || !bus.connect(login, loginPath, loginManager, "PrepareForSleep", this, SLOT(sleepChanged(bool))))
            return false;
        return refresh();
    }

private slots:
    void changed(const QString &interface, const QVariantMap &values, const QStringList &invalidated) {
        if (interface != loginManager) return;
        if (values.contains("LidClosed")) {
            if (!publish(values.value("LidClosed"))) QCoreApplication::exit(1);
        } else if (invalidated.contains("LidClosed") && !refresh()) {
            QCoreApplication::exit(1);
        }
    }

    void sleepChanged(bool preparing) {
        // logind can announce sleep before publishing the switch change.
        sleeping = preparing;
        if (!refresh()) QCoreApplication::exit(1);
    }

private:
    bool refresh() {
        auto call = QDBusMessage::createMethodCall(login, loginPath, properties, "Get");
        call << loginManager << QStringLiteral("LidClosed");
        const QDBusReply<QDBusVariant> result = bus.call(call, QDBus::Block, 1000);
        return result.isValid() && publish(result.value().variant());
    }

    bool publish(const QVariant &closed) {
        if (closed.metaType().id() != QMetaType::Bool) return false;
        report({{"event", "lid"}, {"closed", closed.toBool()}, {"sleeping", sleeping}});
        return true;
    }

    QDBusConnection bus = QDBusConnection::systemBus();
    QDBusServiceWatcher watch{login, bus, QDBusServiceWatcher::WatchForUnregistration};
    bool sleeping = false;
};

class Peripheral final : public QDBusVirtualObject {
    Q_OBJECT
public:
    explicit Peripheral(QByteArray fingerprint) : challenge(std::move(fingerprint)) {
        qDBusRegisterMetaType<Interfaces>();
        qDBusRegisterMetaType<Objects>();
        pulse.setInterval(2000);
        connect(&pulse, &QTimer::timeout, this, &Peripheral::sendChallenge);
        connect(&watch, &QDBusServiceWatcher::serviceUnregistered, this, &Peripheral::lost);
    }

    bool start() {
        if (!bus.isConnected()) return false;
        owner = bus.interface()->serviceOwner(bluez).value();
        if (owner.isEmpty()) return false;
        const auto list = QDBusMessage::createMethodCall(bluez, "/", manager, "GetManagedObjects");
        const QDBusReply<Objects> reply = bus.call(list, QDBus::Block, 3000);
        if (!reply.isValid()) return false;
        const auto objects = reply.value();
        for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
            if (it->contains(gatt) && it->contains(advertising)
                    && it->value("org.bluez.Adapter1").value("Powered").toBool()) {
                adapter = it.key().path();
                break;
            }
        }
        if (adapter.isEmpty() || !bus.registerVirtualObject(app, this, QDBusConnection::SubPath))
            return false;

        auto sessionCall = QDBusMessage::createMethodCall(login, loginPath, loginManager, "GetSession");
        sessionCall << qEnvironmentVariable("XDG_SESSION_ID", "self");
        const QDBusReply<QDBusObjectPath> sessionPath = bus.call(sessionCall, QDBus::Block, 2000);
        if (!sessionPath.isValid()) return false;
        session = sessionPath.value().path();
        if (!bus.connect(login, loginPath, loginManager, "PrepareForSleep",
                         this, SLOT(sleepChanged(bool)))
                || !bus.connect(bluez, {}, properties, "PropertiesChanged",
                                this, SLOT(changed(QString,QVariantMap,QStringList,QDBusMessage)))
                || !bus.connect(bluez, "/", manager, "InterfacesRemoved",
                                this, SLOT(removed(QDBusObjectPath,QStringList))))
            return false;
        registerObject(gatt, "RegisterApplication", app);
        return true;
    }

    QString introspect(const QString &) const override { return {}; }

    bool handleMessage(const QDBusMessage &request, const QDBusConnection &connection) override {
        // Only BlueZ may supply GATT callbacks. Never accept a local D-Bus caller as a peer.
        if (request.service() != owner) return false;
        const auto path = request.path();
        const auto method = request.member();
        const auto iface = request.interface();
        if (path == app && iface == manager && method == "GetManagedObjects") {
            const Objects tree{
                {QDBusObjectPath(service), {{"org.bluez.GattService1", {{"UUID", serviceUuid}, {"Primary", true}}}}},
                {QDBusObjectPath(proof), {{characteristic, {
                    {"Service", QVariant::fromValue(QDBusObjectPath(service))}, {"UUID", proofUuid},
                    {"Flags", QStringList{"notify", "encrypt-authenticated-notify", "encrypt-authenticated-write"}}
                }}}}
            };
            return connection.send(request.createReply(QVariant::fromValue(tree)));
        }
        if (path == advert && iface == properties && method == "GetAll") {
            const QVariantMap data{{"Type", "peripheral"}, {"ServiceUUIDs", QStringList{serviceUuid}}};
            return connection.send(request.createReply(data));
        }
        if (path == advert && iface == advertisement && method == "Release") {
            lost();
        } else if (path == proof && iface == characteristic) {
            if (method == "StartNotify") {
                pulse.start();
                QTimer::singleShot(300, this, &Peripheral::sendChallenge);
            } else if (method == "StopNotify") {
                pulse.stop();
                disconnectPeer();
            } else if (method == "WriteValue" && request.signature() == "aya{sv}") {
                const auto args = request.arguments();
                const auto options = qdbus_cast<QVariantMap>(args.at(1));
                if (!receive(args.at(0).toByteArray(), options))
                    return connection.send(request.createErrorReply("org.bluez.Error.NotAuthorized", "Rejected"));
            } else return false;
        } else return false;
        return connection.send(request.createReply());
    }

private slots:
    void sleepChanged(bool sleeping) {
        suspended = sleeping;
        challenge.cancel();
        report({{"event", "reset"}, {"sleep", true}});
    }

    void changed(const QString &iface, const QVariantMap &values, const QStringList &,
                 const QDBusMessage &message) {
        if (message.path() == adapter && iface == "org.bluez.Adapter1"
                && values.contains("Powered") && !values["Powered"].toBool())
            lost();
        if (message.path() == peer && (iface == "org.bluez.Bearer.LE1" || iface == "org.bluez.Device1")
                && values.contains("Connected") && !values["Connected"].toBool())
            disconnectPeer();
    }

    void removed(const QDBusObjectPath &path, const QStringList &interfaces) {
        if (path.path() == adapter) lost();
        if (path.path() == peer && (interfaces.contains("org.bluez.Device1")
                || interfaces.contains("org.bluez.Bearer.LE1")))
            disconnectPeer();
    }

private:
    void disconnectPeer() {
        // BlueZ may retain the subscription for a bonded peer. Only StopNotify
        // stops the timer, so a reconnect can receive a fresh challenge.
        peer.clear();
        challenge.cancel();
        report({{"event", "disconnected"}});
    }

    void lost() {
        challenge.cancel();
        QCoreApplication::exit(1);
    }

    void registerObject(const QString &interface, const QString &method, const QString &path) {
        auto call = QDBusMessage::createMethodCall(bluez, adapter, interface, method);
        call << QDBusObjectPath(path) << QVariantMap{};
        auto *pending = new QDBusPendingCallWatcher(bus.asyncCall(call, 5000), this);
        connect(pending, &QDBusPendingCallWatcher::finished, this, [this, path, pending] {
            pending->deleteLater();
            if (pending->isError()) lost();
            else if (path == app) registerObject(advertising, "RegisterAdvertisement", advert);
            else report({{"event", "ready"}});
        });
    }

    void sendChallenge() {
        if (suspended || !pulse.isActive()) return;
        const auto nonce = challenge.issue(bootTime());
        if (nonce.isEmpty()) return lost();
        auto signal = QDBusMessage::createSignal(proof, properties, "PropertiesChanged");
        signal << characteristic << QVariantMap{{"Value", nonce}} << QStringList{};
        if (!bus.send(signal)) lost();
    }

    bool receive(const QByteArray &packet, const QVariantMap &options) {
        if (suspended || options.value("link") != "LE" || options.value("offset").toUInt()
                || options.value("prepare-authorize").toBool()
                || !options.value("device").value<QDBusObjectPath>().path().startsWith(adapter + "/dev_"))
            return false;
        const auto reading = challenge.accept(packet, bootTime());
        if (!reading) return false;
        peer = options.value("device").value<QDBusObjectPath>().path();
        auto call = QDBusMessage::createMethodCall(login, session, properties, "GetAll");
        call << login + ".Session";
        const QDBusReply<QVariantMap> result = bus.call(call, QDBus::Block, 500);
        const auto state = result.value();
        if (!result.isValid() || !state.value("Active").toBool() || state.value("Remote", true).toBool()
                || state.value("Type") != "wayland") {
            report({{"event", "reset"}});
            return true;
        }
        report({{"event", "reading"}, {"fingerprint", QString::fromLatin1(reading->fingerprint)},
                {"rssi", reading->rssi}});
        return true;
    }

    QDBusConnection bus = QDBusConnection::systemBus();
    QDBusServiceWatcher watch{bluez, bus, QDBusServiceWatcher::WatchForUnregistration};
    QString owner;
    QString adapter;
    QString peer;
    QString session;
    QTimer pulse;
    luna::Challenge challenge;
    bool suspended = false;
};
} // namespace

int main(int argc, char **argv) {
    QCoreApplication application(argc, argv);
    if (argc != 2) return 2;
    const auto argument = QString::fromLocal8Bit(argv[1]);
    if (argument == "--lid") {
        LidMonitor monitor;
        if (!monitor.start()) return 1;
        return application.exec();
    }
    const bool pairing = argument == "--pair";
    if (!pairing && !QRegularExpression("^[0-9a-f]{64}$").match(argument).hasMatch()) return 2;
    Peripheral worker(pairing ? QByteArray{} : argument.toLatin1());
    if (!worker.start()) return 1;
    return application.exec();
}

#include "bluez.moc"
