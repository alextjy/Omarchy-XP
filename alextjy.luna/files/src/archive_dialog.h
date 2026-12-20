#pragma once

#include "operations.h"

class QWidget;

namespace ArchiveDialog {
Files::Change quick(const QStringList &paths, const QString &extension);
QList<Files::Change> extractTo(QWidget *parent, const QStringList &paths);
bool askPassword(QWidget *parent, Files::Change &change);
void test(QWidget *parent, const QStringList &paths);
int desktop(const QString &action, const QStringList &paths);
}
