#include "filechooser.h"

#include <QApplication>
#include <QDBusConnectionInterface>
#include <QDBusContext>
#include <QDBusServiceWatcher>
#include <QFile>
#include <QFileSystemWatcher>
#include <QStandardPaths>
#include <QWindow>
#ifdef LUNA_WINDOWSYSTEM
#include <KWindowSystem>
#endif

namespace {
const QString service = "org.freedesktop.impl.portal.desktop.luna";
const QString desktop = "/org/freedesktop/portal/desktop";

void setParentWindow(FileChooser *dialog, const QString &parent) {
    if (parent.startsWith("x11:") && QApplication::platformName() == "xcb") {
        const auto id = QStringView(parent).mid(4).toULongLong(nullptr, 16);
        if (auto *window = id ? QWindow::fromWinId(id) : nullptr) {
            dialog->winId();
            dialog->windowHandle()->setTransientParent(window);
            QObject::connect(dialog, &QObject::destroyed, window, &QObject::deleteLater);
        }
    }
#ifdef LUNA_WINDOWSYSTEM
    if (parent.startsWith("wayland:") && QApplication::platformName().startsWith("wayland")) {
        dialog->winId();
        KWindowSystem::setMainWindow(dialog->windowHandle(), parent.mid(8));
    }
#endif
}

// Each call owns a distinct Request object until the corresponding dialog
// finishes. A disappearing frontend and Request.Close follow the Escape path.
class Request final : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Request")
public:
    Request(FileChooser *dialog, const QString &sender) : QObject(dialog), dialog(dialog), sender(sender) {
        auto *watcher = new QDBusServiceWatcher(sender, QDBusConnection::sessionBus(),
                                               QDBusServiceWatcher::WatchForUnregistration, this);
        connect(watcher, &QDBusServiceWatcher::serviceUnregistered, dialog, &QDialog::reject);
    }

public slots:
    void Close() {
        if (message().service() == sender)
            dialog->reject();
        else
            sendErrorReply(QDBusError::AccessDenied, QDBusError::errorString(QDBusError::AccessDenied));
    }

private:
    FileChooser *dialog;
    QString sender;
};

class Portal final : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.FileChooser")
public:
    explicit Portal(QObject *parent) : QObject(parent) {}

    bool start() {
        const auto root = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        QFile activation(root + "/dbus-1/services/" + service + ".service");
        if (!activation.open(QIODevice::ReadOnly) || !activation.readAll().split('\n').contains("X-Luna-Managed=true"))
            return false;
        auto bus = QDBusConnection::sessionBus();
        if (!watcher.addPath(activation.fileName()) ||
            !bus.registerObject(desktop, this, QDBusConnection::ExportAllSlots) || !bus.registerService(service))
            return false;
        watcher.addPath(QCoreApplication::applicationFilePath());
        connect(&watcher, &QFileSystemWatcher::fileChanged, this, [this, bus]() mutable {
            bus.unregisterService(service);
            bus.unregisterObject(desktop);
            const auto open = dialogs;
            for (auto *dialog : open)
                dialog->reject();
            QCoreApplication::quit();
        });
        return true;
    }

public slots:
    uint OpenFile(const QDBusObjectPath &handle, const QString &, const QString &parent,
                  const QString &title, const QVariantMap &options, QVariantMap &) {
        return choose(FileChooser::Open, handle.path(), parent, title, options);
    }

    uint SaveFile(const QDBusObjectPath &handle, const QString &, const QString &parent,
                  const QString &title, const QVariantMap &options, QVariantMap &) {
        return choose(FileChooser::Save, handle.path(), parent, title, options);
    }

    uint SaveFiles(const QDBusObjectPath &handle, const QString &, const QString &parent,
                   const QString &title, const QVariantMap &options, QVariantMap &) {
        return choose(FileChooser::SaveFiles, handle.path(), parent, title, options);
    }

private:
    QFileSystemWatcher watcher;
    QSet<FileChooser *> dialogs;

    uint choose(FileChooser::Mode mode, const QString &handle, const QString &parent,
                const QString &title, const QVariantMap &options) {
        auto bus = connection();
        const auto call = message();
        if (!handle.startsWith(desktop + "/request/") ||
            bus.interface()->serviceOwner("org.freedesktop.portal.Desktop").value() != call.service())
            return 2;
        auto *dialog = new FileChooser(mode, title, options);
        auto *request = new Request(dialog, call.service());
        if (!dialog->valid() || !bus.registerObject(handle, request, QDBusConnection::ExportAllSlots)) {
            delete dialog;
            return 2;
        }

        setDelayedReply(true);
        dialogs.insert(dialog);
        connect(dialog, &QDialog::finished, this, [this, dialog, handle, bus, call](int result) mutable {
            dialogs.remove(dialog);
            bus.unregisterObject(handle);
            const bool accepted = result == QDialog::Accepted;
            bus.send(call.createReply({accepted ? 0u : 1u, accepted ? dialog->results() : QVariantMap{}}));
            dialog->deleteLater();
        }, Qt::SingleShotConnection);
        dialog->setWindowModality(options.value("modal", true).toBool() ? Qt::WindowModal : Qt::NonModal);
        setParentWindow(dialog, parent);
        dialog->show();
        return 0;
    }
};
}

bool startFileChooserPortal() {
    auto *portal = new Portal(qApp);
    return portal->start();
}

#include "fileportal.moc"
