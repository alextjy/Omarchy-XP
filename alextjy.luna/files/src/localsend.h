#pragma once

#include <QDateTime>
#include <QHostAddress>
#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QSslConfiguration>
#include <QSslServer>
#include <QUdpSocket>

class Receiver;
class QWidget;

struct Peer {
    QString name;
    QHostAddress address;
    quint16 port = 53317;
    QString protocol = "https";
    QString fingerprint;
    QDateTime seen;

    QUrl url(const QString &route) const;
};

class LocalSend final : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.alextjy.LunaFiles.LocalSend")
public:
    explicit LocalSend(QObject *parent = nullptr);
    bool start(QHostAddress address = QHostAddress::AnyIPv4, quint16 port = 53317);
    void discover(bool announce = true);
    void remember(const QHostAddress &address, const QJsonObject &data);
    QJsonObject info() const;
    QSslConfiguration credentials() const { return server.sslConfiguration(); }
    QList<Peer> neighbors() const { return peers.values(); }
    QString status() const;

    static bool startBackground();
    static void show(QWidget *parent, const QStringList &paths);

public slots:
    void Send(const QStringList &paths);

signals:
    void peersChanged();

private:
    void acceptConnections();
    QSslServer server;
    QUdpSocket discovery;
    QSet<int> multicastInterfaces;
    QMap<QString, Peer> peers;
    QString fingerprint;
    QString error;
    Receiver *receiver = nullptr;
};
