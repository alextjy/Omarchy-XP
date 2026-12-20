#include "operations.h"
#include "archives.h"
#include "catalog.h"

#include <QDir>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QUrl>
#include <fcntl.h>
#include <optional>
#include <sys/stat.h>
#include <unistd.h>

namespace Files {
// Look up the actual Linux mount, even if a dead FUSE server no longer answers stat().
Mounts mountTable() {
    QFile file("/proc/self/mountinfo");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    Mounts result;
    for (const auto &line : file.readAll().split('\n')) {
        const auto fields = line.split(' ');
        const auto split = fields.indexOf("-", 6);
        if (split < 6 || split + 3 >= fields.size())
            continue;
        auto path = fields.at(4);
        path.replace("\\040", " ").replace("\\011", "\t").replace("\\012", "\n").replace("\\134", "\\");
        const auto point = QFile::decodeName(path);
        // Stacked mounts are ambiguous. Never unmount the upper one on behalf of the lower one.
        if (result.contains(point))
            result[point] = {-1, {}, {}, false};
        else
            result.insert(point, {fields.at(0).toInt(), fields.at(split + 1), fields.at(split + 2),
                                  fields.at(5).split(',').contains("ro")});
    }
    return result;
}

CopyDirectory::CopyDirectory(const QString &path)
    : descriptor(::open(QFile::encodeName(path), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)) {}

CopyDirectory::~CopyDirectory() {
    if (descriptor >= 0)
        ::close(descriptor);
}

QString CopyDirectory::path() const {
    return descriptor < 0 ? QString() : QString("/proc/self/fd/%1").arg(descriptor);
}

bool CopyDirectory::matches(const QString &folder) const {
    // The name can stay the same while a mount is replaced or detached.
    struct stat pinned, current;
    return descriptor >= 0 && ::fstat(descriptor, &pinned) == 0
        && ::lstat(QFile::encodeName(folder), &current) == 0
        && pinned.st_dev == current.st_dev && pinned.st_ino == current.st_ino;
}

bool exists(const QString &path) {
    const QFileInfo info(path);
    return info.exists() || info.isSymLink();
}

bool validName(const QString &name) {
    return !name.isEmpty() && name != "." && name != ".." && !name.contains('/') && !name.contains(QChar::Null);
}

static QString nextName(const QString &path, const auto &reserved) {
    const QFileInfo file(path);
    QString stem = file.fileName();
    QString suffix;
    if (!file.isDir() && !file.completeBaseName().isEmpty() && !file.suffix().isEmpty()) {
        const auto extension = Archives::suffix(stem);
        suffix = stem.right(extension.isEmpty() ? file.suffix().size() + 1 : extension.size());
        stem.chop(suffix.size());
    }
    QString candidate = path;
    for (int n = 2; exists(candidate) || reserved.contains(candidate); ++n)
        candidate = file.dir().filePath(stem + " (" + QString::number(n) + ")" + suffix);
    return candidate;
}

QString availableName(const QString &path, const QStringList &reserved) {
    return nextName(path, reserved);
}

QByteArray identity(const QString &path) {
    struct stat st;
    if (::lstat(QFile::encodeName(path), &st) != 0)
        return {};
    return QByteArray::number(qulonglong(st.st_dev)) + '/' + QByteArray::number(qulonglong(st.st_ino))
           + '/' + QByteArray::number(qlonglong(st.st_ctim.tv_sec)) + '/'
           + QByteArray::number(qlonglong(st.st_ctim.tv_nsec));
}

static QString runProcess(const QString &program, const QStringList &arguments, const std::atomic_bool *stop,
                          const std::function<void()> &poll = {}, const QString &workingDirectory = {}) {
    QProcess process;
    if (!workingDirectory.isEmpty())
        process.setWorkingDirectory(workingDirectory);
    process.start(program, arguments);
    if (!process.waitForStarted())
        return process.errorString();
    while (process.state() != QProcess::NotRunning) {
        if (stop && stop->load()) {
            process.kill();
            process.waitForFinished();
            return {};
        }
        if (!process.waitForFinished(stop || poll ? 100 : -1) && poll)
            poll();
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QString error = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
        return error.isEmpty() ? QObject::tr("Operation failed.") : error;
    }
    return {};
}

QString external(const QString &program, const QStringList &arguments, const std::atomic_bool *stop) {
    return runProcess(program, arguments, stop);
}

static QString move(const QString &from, const QString &to) {
    if (::renameat2(AT_FDCWD, QFile::encodeName(from), AT_FDCWD, QFile::encodeName(to), RENAME_NOREPLACE) == 0)
        return {};
    if (errno != EXDEV)
        return QString::fromLocal8Bit(strerror(errno));
    // GNU mv preserves links and extended attributes between filesystems.
    return external("mv", {"-T", "--update=none-fail", "--", from, to});
}

using Archives::Progress;

static QString execute(const Change &change, Result &result, const std::atomic_bool *stop = nullptr,
                       const Progress &copied = {});

// An atomic exchange leaves the original inside the staging folder. Point
// the Recycle Bin back to its real location, including on removable volumes.
static QString setRestorePath(const QString &trashed, const QString &target) {
    QFile metadata(trashInfo(trashed));
    if (!metadata.open(QIODevice::ReadOnly))
        return metadata.errorString();
    auto lines = metadata.readAll().split('\n');
    metadata.close();
    for (auto &line : lines) {
        if (!line.startsWith("Path="))
            continue;
        auto path = target;
        if (!QDir::isAbsolutePath(QUrl::fromPercentEncoding(line.mid(5))))
            path = QDir(QStorageInfo(trashed).rootPath()).relativeFilePath(target);
        line = "Path=" + QUrl::toPercentEncoding(path, "/");
        QSaveFile saved(metadata.fileName());
        const auto bytes = lines.join('\n');
        if (!saved.open(QIODevice::WriteOnly) || saved.write(bytes) != bytes.size() || !saved.commit())
            return saved.errorString();
        return {};
    }
    return QObject::tr("Operation failed.");
}

static QString replaceArchiveFile(const QString &source, const QString &target, const QByteArray &expected,
                                  QTemporaryDir &staging, Result &result) {
    if (identity(target) != expected)
        return QObject::tr("This item has changed since the operation.");
    const auto swap = [&] {
        return ::renameat2(AT_FDCWD, QFile::encodeName(source), AT_FDCWD, QFile::encodeName(target),
                           RENAME_EXCHANGE) == 0;
    };
    const bool exchanged = swap();
    if (!exchanged && errno != ENOSYS && errno != EOPNOTSUPP && errno != EINVAL)
        return QString::fromLocal8Bit(strerror(errno));

    const auto installed = exchanged ? identity(target) : QByteArray();
    const auto before = result.undo.size();
    const auto old = exchanged ? source : target;
    auto error = execute({Action::Trash, old, {}, exchanged ? identity(old) : expected}, result);
    if (error.isEmpty() && result.undo.size() == before)
        error = QObject::tr("This item has changed since the operation.");
    if (error.isEmpty()) {
        auto &restore = result.undo.first();
        restore.to = target;
        restore.previous = expected;
        error = exchanged ? setRestorePath(restore.from, target) : move(source, target);
        if (error.isEmpty())
            return {};
        Result rollback;
        restore.to = old;
        if (!execute(restore, rollback).isEmpty()) {
            restore.to = target;
            return error;
        }
        result.undo.removeFirst();
    }
    if (exchanged && (installed.isEmpty() || installed != identity(target) || !swap())) {
        // Keep the original accessible if another process changed the target.
        staging.setAutoRemove(false);
        return error + "\n" + source;
    }
    return error;
}

static QString archive(const Change &change, Result &result, Archives::Task &task) {
    if (change.action == Action::TestArchive) {
        const auto error = Archives::test(change, task);
        return task.canceled() ? QString() : error;
    }
    const bool here = change.action == Action::ExtractHere;
    const bool editing = change.action == Action::UpdateArchive;
    const auto destination = editing ? change.from : change.to;
    const QDir parent = here ? QDir(destination) : QFileInfo(destination).dir();
    QTemporaryDir staging(parent.filePath(".luna-archive-XXXXXX"));
    if (!staging.isValid())
        return staging.errorString();
    const auto stagedName = change.archive.volumeSize ? QStringLiteral("item.7z") : QStringLiteral("item");
    const auto item = staging.filePath(editing ? QFileInfo(destination).fileName() : stagedName);
    QString error;
    if (change.action == Action::Compress) {
        if (change.archive.volumeSize && exists(Archives::volumeName(destination, 1)))
            return QObject::tr("An item with that name already exists.");
        error = Archives::create(change, item, task);
    } else if (editing) {
        if (change.expected.isEmpty())
            return QObject::tr("This item has changed since the operation.");
        error = Archives::update(change, item, task);
    } else {
        if (!QDir().mkdir(item))
            return QObject::tr("Cannot create the folder.");
        error = Archives::extract(change, item, task);
    }
    if (task.canceled())
        return {};
    if (!error.isEmpty())
        return error;

    const int parts = task.volumes;
    if (parts) {
        // A stale trailing part would be picked up by readers of the new set.
        for (int index = 1; index <= parts + 1; ++index)
            if (exists(Archives::volumeName(destination, index)))
                return QObject::tr("An item with that name already exists.");
    }

    // Test the actual volumes through the same reader as opening the first part.
    if (editing || (change.action == Action::Compress && change.archive.verify)) {
        task.begin(ArchivePhase::Verifying);
        Change check{Action::TestArchive, parts ? Archives::volumeName(item, 1) : item, {}};
        check.passphrase = change.passphrase;
        error = Archives::test(check, task);
        if (task.canceled() || !error.isEmpty())
            return task.canceled() ? QString() : error;
    }

    task.begin(ArchivePhase::Saving);
    if (task.canceled())
        return {};
    // Undo only this archive's publications on a late name collision or
    // cancellation. Never take a file back if another process has changed it.
    const auto first = result.created.size();
    const auto previousUndo = result.undo.size();
    QStringList published;
    const auto rollback = [&] {
        while (!published.isEmpty() && result.undo.size() > previousUndo) {
            const auto &target = result.created.last();
            const auto &undo = result.undo.first();
            if (undo.action != Action::Trash || undo.from != target || identity(target) != undo.expected
                || !move(target, published.last()).isEmpty())
                break;
            result.undo.removeFirst();
            if (result.undo.size() > previousUndo && result.undo.first().action == Action::Restore
                && result.undo.first().to == target) {
                Result restored;
                if (!execute(result.undo.first(), restored).isEmpty()) {
                    result.created.removeLast();
                    break;
                }
                result.undo.removeFirst();
            }
            result.created.removeLast();
            published.removeLast();
        }
    };
    const auto publish = [&](const QString &source, const QString &target, const QByteArray &replace = {}) -> QString {
        const auto error = replace.isEmpty() ? move(source, target)
                                             : replaceArchiveFile(source, target, replace, staging, result);
        if (!error.isEmpty()) {
            rollback();
            return error;
        }
        published.append(source);
        result.created.append(target);
        const auto stamp = identity(target);
        if (!stamp.isEmpty())
            result.undo.prepend({Action::Trash, target, {}, stamp});
        return {};
    };
    if (parts) {
        // Publish the first (openable) part last.
        for (int index = parts; index > 0; --index) {
            task.member(QFileInfo(Archives::volumeName(destination, index)).fileName());
            if (task.canceled()) {
                rollback();
                return {};
            }
            error = publish(Archives::volumeName(item, index), Archives::volumeName(destination, index));
            if (!error.isEmpty())
                return error;
        }
        std::reverse(result.created.begin() + first, result.created.end());
        return {};
    }
    if (!here)
        return publish(item, destination, editing ? change.expected : QByteArray());

    const QDir unpacked(item);
    const auto items = unpacked.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    QSet<QString> reserved;
    for (const auto &name : items)
        reserved.insert(parent.filePath(name));
    const auto original = identity(change.from);
    for (const auto &name : items) {
        task.member(name);
        if (task.canceled()) {
            rollback();
            return {};
        }
        const auto source = unpacked.filePath(name);
        auto target = parent.filePath(name);
        QByteArray replace;
        if (exists(target)) {
            if (change.archive.conflict == Conflict::Skip)
                continue;
            const QFileInfo existing(target), incoming(source);
            const auto stamp = identity(target);
            if (change.archive.conflict == Conflict::ReplaceFiles && existing.isFile()
                && !existing.isSymLink() && incoming.isFile() && !incoming.isSymLink()
                && stamp != original)
                replace = stamp;
            else
                target = nextName(target, reserved);
        }
        error = publish(source, target, replace);
        if (!error.isEmpty())
            return error;
    }
    return {};
}

static QString execute(const Change &change, Result &result, const std::atomic_bool *stop,
                       const Progress &copied) {
    const auto action = change.action;
    const auto &from = change.from;
    auto to = change.to;
    if (change.directory) {
        if (action != Action::Copy || !change.replace.isEmpty()
            || !change.directory->matches(QFileInfo(to).absolutePath()))
            return QObject::tr("Invalid destination.");
        to = QDir(change.directory->path()).filePath(QFileInfo(to).fileName());
    }
    const auto &expected = change.expected;
    const auto &previous = change.previous;
    const auto &replace = change.replace;
    QByteArray sourceStamp;
    if (!from.isEmpty()) {
        if (!QDir::isAbsolutePath(from) || !validName(QFileInfo(from).fileName()) || !exists(from))
            return QObject::tr("The source no longer exists.");
        if (action == Action::Move || action == Action::Trash || change.directory || !expected.isEmpty())
            sourceStamp = identity(from);
        if (!expected.isEmpty() && sourceStamp != expected)
            return QObject::tr("This item has changed since the operation.");
    }
    if (action == Action::ExtractHere) {
        if (!QDir::isAbsolutePath(to) || !QFileInfo(to).isDir())
            return QObject::tr("Invalid destination.");
    } else if (!to.isEmpty()) {
        const QFileInfo target(to);
        if (!QDir::isAbsolutePath(to) || !validName(target.fileName()) || !target.dir().exists())
            return QObject::tr("Invalid destination.");
        if (replace.isEmpty() && exists(to))
            return QObject::tr("An item with that name already exists.");
        if (!from.isEmpty() && QFileInfo(from).isDir() && !QFileInfo(from).isSymLink() && action != Action::Link) {
            const QString source = QFileInfo(from).canonicalFilePath();
            const QString parent = target.dir().canonicalPath();
            if (source.isEmpty() || parent == source || parent.startsWith(source + "/"))
                return QObject::tr("A folder cannot be copied or moved into itself.");
        }
    }

    if (!replace.isEmpty() && ((action != Action::Copy && action != Action::Move)
        || replace == identity(from) || QFileInfo(to).isDir() || replace != identity(to)))
        return QObject::tr("This item has changed since the operation.");

    // Keep the destination intact until the copy is ready to publish. A
    // cancelled copy only removes its private staging directory.
    std::optional<QTemporaryDir> staging;
    QString source = from;
    if (action == Action::Copy) {
        staging.emplace(QFileInfo(to).path() + "/.luna-copy-XXXXXX");
        if (!staging->isValid())
            return staging->errorString();
        source = staging->filePath("item");
        const QFileInfo original(from);
        const auto total = !original.isSymLink() && original.isFile() ? original.size() : 0;
        // chdir happens before exec closes the directory descriptor.
        const auto workingDirectory = change.directory ? staging->path() : QString();
        const auto error = runProcess("cp", {"-a", "--", from, change.directory ? "item" : source}, stop, [&] {
            if (copied && total > 0)
                copied(QFileInfo(source).size(), total, ArchivePhase::Processing, {});
        }, workingDirectory);
        if (!error.isEmpty() || (stop && stop->load()))
            return error;
        if (change.directory && (identity(from) != sourceStamp
                                 || !change.directory->matches(QFileInfo(change.to).absolutePath())))
            return QObject::tr("This item has changed since the operation.");
    }

    if (!replace.isEmpty()) {
        // Recheck the original identity at commit time. From here through
        // publication or rollback, cancellation waits for the next item.
        const int before = result.undo.size();
        const auto backup = execute({Action::Trash, to, {}, replace}, result);
        if (!backup.isEmpty())
            return backup;
        if (result.undo.size() == before)
            return QObject::tr("This item has changed since the operation.");
    }
    QString error;
    QString destination = to;
    Action reverse = Action::Trash;
    switch (action) {
    case Action::NewFolder:
        if (!QDir().mkdir(to))
            return QObject::tr("Cannot create the folder.");
        break;
    case Action::NewFile: {
        QFile file(to);
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            return file.errorString();
        break;
    }
    case Action::Copy:
        error = move(source, to);
        destination = change.to;
        break;
    case Action::Compress:
    case Action::Extract:
    case Action::ExtractHere:
    case Action::UpdateArchive:
    case Action::TestArchive: {
        Archives::Task task{stop, copied};
        const auto error = archive(change, result, task);
        result.passwordRequired = task.passwordRequired;
        return error;
    }
    case Action::Link:
        if (::symlink(QFile::encodeName(from), QFile::encodeName(to)) != 0)
            return QString::fromLocal8Bit(strerror(errno));
        break;
    case Action::Move:
    case Action::Restore:
        error = move(from, to);
        reverse = action == Action::Move ? Action::Move : Action::Trash;
        break;
    case Action::Trash: {
        const auto home = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        if (!QDir().mkpath(home))
            return QObject::tr("Cannot open %1.").arg(home);
        QFile file(from);
        if (!file.moveToTrash())
            return file.errorString();
        destination = file.fileName();
        reverse = Action::Restore;
        break;
    }
    case Action::Erase:
        error = external("rm", {"-r", "--", from});
        break;
    }
    if (!error.isEmpty()) {
        if (!replace.isEmpty()) {
            Result rollback;
            if (execute(result.undo.first(), rollback).isEmpty())
                result.undo.removeFirst();
        }
        return error;
    }
    if (action == Action::Restore || (action == Action::Erase && QFileInfo(from).dir().dirName() == "files"
                                     && trashFolders().contains(QFileInfo(from).path())))
        QFile::remove(trashInfo(from));
    if (!to.isEmpty())
        result.created.append(change.to);
    if (!destination.isEmpty()) {
        const QByteArray stamp = identity(change.directory ? to : destination);
        if (!stamp.isEmpty()) {
            if (!previous.isEmpty() && !to.isEmpty())
                result.restored.insert(previous, stamp);
            const auto target = reverse == Action::Trash ? QString() : from;
            result.undo.prepend({reverse, destination, target, stamp, {}, {}, sourceStamp});
        }
    }
    return {};
}

Result apply(const QList<Change> &changes, QPromise<Result> *progress, const std::atomic_bool *stop,
             ArchiveActivity *activity) {
    Result result;
    // Each item has an equal share. Reserve the last tick for publication.
    const int ticks = qMin<qsizetype>(1000, INT_MAX / qMax<qsizetype>(1, changes.size()));
    if (progress)
        progress->setProgressRange(0, changes.size() * ticks);
    for (const auto &change : changes) {
        if (stop && stop->load())
            break;
        const QString path = change.from.isEmpty() || change.action == Action::Compress ? change.to : change.from;
        const auto published = result.created.size();
        std::atomic_bool checked = false;
        const bool verify = change.action == Action::UpdateArchive || change.archive.verify;
        const auto report = [&](qint64 bytes, qint64 total, ArchivePhase phase, const QString &name) {
            if (progress && change.isArchive())
                progress->suspendIfRequested();
            if (phase == ArchivePhase::Checking)
                checked = true;
            if (activity && change.isArchive()) {
                QMutexLocker guard(&activity->mutex);
                if (activity->item != result.completed || activity->phase != phase) {
                    activity->item = result.completed;
                    activity->phase = phase;
                    activity->done = activity->total = 0;
                    activity->member.clear();
                }
                if (!name.isEmpty())
                    activity->member = name;
                if (total > 0) {
                    activity->done = qBound<qint64>(0, bytes, total);
                    activity->total = total;
                }
            }
            if (!progress || bytes <= 0 || total <= 0 || ticks <= 1)
                return;
            const int initialCheck = checked.load() ? 1 : 0;
            const int phases = 1 + initialCheck + int(verify);
            const int done = phase == ArchivePhase::Checking ? 0 : initialCheck + int(phase == ArchivePhase::Verifying);
            const double fraction = (done + qMin(1.0, double(bytes) / total)) / phases;
            const int partial = qBound(1, int(ticks * fraction), ticks - 1);
            const int value = result.completed * ticks + partial;
            if (activity && change.isArchive())
                progress->setProgressValue(value);
            else
                progress->setProgressValueAndText(value, prettySize(bytes) + " / " + prettySize(total));
        };
        const auto error = execute(change, result, stop, progress || activity ? Progress(report) : Progress());
        if (stop && stop->load() && (change.isArchive() || change.action == Action::Copy)
            && result.created.size() == published && error.isEmpty())
            break;
        if (!error.isEmpty()) {
            result.error = path + "\n\n" + error;
            break;
        }
        ++result.completed;
        if (progress)
            progress->setProgressValueAndText(result.completed * ticks, {});
    }
    return result;
}
}
