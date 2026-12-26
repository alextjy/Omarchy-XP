#include <gio/gdesktopappinfo.h>

#include "app_properties.h"
#include "k1.h"
#include "skin.h"

#include <QApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QTabWidget>
#include <QVBoxLayout>

namespace {

// The user entry can override a packaged launcher without replacing the program.
QString desktopFile(const QString &id) {
    if (id.isEmpty() || id.contains('/'))
        return {};
    const auto file = id + ".desktop";
    const auto path = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, file);
    if (!path.isEmpty())
        return path;
    // A desktop ID can also denote a file in an applications subdirectory.
    g_autoptr(GDesktopAppInfo) app = g_desktop_app_info_new(file.toUtf8());
    return app ? QString::fromUtf8(g_desktop_app_info_get_filename(app)) : QString();
}

QStringList targetWords(const QString &command) {
    g_auto(GStrv) argv = nullptr;
    if (!g_shell_parse_argv(command.toUtf8(), nullptr, &argv, nullptr))
        return {};
    QStringList words;
    for (auto arg = argv; *arg; ++arg)
        words << QString::fromUtf8(*arg).replace("%%", "%");
    if (QFileInfo(words.value(0)).fileName() == "env") {
        words.removeFirst();
        while (!words.isEmpty()) {
            const auto word = words.first();
            if (word == "-u" || word == "--unset" || word == "-C" || word == "--chdir") {
                words = words.mid(2);
            } else if (word == "--") {
                words.removeFirst();
                break;
            } else if ((word.indexOf('=') > 0 && !word.section('=', 0, 0).contains('/'))
                       || word == "-i" || word == "--ignore-environment") {
                words.removeFirst();
            } else {
                break;
            }
        }
    }
    if (QFileInfo(words.value(0)).fileName() == "omarchy-launch-tui")
        words.removeFirst();
    return words;
}

QString query(const QString &program, const QStringList &args) {
    QProcess process;
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("LC_ALL", "C");
    process.setProcessEnvironment(environment);
    process.start(program, args);
    if (!process.waitForFinished(1500)) {
        process.kill();
        return {};
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode())
        return {};
    return QString::fromUtf8(process.readAllStandardOutput()).trimmed();
}

struct Installation {
    QString method;
    QString target;
    QString package;
    QString version;
    QString directory;
    QString installedSize;
    QString website;
};

// A packaged launcher in /usr/bin can be a small wrapper for an app in /opt.
// Only use a separate directory when the package itself owns it.
void packageDetails(Installation &app) {
    const auto info = query("/usr/bin/pacman", {"-Qilq", "--", app.package});
    const auto program = QFileInfo(app.target).fileName();
    for (const auto &line : info.split('\n')) {
        if (line.startsWith("Version "))
            app.version = line.section(':', 1).trimmed();
        else if (line.startsWith("Installed Size "))
            app.installedSize = line.section(':', 1).trimmed();
        else if (line.startsWith("/opt/") || line.startsWith("/usr/lib/")) {
            if (line == "/opt/" + app.package + "/" || line == "/opt/" + program + "/"
                || line == "/usr/lib/" + app.package + "/" || line == "/usr/lib/" + program + "/")
                app.directory = line.chopped(1);
        }
    }
}

