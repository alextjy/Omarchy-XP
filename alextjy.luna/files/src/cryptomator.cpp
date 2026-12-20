#include "cryptomator.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QProcess>
#include <QSaveFile>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QUrl>
#include <QUuid>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/pidfd.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Cryptomator {
namespace {
bool regularFile(const QString &path) {
    const QFileInfo file(path);
    return !file.isSymLink() && file.isFile();
}
}

QString vaultFile(const QString &path) {
    if (path.isEmpty())
        return {};
    const QFileInfo input(path);
    if (!input.isDir() && !markers.contains(input.fileName()))
        return {};
    if (!input.isDir() && !regularFile(path))
        return {};
    const auto folder = input.isDir() ? input.canonicalFilePath() : input.canonicalPath();
    if (!folder.isEmpty()) {
        for (const auto &name : markers) {
            const auto marker = QDir(folder).filePath(name);
            if (regularFile(marker))
                return marker;
        }
    }
    return {};
}

namespace {
QString busyMessage() {
    return QObject::tr("Another vault operation is in progress. Try again shortly.");
}

QString mountChanged() {
    return QObject::tr("The vault mount changed. Refresh and try again.");
}

QString runtimePath(bool create = false) {
    const auto root = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (root.isEmpty())
        return {};
    const auto path = root + "/alextjy.luna-cryptomator";
    const auto encoded = QFile::encodeName(path);
    struct stat st;
    if ((create && ::mkdir(encoded, 0700) && errno != EEXIST) || ::lstat(encoded, &st) || !S_ISDIR(st.st_mode)
        || st.st_uid != ::geteuid() || (st.st_mode & 0077))
        return {};
    return path;
}

bool containsPath(const QString &folder, const QString &path) {
    return folder == "/" || folder == path || path.startsWith(folder + '/');
}

QString checkSources(const Files::MountedDestination &target, const QString &vault, const QString &point) {
    for (qsizetype i = 0; i < target.sources.size(); ++i) {
        const auto &path = target.sources.at(i);
        if (target.identities.value(i).isEmpty() || target.identities.at(i) != Files::identity(path))
            return QObject::tr("This item has changed since the operation.");
        const auto source = QFileInfo(path).canonicalFilePath();
        if (!source.isEmpty() && (containsPath(source, vault) || containsPath(vault, source)
            || (!point.isEmpty() && (containsPath(source, point) || containsPath(point, source)))))
            return QObject::tr("Choose files outside the vault and its mount folder.");
    }
    return {};
}

using Files::Mount;
using Files::Mounts;
using Files::mountTable;

QString provider(Backend backend) {
    switch (backend) {
    case Backend::Fuse: return "org.cryptomator.frontend.fuse.mount.LinuxFuseMountProvider";
    case Backend::Gio: return "org.cryptomator.frontend.webdav.mount.LinuxGioMounter";
    case Backend::WebDav: return "org.cryptomator.frontend.webdav.mount.FallbackMounter";
    }
    return {};
}

QByteArray procFile(int pid, const QString &name) {
    QFile file(QString("/proc/%1/").arg(pid) + name);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QByteArray startTime(int pid) {
    const auto stat = procFile(pid, "stat");
    // The process name (field 2) may itself contain spaces and parentheses.
    return stat.mid(stat.lastIndexOf(')') + 2).split(' ').value(19);
}

struct Record : Session {
    int pid = 0;
    QByteArray started;
    int mountId = 0;

    bool running() const {
        if (pid <= 1 || started.isEmpty() || started != startTime(pid))
            return false;
        const auto args = procFile(pid, "cmdline").split('\0');
        return args.contains("unlock") && args.contains("--password:stdin")
            && args.contains("--mounter=" + provider(backend).toUtf8()) && args.contains(vault.toUtf8())
            && (backend != Backend::Fuse || (args.contains("--mountOption=-ofsname=" + source())
                && args.contains("--mountPoint=" + point.toUtf8())));
    }

    bool owns(const Mount &mount) const {
        return mount.id > 0 && (!mountId || mount.id == mountId) && mount.source == source()
            && (mount.type == "fuse" || mount.type.startsWith("fuse."));
    }

    bool save(const QString &root) const {
        const QJsonObject obj{{"vault", vault}, {"point", point}, {"backend", int(backend)}, {"readOnly", readOnly},
                              {"pid", pid}, {"started", QString::fromLatin1(started)}, {"mountId", mountId}};
        QSaveFile file(root + '/' + id + ".json");
        const auto data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
        return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
    }

    void forget(const QString &root) const {
        if (backend == Backend::Fuse && point == root + '/' + id)
            QDir().rmdir(point);
        QFile::remove(root + '/' + id + ".json");
    }
};

QList<Record> records(const QString &root, const Mounts &mounts, bool prune = false) {
    QList<Record> result;
    if (root.isEmpty() || mounts.isEmpty())
        return result;
    for (const auto &entry : QDir(root).entryInfoList({"*.json"}, QDir::Files | QDir::NoSymLinks)) {
        Record r;
        r.id = entry.completeBaseName();
        if (QUuid(r.id).isNull())
            continue;
        QFile file(entry.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const auto obj = QJsonDocument::fromJson(file.read(65536)).object();
        r.pid = obj.value("pid").toInt();
        r.started = obj.value("started").toString().toLatin1();
        r.vault = obj.value("vault").toString();
        r.point = obj.value("point").toString();
        r.mountId = obj.value("mountId").toInt();
        r.readOnly = obj.value("readOnly").toBool();
        const int backend = obj.value("backend").toInt(-1);
        if (backend < 0 || backend > int(Backend::WebDav) || !r.vault.startsWith('/') || r.pid <= 1)
            continue;
        r.backend = Backend(backend);
        const bool alive = r.running();
        const auto mount = mounts.value(r.point);
        if (r.backend == Backend::Fuse) {
            if (!r.point.startsWith('/'))
                continue;
            r.ready = alive && r.mountId > 0 && r.owns(mount) && r.readOnly == mount.readOnly;
        } else {
            r.ready = alive && !r.point.isEmpty();
        }
        if (alive || (r.backend == Backend::Fuse && mount.id))
            result.append(r);
        else if (prune)
            r.forget(root);
    }
    return result;
}

QString cancelled(bool timeout) {
    return timeout ? QObject::tr("Cryptomator timed out.") : QObject::tr("Operation cancelled.");
}

QString waitForCommand(QProcess &process, int timeout, const std::atomic_bool *cancel = nullptr) {
    QDeadlineTimer limit(timeout);
    while (process.state() != QProcess::NotRunning) {
        if (limit.hasExpired() || (cancel && cancel->load())) {
            process.kill();
            process.waitForFinished(1000);
            return cancelled(limit.hasExpired());
        }
        process.waitForFinished(80);
    }
    return {};
}

QString createVault(const QString &program, const QString &vault, const QByteArray &password,
                    const std::atomic_bool &cancel) {
    QTemporaryDir staging(QFileInfo(vault).absolutePath() + "/.luna-cryptomator-XXXXXX");
    if (!staging.isValid())
        return QObject::tr("Cannot create a vault in this folder.");
    // The CLI requires a non-existent directory. Only publish a complete vault.
    const auto temp = staging.filePath("vault");
    QProcess process;
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(program, {"create", "--password:stdin", temp});
    if (!process.waitForStarted(5000))
        return QObject::tr("Could not start Cryptomator CLI.");
    process.write(password);
    process.closeWriteChannel();
    if (const auto error = waitForCommand(process, 60000, &cancel); !error.isEmpty())
        return error;
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0
        || !regularFile(temp + '/' + configName) || !regularFile(temp + '/' + masterkeyName)
        || !QFileInfo(temp + "/d").isDir())
        return QObject::tr("Cryptomator could not create the vault.");
    if (cancel.load())
        return cancelled(false);
    if (::renameat2(AT_FDCWD, QFile::encodeName(temp), AT_FDCWD, QFile::encodeName(vault), RENAME_NOREPLACE))
        return QObject::tr("Cannot save the vault here. Choose a new folder name.");
    return {};
}

// The same name may resolve through an overmounted parent directory. Check
// the kernel mount ID of the actual directory in addition to the table entry.
bool onMount(const QString &path, int id) {
    struct statx info;
    return id > 0 && ::statx(AT_FDCWD, QFile::encodeName(path), AT_NO_AUTOMOUNT, STATX_MNT_ID, &info) == 0
        && (info.stx_mask & STATX_MNT_ID) && info.stx_mnt_id == quint64(id);
}

QString unmount(const Record &record) {
    const auto table = mountTable();
    if (table.isEmpty())
        return mountChanged();
    const auto mounted = table.value(record.point);
    if (!mounted.id) {
        // A shutdown hook in the CLI calls fusermount by path, too.
        if (QFileInfo(record.point).canonicalFilePath() != record.point)
            return mountChanged();
        return {};
    }
    if (!record.owns(mounted) || (record.running() && !onMount(record.point, mounted.id)))
        return mountChanged();
    QProcess command;
    command.setStandardInputFile(QProcess::nullDevice());
    command.start("fusermount3", {"-u", "--", record.point});
    if (!command.waitForStarted(5000))
        return QObject::tr("Could not start fusermount3.");
    if (auto error = waitForCommand(command, 12000); !error.isEmpty())
        return error;
    const auto after = mountTable();
    if (command.exitStatus() != QProcess::NormalExit || command.exitCode() != 0
        || after.isEmpty() || after.contains(record.point))
        return QObject::tr("Could not unmount the vault. Close open files and folders, then try locking it again.");
    return {};
}

QString stop(const QString &root, const Record &record) {
    // SIGINT alone makes the CLI exit even if the volume is busy. Try a normal
    // unmount first. A pinned CopyDirectory then keeps both the mount and CLI alive.
    const int fd = ::pidfd_open(record.pid, 0);
    const auto closeFd = qScopeGuard([fd] { if (fd >= 0) ::close(fd); });
    const auto failure = QObject::tr("Could not confirm that the vault is locked. Refresh and try again.");
    if (fd < 0 && record.running())
        return failure;
    if (record.backend == Backend::Fuse) {
        if (auto error = unmount(record); !error.isEmpty())
            return error;
    }
    if (record.running()) {
        if (fd < 0 || ::pidfd_send_signal(fd, SIGINT, nullptr, 0) != 0)
            return failure;
        pollfd process{fd, POLLIN, 0};
        if (::poll(&process, 1, 12000) < 1 || record.running())
            return failure;
    }
    // Cancellation may race the initial mount, before the shutdown hook is installed.
    if (record.backend == Backend::Fuse) {
        const auto table = mountTable();
        if (table.isEmpty())
            return failure;
        if (table.contains(record.point)) {
            if (auto error = unmount(record); !error.isEmpty())
                return error;
        }
    } else if (record.backend == Backend::Gio && !record.point.isEmpty() && QFileInfo::exists(record.point)) {
        return failure;
    }
    record.forget(root);
    return {};
}

QStringList unlockArguments(const Record &record, const Options &options) {
    QStringList args{"unlock", "--password:stdin", "--mounter=" + provider(record.backend)};
    if (options.nameLength)
        args << "--maxCleartextNameLength=" + QString::number(options.nameLength);
    if (record.backend == Backend::Fuse) {
        // Custom mount flags replace the defaults of LinuxFuseMountProvider.
        args << "--mountPoint=" + record.point
             << "--mountOption=-ofsname=" + QString::fromLatin1(record.source())
             << "--mountOption=-ouid=" + QString::number(::getuid())
             << "--mountOption=-ogid=" + QString::number(::getgid())
             << "--mountOption=-oattr_timeout=5";
        if (record.readOnly)
            args << "--mountOption=-oro";
        if (options.noExec)
            args << "--mountOption=-onoexec";
    } else {
        args << "--loopbackPort=" + QString::number(options.port);
    }
    args << record.vault;
    return args;
}

// QProcess::startDetached can redirect stdio by filename. Reopen anonymous
// pipes via procfs so passwords and diagnostic output never need a disk file.
struct Pipe {
    int ends[2] = {-1, -1};

    ~Pipe() {
        for (int fd : ends)
            if (fd >= 0)
                ::close(fd);
    }

    bool init() { return ::pipe2(ends, O_CLOEXEC | O_NONBLOCK) == 0; }
    QString path(int index) const { return QString("/proc/self/fd/%1").arg(ends[index]); }
    void endWrite() {
        ::close(ends[1]);
        ends[1] = -1;
    }
};

bool acceptEndpoint(Record &record, const QByteArray &output) {
    const QByteArray marker("Unlocked and mounted vault successfully to ");
    const auto pos = output.lastIndexOf(marker);
    if (pos < 0 || output.indexOf('\n', pos + marker.size()) < 0)
        return false;
    const auto uri = QUrl::fromEncoded(output.mid(pos + marker.size()).split('\n').first().trimmed(), QUrl::StrictMode);
    if (record.backend == Backend::WebDav) {
        if (uri.scheme() != "http" || (uri.host() != "localhost" && uri.host() != "127.0.0.1" && uri.host() != "::1")
            || uri.port() <= 0 || uri.path().size() < 2)
            return false;
        record.point = uri.toString(QUrl::FullyEncoded);
        return true;
    }
    if (!uri.isLocalFile())
        return false;
    const auto point = QDir::cleanPath(uri.toLocalFile());
    const auto table = mountTable();
    if (record.backend == Backend::Gio) {
        const auto gvfs = QString("/run/user/%1/gvfs").arg(::getuid());
        const auto mount = table.value(gvfs);
        if (!point.startsWith(gvfs + "/dav:") || mount.id <= 0 || !mount.type.startsWith("fuse.gvfs"))
            return false;
        record.mountId = mount.id;
        record.point = point;
        return true;
    }
    const auto mount = table.value(record.point);
    if (point != record.point || !record.owns(mount) || mount.readOnly != record.readOnly)
        return false;
    record.mountId = mount.id;
    return true;
}

QString launch(const QString &root, Record &record, const Request &request, const QByteArray &password,
               const std::atomic_bool &cancel) {
    Pipe input, output;
    const auto failed = QObject::tr("Could not start Cryptomator CLI.");
    if (!input.init() || !output.init())
        return failed;
    QProcess cli;
    cli.setProgram(request.program);
    cli.setArguments(unlockArguments(record, request.options));
    cli.setWorkingDirectory(root);
    cli.setStandardInputFile(input.path(0));
    cli.setStandardOutputFile(output.path(1));
    cli.setProcessChannelMode(QProcess::MergedChannels);
    qint64 pid = 0;
    if (!cli.startDetached(&pid))
        return failed;
    output.endWrite();
    record.pid = int(pid);
    record.started = startTime(record.pid);
    const auto storageError = QObject::tr("Cannot save the vault session in your runtime folder.");
    // Register the process before sending the password, including for crash recovery.
    QDeadlineTimer startup(3000);
    while (!record.running()) {
        if (startup.hasExpired() || startTime(record.pid) != record.started || record.started.isEmpty())
            return failed;
        QThread::msleep(10);
    }
    if (!record.save(root))
        return storageError;
    if (::write(input.ends[1], password.constData(), password.size()) != password.size())
        return failed;
    input.endWrite();

    QDeadlineTimer limit(60000);
    QByteArray outputText;
    while (!cancel.load() && !limit.hasExpired()) {
        char buffer[4096];
        const auto n = ::read(output.ends[0], buffer, sizeof(buffer));
        if (n > 0) {
            outputText.append(buffer, n);
            if (outputText.contains("InvalidPassphraseException"))
                return QObject::tr("Incorrect vault password.");
            if (acceptEndpoint(record, outputText)) {
                record.ready = true;
                return record.save(root) ? QString() : storageError;
            }
            if (outputText.size() > 32768)
                outputText.remove(0, 16384);
        } else if (n == 0 || !record.running()) {
            return QObject::tr("Could not unlock the vault. Check the password, vault format and mount options.");
        } else {
            pollfd stream{output.ends[0], POLLIN, 0};
            ::poll(&stream, 1, 100);
        }
    }
    return cancelled(limit.hasExpired());
}

QString chooseMount(const QString &root, const Request &request, Record &record) {
    const auto &options = request.options;
    record.backend = options.backend;
    if (record.backend != Backend::Fuse)
        return {};
    record.readOnly = options.readOnly;
    const bool automatic = options.mountPoint.isEmpty();
    const QFileInfo folder(options.mountPoint);
    record.point = automatic ? root + '/' + record.id : folder.canonicalFilePath();
    const auto mounts = mountTable();
    if (mounts.isEmpty() || mounts.contains(record.point) || record.point.isEmpty()
        || containsPath(record.vault, record.point) || containsPath(record.point, record.vault))
        return QObject::tr("Choose a separate, empty mount folder.");
    if (auto error = checkSources(request.target, record.vault, record.point); !error.isEmpty())
        return error;
    if (automatic) {
        if (!::mkdir(QFile::encodeName(record.point), 0700))
            return {};
    } else if (folder.isAbsolute() && folder.isDir() && folder.isReadable() && folder.isWritable()
               && !folder.isSymLink() && !containsPath(root, record.point)
               && QDir(record.point).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
        return {};
    }
    return QObject::tr("Choose an empty mount folder or clear the mount point for automatic selection.");
}

QString checkDestination(const Record &record, Files::MountedDestination &target) {
    if (!record.ready || !record.running())
        return mountChanged();
    if (!target.sources.isEmpty() && (record.backend != Backend::Fuse || record.readOnly))
        return QObject::tr("Select a writable FUSE mount to add files.");
    if (record.backend == Backend::WebDav)
        return {};
    const auto &point = record.point;
    if (point.isEmpty() || QFileInfo(point).canonicalFilePath() != point)
        return mountChanged();
    auto directory = std::make_shared<Files::CopyDirectory>(point);
    const auto table = mountTable();
    if (!directory->matches(point) || !onMount(directory->path(), record.mountId))
        return mountChanged();
    if (record.backend == Backend::Gio) {
        const auto mount = table.value(QFileInfo(point).path());
        if (mount.id != record.mountId || !mount.type.startsWith("fuse.gvfs"))
            return mountChanged();
    } else {
        const auto mount = table.value(point);
        if (!record.owns(mount) || mount.readOnly != record.readOnly)
            return mountChanged();
    }
    if (!target.sources.isEmpty()) {
        if (!QFileInfo(point).isWritable())
            return QObject::tr("Select a writable FUSE mount to add files.");
        if (auto error = checkSources(target, record.vault, point); !error.isEmpty())
            return error;
        target.directory = directory;
    }
    target.folder = point;
    return {};
}

QString newPath(const QString &path) {
    const QFileInfo file(path);
    const auto folder = file.dir().canonicalPath();
    if (!file.isAbsolute() || folder.isEmpty() || !Files::validName(file.fileName()) || Files::exists(path))
        return {};
    return QDir(folder).filePath(file.fileName());
}

QString execute(Request &request, QByteArray &password, const std::atomic_bool &cancel, Result &result) {
    const auto &options = request.options;
    if (!request.target.sources.isEmpty() && (!request.mount || options.backend != Backend::Fuse || options.readOnly))
        return QObject::tr("Select a writable FUSE mount to add files.");
    Record record;
    record.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (request.create) {
        record.vault = newPath(request.path);
        if (record.vault.isEmpty())
            return QObject::tr("Choose a new vault folder that does not already exist.");
    } else {
        const auto marker = vaultFile(request.path);
        if (marker.isEmpty())
            return QObject::tr("Select a vault folder, vault.cryptomator or masterkey.cryptomator.");
        record.vault = QFileInfo(marker).absolutePath();
    }

    const auto root = runtimePath(true);
    if (root.isEmpty())
        return QObject::tr("Cannot save the vault session in your runtime folder.");
    QLockFile guard(root + "/operation.lock");
    guard.setStaleLockTime(0);
    if (!guard.tryLock())
        return busyMessage();
    const auto mounts = mountTable();
    if (mounts.isEmpty())
        return mountChanged();
    for (const auto &current : records(root, mounts, true)) {
        if (current.vault != record.vault)
            continue;
        if (request.create || (options.readOnly && !current.readOnly) || current.backend != options.backend
            || options.noExec || options.nameLength || options.port
            || (!options.mountPoint.isEmpty() && QFileInfo(options.mountPoint).canonicalFilePath() != current.point))
            return QObject::tr("Lock this vault before changing its mount options.");
        result.session = current;
        result.target = request.target;
        return checkDestination(current, result.target);
    }
    // A single write up to PIPE_BUF leaves no partial password for the CLI.
    if (password.isEmpty() || password.size() > 4095 || password.contains('\n') || password.contains('\r')
        || password.contains('\0'))
        return QObject::tr("Enter a single-line password of up to 4095 UTF-8 bytes.");
    if (request.program.isEmpty())
        return QObject::tr("Could not start Cryptomator CLI.");
    password.append('\n');
    if (cancel.load())
        return cancelled(false);
    if (request.mount) {
        if (auto error = chooseMount(root, request, record); !error.isEmpty())
            return error;
    }
    const auto mountFolder = record.point.isEmpty() ? QByteArray() : Files::identity(record.point);
    const auto cleanup = qScopeGuard([&] {
        if (!record.pid && record.point == root + '/' + record.id)
            QDir().rmdir(record.point);
    });
    if (request.create) {
        if (auto error = createVault(request.program, record.vault, password, cancel); !error.isEmpty())
            return error;
        result.created = record.vault;
        if (!request.mount)
            return {};
    }
    if (!regularFile(record.vault + '/' + configName) || !regularFile(record.vault + '/' + masterkeyName))
        return QObject::tr("This vault requires Cryptomator Desktop. CLI needs a format 8 vault with a local masterkey.");
    if (record.backend == Backend::Fuse) {
        const auto current = mountTable();
        if (current.isEmpty() || current.contains(record.point) || mountFolder.isEmpty()
            || mountFolder != Files::identity(record.point))
            return mountChanged();
    }
    if (cancel.load())
        return cancelled(false);
    auto error = launch(root, record, request, password, cancel);
    if (!error.isEmpty() || cancel.load()) {
        if (record.pid > 1) {
            if (auto cleanupError = stop(root, record); !cleanupError.isEmpty())
                return cleanupError;
        }
        return error.isEmpty() ? cancelled(false) : error;
    }
    result.session = record;
    result.target = request.target;
    return checkDestination(record, result.target);
}
}

QList<Session> sessions(const Files::Mounts &mounts) {
    QList<Session> result;
    for (const auto &record : records(runtimePath(), mounts))
        result.append(record);
    return result;
}

Result run(Request request, QByteArray password, const std::atomic_bool &cancel) {
    const auto clear = qScopeGuard([&] { password.fill('\0'); });
    Result result;
    result.error = execute(request, password, cancel, result);
    return result;
}

Result open(const Session &session, Files::MountedDestination target) {
    Result result;
    result.error = mountChanged();
    for (const auto &record : records(runtimePath(), mountTable())) {
        if (record.id == session.id && record.point == session.point && record.vault == session.vault) {
            result.session = record;
            result.target = std::move(target);
            result.error = checkDestination(record, result.target);
            break;
        }
    }
    return result;
}

QString lock(const Session &session) {
    const auto root = runtimePath();
    if (root.isEmpty())
        return mountChanged();
    QLockFile guard(root + "/operation.lock");
    guard.setStaleLockTime(0);
    if (!guard.tryLock())
        return busyMessage();
    for (const auto &record : records(root, mountTable(), true)) {
        if (record.id == session.id && record.vault == session.vault && record.point == session.point)
            return stop(root, record);
    }
    return mountChanged();
}
}
