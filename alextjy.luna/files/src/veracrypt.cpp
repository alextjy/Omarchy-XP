#include "veracrypt.h"
#include "components.h"
#include "language.h"
#include "skin.h"
#include "terminal.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QTimer>
#include <QtConcurrentRun>
#include <fcntl.h>
#include <sys/stat.h>

namespace VeraCrypt {
bool isContainer(const QString &name) {
    return std::any_of(extensions.begin(), extensions.end(), [&](const auto &suffix) {
        return name.endsWith(suffix, Qt::CaseInsensitive);
    });
}

Listing parseListing(const QByteArray &output, const QByteArray &errors, int code) {
    // VeraCrypt returns failure even for a successful query with zero mounts.
    if (code != 0) {
        if (code == 1 && (output + errors).trimmed() == "Error: No volumes mounted.")
            return {};
        return {{}, QObject::tr("Could not read the mounted VeraCrypt volumes.")};
    }

    // The Unix --list format quotes paths containing spaces and doubles
    // embedded apostrophes. Reject incomplete or ambiguous snapshots.
    static const QRegularExpression row(
        R"(^([1-9][0-9]?): ('/(?:[^']|'')*'|/[^ ]+) +(/dev/[^ ]+|-) +('/(?:[^']|'')*'|/[^ ]+|-) *$)");
    const auto path = [](QString value) {
        if (value == "-")
            return QString();
        if (value.startsWith('\''))
            return value.mid(1, value.size() - 2).replace("''", "'");
        return value;
    };
    Listing listing;
    QSet<int> occupied;
    for (const auto &line : QString::fromUtf8(output).split('\n', Qt::SkipEmptyParts)) {
        const auto match = row.match(line);
        const int slot = match.captured(1).toInt();
        if (!match.hasMatch() || slot > 64 || occupied.contains(slot) || line.contains(QChar::ReplacementCharacter)
            || line.contains('\r') || line.contains(QChar::Null))
            return {{}, QObject::tr("Unexpected VeraCrypt volume list. Refresh and try again.")};
        occupied.insert(slot);
        listing.volumes.append({slot, path(match.captured(2)), path(match.captured(3)), path(match.captured(4))});
    }
    return listing;
}

static bool containsVolume(const QStringList &sources, const QString &container) {
    const QFileInfo file(container);
    const auto stamp = Files::identity(container);
    for (const auto &path : sources) {
        const QFileInfo source(path);
        if (file == source || (!stamp.isEmpty() && stamp == Files::identity(path))
            || (source.isDir() && container.startsWith(source.canonicalFilePath() + "/")))
            return true;
    }
    return false;
}

QString checkDestination(const Volume &volume, Destination &target) {
    const auto mount = QFileInfo(volume.mount).canonicalFilePath();
    if (mount.isEmpty() || mount == "/" || mount != volume.mount || volume.device.isEmpty())
        return QObject::tr("The volume has no accessible mount point.");
    auto directory = std::make_shared<Files::CopyDirectory>(mount);
    const QStorageInfo storage(mount);
    const auto device = QFile::decodeName(storage.device());
    if (!storage.isReady() || storage.rootPath() != mount || device.isEmpty()
        || QFileInfo(device) != QFileInfo(volume.device) || !directory->matches(mount))
        return QObject::tr("The mount point changed. Refresh and try again.");
    if (!target.sources.isEmpty()) {
        if (storage.isReadOnly() || !QFileInfo(mount).isWritable())
            return QObject::tr("The volume is read-only or you do not have write access.");
        if (containsVolume(target.sources, QFileInfo(volume.path).canonicalFilePath()))
            return QObject::tr("The selection includes the destination container.");
        target.directory = directory;
    }
    target.folder = mount;
    return {};
}

namespace {
const QStringList hashes{"SHA-512", "SHA-256", "BLAKE2s-256", "Whirlpool", "Streebog", "Argon2id"};

// --create and --change require VeraCrypt's text UI. Its controlling tty
// handles all password, PIM, keyfile and elevation prompts.
class Console final : public QDialog {
public:
    Console(QWidget *parent, const QString &title, const QStringList &arguments) : QDialog(parent) {
        setWindowTitle(title);
        resizeForScreen(this, {660, 360});
        auto *layout = K1::dialogLayout(this);
        const bool changing = arguments.contains("--change");
        auto *status = new QLabel(changing
            ? tr("At a prompt, press Ctrl+C to cancel. After the final prompt, wait for VeraCrypt to finish updating the volume.")
            : tr("Follow the VeraCrypt prompts below. Passwords are hidden. Press Ctrl+C to cancel."));
        status->setWordWrap(true);
        console->setAccessibleName(title);
        auto *close = new QPushButton(tr("Cancel"));
        close->setAutoDefault(false);
        layout->addWidget(status);
        layout->addWidget(console, 1);
        layout->addWidget(close, 0, Qt::AlignRight);
        connect(close, &QPushButton::clicked, this, &Console::reject);
        connect(console, &UpdateTerminal::completed, this, [=, this](int code) {
            running = false;
            if (!code && !changing) {
                accept();
                return;
            }
            status->setText(code ? tr("VeraCrypt stopped before completing the operation.")
                                 : tr("VeraCrypt updated the volume successfully."));
            close->setText(tr("&Close"));
            close->setFocus();
        });
        QTimer::singleShot(0, console, [this, arguments] {
            console->run(componentExecutable(Component::VeraCrypt),
                         QStringList{"--text", "--load-preferences", "--random-source=/dev/urandom"} + arguments);
        });
    }

