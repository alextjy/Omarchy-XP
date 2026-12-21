#pragma once

#include <QString>

class QWidget;

enum class Component { ClamAV, Syncthing, Mole, ImageHost, FFmpeg, Ghostscript, ImageMagick, LibHeif, LibreOffice, VeraCrypt, Age, AgeKeygen, AgeInspect, CryptomatorCli, Cryptomator };

QString componentExecutable(Component component);
bool requireComponent(QWidget *parent, Component component);
bool startCryptomatorDesktop(QWidget *parent, const QString &vaultFile = {});
