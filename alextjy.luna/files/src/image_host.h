#pragma once

#include <QNetworkAccessManager>
#include <QProcess>
#include <QTimer>

struct HostSettings {
    bool standalone = false;
    int port = 36677;
    QString key;
    QString provider;
    QString profile;
};

class ImageHost final : public QObject {
    Q_OBJECT
public:
    ImageHost(QObject *parent, const HostSettings &settings);
    ~ImageHost() override;
    void upload(const QString &path);
    void cancel();

signals:
    void completed(const QString &link, const QString &error, bool stopBatch);

private:
    void request(const QString &path);
    void submit(const QString &path);
    void parse(const QByteArray &bytes);
    void fail(const QString &error);

    HostSettings settings;
    QTimer timeout;
    QNetworkAccessManager network;
    QNetworkReply *reply = nullptr;
    QProcess engine;
};
