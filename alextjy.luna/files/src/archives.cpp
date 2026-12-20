#include "archive_engine.h"

#include <QDirListing>
#include <fcntl.h>
#include <unistd.h>

namespace Archives {
namespace {
struct Format {
    QString suffix;
    int (*filter)(archive *);
};

const QList<Format> writers{
    {".zip", nullptr}, {".7z", nullptr}, {".tar", nullptr},
    {".tar.gz", archive_write_add_filter_gzip}, {".tar.bz2", archive_write_add_filter_bzip2},
    {".tar.xz", archive_write_add_filter_xz}, {".tar.zst", archive_write_add_filter_zstd},
    {".tar.lz4", archive_write_add_filter_lz4},
};
const QStringList suffixes = formats() + QStringList{
    ".tgz", ".tbz", ".tbz2", ".tb2", ".txz", ".tzst", ".gtar", ".zipx", ".rar", ".7z.001",
    ".gz", ".bz2", ".xz", ".zst", ".lz4", ".cab", ".cpio", ".lha", ".lzh", ".ar", ".tar.lz", ".lz",
    ".tar.lzma", ".lzma"};

QString failure(archive *handle) {
    const auto *error = archive_error_string(handle);
    return error ? QString::fromLocal8Bit(error) : QObject::tr("Operation failed.");
}

QString collect(const Files::Change &change, QList<Source> &sources, Task &task) {
    task.begin(Phase::Scanning);
    const auto parent = QFileInfo(change.to).dir().canonicalPath();
    if (parent.isEmpty())
        return QObject::tr("Invalid destination.");
    QSet<QString> names;
    for (const auto &path : change.members) {
        const QFileInfo file(path);
        if (!file.isAbsolute() || !Files::validName(file.fileName()) || !Files::exists(path))
            return QObject::tr("The source no longer exists.");
        if (names.contains(file.fileName()))
            return QObject::tr("Multiple items have the name %1.").arg(file.fileName());
        names.insert(file.fileName());
        const auto parentLength = path.lastIndexOf('/') + 1;
        const auto add = [&](const QString &source) -> QString {
            Source item{source, source.mid(parentLength), {}, {}};
            const auto encoded = QFile::encodeName(source);
            if (::lstat(encoded, &item.info) != 0)
                return QObject::tr("Cannot open %1.").arg(source);
            if (S_ISLNK(item.info.st_mode)) {
                item.link.resize(4096);
                const auto length = ::readlink(encoded, item.link.data(), item.link.size());
                if (length <= 0 || length == item.link.size())
                    return QObject::tr("Cannot open %1.").arg(source);
                item.link.resize(length);
                item.info.st_size = length;
            } else if (S_ISDIR(item.info.st_mode)) {
                if (::access(encoded, R_OK | X_OK) != 0)
                    return QObject::tr("Cannot open %1.").arg(source);
                item.info.st_size = 0;
            } else if (!S_ISREG(item.info.st_mode)) {
                return unsafePath();
            }
            if (memberPath(item.name) != item.name)
                return unsafePath();
            task.member(item.name);
            sources.append(item);
            return {};
        };
        if (const auto error = add(path); !error.isEmpty())
            return error;
        if (!S_ISDIR(sources.last().info.st_mode))
            continue;
        const auto folder = file.canonicalFilePath();
        if (folder.isEmpty() || parent == folder || parent.startsWith(folder + "/"))
            return QObject::tr("A folder cannot be copied or moved into itself.");
        using Flag = QDirListing::IteratorFlag;
        for (const auto &entry : QDirListing(path, Flag::Recursive | Flag::IncludeHidden | Flag::IncludeBrokenSymlinks)) {
            if (task.canceled())
                return {};
            if (const auto error = add(entry.filePath()); !error.isEmpty())
                return error;
        }
    }
    task.begin(Phase::Processing);
    return {};
}

bool matches(const struct stat &now, const struct stat &before) {
    return now.st_dev == before.st_dev && now.st_ino == before.st_ino
        && now.st_ctim.tv_sec == before.st_ctim.tv_sec && now.st_ctim.tv_nsec == before.st_ctim.tv_nsec
        && (!S_ISREG(now.st_mode) || now.st_size == before.st_size);
}

QString checkSources(const QList<Source> &sources, Task &task) {
    // Include directories so new or removed children invalidate the snapshot too.
    for (const auto &source : sources) {
        task.member(source.name);
        if (task.canceled())
            return {};
        struct stat now;
        if (::lstat(QFile::encodeName(source.file), &now) != 0 || !matches(now, source.info))
            return QObject::tr("The source changed during compression: %1").arg(source.file);
    }
    return {};
}

// Stream retained TAR members (and ZIPs requiring UTF-8 passwords) from
// reader to writer. Even an encrypted archive larger than the free space
// available for its unpacked contents can be edited this way.
QString copyEntries(archive *writer, const Files::Change &change, const QHash<QString, QString> &paths,
                    qint64 &written, qint64 total, Task &task) {
    std::unique_ptr<archive, decltype(&archive_read_free)> input(archive_read_new(), archive_read_free);
    auto *reader = input.get();
    if (suffix(change.from) == ".zip") {
        if (archive_read_support_format_zip_seekable(reader) != ARCHIVE_OK
            || archive_read_add_passphrase(reader, change.passphrase) != ARCHIVE_OK)
            return failure(reader);
    } else {
        for (const auto enable : {archive_read_support_format_tar, archive_read_support_filter_gzip,
                                  archive_read_support_filter_bzip2, archive_read_support_filter_xz,
                                  archive_read_support_filter_zstd, archive_read_support_filter_lz4})
            if (enable(reader) != ARCHIVE_OK)
                return failure(reader);
    }
    if (archive_read_open_filename(reader, QFile::encodeName(change.from), 65536) != ARCHIVE_OK)
        return failure(reader);
    qsizetype copied = 0;
    char buffer[131072];
    while (!task.canceled()) {
        archive_entry *entry;
        const auto status = archive_read_next_header(reader, &entry);
        if (status == ARCHIVE_EOF)
            break;
        if (status != ARCHIVE_OK)
            return failure(reader);
        const auto path = memberPath(QString::fromUtf8(archive_entry_pathname_utf8(entry)));
        const auto target = paths.value(path);
        if (target.isEmpty())
            continue;
        task.member(target);
        archive_entry_copy_pathname(entry, QFile::encodeName(target));
        if (archive_entry_hardlink(entry)) {
            const auto linked = memberPath(QString::fromUtf8(archive_entry_hardlink_utf8(entry)));
            if (!paths.contains(linked))
                return unsafePath();
            archive_entry_copy_hardlink(entry, QFile::encodeName(paths.value(linked)));
        }
        if (archive_write_header(writer, entry) != ARCHIVE_OK)
            return failure(writer);
        while (!task.canceled()) {
            const auto count = archive_read_data(reader, buffer, sizeof(buffer));
            if (count < 0)
                return failure(reader);
            if (!count)
                break;
            if (archive_write_data(writer, buffer, count) != count)
                return failure(writer);
            written += count;
            task.report(written, total);
        }
        if (archive_write_finish_entry(writer) != ARCHIVE_OK)
            return failure(writer);
        ++copied;
    }
    if (!task.canceled() && copied != paths.size())
        return QObject::tr("This item has changed since the operation.");
    return archive_read_close(reader) == ARCHIVE_OK ? QString() : failure(reader);
}

QString pack(const Files::Change &change, const QList<Source> &sources, const Format &format,
             const QString &output, Task &task, const QHash<QString, QString> &retained = {}, qint64 total = 0) {
    std::unique_ptr<archive, decltype(&archive_write_free)> handle(archive_write_new(), archive_write_free);
    auto *writer = handle.get();
    const auto level = QByteArray::number(change.compressionLevel);
    if (format.suffix == ".zip") {
        if (archive_write_set_format_zip(writer) != ARCHIVE_OK)
            return failure(writer);
        if (!change.passphrase.isEmpty()
            && (archive_write_set_format_option(writer, "zip", "encryption", "aes256") != ARCHIVE_OK
                || archive_write_set_passphrase(writer, change.passphrase) != ARCHIVE_OK))
            return failure(writer);
        if (change.compressionLevel >= 0
            && archive_write_set_format_option(writer, "zip", "compression-level", level) != ARCHIVE_OK)
            return failure(writer);
    } else {
        if (archive_write_set_format_pax_restricted(writer) != ARCHIVE_OK)
            return failure(writer);
        if (format.filter && (format.filter(writer) != ARCHIVE_OK
            || (change.compressionLevel > 0
                && archive_write_set_filter_option(writer, nullptr, "compression-level", level) != ARCHIVE_OK)))
            return failure(writer);
    }
    if (archive_write_open_filename(writer, QFile::encodeName(output)) != ARCHIVE_OK)
        return failure(writer);

    qint64 written = 0;
    for (const auto &source : sources)
        if (source.info.st_size <= INT64_MAX - total)
            total += source.info.st_size;
    if (!retained.isEmpty()) {
        const auto error = copyEntries(writer, change, retained, written, total, task);
        if (!error.isEmpty() || task.canceled()) {
            archive_write_fail(writer);
            return error;
        }
    }
    char buffer[131072];
    for (const auto &source : sources) {
        if (task.canceled())
            break;
        task.member(source.name);
        Entry entry(archive_entry_new(), archive_entry_free);
        archive_entry_copy_stat(entry.get(), &source.info);
        archive_entry_copy_pathname(entry.get(), QFile::encodeName(source.name));
        if (!source.link.isEmpty()) {
            archive_entry_copy_symlink(entry.get(), source.link);
            archive_entry_set_size(entry.get(), 0);
        }
        if (archive_write_header(writer, entry.get()) != ARCHIVE_OK)
            return failure(writer);
        if (S_ISREG(source.info.st_mode)) {
            QFile input;
            if (!openRegular(input, source.file, &source.info))
                return QObject::tr("Cannot open %1.").arg(source.file);
            qint64 remaining = source.info.st_size;
            while (remaining > 0 && !task.canceled()) {
                const auto count = input.read(buffer, qMin<qint64>(remaining, sizeof(buffer)));
                if (count <= 0)
                    return QObject::tr("Cannot open %1.").arg(source.file);
                if (archive_write_data(writer, buffer, count) != count)
                    return failure(writer);
                written += count;
                remaining -= count;
                task.report(written, total);
            }
            if (task.canceled())
                break;
        }
        if (archive_write_finish_entry(writer) != ARCHIVE_OK)
            return failure(writer);
    }
    if (task.canceled()) {
        archive_write_fail(writer);
        return {};
    }
    return archive_write_close(writer) == ARCHIVE_OK ? QString() : failure(writer);
}

QString read(const Files::Change &change, Listing *listing, Disk *disk, Task &task) {
    const auto &path = change.from;
    if (!QFileInfo(path).isFile())
        return QObject::tr("Cannot open %1.").arg(path);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return file.errorString();
    const auto magic = file.read(8);
    const auto size = file.size();
    file.close();
    if (magic.startsWith("7z\xbc\xaf\x27\x1c"))
        return readSeven(change, 7, listing, disk, task);
    if (magic.size() >= 7 && magic.startsWith("Rar!\x1a\x07"))
        return readSeven(change, magic[6] == 1 ? 0xcc : 3, listing, disk, task);
    if (magic.startsWith("PK\x03\x04") || magic.startsWith("PK\x05\x06"))
        return readSeven(change, 1, listing, disk, task);

    std::unique_ptr<archive, decltype(&archive_read_free)> input(archive_read_new(), archive_read_free);
    auto *reader = input.get();
    for (auto enable : {archive_read_support_filter_gzip, archive_read_support_filter_bzip2,
                        archive_read_support_filter_xz, archive_read_support_filter_zstd,
                        archive_read_support_filter_lz4, archive_read_support_filter_lzip, archive_read_support_filter_lzma,
                        archive_read_support_format_zip, archive_read_support_format_tar,
                        archive_read_support_format_cab, archive_read_support_format_cpio,
                        archive_read_support_format_lha, archive_read_support_format_ar,
                        archive_read_support_format_raw}) {
        if (enable(reader) != ARCHIVE_OK)
            return failure(reader);
    }
    if (!change.passphrase.isEmpty())
        archive_read_add_passphrase(reader, change.passphrase);
    if (archive_read_open_filename(reader, QFile::encodeName(path), 65536) != ARCHIVE_OK)
        return failure(reader);
    const QSet<QString> members(change.members.cbegin(), change.members.cend());
    QSet<QString> remaining = members;
    while (!task.canceled()) {
        archive_entry *entry;
        const int status = archive_read_next_header(reader, &entry);
        if (status == ARCHIVE_EOF)
            break;
        if (status != ARCHIVE_OK)
            return failure(reader);
        const bool raw = archive_format(reader) == ARCHIVE_FORMAT_RAW;
        if (raw && archive_filter_code(reader, 0) == ARCHIVE_FILTER_NONE)
            return QObject::tr("Invalid compressed file.");
        const auto name = raw ? baseName(path) : memberPath(QString::fromUtf8(archive_entry_pathname_utf8(entry)));
        const auto type = archive_entry_filetype(entry);
        if (name == "." && type == AE_IFDIR)
            continue;
        if (name.isEmpty() || name == "." ||
            (type != AE_IFDIR && type != AE_IFREG && type != AE_IFLNK && !archive_entry_hardlink(entry)))
            return unsafePath();
        const bool encrypted = archive_entry_is_encrypted(entry);
        if (listing) {
            task.member(name);
            Item item{name, type == AE_IFDIR, archive_entry_size_is_set(entry) ? archive_entry_size(entry) : -1,
                      archive_entry_mtime(entry), encrypted};
            item.link = type == AE_IFLNK || archive_entry_hardlink(entry);
            listing->items.append(item);
            listing->encrypted |= encrypted;
            continue;
        }
        if (!selected(name, members, &remaining))
            continue;
        task.member(name);
        if (encrypted && change.passphrase.isEmpty())
            return task.passwordError();
        if (disk) {
            const auto error = disk->begin(entry, name);
            if (!error.isEmpty())
                return error;
        }
        while (!task.canceled()) {
            const void *buffer;
            size_t count;
            la_int64_t offset;
            const int result = archive_read_data_block(reader, &buffer, &count, &offset);
            if (result == ARCHIVE_EOF)
                break;
            if (result != ARCHIVE_OK)
                return encrypted ? task.passwordError() : failure(reader);
            if (disk) {
                const auto error = disk->write(buffer, count, offset);
                if (!error.isEmpty())
                    return error;
            }
            if (size > 0)
                task.report(archive_filter_bytes(reader, -1), size);
        }
        if (disk) {
            const auto error = disk->finish();
            if (!error.isEmpty())
                return error;
        }
    }
    if (!listing && !remaining.isEmpty())
        return QObject::tr("This item has changed since the operation.");
    return archive_read_close(reader) == ARCHIVE_OK ? QString() : failure(reader);
}
}

bool openRegular(QFile &file, const QString &path, const struct stat *expected) {
    file.close();
    const int fd = ::open(QFile::encodeName(path), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0)
        return false;
    struct stat info;
    if (::fstat(fd, &info) == 0 && S_ISREG(info.st_mode) && (!expected || matches(info, *expected))
        && file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle))
        return true;
    ::close(fd);
    return false;
}

