#include "explorer.h"
#include "app_properties.h"
#include "archives.h"
#include "clamav.h"
#include "filechooser.h"
#include "control.h"
#include "localsend.h"
#include "mihomo.h"
#include "tailscale.h"
#include "updates.h"

#include "language.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDir>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QUrl>

static const QString serviceName = "org.freedesktop.FileManager1";

// D-Bus activation handles "Show in Folder" requests from other apps.
// With the service file gone, release the bus name even if a window is open.
class FileManager : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.FileManager1")
public:
    bool start() {
        auto bus = QDBusConnection::sessionBus();
        const QString directory = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                                  + "/dbus-1/services";
        const QString service = directory + "/" + serviceName + ".service";
        watcher.addPath(directory);
        connect(&watcher, &QFileSystemWatcher::directoryChanged, this, [service] {
            if (!QFile::exists(service))
                QDBusConnection::sessionBus().unregisterService(serviceName);
        });
        QTimer::singleShot(15000, this, [] {
            if (QApplication::topLevelWidgets().isEmpty())
                QCoreApplication::quit();
        });
        return QFile::exists(service) && bus.registerObject("/org/freedesktop/FileManager1", this,
                 QDBusConnection::ExportAllSlots) && bus.registerService(serviceName);
    }

public slots:
    void ShowFolders(const QStringList &urls, const QString &) { show(urls, true, false); }
    void ShowItems(const QStringList &urls, const QString &) { show(urls, false, false); }
    void ShowItemProperties(const QStringList &urls, const QString &) { show(urls, false, true); }

private:
    QFileSystemWatcher watcher;

    void show(const QStringList &urls, bool folders, bool properties) {
        QMap<QString, QStringList> groups;
        for (const auto &uri : urls) {
            const QUrl url(uri);
            if (!url.isLocalFile() || (!url.host().isEmpty() && url.host() != "localhost")) {
                sendErrorReply(QDBusError::NotSupported, tr("Expected a local file URI"));
                return;
            }
            const QFileInfo file(url.toLocalFile());
            if (folders || file.isRoot())
                groups.insert(file.absoluteFilePath(), {});
            else
                groups[file.absolutePath()].append(file.absoluteFilePath());
        }
        for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
            auto *window = new Explorer(it.key());
            window->setAttribute(Qt::WA_DeleteOnClose);
            window->reveal(it.value(), properties);
            window->show();
        }
    }
};

