#pragma once

#include <QJsonObject>

void controlProgress(const QJsonObject &data);
QString controlJob();
int runControl(int argc, char **argv);
QJsonObject localSendControl(const QString &operation, const QJsonObject &args);

namespace ClamAV {
QJsonObject virusControl(const QString &operation, const QJsonObject &args);
QJsonObject configControl(const QString &name, const QJsonObject &args, const QString &copy = {});
int controlEditor(int argc, char **argv);
QStringList quickFolders();
}