QString unsafePath() {
    return QObject::tr("The archive contains an unsafe path or unsupported file type.");
}

QString memberPath(const QString &name) {
    if (name.isEmpty() || name.startsWith('/') || name.startsWith('\\') || name.contains(QChar::Null)
        || (name.size() > 1 && name[1] == ':') || name.split('/').contains(".."))
        return {};
    return QDir::cleanPath(name);
}

bool selected(const QString &name, const QSet<QString> &members, QSet<QString> *remaining) {
    if (members.isEmpty())
        return true;
    bool included = false;
    for (auto length = name.size(); length > 0; length = name.lastIndexOf('/', length - 1)) {
        const auto prefix = name.left(length);
        if (members.contains(prefix)) {
            included = true;
            if (remaining)
                remaining->remove(prefix);
        }
    }
    return included;
}

Disk::Disk(const QString &folder) : root(folder) {
    archive_write_disk_set_options(writer.get(), ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_SECURE_SYMLINKS
                                   | ARCHIVE_EXTRACT_SECURE_NODOTDOT | ARCHIVE_EXTRACT_NO_OVERWRITE);
}

QString Disk::begin(archive_entry *entry, const QString &name) {
    if (archive_entry_hardlink(entry)) {
        const auto target = memberPath(QString::fromUtf8(archive_entry_hardlink_utf8(entry)));
        if (target.isEmpty() || target == ".")
            return unsafePath();
        archive_entry_copy_hardlink(entry, QFile::encodeName(root.filePath(target)));
    }
    if (archive_entry_filetype(entry) == AE_IFLNK) {
        const auto target = QString::fromUtf8(archive_entry_symlink_utf8(entry));
        const auto resolved = QDir::cleanPath(QFileInfo(name).path() + "/" + target);
        if (target.isEmpty() || target.startsWith('/') || resolved == ".." || resolved.startsWith("../"))
            return unsafePath();
    }
    archive_entry_copy_pathname(entry, QFile::encodeName(root.filePath(name)));
    return archive_write_header(writer.get(), entry) == ARCHIVE_OK ? QString() : failure(writer.get());
}

