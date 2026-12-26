#include "catalog.h"
#include "archives.h"
#include "privacy.h"
#include "skin.h"

#include <QCollator>
#include <QDir>
#include <QDirListing>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QMimeData>
#include <QMimeDatabase>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSettings>
#include <QUrl>
#include <limits>
#include <unistd.h>

using Paths = QStandardPaths;

QString folderViewKey(const Location &location, bool remember) {
    if (!remember || location.path.isEmpty()) return "view";
    if (location.searching()) return "folderViews/search";
    return "folderViews/" + QUrl::toPercentEncoding(location.path);
}

int savedView(const QSettings &settings, const Location &location) {
    const auto key = folderViewKey(location, settings.value("rememberViews", true).toBool());
    const auto mode = location.searching() || location.path == recycleBin ? View::Details : View::Tiles;
    return qBound(0, settings.value(key, settings.value("view", int(mode))).toInt(), int(View::Details));
}

bool toolbarVisible(const QSettings &settings) {
    // Keep a previously arranged toolbar visible unless the user hid it.
    return settings.value("toolbar", settings.contains("toolOrder")).toBool();
}

QStringList toolbarOrder(const QSettings &settings) {
    const QStringList tools{"archives", "compressor", "formatConverter", "imageUpload", "localSend",
                            "syncthing", "diskTree", "mole", "privacy"};
    auto order = settings.value("toolOrder").toStringList() + tools;
    order.replaceInStrings(QRegularExpression("^veracrypt$"), "privacy");
    order.removeDuplicates();
    order.removeIf([&](const QString &id) { return !tools.contains(id); });
    return order;
}

QString prettySize(qint64 bytes) {
    return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}

static constexpr struct {
    Paths::StandardLocation id;
    const char *icon;
} folders[] = {
    {Paths::HomeLocation, "home"}, {Paths::DocumentsLocation, "documents"},
    {Paths::DesktopLocation, "desktop"}, {Paths::DownloadLocation, "download"},
    {Paths::PicturesLocation, "pictures"}, {Paths::MusicLocation, "music"},
    {Paths::MoviesLocation, "videos"}, {Paths::PublicShareLocation, "shared"},
    {Paths::TemplatesLocation, "templates"}
};

// Both the shell and Explorer prefer exact XDG locations to name hints.
// A disabled XDG location can point back to the home directory.
QJsonObject folderIcons() {
    static const auto names = [] {
        QJsonObject icons;
        auto add = [&](const QString &icon, const QStringList &aliases) {
            for (const auto &name : aliases)
                icons.insert(name, icon);
        };
        add("documents", {"documents", "docs", "my documents", "文档", "文件", "文檔", "我的文档", "我的文件"});
        add("desktop", {"desktop", "桌面"});
        add("download", {"downloads", "download", "下载", "下載"});
        add("pictures", {"pictures", "my pictures", "photos", "images", "screenshots", "图片", "圖片", "照片",
                         "截图", "截圖", "螢幕截圖", "我的图片", "我的圖片"});
        add("music", {"music", "my music", "audio", "音乐", "音樂", "音频", "音訊", "我的音乐", "我的音樂"});
        add("videos", {"videos", "my videos", "movies", "recordings", "视频", "影片", "視訊", "录像", "錄影",
                       "我的视频", "我的影片"});
        add("shared", {"public", "shared", "share", "sync", "公共", "公开", "公開", "共享", "分享"});
        add("projects", {"projects", "project", "code", "development", "src", "repos", "github",
                         "workspace", "workspaces", "项目", "項目", "专案", "專案", "代码", "程式碼", "开发", "開發"});
        add("templates", {"templates", "模板", "範本"});
        add("favorites", {"favorites", "favourites", "bookmarks", "收藏夹", "我的最爱", "我的最愛", "書籤", "书签"});
        add("backups", {"backups", "backup", "archives", "备份", "備份", "归档", "封存"});
        add("applications", {"apps", "applications", "programs", "应用", "应用程序", "應用程式"});
        return icons;
    }();
    auto result = names;
    for (const auto &folder : folders) {
        const auto path = QDir::cleanPath(Paths::writableLocation(folder.id));
        if (!path.isEmpty() && !result.contains(path))
            result.insert(path, folder.icon);
    }
    return result;
}

