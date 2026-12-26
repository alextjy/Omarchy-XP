#include <gio/gio.h>

#include "remotedrives.h"
#include "k1.h"
#include "skin.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLockFile>
#include <QMessageBox>
#include <QPointer>
#include <QProcess>
#include <QProgressDialog>
#include <QPushButton>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QVBoxLayout>
#include <memory>
#include <utility>

namespace RemoteDrives {
namespace {
QString runtimeDirectory() {
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
}

QList<Drive> rcloneMounts() {
    QFile mounts("/proc/self/mountinfo");
    if (!mounts.open(QIODevice::ReadOnly))
        return {};
    return rcloneDrives(mounts.readAll(), runtimeDirectory());
}

const QStringList protocols{"sftp", "ftp", "davs", "dav"};
}

// Match the private directory to the tag passed to rclone via --devname.
// The kernel mount ID also distinguishes a replacement at the same path.
QList<Drive> rcloneDrives(const QByteArray &mountInfo, const QString &runtime) {
    QList<Drive> drives;
    QSet<QString> seen, covered;
    for (const auto &line : mountInfo.split('\n')) {
        if (!line.contains("/luna-rclone-"))
            continue;
        const auto fields = line.split(' ');
        const auto separator = fields.indexOf("-", 6);
        if (separator < 6 || separator + 3 >= fields.size())
            continue;
        auto directory = fields.at(4);
        directory.replace("\\040", " ").replace("\\011", "\t").replace("\\012", "\n").replace("\\134", "\\");
        const auto path = QFile::decodeName(directory);
        if (!path.startsWith(runtime + "/luna-rclone-") || path.lastIndexOf('/') != runtime.size())
            continue;
        if (seen.contains(path))
            covered.insert(path);
        seen.insert(path);
        const auto tag = directory.mid(directory.lastIndexOf('/') + 1) + ':';
        const auto &device = fields.at(separator + 2);
        const auto id = fields.first().toULongLong();
        if (id && fields.at(3) == "/" && fields.at(separator + 1) == "fuse.rclone" && device.startsWith(tag))
            drives.append({path, QUrl::fromPercentEncoding(device.mid(tag.size())), id});
    }
    // An overmount could otherwise redirect a disconnect to an unrelated drive.
    drives.removeIf([&covered](const Drive &drive) { return covered.contains(drive.path); });
    return drives;
}

QList<Drive> mounted() {
    auto drives = rcloneMounts();
    const QDir gvfs(runtimeDirectory() + "/gvfs");
    const auto entries = gvfs.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const auto &name : entries) {
        const auto scheme = name.section(':', 0, 0);
        if (!protocols.contains(scheme))
            continue;
        QString host, user, port;
        const auto attributes = name.section(':', 1).split(',');
        for (const auto &attribute : attributes) {
            const auto value = QUrl::fromPercentEncoding(attribute.section('=', 1).toUtf8());
            if (attribute.startsWith("host="))
                host = value;
            else if (attribute.startsWith("user="))
                user = value + "@";
            else if (attribute.startsWith("port="))
                port = ":" + value;
        }
        const auto service = scheme.startsWith("dav") ? QString("WebDAV") : scheme.toUpper();
        const auto label = host.isEmpty() ? name : service + " · " + user + host + port;
        drives.append({gvfs.filePath(name), label});
    }
    return drives;
}

QUrl serverUrl(const QString &protocol, QString address) {
    address = address.trimmed();
    if (address.isEmpty() || !protocols.contains(protocol))
        return {};
    if (!address.contains("://"))
        address.prepend(protocol + "://");
    QUrl url(address);
    if ((url.scheme() == "https" && protocol == "davs") || (url.scheme() == "http" && protocol == "dav"))
        url.setScheme(protocol);
    if (!url.isValid() || url.scheme() != protocol || url.host().isEmpty() || url.port() == 0 ||
        url.userInfo().contains(':') || url.hasQuery() || url.hasFragment() ||
        url.toEncoded().contains("%00"))
        return {};
    return url;
}