Installation installation(const QStringList &words, QString flatpakId, const QString &snap) {
    Installation app;
    const auto program = words.value(0);
    const auto name = QFileInfo(program).fileName();
    if (name == "omarchy-launch-webapp" || name == "omarchy-launch-or-focus-webapp") {
        app.method = QObject::tr("Omarchy web app");
        app.website = words.value(name == "omarchy-launch-webapp" ? 1 : 2);
        return app;
    }
    if (name == "flatpak" && flatpakId.isEmpty()) {
        const auto run = words.indexOf("run");
        if (run >= 0) {
            for (const auto &word : words.mid(run + 1)) {
                if (!word.startsWith('-') && word.contains('.')) {
                    flatpakId = word;
                    break;
                }
            }
        }
    }
    if (!flatpakId.isEmpty() || name == "flatpak") {
        app.method = "Flatpak";
        app.package = flatpakId;
        if (!flatpakId.isEmpty() && !flatpakId.startsWith('-'))
            app.directory = query("/usr/bin/flatpak", {"info", "--show-location", flatpakId});
        return app;
    }
    if (!snap.isEmpty() || program.startsWith("/snap/bin/")) {
        app.method = "Snap";
        app.package = snap.isEmpty() ? name.section('.', 0, 0) : snap;
        app.target = program;
        const auto current = "/snap/" + app.package + "/current";
        if (!app.package.contains('/') && QFileInfo(current).isDir())
            app.directory = current;
        return app;
    }
    if (program.isEmpty()) {
        app.method = QObject::tr("Unknown");
        return app;
    }
    if (name == "sh" || name == "bash" || name == "zsh" || name == "fish") {
        app.method = QObject::tr("Shell command");
        return app;
    }
    const auto path = QStandardPaths::findExecutable(program);
    if (path.isEmpty()) {
        app.method = QObject::tr("Target unavailable");
        app.target = program;
        return app;
    }
    app.target = QFileInfo(path).canonicalFilePath();
    if (app.target.isEmpty())
        app.target = path;
    app.directory = QFileInfo(app.target).absolutePath();
    if (app.target.endsWith(".AppImage", Qt::CaseInsensitive)) {
        app.method = "AppImage";
        return app;
    }
    app.package = query("/usr/bin/pacman", {"-Qoq", "--", app.target});
    if (app.package.isEmpty())
        app.method = QObject::tr("Local executable");
    else {
        app.method = QObject::tr("Pacman package");
        packageDetails(app);
    }
    return app;
}

QLineEdit *field(const QString &value) {
    auto *edit = new QLineEdit(value);
    edit->setReadOnly(true);
    edit->setCursorPosition(0);
    return edit;
}

QLabel *plain(const QString &value) {
    auto *label = new QLabel;
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    label->setWordWrap(true);
    label->setText(value);
    return label;
}

QFormLayout *page(QTabWidget *tabs, const QString &title, const QIcon &icon, const QString &name) {
    auto *widget = new QWidget;
    auto *form = new QFormLayout(widget);
    form->setContentsMargins(K1::pad, K1::group, K1::pad, K1::group);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setVerticalSpacing(K1::row - K1::buttonHeight);
    form->setHorizontalSpacing(K1::group);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setFormAlignment(Qt::AlignTop);
    auto *image = new QLabel;
    image->setPixmap(icon.pixmap(32));
    auto *heading = plain(name);
    K1::headingLabel(heading);
    heading->setMinimumHeight(32);
    form->addRow(image, heading);
    auto *line = new QFrame;
    line->setFrameStyle(QFrame::HLine | QFrame::Sunken);
    form->addRow(line);
    tabs->addTab(scrollPage(widget), art(tabs->count() ? "shortcut" : "properties"), title);
    return form;
}

void locateButton(QFormLayout *form, const QString &title, const QString &path) {
    auto *button = new QPushButton(title);
    button->setAutoDefault(false);
    button->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    button->setEnabled(QDir::isAbsolutePath(path) && QFileInfo::exists(path));
    QObject::connect(button, &QPushButton::clicked, button, [path] {
        QProcess::startDetached(QCoreApplication::applicationFilePath(), {"--", path});
    });
    form->addRow(QString(), button);
}

} // namespace

QJsonObject appControl(const QString &operation, const QJsonObject &args) {
    if (operation == "apps.list") {
        const auto search = args.value("search").toString();
        QJsonArray items;
        auto *apps = g_app_info_get_all();
        for (auto *entry = apps; entry; entry = entry->next) {
            auto *app = G_APP_INFO(entry->data);
            const auto id = QString::fromUtf8(g_app_info_get_id(app));
            const auto name = QString::fromUtf8(g_app_info_get_display_name(app));
            if (g_app_info_should_show(app) && id.endsWith(".desktop")
                && (id.contains(search, Qt::CaseInsensitive) || name.contains(search, Qt::CaseInsensitive)))
                items.append(QJsonObject{{"id", id.chopped(8)}, {"name", name}});
        }
        g_list_free_full(apps, g_object_unref);
        return {{"items", items}};
    }
    const auto path = desktopFile(args.value("id").toString());
    g_autoptr(GDesktopAppInfo) app = g_desktop_app_info_new_from_filename(path.toUtf8());
    if (!app) return {{"error", "unknown"}};
    auto read = [app](const char *key) {
        g_autofree char *field = g_desktop_app_info_get_string(app, key);
        return QString::fromUtf8(field);
    };
    const auto command = read("Exec");
    const auto info = installation(targetWords(command), read("X-Flatpak"), read("X-SnapInstanceName"));
    return {{"desktopFile", path}, {"command", command}, {"workingDirectory", read("Path")},
            {"name", QString::fromUtf8(g_app_info_get_display_name(G_APP_INFO(app)))},
            {"comment", QString::fromUtf8(g_app_info_get_description(G_APP_INFO(app)))},
            {"method", info.method}, {"target", info.target}, {"package", info.package}, {"version", info.version},
            {"directory", info.directory}, {"installedSize", info.installedSize}, {"website", info.website}};
}

