#pragma once

#include <QDateTime>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QSet>
#include <QSslServer>
#include <QTimer>
#include <QUdpSocket>

class QDialog;
class Receiver;
class WebShare;

struct Peer {
    QString name;
    QHostAddress address;
    quint16 port = 53317;
    QString protocol = "https";
    QString fingerprint;
    QDateTime seen;
    QString model;
    bool download = false;

    QUrl url(const QString &route) const;
    QString endpoint() const;
    static Peer fromAddress(const QString &input, quint16 defaultPort, const QString &protocol);
};

struct SendItem {
    QString path;
    QString name;
    qint64 size = 0;
    QString id;
    QByteArray bytes;
    QString checksum;
    QDateTime modified;
    QJsonObject metadata(bool single) const;
    QIODevice *open() const;
};

class LocalSend final : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.alextjy.LunaFiles.LocalSend")
public:
    explicit LocalSend(QObject *parent = nullptr, const QString &profile = {});
    ~LocalSend() override;
    bool start(QHostAddress address = QHostAddress::AnyIPv4, int port = -1);
    void stop();
    bool online() const { return activeServer->isListening(); }
    bool headless = false;
    QString receiveFolder;
    QStringList receivedPaths;
    void discover(bool announce = true);
    QNetworkReply *probe(const Peer &target, QObject *context, std::function<void(Peer, QString)> done,
                         bool lookupOnly = false);
    void remember(const QHostAddress &address, const QJsonObject &data);
    QJsonObject info() const;
    QSslConfiguration credentials() const { return server.sslConfiguration(); }
    static QString certificateId(const QSslCertificate &certificate);
    QNetworkRequest request(const QUrl &url, int seconds = 125) const;
    static void verifyPeer(QNetworkReply *reply, const QString &fingerprint);
    QList<Peer> neighbors() const;
    QStringList addresses() const;
    QString status() const;
    QString destination() const;
    QJsonObject settings() const { return state["settings"].toObject(); }
    bool configure(const QJsonObject &options, bool restart = false);
    bool isFavorite(const QString &id) const;
    QString favoriteName(const QString &id) const;
    bool setFavorite(const Peer &peer, bool save);
    QJsonArray history() const { return state["history"].toArray(); }
    void record(const QString &sender, const QString &path, qint64 size, const QString &message = {});
    bool saveHistory(const QJsonArray &entries);
    void showLink(QWidget *parent, const QList<SendItem> &items = {});
    WebShare *share() const { return web; }
    QString errorString() const { return error; }

    static void watchBackground();
    static bool startBackground();
    static void show(QWidget *parent, const QStringList &paths);

public slots:
    void Send(const QStringList &paths);

signals:
    void peersChanged();
    void statusChanged();
    void historyChanged();
    void filesRequested(const QStringList &paths);
    void stopping();
    void transferFinished(bool success);

private:
    bool initialize();
    bool save(const QString &key, const QJsonValue &value);
    bool listen(bool fallback);
    void acceptConnections();
    void stopReceiving();
    bool nearby(const QHostAddress &address) const;
    void registerPeer(const Peer &target);
    QString directory;
    QJsonObject state;
    QHostAddress bindAddress;
    int bindPort = -1;
    QSslServer server;
    QTcpServer plain;
    QTcpServer *activeServer = &server;
    QTimer historyTimer;
    QUdpSocket discovery;
    QTimer announcements;
    QNetworkAccessManager network;
    QSet<QString> probing;
    int generation = 0;
    QSet<int> multicastInterfaces;
    QMap<QString, Peer> peers;
    QString fingerprint;
    QString error;
    Receiver *receiver = nullptr;
    WebShare *web = nullptr;
    QPointer<QDialog> panel;
};
