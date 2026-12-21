#pragma once

#include <QString>

class QJsonObject;
QJsonObject appControl(const QString &operation, const QJsonObject &args);
int showAppProperties(const QString &id);