static QString folderIcon(const QString &path, const QJsonObject &icons) {
    const auto cleaned = QDir::cleanPath(path);
    if (icons.contains(cleaned) && cleaned.startsWith('/'))
        return icons.value(cleaned).toString();
    return icons.value(QFileInfo(cleaned).fileName().toLower()).toString("folder");
}

// Use the original QSettings string list, including escaping of commas,
// quotes and non-ASCII paths. Only an unset list gets default places.
QStringList favoritePaths() {
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "alextjy.luna", "files");
    if (settings.contains("favorites"))
        return settings.value("favorites").toStringList();
    QStringList paths;
    for (const auto &folder : folders) {
        const auto path = QDir::cleanPath(Paths::writableLocation(folder.id));
        if (!paths.contains(path) && QFileInfo(path).isDir())
            paths.append(path);
    }
    return paths;
}

void saveFavorites(const QStringList &paths) {
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "alextjy.luna", "files");
    settings.setValue("favorites", paths);
    settings.sync();
}

QString locationName(const QString &path) {
    if (path == computer)
        return QObject::tr("My Computer");
    if (path == recycleBin)
        return QObject::tr("Recycle Bin");
    if (path == "/")
        return QObject::tr("Local Disk (/)");

    return QFileInfo(QDir::cleanPath(path)).fileName();
}

QString locationIcon(const QString &path, const QJsonObject &icons) {
    if (path == computer)
        return "computer";
    if (path == recycleBin)
        return "trash";
    if (path == "/")
        return "drive";
    return folderIcon(path, icons);
}

// A disk can have multiple partitions, encrypted mappings and several
// bind mounts or Btrfs subvolumes for the same filesystem.
struct Volumes {
    QStringList paths;
    QString label;
    int priority = 0;
};

static bool volumeMapper(const QString &name) {
    return name.startsWith("veracrypt") && QStringView(name).sliced(9).toUInt() > 0;
}

static void collectMounts(const QJsonObject &node, Volumes &volumes) {
    // A mapped volume is shown separately. Its path must also stay out of
    // the underlying disk's ordinary "Send to" destinations.
    if (volumeMapper(node.value("name").toString()))
        return;
    QString best;
    bool boot = false;
    for (const auto &mount : node.value("mountpoints").toArray()) {
        const QString path = mount.toString();
        if (path == "/boot" || path.startsWith("/boot/") || path == "/efi") {
            boot = true;
            continue;
        }
        if (path.startsWith('/') && (best.isEmpty() || path.size() < best.size()))
            best = path;
    }
    if (!best.isEmpty() && !volumes.paths.contains(best)) {
        if (best == "/")
            volumes.paths.prepend(best);
        else
            volumes.paths.append(best);
    }

    QString label = node.value("label").toString().trimmed();
    int priority = 0;
    if (best == "/") {
        priority = 4;
        if (label.isEmpty())
            label = "Omarchy";
    } else if (!best.isEmpty()) {
        priority = label.isEmpty() ? 2 : 3;
        if (label.isEmpty())
            label = QFileInfo(best).fileName();
    } else if (!boot && !label.isEmpty() && node.value("fstype") != "swap") {
        priority = 1;
    }
    if (priority > volumes.priority) {
        volumes.priority = priority;
        volumes.label = label;
    }
    for (const auto &child : node.value("children").toArray())
        collectMounts(child.toObject(), volumes);
}

QList<Entry> diskEntries(const QByteArray &json) {
    QList<Entry> entries;
    QSet<QString> usedNames;
    for (const auto &value : QJsonDocument::fromJson(json).object().value("blockdevices").toArray()) {
        const auto node = value.toObject();
        const auto name = node.value("kname").toString();
        const auto capacity = node.value("size").toInteger();
        if (node.value("type") != "disk" || capacity <= 0 || name.isEmpty() ||
            name.startsWith("zram") || name.startsWith("ram") || name.startsWith("loop"))
            continue;
        const bool removable = node.value("rm").toBool() || node.value("tran") == "usb";
        Volumes volumes;
        collectMounts(node, volumes);
        if (volumes.label.isEmpty())
            volumes.label = removable ? QObject::tr("Removable Disk") : QObject::tr("Local Disk");
        Entry disk;
        disk.file = QFileInfo("/dev/" + name);
        disk.name = volumes.label;
        for (int suffix = 2; usedNames.contains(disk.name); ++suffix)
            disk.name = QString("%1 (%2)").arg(volumes.label, QString::number(suffix));
        usedNames.insert(disk.name);
        disk.icon = removable ? "usb" : "drive";
        disk.group = QObject::tr("Hard Disk Drives");
        disk.type = QObject::tr("Not mounted");
        disk.capacity = disk.size = capacity;
        disk.mounts = volumes.paths;
        for (const auto &path : std::as_const(disk.mounts)) {
            const QStorageInfo volume(path);
            if (volume.isReady() && volume.rootPath() == path && volume.bytesTotal() > 0) {
                disk.size = volume.bytesTotal();
                disk.free = volume.bytesAvailable();
                disk.type = QString::fromLatin1(volume.fileSystemType()).toUpper();
                break;
            }
        }
        entries.append(disk);
    }
    return entries;
}