namespace {
class ConnectDialog final : public QDialog {
public:
    explicit ConnectDialog(QWidget *parent);
    ~ConnectDialog() override;
    QString path;

private:
    void selectProtocol();
    void stopProcess();
    void start();
    void startRclone();
    void run(const QStringList &arguments, std::function<void()> success);
    void discardMountPoint();
    void failed(const QString &message);
    void mount(const QUrl &url);
    static void askPassword(GMountOperation *operation, const char *message, const char *user,
                            const char *domain, GAskPasswordFlags flags, gpointer data);
    static void askQuestion(GMountOperation *operation, const char *message, const char **choices, gpointer data);

    QComboBox *protocol = new QComboBox;
    QLineEdit *address = new QLineEdit;
    QComboBox *remote = new QComboBox;
    QFormLayout *form = new QFormLayout;
    QLabel *status = new QLabel;
    QPushButton *submit = new QPushButton(tr("Connect"));
    QTimer timeout;
    QProcess process;
    std::unique_ptr<QLockFile> mountLock;
    QString mountPoint;
    GMountOperation *operation = g_mount_operation_new();
    GCancellable *cancel = g_cancellable_new();
};

ConnectDialog::ConnectDialog(QWidget *parent) : QDialog(parent) {
    setObjectName("connectServer");
    setWindowIcon(art("networkdrive"));
    setWindowTitle(tr("Connect to Server…"));
    auto *layout = K1::toolLayout(this);
    form->setContentsMargins(K1::pad, K1::pad, K1::pad, K1::gap);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setVerticalSpacing(K1::row - K1::buttonHeight);
    protocol->setObjectName("protocol");
    protocol->addItem("SFTP", "sftp");
    protocol->addItem("FTP", "ftp");
    protocol->addItem("WebDAV (HTTPS)", "davs");
    protocol->addItem("WebDAV (HTTP)", "dav");
    protocol->addItem("S3 / rclone", "rclone");
    remote->setObjectName("remote");
    remote->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    address->setObjectName("serverAddress");
    address->setClearButtonEnabled(true);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("Protocol"), protocol);
    form->addRow(tr("Remote"), remote);
    form->addRow(tr("Address"), address);
    layout->addLayout(form);
    status->setObjectName("connectionStatus");
    status->setContentsMargins(K1::pad, 0, K1::pad, K1::tight);
    status->setWordWrap(true);
    status->setTextFormat(Qt::PlainText);
    layout->addWidget(status);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    buttons->addButton(submit, QDialogButtonBox::AcceptRole);
    submit->setObjectName("connectButton");
    submit->setDefault(true);
    K1::footer(layout)->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &ConnectDialog::start);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(protocol, &QComboBox::currentIndexChanged, this, &ConnectDialog::selectProtocol);
    timeout.setSingleShot(true);
    timeout.setInterval(45000);
    connect(&timeout, &QTimer::timeout, this, [this] {
        g_cancellable_cancel(cancel);
        stopProcess();
        reject();
        QMessageBox::warning(parentWidget(), windowTitle(), tr("Connection timed out."));
    });
    g_signal_connect(operation, "ask-password", G_CALLBACK(askPassword), this);
    g_signal_connect(operation, "ask-question", G_CALLBACK(askQuestion), this);
    selectProtocol();
    resizeForScreen(this, {446, 204});
}

ConnectDialog::~ConnectDialog() {
    g_cancellable_cancel(cancel);
    g_signal_handlers_disconnect_by_data(operation, this);
    g_object_unref(operation);
    g_object_unref(cancel);
    stopProcess();
    discardMountPoint();
}

void ConnectDialog::stopProcess() {
    if (process.state() == QProcess::NotRunning)
        return;
    process.disconnect(this);
    // Let rclone interrupt its child while --daemon is waiting for FUSE.
    process.terminate();
    if (!process.waitForFinished(1000)) {
        process.kill();
        process.waitForFinished(1000);
    }
}

void ConnectDialog::discardMountPoint() {
    // A daemon that finished before cancellation remains available in the
    // sidebar. Only an explicit Disconnect can detach a mounted filesystem.
    if (!mountPoint.isEmpty())
        QDir().rmdir(std::exchange(mountPoint, {}));
    mountLock.reset();
}

