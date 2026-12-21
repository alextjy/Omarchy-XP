#pragma once

#include "localsend.h"
#include <QElapsedTimer>
#include <atomic>
#include <memory>

struct Selection {
    QList<SendItem> items;
    QString error;
};

Selection collectFiles(const QStringList &paths, const std::shared_ptr<std::atomic_bool> &cancel);
Selection checksums(QList<SendItem> items, const std::shared_ptr<std::atomic_bool> &cancel);

class Outgoing final : public QObject {
    Q_OBJECT
public:
    Outgoing(LocalSend *service, QWidget *parent);
    void start(const QList<SendItem> &files, const QList<Peer> &devices);
    void cancel();

signals:
    void progress(const QString &message, int value);
    void finished(const QString &result);

private:
    void nextDevice();
    void prepare(const QString &pin = {});
    void upload();
    void request(const QUrl &url, QIODevice *file, const QByteArray &json, std::function<void(QJsonObject)> done);
    void endDevice(const QString &message, bool failed = false);
    void cancelRemote();

    LocalSend *service;
    QNetworkAccessManager network;
    QPointer<QNetworkReply> active;
    QPointer<QDialog> prompt;
    QList<Peer> targets;
    Peer peer;
    QList<SendItem> items;
    QList<SendItem> queue;
    QJsonObject tokens;
    QString session;
    QStringList results;
    QElapsedTimer elapsed;
    int accepted = 0;
    qint64 total = 0;
    qint64 sent = 0;
};