int main(int argc, char **argv) {
    if (argc == 4 && QByteArrayView(argv[1]) == "--appimage-metadata") {
        QCoreApplication app(argc, argv);
        const auto args = app.arguments();
        const auto data = Archives::appImageMetadata(args.at(3), args.at(2).toLongLong());
        puts(QJsonDocument(data).toJson(QJsonDocument::Compact).constData());
        return 0;
    }
    if (argc == 2 && QByteArrayView(argv[1]) == "--control")
        return runControl(argc, argv);
    if (argc == 4 && QByteArrayView(argv[1]) == "--control-editor")
        return ClamAV::controlEditor(argc, argv);
    QApplication app(argc, argv);
    app.setApplicationName("luna-files");
    app.setOrganizationName("alextjy.luna");
    app.setDesktopFileName("luna-files");
    Language language;
    applySkin();
    app.setWindowIcon(art("computer"));

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({"watch-desktop", QObject::tr("Stream changes to desktop locations")});
    parser.addOption({"mihomo", QObject::tr("Open Broadband Connection (Mihomo)")});
    parser.addOption({"tailscale", QObject::tr("Open My Network Places")});
    parser.addOption({"tailscale-settings", QObject::tr("Open Tailscale settings")});
    parser.addOption({"updates", QObject::tr("Open the Luna package manager")});
    parser.addOption({"check-updates", QObject::tr("Refresh the Start menu update count")});
    parser.addOption({"auto-update-appimages", QObject::tr("Apply enabled AppImage updates during a scheduled check")});
    parser.addOption({"clamav", QObject::tr("Open the ClamAV control panel")});
    parser.addOption({"privacy", QObject::tr("Open Encryption and Privacy")});
    parser.addOption({"age", QObject::tr("Open the age control panel")});
    parser.addOption({"cryptomator", QObject::tr("Open the Cryptomator control panel")});
    parser.addOption({"veracrypt", QObject::tr("Open the VeraCrypt control panel")});
    parser.addOption({"clamav-config", QObject::tr("Edit a ClamAV configuration copy for sudoedit"), QObject::tr("name")});
    parser.addOption({"clamav-status", QObject::tr("Report ClamAV status for the Start menu")});
    parser.addOption({"desktop-action", QObject::tr("Act on selected desktop files"), QObject::tr("action")});
    parser.addOption({"app-properties", QObject::tr("Show properties of an application shortcut"), QObject::tr("desktop-id")});
    parser.addOption({"empty-trash", QObject::tr("Confirm emptying the Recycle Bin")});
    parser.addOption({"trash-properties", QObject::tr("Show Recycle Bin properties")});
    parser.addOption({"layout", QObject::tr("Layout"), "list|tiles|columns|split:N:M"});
    parser.addOption({"explore", QObject::tr("Show the folder tree")});
    parser.addOption({"computer", QObject::tr("Open My Computer")});
    parser.addOption({"trash", QObject::tr("Open the Recycle Bin")});
    parser.addOption({"service", QObject::tr("Handle FileManager1 requests")});
    parser.addOption({"file-chooser", QObject::tr("Handle file chooser requests from other applications")});
    parser.addOption({"background", QObject::tr("Receive LocalSend transfers while Luna is active")});
    parser.addPositionalArgument(QObject::tr("location"),
        QObject::tr("Folder, archive, encrypted file or volume to open, local URL or file to select"), QObject::tr("[location…]"));
    parser.process(app);
    if (parser.isSet("mihomo"))
        return runMihomo();
    if (parser.isSet("tailscale") || parser.isSet("tailscale-settings"))
        return runTailscale(parser.isSet("tailscale-settings"));
    if (parser.isSet("updates") || parser.isSet("check-updates"))
        return runUpdates(parser.isSet("updates"), parser.isSet("auto-update-appimages"));
    if (parser.isSet("clamav-status"))
        return ClamAV::printStatus();
    if (parser.isSet("clamav-config"))
        return ClamAV::editConfiguration(parser.value("clamav-config"), parser.positionalArguments().value(0));
    if (parser.isSet("clamav"))
        return ClamAV::run();
    if (parser.isSet("privacy"))
        return Explorer::runPrivacy({}, QDir::homePath());
    if (parser.isSet("age"))
        return Explorer::runPrivacy(Age::Action::Panel, QDir::homePath());
    if (parser.isSet("cryptomator"))
        return Explorer::runPrivacy(Cryptomator::Action::Panel, QDir::homePath());
    if (parser.isSet("veracrypt"))
        return Explorer::runPrivacy(VeraCrypt::Action::Panel, QDir::homePath());
    if (parser.isSet("watch-desktop")) {
        LocalSend::watchBackground();
        return watchDesktop(language);
    }
    if (parser.isSet("desktop-action"))
        return desktopAction(parser.value("desktop-action"), parser.positionalArguments());
    if (parser.isSet("app-properties"))
        return showAppProperties(parser.value("app-properties"));
    if (parser.isSet("empty-trash"))
        return emptyRecycleBin() ? 0 : 1;
    if (parser.isSet("trash-properties")) {
        recycleProperties();
        return 0;
    }
    if (parser.isSet("file-chooser")) {
        language.followChanges();
        app.setQuitOnLastWindowClosed(false);
        return startFileChooserPortal() ? app.exec() : 1;
    }
    if (parser.isSet("service")) {
        language.followChanges();
        FileManager service;
        if (!service.start())
            return 1;
        return app.exec();
    }
    const bool listening = LocalSend::startBackground();
    if (listening)
        language.followChanges();
    if (parser.isSet("background"))
        return listening ? app.exec() : 0;
    auto paths = parser.positionalArguments();
    if (parser.isSet("computer") && paths.isEmpty())
        paths.prepend(computer);
    if (parser.isSet("trash"))
        paths.prepend(recycleBin);
    if (paths.isEmpty())
        paths.append(QDir::homePath());
    for (auto path : paths) {
        if (path.startsWith("file:"))
            path = QUrl(path).toLocalFile();
        auto *window = new Explorer(path);
        if (parser.isSet("layout") && !window->showLayout(parser.value("layout"))) {
            delete window;
            parser.showHelp(2);
        }
        if (parser.isSet("explore"))
            window->showFolders();
        window->setAttribute(Qt::WA_DeleteOnClose);
        window->show();
    }
    return app.exec();
}

#include "main.moc"
