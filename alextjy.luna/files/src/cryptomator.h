#pragma once

#include "operations.h"

class QWidget;

namespace Cryptomator {
enum class Action { Panel, Open, Create, Add, Desktop };

Files::MountedDestination show(QWidget *parent, Action action, const QString &folder, const QStringList &paths = {});

inline const QString configName = "vault.cryptomator";
inline const QString masterkeyName = "masterkey.cryptomator";
inline const QStringList markers{configName, masterkeyName};
QString vaultFile(const QString &path);

enum class Backend { Fuse, Gio, WebDav };

struct Options {
    Backend backend = Backend::Fuse;
    QString mountPoint;
    bool readOnly = false;
    bool noExec = false;
    int nameLength = 0;
    int port = 0;
};

struct Session {
    QString id;
    QString vault;
    QString point;
    Backend backend = Backend::Fuse;
    bool readOnly = false;
    bool ready = false;

    QByteArray source() const { return "luna-cryptomator-" + id.toLatin1(); }
};

struct Request {
    QString program;
    QString path;
    Options options;
    bool create = false;
    bool mount = true;
    Files::MountedDestination target;
};

struct Result {
    QString error;
    QString created;
    Session session;
    Files::MountedDestination target;
};

QList<Session> sessions(const Files::Mounts &mounts = Files::mountTable());
Result run(Request request, QByteArray password, const std::atomic_bool &cancel);
Result open(const Session &session, Files::MountedDestination target);
QString lock(const Session &session);
}