void ConnectDialog::selectProtocol() {
    const auto scheme = protocol->currentData().toString();
    const bool cloud = scheme == "rclone";
    form->setRowVisible(remote, cloud);
    auto *label = qobject_cast<QLabel *>(form->labelForField(address));
    label->setText(cloud ? tr("Bucket or path") : tr("Address"));
    address->clear();
    if (!cloud) {
        const auto example = scheme == "davs" ? "https" : scheme == "dav" ? "http" : scheme;
        address->setPlaceholderText(example + "://user@example.org/folder");
        status->setText(tr("Enter a server address without a password. GVfs will request credentials if needed."));
        submit->setEnabled(true);
        return;
    }
    address->setPlaceholderText("bucket/folder");
    remote->clear();
    submit->setEnabled(false);
    if (QStandardPaths::findExecutable("rclone").isEmpty()) {
        status->setText(tr("Install rclone and configure a remote with rclone config."));
        return;
    }
    status->setText(tr("Reading rclone remotes…"));
    run({"listremotes", "--ask-password=false"}, [this] {
        const auto lines = process.readAllStandardOutput().split('\n');
        for (auto line : lines) {
            if (line.endsWith('\r'))
                line.chop(1);
            if (line.size() > 1 && line.endsWith(':') && line.count(':') == 1 && !line.contains(','))
                remote->addItem(QString::fromUtf8(line.chopped(1)));
        }
        submit->setEnabled(remote->count() > 0);
        status->setText(remote->count() ? tr("Leave the path empty to open the root of the remote.")
                                        : tr("Configure an S3 or other remote with rclone config."));
    });
}

void ConnectDialog::failed(const QString &message) {
    timeout.stop();
    protocol->setEnabled(true);
    address->setEnabled(true);
    remote->setEnabled(true);
    submit->setEnabled(protocol->currentData() != "rclone" || remote->count());
    status->setText(message);
    discardMountPoint();
}

void ConnectDialog::run(const QStringList &arguments, std::function<void()> success) {
    protocol->setEnabled(false);
    remote->setEnabled(false);
    address->setEnabled(false);
    submit->setEnabled(false);
    process.disconnect(this);
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            failed(process.errorString());
    });
    connect(&process, &QProcess::finished, this, [this, success](int code, QProcess::ExitStatus exit) {
        timeout.stop();
        protocol->setEnabled(true);
        remote->setEnabled(true);
        address->setEnabled(true);
        if (code || exit != QProcess::NormalExit) {
            const auto error = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
            failed(error.isEmpty() ? tr("Operation failed.") : error);
        } else {
            success();
        }
    });
    timeout.start();
    process.setStandardInputFile(QProcess::nullDevice());
    process.start("rclone", arguments);
}

void ConnectDialog::startRclone() {
    auto folder = address->text().trimmed();
    if (folder.startsWith('/'))
        folder.remove(0, 1);
    if (folder.split('/').contains("..") || folder.contains(QChar::Null)) {
        failed(tr("Invalid destination."));
        return;
    }
    const auto source = remote->currentText() + ":" + folder;
    // Serialize competing connects across windows and keep VFS writes apart
    // from user-run rclone instances, including mounts of overlapping paths.
    const auto key = QCryptographicHash::hash(source.toUtf8(), QCryptographicHash::Sha256).toHex();
    mountLock = std::make_unique<QLockFile>(runtimeDirectory() + "/luna-connect-" + key + ".lock");
    mountLock->setStaleLockTime(0);
    if (!mountLock->tryLock()) {
        failed(tr("An operation is already in progress."));
        return;
    }
    for (const auto &drive : rcloneMounts()) {
        if (drive.name == source) {
            path = drive.path;
            accept();
            return;
        }
    }
    QTemporaryDir directory(runtimeDirectory() + "/luna-rclone-XXXXXX");
    directory.setAutoRemove(false);
    if (!directory.isValid()) {
        failed(directory.errorString());
        return;
    }
    mountPoint = directory.path();
    const auto device = QFileInfo(mountPoint).fileName() + ":" + QUrl::toPercentEncoding(source);
    const auto cache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
                     + "/alextjy.luna/files/rclone/" + key;
    // Wait for upload on close so a cross-filesystem move sees write errors.
    run({"mount", "--daemon", "--daemon-wait", "30s", "--ask-password=false",
         "--cache-dir", cache, "--vfs-cache-mode", "writes", "--vfs-write-back", "0s", "--devname", device,
         "--", source, mountPoint}, [this, source] {
        for (const auto &drive : rcloneMounts()) {
            if (drive.path == mountPoint && drive.name == source) {
                path = std::exchange(mountPoint, {});
                accept();
                return;
            }
        }
        failed(tr("The remote did not provide a local mount point."));
    });
}

