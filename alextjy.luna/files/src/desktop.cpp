#include "explorer.h"
#include "language.h"
#include "archive_dialog.h"
#include "archives.h"
#include "fileprogress.h"

#include <QApplication>
#include <QBuffer>
#include <QDialogButtonBox>
#include <QDirListing>
#include <QFormLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QProcess>
#include <QStandardPaths>
#include <QStorageInfo>

static QByteArray thumbnail(const Entry &entry) {
    if (!entry.file.isFile() || entry.file.isSymLink())
        return {};
    if (entry.icon == "video") {
        QProcess decoder;
        decoder.start("ffmpegthumbnailer", {"-i", entry.path(), "-o", "-", "-s", "96",
                                           "-c", "png", "-P", "file", "-t", "10"});
        if (!decoder.waitForFinished(5000)) {
            decoder.kill();
            decoder.waitForFinished();
            return {};
        }
        if (decoder.exitCode() == 0)
            return decoder.readAllStandardOutput();
    } else if (entry.icon == "image") {
        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);
        if (readImage(entry.path(), QSize(96, 96)).save(&buffer, "PNG"))
            return buffer.data();
    }
    return {};
}

int desktopAction(const QString &action, const QStringList &arguments) {
    const QString desktop = QDir::home().filePath("Desktop");
    if (action == "volumeNew" && arguments.isEmpty())
        return Explorer::runPrivacy(VeraCrypt::Action::Create, desktop);
    if (action == "vaultNew" && arguments.isEmpty())
        return Explorer::runPrivacy(Cryptomator::Action::Create, desktop);
    if (action == "privacyPanel" && arguments.isEmpty())
        return Explorer::runPrivacy({}, desktop);
    if (arguments.isEmpty())
        return 1;
    auto paths = arguments;
    QList<Files::Change> changes;
    if (action == "copy" || action == "move" || action == "link" || action == "shelf-copy") {
        const auto folder = paths.takeFirst();
        paths.removeDuplicates();
        const QFileInfo target(folder);
        if (paths.isEmpty() || !target.isDir())
            return 1;
        if (action == "shelf-copy") {
            if (!target.isAbsolute() || target.fileName() != "Files" || target.isSymLink())
                return 1;
        } else if (folder != desktop && target.path() != desktop) {
            return 1;
        }
        QStringList reserved;
        auto operation = Files::Action::Copy;
        if (action == "move")
            operation = Files::Action::Move;
        if (action == "link")
            operation = Files::Action::Link;
        for (const auto &path : paths) {
            const QFileInfo source(path);
            if (operation == Files::Action::Move && source.dir() == QDir(folder))
                continue;
            const auto name = operation == Files::Action::Link ? QObject::tr("Shortcut to %1").arg(source.fileName())
                                                               : source.fileName();
            const auto destination = Files::availableName(QDir(folder).filePath(name), reserved);
            reserved.append(destination);
            changes.append({operation, path, destination});
        }
    } else {
        paths.removeDuplicates();
        for (const auto &path : paths) {
            if (QFileInfo(path).path() != desktop || !Files::validName(QFileInfo(path).fileName()))
                return 1;
        }
        if (action == "openFolder" && paths.size() == 1 && QFileInfo(paths.first()).isDir()) {
            if (Privacy::isVaultFolder(paths.first()))
                return Explorer::runPrivacy(Cryptomator::Action::Open, desktop, paths);
            return QProcess::startDetached("xdg-open", paths) ? 0 : 1;
        }
        static const QMap<QString, Privacy::Action> privacyActions{
            {"privacyPanel", {}}, {"agePanel", Age::Action::Panel},
            {"vaultPanel", Cryptomator::Action::Panel}, {"volumePanel", VeraCrypt::Action::Panel},
            {"ageEncrypt", Age::Action::Encrypt},
            {"ageDecrypt", Age::Action::Decrypt}, {"ageInspect", Age::Action::Inspect},
            {"vaultCreate", Cryptomator::Action::Create}, {"vaultAdd", Cryptomator::Action::Add},
            {"volumeCreate", VeraCrypt::Action::Create}, {"volumeAdd", VeraCrypt::Action::Add}};
        if (auto it = privacyActions.constFind(action); it != privacyActions.cend())
            return Explorer::runPrivacy(it.value(), desktop, paths);
        if (paths.size() == 1) {
            if (action == "vaultOpen")
                return Explorer::runPrivacy(Cryptomator::Action::Open, desktop, paths);
            if (action == "volumeOpen")
                return Explorer::runPrivacy(VeraCrypt::Action::Open, desktop, paths);
        }
        if (action.startsWith("archive"))
            return ArchiveDialog::desktop(action, paths);
        if (action == "thumbnails") {
            for (const auto &path : paths) {
                const auto png = thumbnail(fileEntry(QFileInfo(path)));
                const QJsonObject result{{"path", path}, {"png", QString::fromLatin1(png.toBase64())}};
                puts(QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
                fflush(stdout);
            }
            return 0;
        }
        if (action == "properties") {
            QList<Entry> entries;
            for (const auto &path : paths)
                entries.append(fileEntry(QFileInfo(path)));
            showFileProperties(nullptr, entries);
            return 0;
        }
        if (action == "delete") {
            changes = confirmDelete(nullptr, paths, false);
        } else if (action == "rename" && paths.size() == 1) {
            const QFileInfo file(paths.first());
            const auto stamp = Files::identity(file.filePath());
            if (stamp.isEmpty())
                return 1;
            bool accepted = false;
            const auto name = QInputDialog::getText(nullptr, file.fileName(),
                file.isDir() ? QObject::tr("Rename this folder") : QObject::tr("Rename this file"),
                QLineEdit::Normal, file.fileName(), &accepted);
            if (!accepted || name == file.fileName())
                return 0;
            if (!Files::validName(name))
                return 1;
            changes.append({Files::Action::Move, file.filePath(), file.dir().filePath(name), stamp});
        } else {
            return 1;
        }
    }
    if (changes.isEmpty())
        return 0;
    const auto result = FileProgress(nullptr, changes).run();
    if (!result.error.isEmpty()) {
        qWarning().noquote() << result.error;
        return 1;
    }
    for (const auto &path : result.created)
        puts(QJsonDocument(QJsonArray{path}).toJson(QJsonDocument::Compact).constData());
    return result.completed == changes.size() ? 0 : 2;
}

void playSound(const QString &name) {
    if (QCoreApplication::applicationName() == "luna-files")
        QProcess::startDetached("omarchy-shell", {"-q", "alextjy.luna", "sound", name});
}

static auto trashItems(const QString &folder) {
    return QDirListing(folder, QDirListing::IteratorFlag::IncludeHidden | QDirListing::IteratorFlag::IncludeBrokenSymlinks);
}

static bool hasTrash() {
    for (const auto &root : trashFolders()) {
        auto items = trashItems(root);
        if (items.begin() != items.end())
            return true;
    }
    return false;
}

// Watch directory replacement as well as the contents. In particular,
// QSettings saves atomically, and Trash/files may not exist at login.
void watchChanges(QFileSystemWatcher &watcher, const QStringList &paths) {
    QSet<QString> desired;
    for (auto path : paths) {
        while (!QFileInfo::exists(path) && path != "/")
            path = QFileInfo(path).absolutePath();
        desired.insert(path);
    }
    const auto watched = watcher.files() + watcher.directories();
    for (const auto &path : watched) {
        if (!desired.remove(path))
            watcher.removePath(path);
    }
    if (!desired.isEmpty())
        watcher.addPaths(desired.values());
}

int watchDesktop(Language &language) {
    QFileSystemWatcher watcher;
    QTimer debounce;
    debounce.setSingleShot(true);
    debounce.setInterval(80);
    QTimer mounts;
    mounts.setInterval(15000);
    QByteArray last;
    auto update = [&] {
        QSettings settings(QSettings::IniFormat, QSettings::UserScope, "alextjy.luna", "files");
        auto paths = trashFolders();
        paths << settings.fileName() << QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/user-dirs.dirs";
        watchChanges(watcher, paths);

        QJsonArray links;
        const auto icons = folderIcons();
        for (const auto &path : favoritePaths())
            links.append(QJsonObject{{"path", path}, {"name", locationName(path)}, {"icon", locationIcon(path, icons)}});
        const QJsonObject snapshot{{"favorites", links}, {"full", hasTrash()}, {"folderIcons", icons},
                                   {"archiveExtensions", QJsonArray::fromStringList(Archives::extensions())},
                                   {"volumeExtensions", QJsonArray::fromStringList(VeraCrypt::extensions)},
                                   {"ageExtensions", QJsonArray::fromStringList(Age::extensions)},
                                   {"vaultMarkers", QJsonArray::fromStringList(Cryptomator::markers)}};
        const auto data = QJsonDocument(snapshot).toJson(QJsonDocument::Compact);
        if (data != last) {
            puts(data.constData());
            fflush(stdout);
            last = data;
        }
    };
    QObject::connect(&watcher, &QFileSystemWatcher::directoryChanged, &debounce, [&] { debounce.start(); });
    QObject::connect(&watcher, &QFileSystemWatcher::fileChanged, &debounce, [&] { debounce.start(); });
    QObject::connect(&debounce, &QTimer::timeout, update);
    QObject::connect(&mounts, &QTimer::timeout, update);
    QObject::connect(&language, &Language::changed, &debounce, [&] { debounce.start(); });
    language.followChanges();
    mounts.start();
    update();
    return QApplication::exec();
}

bool emptyRecycleBin(QWidget *parent) {
    QList<Files::Change> changes;
    for (const auto &root : trashFolders()) {
        for (const auto &item : trashItems(root)) {
            const auto path = item.filePath();
            const auto stamp = Files::identity(path);
            if (!stamp.isEmpty())
                changes.append({Files::Action::Erase, path, {}, stamp});
        }
    }
    if (changes.isEmpty())
        return true;

    QMessageBox box(QMessageBox::Question, QObject::tr("Confirm Delete"),
                    QObject::tr("Permanently delete %1?").arg(itemCount(changes.size())),
                    QMessageBox::Yes | QMessageBox::No, parent);
    box.setDefaultButton(QMessageBox::No);
    box.setTextFormat(Qt::PlainText);
    if (changes.size() == 1)
        box.setInformativeText(QFileInfo(changes.first().from).fileName());
    playSound("dialog-question");
    if (box.exec() != QMessageBox::Yes)
        return true;

    // Delete only the exact items the user confirmed. A file added while
    // the dialog is open remains in the bin.
    const auto result = FileProgress(parent, changes, true).run();
    if (!result.error.isEmpty()) {
        playSound("dialog-error");
        QMessageBox error(QMessageBox::Warning, locationName(recycleBin), result.error, QMessageBox::Ok, parent);
        error.setTextFormat(Qt::PlainText);
        error.exec();
        return false;
    }
    if (result.completed == changes.size() && !hasTrash())
        playSound("trash-empty");
    return true;
}

QList<TrashVolume> trashVolumes() {
    QList<TrashVolume> volumes;
    for (const auto &root : trashFolders()) {
        int count = 0;
        for (const auto &item : trashItems(root)) {
            Q_UNUSED(item);
            ++count;
        }
        const QStorageInfo drive(QFileInfo(root).exists() ? root : QDir::homePath());
        volumes.append({root, drive.rootPath(), count, drive.bytesAvailable()});
    }
    return volumes;
}

void recycleProperties() {
    QDialog dialog;
    dialog.setWindowTitle(QObject::tr("Recycle Bin Properties"));
    dialog.setWindowIcon(art(hasTrash() ? "full" : "trash"));
    auto *layout = K1::toolLayout(&dialog);
    auto *tabs = K1::pages();
    layout->addWidget(tabs);
    for (const auto &[root, mount, count, free] : trashVolumes()) {
        auto *page = new QWidget;
        auto *form = new QFormLayout(page);
        auto *icon = new QLabel;
        icon->setPixmap(art(count ? "full" : "trash").pixmap(32));
        form->addRow(icon, new QLabel(locationName(recycleBin)));
        auto *path = new QLabel(root);
        path->setTextFormat(Qt::PlainText);
        path->setWordWrap(true);
        form->addRow(QObject::tr("Location:"), path);
        form->addRow(QObject::tr("Items:"), new QLabel(QLocale().toString(count)));
        form->addRow(QObject::tr("Free space:"), new QLabel(prettySize(free)));
        tabs->addTab(page, mount);
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    K1::footer(layout, tabs)->addWidget(buttons);
    resizeForScreen(&dialog, {390, 260});
    dialog.exec();
}
