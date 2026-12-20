#pragma once

#include <QString>

class QWidget;

enum class Component { ClamAV, Syncthing, Mole };

QString componentExecutable(Component component);
bool requireComponent(QWidget *parent, Component component);