void ConnectDialog::start() {
    status->setText(tr("Connecting…"));
    const auto scheme = protocol->currentData().toString();
    if (scheme == "rclone") {
        startRclone();
        return;
    }
    const auto url = serverUrl(scheme, address->text());
    if (!url.isValid()) {
        failed(tr("Check the server address and protocol. Enter passwords only when prompted."));
        return;
    }
    mount(url);
}

void ConnectDialog::mount(const QUrl &url) {
    protocol->setEnabled(false);
    address->setEnabled(false);
    submit->setEnabled(false);
    timeout.start();
    g_autoptr(GFile) file = g_file_new_for_uri(url.toEncoded().constData());
    g_file_mount_enclosing_volume(file, G_MOUNT_MOUNT_NONE, operation, cancel,
        [](GObject *source, GAsyncResult *result, gpointer data) {
            std::unique_ptr<QPointer<ConnectDialog>> guard(static_cast<QPointer<ConnectDialog> *>(data));
            g_autoptr(GError) error = nullptr;
            const bool ok = g_file_mount_enclosing_volume_finish(G_FILE(source), result, &error);
            auto *dialog = guard->data();
            if (!dialog || g_cancellable_is_cancelled(dialog->cancel))
                return;
            dialog->timeout.stop();
            if (!ok && !g_error_matches(error, G_IO_ERROR, G_IO_ERROR_ALREADY_MOUNTED)) {
                // GVfs reports NOT_MOUNTED when it has no mountable backend.
                if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED) ||
                    g_error_matches(error, G_IO_ERROR, G_IO_ERROR_NOT_MOUNTED))
                    dialog->failed(tr("The GVfs backend for this protocol is unavailable."));
                else
                    dialog->failed(error ? QString::fromUtf8(error->message) : tr("Operation failed."));
                return;
            }
            g_autofree char *local = g_file_get_path(G_FILE(source));
            if (!local) {
                dialog->failed(tr("GVfs could not provide a local path. Check the GVfs FUSE service."));
                return;
            }
            dialog->path = QFile::decodeName(local);
            dialog->accept();
        }, new QPointer<ConnectDialog>(this));
}

void ConnectDialog::askPassword(GMountOperation *operation, const char *message, const char *user,
                                const char *domain, GAskPasswordFlags flags, gpointer data) {
    auto *owner = static_cast<ConnectDialog *>(data);
    owner->timeout.stop();
    QDialog prompt(owner);
    prompt.setWindowTitle(owner->windowTitle());
    auto *body = K1::dialogLayout(&prompt);
    auto *form = K1::form(body);
    auto *title = new QLabel(QString::fromUtf8(message));
    title->setTextFormat(Qt::PlainText);
    title->setWordWrap(true);
    form->addRow(title);
    auto *anonymous = new QCheckBox(tr("Anonymous login"));
    form->addRow(anonymous);
    anonymous->setVisible(flags & G_ASK_PASSWORD_ANONYMOUS_SUPPORTED);
    auto *name = new QLineEdit(QString::fromUtf8(user));
    auto *realm = new QLineEdit(QString::fromUtf8(domain));
    auto *password = new QLineEdit;
    password->setEchoMode(QLineEdit::Password);
    form->addRow(tr("User name"), name);
    form->addRow(tr("Domain"), realm);
    form->addRow(tr("Password"), password);
    form->setRowVisible(name, flags & G_ASK_PASSWORD_NEED_USERNAME);
    form->setRowVisible(realm, flags & G_ASK_PASSWORD_NEED_DOMAIN);
    form->setRowVisible(password, flags & G_ASK_PASSWORD_NEED_PASSWORD);
    for (auto *field : {name, realm, password})
        connect(anonymous, &QCheckBox::toggled, field, &QLineEdit::setDisabled);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    body->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &prompt, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &prompt, &QDialog::reject);
    if (!name->text().isEmpty() || name->isHidden())
        password->setFocus();
    resizeForScreen(&prompt, {390, 222});
    const bool ok = prompt.exec() == QDialog::Accepted;
    owner->timeout.start();
    if (ok) {
        g_mount_operation_set_anonymous(operation, anonymous->isChecked());
        g_mount_operation_set_username(operation, name->text().toUtf8().constData());
        g_mount_operation_set_domain(operation, realm->text().toUtf8().constData());
        g_mount_operation_set_password(operation, password->text().toUtf8().constData());
        g_mount_operation_set_password_save(operation, G_PASSWORD_SAVE_NEVER);
    }
    g_mount_operation_reply(operation, ok ? G_MOUNT_OPERATION_HANDLED : G_MOUNT_OPERATION_ABORTED);
}