QList<Entry> drives() {
    QProcess process;
    process.start("lsblk", {"--bytes", "--json", "--output", "NAME,KNAME,TYPE,LABEL,FSTYPE,SIZE,RM,TRAN,MOUNTPOINTS"});
    if (!process.waitForFinished(4000)) {
        process.kill();
        process.waitForFinished();
    }
    auto entries = diskEntries(process.readAllStandardOutput());
    // Filter mountinfo first. Polling every network filesystem for free
    // space would make unrelated servers part of each drive refresh.
    const auto mounts = Files::mountTable();
    std::optional<QList<Cryptomator::Session>> vaults;
    for (const auto &[point, mount] : mounts.asKeyValueRange()) {
        const auto &device = mount.source;
        const bool vault = device.startsWith("luna-cryptomator-");
        if (!vault && !(device.startsWith("/dev/mapper/") && volumeMapper(QString::fromLatin1(device.mid(12)))))
            continue;
        Entry drive;
        drive.file = QFileInfo(point);
        drive.name = drive.file.fileName();
        if (vault) {
            if (!vaults)
                vaults = Cryptomator::sessions(mounts);
            const auto found = std::ranges::find_if(*vaults, [&](const auto &session) {
                return session.ready && session.point == point && session.source() == device;
            });
            if (found == vaults->end())
                continue;
            drive.name = QFileInfo(found->vault).fileName();
        }
        const QStorageInfo storage(point);
        if (!storage.isReady() || storage.rootPath() != point || storage.device() != device || storage.bytesTotal() <= 0)
            continue;
        drive.encryptedDevice = device;
        drive.icon = vault ? "cryptomator" : "veracrypt";
        drive.type = vault ? QObject::tr("Cryptomator vault") : QObject::tr("VeraCrypt volume");
        drive.group = QObject::tr("Encrypted volumes");
        drive.mounts = {point};
        drive.capacity = drive.size = storage.bytesTotal();
        drive.free = storage.bytesAvailable();
        entries.append(drive);
    }
    return entries;
}

QStringList trashFolders() {
    QStringList roots{Paths::writableLocation(Paths::GenericDataLocation) + "/Trash/files"};
    const auto uid = QString::number(getuid());
    for (const auto &volume : QStorageInfo::mountedVolumes()) {
        if (!volume.isReady())
            continue;
        for (const auto &name : {".Trash-" + uid, ".Trash/" + uid}) {
            if (name.contains('/') && QFileInfo(QDir(volume.rootPath()).filePath(".Trash")).isSymLink())
                continue;
            const QFileInfo trash(QDir(volume.rootPath()).filePath(name));
            if (trash.isDir() && !trash.isSymLink() && trash.ownerId() == getuid())
                roots.append(trash.filePath() + "/files");
        }
    }
    roots.removeIf([](const QString &root) {
        const QDir parent = QFileInfo(root).dir();
        const QFileInfo trash(parent.path());
        for (const auto &folder : {trash, QFileInfo(root), QFileInfo(parent.filePath("info"))}) {
            if (folder.isSymLink() || (folder.exists() && (!folder.isDir() || folder.ownerId() != getuid())))
                return true;
        }
        return false;
    });
    roots.removeDuplicates();
    return roots;
}

QString trashInfo(const QString &path) {
    const QFileInfo file(path);
    return QDir::cleanPath(file.path() + "/../info/" + file.fileName() + ".trashinfo");
}

static QString originalPath(const QString &path) {
    QFile metadata(trashInfo(path));
    if (!metadata.open(QIODevice::ReadOnly))
        return {};
    while (!metadata.atEnd()) {
        QByteArray line = metadata.readLine();
        if (!line.startsWith("Path="))
            continue;
        const QString original = QUrl::fromPercentEncoding(line.mid(5).trimmed());
        if (QDir::isAbsolutePath(original))
            return original;
        if (original.isEmpty() || original.split('/').contains(".."))
            return {};
        return QDir(QStorageInfo(path).rootPath()).filePath(original);
    }
    return {};
}

