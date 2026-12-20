#pragma once

#include <QList>
#include <QString>
#include <QUrl>

class QWidget;

namespace RemoteDrives {
struct Drive {
    QString path;
    QString name;
    quint64 rcloneMountId = 0;
    bool operator==(const Drive &) const = default;
};

QList<Drive> mounted();
QList<Drive> rcloneDrives(const QByteArray &mountInfo, const QString &runtime);
QUrl serverUrl(const QString &protocol, QString address);
QString connectToServer(QWidget *parent);
bool disconnectDrive(QWidget *parent, const Drive &drive);
}