    void reject() override {
        if (running)
            console->interrupt();
        else
            QDialog::reject();
    }
private:
    UpdateTerminal *console = new UpdateTerminal;
    bool running = true;
};

class Create : public QDialog {
public:
    Create(QWidget *parent, const QString &folder, const QStringList &sources) : QDialog(parent), sources(sources) {
        setWindowTitle(tr("New VeraCrypt Volume"));
        setObjectName("createVolume");
        auto *layout = K1::dialogLayout(this);
        auto *form = new QFormLayout;
        form->setSpacing(K1::gap);
        layout->addLayout(form);
        const auto name = sources.size() == 1 ? QFileInfo(sources.first()).completeBaseName() : tr("Encrypted disk");
        path->setText(Files::availableName(QDir(folder).filePath(name + ".hc")));
        path->setObjectName("containerPath");
        auto *browse = new QPushButton(tr("Browse…"));
        auto *file = new QHBoxLayout;
        file->addWidget(path, 1);
        file->addWidget(browse);
        form->addRow(tr("Volume file"), file);
        path->setAccessibleName(tr("Volume file"));
        connect(browse, &QPushButton::clicked, this, [this] {
            auto chosen = QFileDialog::getSaveFileName(this, windowTitle(), path->text(),
                tr("VeraCrypt volume") + " (*.hc);;" + tr("All files") + " (*)", nullptr,
                QFileDialog::DontConfirmOverwrite);
            if (!chosen.isEmpty())
                path->setText(QFileInfo(chosen).suffix().isEmpty() ? chosen + ".hc" : chosen);
        });

        size->setRange(1, INT_MAX);
        size->setValue(64);
        size->setAccessibleName(tr("Capacity"));
        units->addItems({"MiB", "GiB"});
        units->setAccessibleName(tr("Size unit"));
        auto *amount = new QHBoxLayout;
        amount->addWidget(size, 1);
        amount->addWidget(units);
        form->addRow(tr("Capacity"), amount);
        encryption->addItems({"AES", "Serpent", "Twofish", "Camellia", "Kuznyechik",
            "AES-Twofish", "AES-Twofish-Serpent", "Camellia-Kuznyechik", "Camellia-Serpent",
            "Kuznyechik-AES", "Kuznyechik-Serpent-Camellia", "Kuznyechik-Twofish",
            "Serpent-AES", "Serpent-Twofish-AES", "Twofish-Serpent"});
        form->addRow(tr("Encryption algorithm"), encryption);
        hash->addItems(hashes);
        form->addRow(tr("Key derivation"), hash);
        filesystem->addItems({"FAT", "exFAT", "Ext4", "NTFS", "Ext2", "Ext3", "Btrfs"});
        form->addRow(tr("File system"), filesystem);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
        auto *start = buttons->addButton(tr("Create"), QDialogButtonBox::AcceptRole);
        if (!sources.isEmpty())
            measureSelection(layout, start);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, this, &Create::create);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        resizeForScreen(this, {510, sizeHint().height()});
    }

    QString created;
private:
    const QStringList sources;
    QLineEdit *path = new QLineEdit;
    QSpinBox *size = new QSpinBox;
    QComboBox *units = new QComboBox;
    QComboBox *encryption = new QComboBox;
    QComboBox *hash = new QComboBox;
    QComboBox *filesystem = new QComboBox;
    FileTotals selection;
    bool capacityEdited = false;

