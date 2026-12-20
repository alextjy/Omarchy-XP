#pragma once

#include <QString>

class QWidget;

enum class Component { ClamAV, Syncthing, Mole, VeraCrypt };

QString componentExecutable(Component component);
bool requireComponent(QWidget *parent, Component component);