static void describe(Entry &entry, const QMimeDatabase &database, const QJsonObject &icons) {
    if (entry.file.isDir()) {
        entry.icon = folderIcon(entry.original.isEmpty() ? entry.path() : entry.original, icons);
        entry.type = entry.file.isSymLink() ? QObject::tr("Shortcut") : QObject::tr("File Folder");
        return;
    }
    entry.size = entry.file.size();
    const QMimeType mime = database.mimeTypeForFile(entry.name, QMimeDatabase::MatchExtension);
    const auto type = mime.name();
    const auto extension = QFileInfo(entry.name).suffix().toUpper();
    entry.icon = "file";
    if (Age::encryptedSuffix(entry.name))
        entry.icon = "age";
    else if (Cryptomator::markers.contains(entry.name))
        entry.icon = "cryptomator";
    else if (VeraCrypt::isContainer(entry.name))
        entry.icon = "veracrypt";
    else if (type.startsWith("image/"))
        entry.icon = "image";
    else if (type.startsWith("audio/"))
        entry.icon = "audio";
    else if (type.startsWith("video/"))
        entry.icon = "video";
    else if (type.startsWith("font/"))
        entry.icon = "font";
    else if (type == "text/html")
        entry.icon = "html";
    else if (type.startsWith("text/") || type == "application/json")
        entry.icon = "text";
    else if (!Archives::suffix(entry.name).isEmpty())
        entry.icon = "archive";
    else if (entry.file.isExecutable() || type == "application/x-desktop")
        entry.icon = "app";

    if (entry.file.isSymLink() || type == "application/x-desktop")
        entry.type = QObject::tr("Shortcut");
    else if (entry.icon == "age")
        entry.type = QObject::tr("age encrypted file");
    else if (entry.icon == "cryptomator")
        entry.type = QObject::tr("Cryptomator vault");
    else if (type == "text/plain")
        entry.type = QObject::tr("Text Document");
    else if (entry.icon == "archive")
        entry.type = QObject::tr("%1 Archive").arg(Archives::suffix(entry.name).mid(1).toUpper());
    else if (entry.icon == "veracrypt")
        entry.type = QObject::tr("VeraCrypt volume");
    else if (entry.icon == "app")
        entry.type = QObject::tr("Application");
    else if (entry.icon == "image")
        entry.type = QObject::tr("%1 Image").arg(extension);
    else if (entry.icon == "video")
        entry.type = QObject::tr("%1 Video").arg(extension);
    else if (entry.icon == "audio")
        entry.type = QObject::tr("%1 Audio").arg(extension);
    else if (extension.isEmpty())
        entry.type = QObject::tr("File");
    else
        entry.type = QObject::tr("%1 File").arg(extension);
}

Entry fileEntry(const QFileInfo &file) {
    Entry entry;
    entry.file = file;
    entry.name = file.fileName();
    describe(entry, QMimeDatabase(), file.isDir() ? folderIcons() : QJsonObject{});
    return entry;
}

static bool containsText(const QFileInfo &file, const QByteArray &needle, QPromise<QList<Entry>> *job) {
    if (!file.isFile() || file.isSymLink())
        return false;
    QFile input(file.filePath());
    if (!input.open(QIODevice::ReadOnly))
        return false;
    QByteArray buffer;
    while (!input.atEnd() && !(job && job->isCanceled())) {
        const auto block = input.read(65536);
        if (block.isEmpty())
            break;
        buffer += block.toLower();
        if (buffer.contains(needle))
            return true;
        buffer = buffer.right(needle.size() - 1);
    }
    return false;
}

QList<Entry> computerEntries(const QList<Entry> &disks) {
    QList<Entry> entries;
    const auto icons = folderIcons();
    for (const auto &path : favoritePaths())
        entries.append({QFileInfo(path), locationName(path), locationIcon(path, icons), path,
                        QObject::tr("Favorites"), {}});
    entries.append(disks);
    return entries;
}

class NameFilter {
public:
    explicit NameFilter(const QString &text) : text(text) {
        if (text.contains('*') || text.contains('?')) {
            pattern = QRegularExpression::fromWildcard(text, Qt::CaseInsensitive,
                                                        QRegularExpression::NonPathWildcardConversion);
            if (!pattern->isValid())
                pattern.reset();
        }
    }