QString Disk::write(const void *buffer, size_t size, qint64 offset) {
    return archive_write_data_block(writer.get(), buffer, size, offset) == ARCHIVE_OK ? QString() : failure(writer.get());
}

QString Disk::finish() {
    return archive_write_finish_entry(writer.get()) == ARCHIVE_OK ? QString() : failure(writer.get());
}

QString Disk::close() {
    return archive_write_close(writer.get()) == ARCHIVE_OK ? QString() : failure(writer.get());
}

QStringList formats() {
    QStringList result;
    for (const auto &writer : writers)
        result.append(writer.suffix);
    return result;
}

QStringList extensions() {
    return suffixes;
}

QString patterns() {
    return "*" + suffixes.join(" *");
}

QString suffix(const QString &path) {
    for (const auto &extension : suffixes)
        if (path.endsWith(extension, Qt::CaseInsensitive))
            return extension;
    return {};
}

QString baseName(const QString &path) {
    auto file = QFileInfo(path).fileName();
    file.chop(suffix(file).size());
    return Files::validName(file) ? file : QObject::tr("Archive");
}

QString volumeName(const QString &path, int index) {
    return path + "." + QString::number(index).rightJustified(3, '0');
}

bool supportsEncryption(const QString &extension) {
    return extension == ".zip" || extension == ".7z";
}