int showAppProperties(const QString &id) {
    const auto path = desktopFile(id);
    g_autoptr(GKeyFile) file = g_key_file_new();
    if (path.isEmpty() || !g_key_file_load_from_file(file, path.toUtf8(), G_KEY_FILE_KEEP_TRANSLATIONS, nullptr)) {
        QMessageBox::warning(nullptr, QObject::tr("Shortcut"), QObject::tr("The application shortcut is unavailable."));
        return 1;
    }
    auto value = [file](const char *key) {
        g_autofree char *text = g_key_file_get_string(file, "Desktop Entry", key, nullptr);
        return QString::fromUtf8(text);
    };
    auto localized = [file](const char *key, const QString &fallback = {}) {
        g_autofree char *text = g_key_file_get_locale_string(file, "Desktop Entry", key, QLocale().name().toUtf8(), nullptr);
        return text && *text ? QString::fromUtf8(text) : fallback;
    };
    const auto name = localized("Name", id);
    const auto command = value("Exec");
    auto app = installation(targetWords(command), value("X-Flatpak"), value("X-SnapInstanceName"));
    if (!app.website.isEmpty())
        app.directory = QFileInfo(path).absolutePath();
    const auto target = QFileInfo(app.target);
    const auto iconName = value("Icon");
    auto icon = QDir::isAbsolutePath(iconName) ? QIcon(iconName) : QIcon::fromTheme(iconName, art("app"));
    if (icon.isNull())
        icon = art("app");
    QDialog dialog;
    dialog.setWindowIcon(icon);
    const auto title = QObject::tr("%1 Properties").arg(name);
    QApplication::setApplicationDisplayName(title);
    dialog.setWindowTitle(title);
    auto *layout = K1::toolLayout(&dialog);
    auto *tabs = K1::pages();
    layout->addWidget(tabs);
    auto *general = page(tabs, QObject::tr("General"), icon, name);
    general->addRow(QObject::tr("Installation method"), plain(app.method));
    if (!app.package.isEmpty())
        general->addRow(QObject::tr("Package"), plain(app.package));
    if (!app.version.isEmpty())
        general->addRow(QObject::tr("Version"), plain(app.version));
    general->addRow(QObject::tr("Install location"), field(app.directory.isEmpty() ? QObject::tr("Unknown") : app.directory));
    if (!app.website.isEmpty())
        general->addRow(QObject::tr("Website"), field(app.website));
    if (!app.target.isEmpty())
        general->addRow(QObject::tr("Executable"), field(app.target));
    if (!app.installedSize.isEmpty())
        general->addRow(QObject::tr("Installed size"), plain(app.installedSize));
    if (target.isAbsolute() && target.isFile()) {
        if (app.installedSize.isEmpty())
            general->addRow(QObject::tr("File size"), plain(prettySize(target.size())));
        general->addRow(QObject::tr("Date Modified"), plain(QLocale().toString(target.lastModified(), QLocale::ShortFormat)));
        general->addRow(QObject::tr("Owner"), plain(target.owner()));
    }
    const auto destination = app.directory == target.absolutePath() ? app.target : app.directory;
    locateButton(general, QObject::tr("Find Target…"), destination);

    auto *shortcut = page(tabs, QObject::tr("Shortcut"), icon, name);
    shortcut->addRow(QObject::tr("Target type"), plain(localized("GenericName", QObject::tr("Application"))));
    shortcut->addRow(QObject::tr("Target"), field(command));
    shortcut->addRow(QObject::tr("Start in"), field(value("Path")));
    shortcut->addRow(QObject::tr("Comment"), field(localized("Comment")));
    shortcut->addRow(QObject::tr("Shortcut file"), field(path));
    locateButton(shortcut, QObject::tr("Locate shortcut…"), path);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok);
    buttons->button(QDialogButtonBox::Ok)->setDefault(true);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    K1::footer(layout, tabs)->addWidget(buttons);
    resizeForScreen(&dialog, {520, 480});
    dialog.exec();
    return 0;
}