    bool accepts(const QString &name) const {
        return pattern ? pattern->match(name).hasMatch() : name.contains(text, Qt::CaseInsensitive);
    }

private:
    QString text;
    std::optional<QRegularExpression> pattern;
};

QList<Entry> scan(const Location &location, bool hidden, QPromise<QList<Entry>> *job) {
    if (location.path == computer)
        return computerEntries(drives());

    const bool trash = location.path == recycleBin;
    const QStringList roots = trash ? trashFolders() : QStringList{location.path};
    QDirListing::IteratorFlags flags = QDirListing::IteratorFlag::IncludeBrokenSymlinks;
    if (hidden || trash)
        flags |= QDirListing::IteratorFlag::IncludeHidden;
    if (location.searching() && location.recursive)
        flags |= QDirListing::IteratorFlag::Recursive;

    const NameFilter filter(location.pattern);
    const auto needle = location.contents.toUtf8().toLower();
    const QMimeDatabase database;
    const auto icons = folderIcons();

    QList<Entry> entries;
    QElapsedTimer progress;
    int checked = 0;
    if (job && location.searching()) {
        job->setProgressRange(0, std::numeric_limits<int>::max());
        progress.start();
    }
    for (const auto &root : roots) {
        for (const auto &item : QDirListing(root, flags)) {
            if (job && job->isCanceled())
                return {};
            if (job && location.searching() && progress.elapsed() >= 150) {
                job->setProgressValueAndText(checked, QObject::tr("%1 checked · %2 found")
                                                         .arg(checked).arg(entries.size()));
                progress.restart();
            }
            ++checked;
            if (!location.pattern.isEmpty() && !filter.accepts(item.fileName()))
                continue;
            if (!needle.isEmpty() && !containsText(item.fileInfo(), needle, job))
                continue;
            Entry entry;
            entry.file = item.fileInfo();
            if (trash)
                entry.original = originalPath(item.filePath());
            entry.name = entry.original.isEmpty() ? item.fileName() : QFileInfo(entry.original).fileName();
            describe(entry, database, icons);
            entries.append(std::move(entry));
        }
    }
    return entries;
}

Catalog::Catalog(QObject *parent) : QAbstractTableModel(parent) {}

int Catalog::rowCount(const QModelIndex &parent) const {
    if (parent.isValid())
        return 0;
    return filter.isEmpty() ? items.size() : matches.size();
}

int Catalog::columnCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : 5;
}

QVariant Catalog::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= rowCount())
        return {};
    const Entry &entry = at(index.row());
    if (role == Qt::ToolTipRole || (role == Qt::AccessibleDescriptionRole && index.column() == Name)) {
        if (role == Qt::AccessibleDescriptionRole && !entry.original.isEmpty())
            return entry.original + "\n" + entry.type;
        if (entry.path() == entry.type)
            return entry.path();
        return entry.path() + "\n" + (entry.mounts.isEmpty() ? entry.type : entry.mounts.join("\n"));
    }
    if (role == Qt::DecorationRole && index.column() == Name)
        return fileIcon(entry);
    if (role == Qt::TextAlignmentRole && index.column() == Size)
        return int(Qt::AlignRight | Qt::AlignVCenter);
    if (role != Qt::DisplayRole && role != Qt::EditRole && role != Qt::AccessibleTextRole)
        return {};
    switch (index.column()) {
    case Name: return entry.name;
    case Size: return entry.disk() ? prettySize(entry.capacity) : entry.file.isDir() && entry.free < 0 ? QString() : prettySize(entry.size);
    case Type: return entry.type;
    case Modified: return QLocale().toString(entry.file.lastModified(), QLocale::ShortFormat);
    case Folder:
        if (current.path == recycleBin)
            return entry.original.isEmpty() ? QString() : QFileInfo(entry.original).path();
        return entry.file.path();
    }
    return {};
}

QVariant Catalog::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || (role != Qt::DisplayRole && role != Qt::AccessibleTextRole))
        return {};
    const QStringList titles{tr("Name"), tr("Size"), tr("Type"), tr("Date Modified"),
                             current.path == recycleBin ? tr("Original Location") : tr("In Folder")};
    return titles.value(section);
}

