#pragma once

#include "operations.h"

class QWidget;

namespace VeraCrypt {
inline const QStringList extensions{".hc", ".veracrypt", ".vc", ".tc"};
bool isContainer(const QString &name);

struct Volume {
    int slot;
    QString path;
    QString device;
    QString mount;
};

struct Listing {
    QList<Volume> volumes;
    QString error;
};

Listing parseListing(const QByteArray &output, const QByteArray &errors, int code);

enum class Action { Panel, Open, Create, Add };

struct Destination {
    QString folder;
    QStringList sources;
    QList<QByteArray> identities;
    std::shared_ptr<Files::CopyDirectory> directory;
};

Destination show(QWidget *parent, Action action, const QString &folder, const QStringList &paths = {});

// Called only with a fresh listing, including after an interactive mount.
QString checkDestination(const Volume &volume, Destination &target);
QString createContainer(QWidget *parent, const QString &folder, const QStringList &sources);
void changePassword(QWidget *parent, const QString &path);
}
