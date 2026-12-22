#pragma once

#include <QJsonObject>

int runUpdates(bool showWindow, bool autoUpdateAppImages);
QJsonObject packageTerminalControl(const QString &operation, const QJsonObject &args);