Qt::ItemFlags Catalog::flags(const QModelIndex &index) const {
    auto flags = QAbstractTableModel::flags(index);
    if (index.isValid() && current.folder()) {
        flags |= Qt::ItemIsDragEnabled;
        if (index.column() == Name)
            flags |= Qt::ItemIsEditable;
    }
    return flags;
}

QMimeData *Catalog::mimeData(const QModelIndexList &indexes) const {
    auto *mime = new QMimeData;
    QList<QUrl> urls;
    for (const auto &index : indexes)
        if (index.column() == Name)
            urls.append(QUrl::fromLocalFile(at(index.row()).path()));
    mime->setUrls(urls);
    return mime;
}

bool Catalog::setData(const QModelIndex &index, const QVariant &value, int role) {
    if (role != Qt::EditRole || !index.isValid() || !current.folder())
        return false;
    if (const auto &entry = at(index.row()); entry.name != value.toString())
        emit renamed(entry.path(), value.toString());
    return true;
}

void Catalog::Order::arrange(QList<Entry> &items) const {
    if (items.size() < 2)
        return;
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::stable_sort(items.begin(), items.end(), [&](const Entry &a, const Entry &b) {
        if (a.group != b.group) {
            if (a.disk() != b.disk())
                return b.disk();
            return a.group < b.group;
        }
        // computerEntries already supplies the user's order. Preserve it
        // until they explicitly sort this view.
        if (!a.group.isEmpty() && !a.disk() && !sortFavorites)
            return false;
        if (a.file.isDir() != b.file.isDir())
            return a.file.isDir();
        int result = 0;
        switch (column) {
        case Size: {
            const auto left = a.disk() ? a.capacity : a.size;
            const auto right = b.disk() ? b.capacity : b.size;
            result = (left > right) - (left < right);
            break;
        }
        case Type: result = collator.compare(a.type, b.type); break;
        case Modified:
            result = (a.file.lastModified() > b.file.lastModified()) - (a.file.lastModified() < b.file.lastModified());
            break;
        case Folder:
            result = collator.compare(a.original.isEmpty() ? a.file.path() : QFileInfo(a.original).path(),
                                      b.original.isEmpty() ? b.file.path() : QFileInfo(b.original).path());
            break;
        }
        if (!result)
            result = collator.compare(a.name, b.name);
        return direction == Qt::AscendingOrder ? result < 0 : result > 0;
    });
}

void Catalog::sort(int column, Qt::SortOrder order) {
    if (column < Name || column > Folder)
        return;
    const Order next{column, order, current.path == computer};
    if (ordering == next)
        return;
    ordering = next;
    emit layoutAboutToBeChanged();
    const auto old = persistentIndexList();
    QStringList paths;
    for (const auto &index : old)
        paths.append(at(index.row()).path());
    ordering.arrange(items);
    updateMatches();
    QHash<QString, int> rows;
    if (!old.isEmpty()) {
        rows.reserve(rowCount());
        for (int row = 0; row < rowCount(); ++row)
            rows.insert(at(row).path(), row);
    }
    QModelIndexList replacement;
    for (int i = 0; i < paths.size(); ++i)
        replacement.append(index(rows.value(paths[i]), old[i].column()));
    changePersistentIndexList(old, replacement);
    emit layoutChanged();
}

void Catalog::resetLocation(const Location &location, const QString &query, Order order) {
    beginResetModel();
    current = location;
    ordering = order;
    items.clear();
    filter = query;
    matches.clear();
    endResetModel();
}

void Catalog::replace(QList<Entry> rows, const Location &location, std::optional<Order> sortedBy) {
    if (location.path != current.path)
        ordering.sortFavorites = false;
    // The user can change columns while a background scan is in flight.
    if (sortedBy != ordering)
        ordering.arrange(rows);
    beginResetModel();
    current = location;
    items = std::move(rows);
    updateMatches();
    endResetModel();
}

void Catalog::updateMatches() {
    matches.clear();
    if (filter.isEmpty())
        return;
    const NameFilter predicate(filter);
    for (int i = 0; i < items.size(); ++i) {
        if (predicate.accepts(items.at(i).name))
            matches.append(i);
    }
}

void Catalog::setFilter(const QString &query) {
    if (query == filter)
        return;
    beginResetModel();
    filter = query;
    updateMatches();
    endResetModel();
}

QModelIndex Catalog::find(const QString &path) const {
    for (int row = 0; row < rowCount(); ++row)
        if (at(row).path() == path)
            return index(row, 0);
    return {};
}