    void measureSelection(QVBoxLayout *layout, QPushButton *start) {
        start->setEnabled(false);
        auto *summary = new QLabel(tr("Calculating…"));
        summary->setWordWrap(true);
        summary->setToolTip(Qt::convertFromPlainText(sources.join('\n')));
        layout->addWidget(summary);
        auto *job = new QFutureWatcher<FileTotals>(this);
        connect(job, &QFutureWatcherBase::finished, this, [this, job, summary, start] {
            if (job->isCanceled())
                return;
            selection = job->resultAt(job->future().resultCount() - 1);
            summary->setText(tr("Copy %1 (%2) after mounting.").arg(itemCount(sources.size()), prettySize(selection.bytes)));
            // Leave room for filesystem metadata and short files. Never
            // replace an explicit size while a directory scan is finishing.
            const auto mib = selection.bytes / (1024 * 1024);
            if (!capacityEdited)
                size->setValue(std::clamp<qint64>(mib + mib / 16 + 16, 64, INT_MAX));
            start->setEnabled(true);
        });
        connect(size, &QSpinBox::valueChanged, this, [this] { capacityEdited = true; });
        connect(units, &QComboBox::currentIndexChanged, this, [this] { capacityEdited = true; });
        connect(this, &QDialog::finished, job, &QFutureWatcherBase::cancel);
        job->setFuture(QtConcurrent::run([paths = sources](QPromise<FileTotals> &promise) {
            QList<Entry> entries;
            for (const auto &path : paths) {
                Entry entry;
                entry.file = QFileInfo(path);
                entries.append(entry);
            }
            measureFiles(promise, entries);
        }));
    }

    void create() {
        const QFileInfo file(path->text());
        const auto parent = file.dir().canonicalPath();
        if (file.isRelative() || parent.isEmpty() || !Files::validName(file.fileName())
            || path->text().contains('\n') || path->text().contains('\r')) {
            QMessageBox::warning(this, windowTitle(), tr("Invalid destination."));
            return;
        }
        const auto target = QDir(parent).filePath(file.fileName());
        if (Files::exists(target)) {
            QMessageBox::warning(this, windowTitle(), tr("An item with that name already exists."));
            return;
        }
        if (containsVolume(sources, target)) {
            QMessageBox::warning(this, windowTitle(), tr("The selection includes the destination container."));
            return;
        }

        const auto bytes = qint64(size->value()) << (units->currentIndex() ? 30 : 20);
        if (bytes <= selection.bytes) {
            QMessageBox::warning(this, windowTitle(), tr("Choose a capacity larger than the selected files."));
            return;
        }
        if (filesystem->currentText() == "FAT" && selection.largestFile >= (1LL << 32)) {
            QMessageBox::warning(this, windowTitle(), tr("FAT cannot store a file of 4 GiB or more. Choose another file system."));
            filesystem->setFocus();
            return;
        }
        const QStorageInfo storage(parent);
        if (storage.bytesTotal() > 0 && storage.bytesAvailable() >= 0 && bytes > storage.bytesAvailable()) {
            QMessageBox::warning(this, windowTitle(), tr("Insufficient free space."));
            return;
        }

        // Never give the formatter an existing path. Publish only a completed
        // regular file, even when a concurrent creator chose the same name.
        QTemporaryDir stage(parent + "/.luna-volume-XXXXXX");
        if (!stage.isValid()) {
            QMessageBox::warning(this, windowTitle(), stage.errorString());
            return;
        }
        const auto temporary = stage.filePath("volume.hc");
        const QStringList args{"--create", "--volume-type=normal", "--size=" + QString::number(bytes),
            "--encryption=" + encryption->currentText(), "--hash=" + hash->currentText(),
            "--filesystem=" + filesystem->currentText(), temporary};
        if (Console(this, windowTitle(), args).exec() != Accepted)
            return;
        const QFileInfo result(temporary);
        if (!result.isFile() || result.isSymLink() || result.size() != bytes
            || ::renameat2(AT_FDCWD, QFile::encodeName(temporary), AT_FDCWD, QFile::encodeName(target),
                           RENAME_NOREPLACE) != 0) {
            QMessageBox::warning(this, windowTitle(), tr("Could not save the new VeraCrypt volume."));
            return;
        }
        created = target;
        accept();
    }
};
}

QString createContainer(QWidget *parent, const QString &folder, const QStringList &sources) {
    Create dialog(parent, folder, sources);
    return dialog.exec() == QDialog::Accepted ? dialog.created : QString();
}

void changePassword(QWidget *parent, const QString &path) {
    const auto title = QObject::tr("Change password, PIM or keyfiles");
    bool accepted = false;
    const auto kdf = QInputDialog::getItem(parent, title, QObject::tr("Key derivation"),
        QStringList{QObject::tr("Keep current setting")} + hashes, 0, false, &accepted);
    if (!accepted)
        return;
    QStringList arguments{"--change"};
    if (hashes.contains(kdf))
        arguments << "--new-hash=" + kdf;
    Console(parent, title, arguments << path).exec();
}
}
