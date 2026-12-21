#pragma once

#include "localsend.h"
#include <QDialog>

class WebShare final : public QDialog {
public:
    WebShare(LocalSend *service, QWidget *parent, const QList<SendItem> &selection);
    bool sending() const { return !files.isEmpty(); }
    QByteArray page() const;
    void prepare(QObject *request, const QHostAddress &address, const QString &pin,
                 std::function<void(int, QJsonObject)> respond);
    SendItem download(const QHostAddress &address, const QString &session, const QString &fileId) const;
    bool autoAccept() const;

private:
    void grant(const QHostAddress &address, std::function<void(int, QJsonObject)> respond);
    LocalSend *service;
    QMap<QString, SendItem> files;
    QMap<QString, QHostAddress> sessions;
    QHash<QHostAddress, int> attempts;
    class QCheckBox *automatic;
    class QLineEdit *passcode;
    class QLabel *activity;
    QPointer<QDialog> pending;
};