QString passwordError(const QByteArray &passphrase) {
    if (passphrase.contains('\0') || passphrase.contains('\n') || passphrase.contains('\r'))
        return QObject::tr("Passwords cannot contain line breaks or null characters.");
    return {};
}

QString Task::passwordError() {
    passwordRequired = true;
    return QObject::tr("Incorrect password or damaged archive.");
}

Listing list(const QString &path, const std::atomic_bool *stop, const QByteArray &passphrase) {
    Listing result;
    Files::Change change{Files::Action::TestArchive, path, {}};
    change.passphrase = passphrase;
    Task task{stop};
    result.error = read(change, &result, nullptr, task);
    return result;
}

QString create(const Files::Change &change, const QString &output, Task &task) {
    task.volumes = 0;
    const auto extension = suffix(change.to);
    const auto format = std::find_if(writers.cbegin(), writers.cend(), [&](const Format &writer) {
        return writer.suffix == extension;
    });
    if (format == writers.cend() || change.members.isEmpty() || change.archive.volumeSize < 0
        || (change.archive.volumeSize && (extension != ".7z" || change.archive.volumeSize < 1024)))
        return QObject::tr("Invalid destination.");
    const int level = change.compressionLevel;
    if (level < -1 || level > 9 || (level == 0 && extension.startsWith(".tar.")) || (level > 0 && extension == ".tar"))
        return QObject::tr("Invalid compression level.");
    const bool encrypt = !change.passphrase.isEmpty();
    if ((encrypt && !supportsEncryption(extension))
        || (change.archive.encryptNames && (!encrypt || extension != ".7z")))
        return QObject::tr("Password protection is available for ZIP and 7z.");
    if (const auto error = passwordError(change.passphrase); !error.isEmpty())
        return error;
    QList<Source> sources;
    if (const auto error = collect(change, sources, task); !error.isEmpty() || task.canceled())
        return error;
    const auto error = extension == ".7z" ? writeSeven(change, sources, output, task)
                                         : pack(change, sources, *format, output, task);
    if (!error.isEmpty() || task.canceled())
        return error;

    if (encrypt) {
        const auto contents = list(task.volumes ? volumeName(output, 1) : output, task.stop, change.passphrase);
        if (!contents.error.isEmpty() || task.canceled())
            return contents.error;
        bool encrypted = false;
        for (const auto &item : contents.items) {
            if (!item.directory && !item.link && item.size > 0) {
                if (!item.encrypted)
                    return QObject::tr("Could not encrypt the archive.");
                encrypted = true;
            }
        }
        if (!encrypted)
            return QObject::tr("Select at least one non-empty file to encrypt.");
        if (change.archive.encryptNames && !contents.encryptedNames)
            return QObject::tr("Could not encrypt the archive.");
    }
    return checkSources(sources, task);
}