void ConnectDialog::askQuestion(GMountOperation *operation, const char *message, const char **choices, gpointer data) {
    auto *owner = static_cast<ConnectDialog *>(data);
    owner->timeout.stop();
    QMessageBox box(QMessageBox::Question, owner->windowTitle(), QString::fromUtf8(message),
                    QMessageBox::Cancel, owner);
    box.setTextFormat(Qt::PlainText);
    QList<QAbstractButton *> options;
    for (int i = 0; choices[i]; ++i)
        options.append(box.addButton(QString::fromUtf8(choices[i]), QMessageBox::ActionRole));
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    owner->timeout.start();
    const int choice = options.indexOf(box.clickedButton());
    if (choice >= 0)
        g_mount_operation_set_choice(operation, choice);
    g_mount_operation_reply(operation, choice >= 0 ? G_MOUNT_OPERATION_HANDLED : G_MOUNT_OPERATION_ABORTED);
}
}

QString connectToServer(QWidget *parent) {
    ConnectDialog dialog(parent);
    return dialog.exec() == QDialog::Accepted ? dialog.path : QString();
}

bool disconnectDrive(QWidget *parent, const Drive &drive) {
    if (drive.rcloneMountId) {
        if (!rcloneMounts().contains(drive))
            return false;
    } else {
        const QFileInfo entry(drive.path);
        if (entry.absolutePath() != runtimeDirectory() + "/gvfs" ||
            !protocols.contains(entry.fileName().section(':', 0, 0)) || entry.isSymLink() || !entry.isDir())
            return false;
    }
    QProgressDialog dialog(QObject::tr("Disconnecting…"), QObject::tr("Cancel"), 0, 0, parent);
    dialog.setWindowTitle(drive.name);
    QProcess command;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&command, &QProcess::finished, &dialog, &QDialog::accept);
    QObject::connect(&command, &QProcess::errorOccurred, &dialog, &QDialog::reject);
    QObject::connect(&timeout, &QTimer::timeout, &dialog, &QDialog::reject);
    timeout.start(30000);
    if (drive.rcloneMountId)
        command.start("fusermount3", {"-u", "--", drive.path});
    else
        command.start("gio", {"mount", "-u", drive.path});
    command.closeWriteChannel();
    if (dialog.exec() != QDialog::Accepted) {
        const bool failed = command.state() == QProcess::NotRunning;
        if (!failed) {
            command.kill();
            command.waitForFinished(1000);
        }
        if (!timeout.isActive() || failed)
            QMessageBox::warning(parent, drive.name, failed ? command.errorString() : QObject::tr("Connection timed out."));
        return false;
    }
    if (command.exitStatus() != QProcess::NormalExit || command.exitCode()) {
        const auto error = QString::fromLocal8Bit(command.readAllStandardError()).trimmed();
        QMessageBox::warning(parent, drive.name, error.isEmpty() ? QObject::tr("Operation failed.") : error);
        return false;
    }
    if (drive.rcloneMountId)
        QDir().rmdir(drive.path);
    return true;
}
}
