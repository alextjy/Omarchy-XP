#include "components.h"
#include "skin.h"
#include "terminal.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

namespace {
struct ComponentInfo {
    QString name;
    QString command;
    QString icon;
};

ComponentInfo componentInfo(Component component) {
    switch (component) {
    case Component::ClamAV: return {"ClamAV", "clamav", "download"};
    case Component::Syncthing: return {"Syncthing", "syncthing", "download"};
    case Component::Mole: return {"Mole", "mole", "download"};
    case Component::VeraCrypt: return {"VeraCrypt", "veracrypt", "veracrypt"};
    case Component::Age: return {"age", "age", "age"};
    case Component::AgeKeygen: return {"age-keygen", "age-keygen", "age"};
    case Component::AgeInspect: return {"age-inspect", "age-inspect", "age"};
    case Component::CryptomatorCli: return {"Cryptomator CLI", "cryptomator-cli", "cryptomator"};
    case Component::Cryptomator: return {"Cryptomator", "cryptomator", "cryptomator"};
    case Component::ImageHost: return {QObject::tr("Image Hosting"), "image-host", "download"};
    case Component::FFmpeg: return {"FFmpeg", "ffmpeg", "download"};
    case Component::Ghostscript: return {"Ghostscript", "ghostscript", "download"};
    case Component::ImageMagick: return {"ImageMagick", "imagemagick", "download"};
    case Component::LibHeif: return {"libheif", "libheif", "download"};
    case Component::LibreOffice: return {"LibreOffice", "libreoffice", "download"};
    }
    Q_UNREACHABLE();
}

const QString flatpakId = "org.cryptomator.Cryptomator";

QString themeDirectory() {
    return QDir::home().filePath(".config/omarchy/themes/omarchy-xp");
}

bool needsAppImageExtraction(const QString &program, const QString &vaultFile) {
    // Upstream's AppRun expands unquoted arguments. Check for type 2 AppImages
    // even when the user has renamed or linked one as "cryptomator" on PATH.
    static const QRegularExpression shellChars(R"([\s*?\[])");
    if (QFileInfo("/dev/fuse").isWritable() && !vaultFile.contains(shellChars))
        return false;
    QFile image(program);
    return image.open(QIODevice::ReadOnly) && image.read(11).mid(8) == "AI\x02";
}

QString cryptomatorExecutable(Component component, QStringList paths) {
    const auto command = componentInfo(component).command;
    const auto home = QDir::home();
    paths << home.filePath(".local/opt/" + command + "/bin")
          << home.filePath("Applications/" + command + "/bin") << "/opt/" + command + "/bin";
    if (component == Component::CryptomatorCli) {
        paths << home.filePath(".local/state/omarchy/luna-cryptomator-cli/bin");
        return QStandardPaths::findExecutable(command, paths);
    }
    const auto native = QStandardPaths::findExecutable(command, paths);
    if (!native.isEmpty())
        return native;

    const auto data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    paths << "/opt/Cryptomator/bin" << data + "/flatpak/exports/bin" << "/var/lib/flatpak/exports/bin";
    for (const auto &name : QStringList{"Cryptomator", flatpakId, "Cryptomator.AppImage", "cryptomator.AppImage"}) {
        const auto program = QStandardPaths::findExecutable(name, paths);
        if (!program.isEmpty())
            return program;
    }
    // Flatpak usually exports an executable shim. Also handle installations
    // that have a deployment but no exported command.
    const auto flatpak = QStandardPaths::findExecutable("flatpak", paths);
    const auto metadata = "/flatpak/app/" + flatpakId + "/current/active/metadata";
    if (!flatpak.isEmpty() && (QFileInfo::exists(data + metadata) || QFileInfo::exists("/var/lib" + metadata)))
        return flatpak;

    for (const auto &folder : {home.filePath("Applications"), home.filePath("AppImages"),
                               home.filePath(".local/bin"), data + "/applications"}) {
        const auto images = QDir(folder).entryInfoList({"cryptomator*.AppImage"},
                                                       QDir::Files | QDir::Executable, QDir::Time);
        for (const auto &image : images) {
            if (!image.fileName().startsWith("cryptomator-cli", Qt::CaseInsensitive))
                return image.absoluteFilePath();
        }
    }
    return QStandardPaths::findExecutable(home.filePath(".local/state/omarchy/luna-cryptomator/bin/Cryptomator"));
}

class Installation final : public QDialog {
public:
    Installation(QWidget *parent, Component component) : QDialog(parent) {
        const auto info = componentInfo(component);
        setWindowTitle(tr("Install %1").arg(info.name));
        setWindowIcon(art(info.icon));
        resizeForScreen(this, {650, 370});
        auto *layout = K1::dialogLayout(this);
        auto *content = new QWidget;
        auto *page = new QVBoxLayout(content);
        page->setContentsMargins(0, 0, 0, 0);
        auto *status = new QLabel(tr("Installing %1…").arg(info.name));
        status->setWordWrap(true);
        terminal->setAccessibleName(windowTitle());
        page->addWidget(status);
        page->addWidget(terminal, 1);
        layout->addWidget(scrollPage(content), 1);
        closeButton->setAutoDefault(false);
        layout->addWidget(closeButton, 0, Qt::AlignRight);
        connect(closeButton, &QPushButton::clicked, this, &Installation::reject);
        connect(terminal, &UpdateTerminal::completed, this, [=, this](int code) {
            running = false;
            if (cancelled) {
                reject();
                return;
            }
            if (code == 0 && !componentExecutable(component).isEmpty()) {
                accept();
                return;
            }
            status->setText(tr("Could not install %1.").arg(info.name));
            closeButton->setText(tr("&Close"));
            closeButton->setFocus();
        });
        QTimer::singleShot(0, this, [this, info] {
            if (cancelled) {
                QDialog::reject();
                return;
            }
            terminal->run("python3", {"-B", themeDirectory() + "/luna", "component", info.command});
        });
    }