QString extract(const Files::Change &change, const QString &folder, Task &task) {
    if (const auto error = passwordError(change.passphrase); !error.isEmpty())
        return error;
    const auto base = QDir(folder).canonicalPath();
    if (base.isEmpty())
        return QObject::tr("Invalid destination.");
    Disk disk(base);
    const auto error = read(change, nullptr, &disk, task);
    return error.isEmpty() && !task.canceled() ? disk.close() : error;
}

QString test(const Files::Change &change, Task &task) {
    return read(change, nullptr, nullptr, task);
}

namespace {
QString planEdit(const Files::Change &change, const Listing &contents, const QList<Source> &sources,
                 QList<Existing> &kept, QSet<QString> &protectedFiles, Task &task) {
    const auto &from = change.archive.renameFrom;
    const auto &name = change.archive.renameTo;
    const auto to = from.left(from.lastIndexOf('/') + 1) + name;
    if (!from.isEmpty() && (from == "." || memberPath(from) != from || !Files::validName(name)
                            || memberPath(to) != to))
        return unsafePath();
    const QSet<QString> remove(change.archive.remove.cbegin(), change.archive.remove.cend());
    for (const auto &path : remove)
        if (path.isEmpty() || path == "." || memberPath(path) != path)
            return unsafePath();

    const bool merge = change.archive.conflict == Files::Conflict::ReplaceFiles;
    QSet<QString> addedFiles, addedFolders;
    for (const auto &source : sources) {
        if (S_ISDIR(source.info.st_mode))
            addedFolders.insert(source.name);
        else
            addedFiles.insert(source.name);
        if (contents.encrypted && S_ISREG(source.info.st_mode) && source.info.st_size > 0)
            protectedFiles.insert(source.name);
    }

    // A ZIP directory may have no record of its own. Match complete path
    // components so renaming "photos" also handles "photos/2026/a.jpg".
    QSet<QString> remaining = remove;
    bool renamed = false;
    for (qsizetype index = 0; index < contents.items.size(); ++index) {
        if (task.canceled())
            return {};
        const auto &item = contents.items.at(index);
        const auto &path = item.path;
        if (!from.isEmpty() && (path == to || path.startsWith(to + "/")))
            return QObject::tr("An item with that name already exists.");
        if (!remove.isEmpty() && selected(path, remove, &remaining))
            continue;
        Existing entry{quint32(index), {}};
        if (!from.isEmpty() && (path == from || path.startsWith(from + "/"))) {
            entry.newPath = to + path.mid(from.size());
            renamed = true;
        }
        const auto &target = entry.newPath.isEmpty() ? path : entry.newPath;
        // A file cannot replace an implicit parent directory. When merging,
        // retain archive-only children even if their directory is being added.
        if (!addedFiles.isEmpty() && selected(target, addedFiles)) {
            if (!merge || item.directory || !addedFiles.contains(target))
                return QObject::tr("Multiple items have the name %1.").arg(target);
            continue;
        }
        if (addedFolders.contains(target)) {
            if (!merge || !item.directory)
                return QObject::tr("Multiple items have the name %1.").arg(target);
            continue;
        }
        if (!merge && !addedFolders.isEmpty() && selected(target, addedFolders))
            return QObject::tr("Multiple items have the name %1.").arg(target);
        if (item.encrypted && !item.directory && !item.link && item.size > 0)
            protectedFiles.insert(target);
        kept.append(entry);
    }
    if (!remaining.isEmpty() || (!from.isEmpty() && !renamed))
        return QObject::tr("This item has changed since the operation.");
    if (kept.isEmpty() && change.members.isEmpty())
        return QObject::tr("Keep at least one item in the archive.");
    return {};
}

QString writeEdit(const Files::Change &change, const Format &format, const Listing &contents,
                  const QList<Source> &sources, const QList<Existing> &kept, const QString &output, Task &task) {
    // The SDK accepts only short ASCII passwords for writing new ZIP data.
    const bool zipFallback = format.suffix == ".zip" && !sources.isEmpty()
        && (change.passphrase.size() > 99 || std::any_of(change.passphrase.cbegin(), change.passphrase.cend(),
            [](unsigned char ch) { return ch < 32 || ch > 126; }));
    if (supportsEncryption(format.suffix) && !zipFallback)
        return writeSeven(change, sources, output, task, kept);

    QHash<QString, QString> paths;
    qint64 size = 0;
    for (const auto &entry : kept) {
        const auto &item = contents.items.at(entry.index);
        paths.insert(item.path, entry.newPath.isEmpty() ? item.path : entry.newPath);
        if (item.size > 0 && item.size <= INT64_MAX - size)
            size += item.size;
    }
    return pack(change, sources, format, output, task, paths, size);
}

QString edit(const Files::Change &change, const Format &format, const Listing &contents,
             const QString &output, Task &task) {
    Files::Change request = change;
    request.to = change.from;
    request.archive.encryptNames = contents.encryptedNames;
    if (!contents.encrypted)
        request.passphrase.clear();
    QList<Source> sources;
    if (const auto error = collect(request, sources, task); !error.isEmpty() || task.canceled())
        return error;

    QList<Existing> kept;
    QSet<QString> protectedFiles;
    const auto planned = planEdit(request, contents, sources, kept, protectedFiles, task);
    if (!planned.isEmpty() || task.canceled())
        return planned;
    const auto error = writeEdit(request, format, contents, sources, kept, output, task);
    if (!error.isEmpty() || task.canceled())
        return error;
    if (contents.encrypted) {
        const auto updated = list(output, task.stop, request.passphrase);
        if (!updated.error.isEmpty() || task.canceled())
            return updated.error;
        if (contents.encryptedNames && !updated.encryptedNames)
            return QObject::tr("Could not encrypt the archive.");
        for (const auto &item : updated.items)
            if (item.encrypted)
                protectedFiles.remove(item.path);
        if (!protectedFiles.isEmpty())
            return QObject::tr("Could not encrypt the archive.");
    }
    return checkSources(sources, task);
}
}