    void reject() override {
        if (!running) {
            QDialog::reject();
        } else if (!cancelled) {
            cancelled = true;
            closeButton->setText(tr("Cancelling…"));
            closeButton->setEnabled(false);
            terminal->interrupt();
        }
    }

private:
    UpdateTerminal *terminal = new UpdateTerminal;
    QPushButton *closeButton = new QPushButton(tr("Cancel"));
    bool running = true;
    bool cancelled = false;
};
}

QString componentExecutable(Component component) {
    auto paths = qEnvironmentVariable("PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts);
    paths << QDir::home().filePath(".local/bin") << QDir::home().filePath("bin");
    auto executable = componentInfo(component).command;
    switch (component) {
    case Component::ImageHost: executable = "picgo"; break;
    case Component::Ghostscript: executable = "gs"; break;
    case Component::ImageMagick: executable = "magick"; break;
    case Component::LibHeif: executable = "heif-enc"; break;
    case Component::LibreOffice: executable = "soffice"; break;
    case Component::ClamAV: executable = "clamscan"; break;
    default: break;
    }
    if (component == Component::ImageHost) {
        // Both the original and the extended uploader install a command called picgo.
        const QStringList candidates{QStandardPaths::findExecutable(executable),
            QDir::home().filePath(".local/state/omarchy/luna-image-host/node_modules/piclist/bin/picgo")};
        for (const auto &candidate : candidates) {
            const QFileInfo cli(candidate);
            if (!cli.isExecutable() || !cli.isFile())
                continue;
            QFile manifest(cli.canonicalPath() + "/../package.json");
            if (!manifest.open(QIODevice::ReadOnly))
                continue;
            const auto package = QJsonDocument::fromJson(manifest.read(65536)).object();
            if (package["name"] == "piclist" && package["version"].toString().section('.', 0, 0).toInt() >= 3)
                return cli.canonicalFilePath();
        }
        return {};
    }
    if (component == Component::Mole) {
        paths << QDir::home().filePath(".local/state/omarchy/luna-mole");
        for (const auto *name : {"mole", "mo"}) {
            const auto path = QStandardPaths::findExecutable(name, paths);
            if (!path.isEmpty())
                return path;
        }
        return {};
    }
    if (component == Component::ClamAV) {
        const auto daemon = QStandardPaths::findExecutable("clamd");
        if (!daemon.isEmpty())
            return daemon;
    }
    if (component == Component::Cryptomator || component == Component::CryptomatorCli)
        return cryptomatorExecutable(component, paths);
    return QStandardPaths::findExecutable(executable, paths);
}

bool requireComponent(QWidget *parent, Component component) {
    if (!componentExecutable(component).isEmpty())
        return true;
    const auto info = componentInfo(component);
    auto message = QObject::tr("%1 is not installed. Install it now?").arg(info.name);
    if (component == Component::Cryptomator || component == Component::CryptomatorCli)
        message = QObject::tr("Download the official %1 release and install it for this user?").arg(info.name);
    if (component == Component::Age || component == Component::AgeKeygen || component == Component::AgeInspect)
        message = QObject::tr("Install the age package containing age, age-keygen and age-inspect?");
    QMessageBox prompt(QMessageBox::Question, QObject::tr("Install %1").arg(info.name), message,
                       QMessageBox::Yes | QMessageBox::No, parent);
    prompt.setWindowIcon(art(info.icon));
    prompt.setDefaultButton(QMessageBox::No);
    if (prompt.exec() != QMessageBox::Yes)
        return false;
    return Installation(parent, component).exec() == QDialog::Accepted;
}

bool startCryptomatorDesktop(QWidget *parent, const QString &vaultFile) {
    if (!requireComponent(parent, Component::Cryptomator))
        return false;
    auto program = componentExecutable(Component::Cryptomator);
    auto directory = QDir::homePath();
    const auto marker = vaultFile.isEmpty() ? QString() : QFileInfo(vaultFile).absoluteFilePath();
    QStringList arguments;
    if (QFileInfo(program).fileName() == "flatpak") {
        arguments << "run" << flatpakId;
    } else if (needsAppImageExtraction(program, marker)
               && QFileInfo::exists(themeDirectory() + "/luna_installer/cryptomator.py")) {
        arguments << "-B" << "-m" << "luna_installer.cryptomator" << program;
        directory = themeDirectory();
        program = "python3";
    }
    if (!marker.isEmpty())
        arguments << marker;
    if (!program.isEmpty() && QProcess::startDetached(program, arguments, directory))
        return true;
    QMessageBox::warning(parent, componentInfo(Component::Cryptomator).name, QObject::tr("Could not start Cryptomator."));
    return false;
}