QString update(const Files::Change &change, const QString &output, Task &task) {
    const auto extension = suffix(change.from);
    const auto format = std::find_if(writers.cbegin(), writers.cend(), [&](const Format &writer) {
        return writer.suffix == extension;
    });
    if (format == writers.cend() || QFileInfo(change.from).isSymLink() || change.archive.volumeSize
        || (change.members.isEmpty() && change.archive.remove.isEmpty() && change.archive.renameFrom.isEmpty()))
        return QObject::tr("Invalid destination.");
    if (const auto error = passwordError(change.passphrase); !error.isEmpty())
        return error;
    task.begin(Phase::Scanning);
    Listing contents;
    contents.error = read(change, &contents, nullptr, task);
    if (task.canceled())
        return {};
    if (contents.encrypted && (change.passphrase.isEmpty() || !contents.error.isEmpty()))
        return task.passwordError();
    if (!contents.error.isEmpty())
        return contents.error;

    QSet<QString> names;
    for (const auto &item : contents.items) {
        if (names.contains(item.path))
            return QObject::tr("Multiple items have the name %1.").arg(item.path);
        names.insert(item.path);
    }
    for (const auto &path : change.members)
        if (Files::identity(path) == change.expected)
            return QObject::tr("Invalid destination.");

    if (contents.encrypted && !contents.encryptedNames) {
        task.begin(Phase::Checking);
        // Authenticate the original even when deleting its only encrypted file.
        Files::Change check{Files::Action::TestArchive, change.from, {}};
        check.passphrase = change.passphrase;
        if (const auto error = test(check, task); !error.isEmpty() || task.canceled())
            return error;
    }
    const auto error = edit(change, *format, contents, output, task);
    if (!error.isEmpty() || task.canceled())
        return error;
    if (Files::identity(change.from) != change.expected)
        return QObject::tr("This item has changed since the operation.");
    struct stat original;
    if (::stat(QFile::encodeName(change.from), &original) != 0
        || ::chmod(QFile::encodeName(output), original.st_mode & 0777) != 0)
        return QString::fromLocal8Bit(strerror(errno));
    return {};
}
}
