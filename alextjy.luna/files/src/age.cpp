#include "age.h"
#include "k1.h"
#include "archives.h"
#include "components.h"
#include "skin.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QGroupBox>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QShortcut>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QTabBar>
#include <QTemporaryFile>
#include <QThread>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <csignal>
#include <fcntl.h>
#include <pty.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Age {
qsizetype encryptedSuffix(const QString &name) {
    for (const auto &suffix : extensions)
        if (name.endsWith(suffix, Qt::CaseInsensitive))
            return suffix.size();
    return 0;
}

bool encryptedSelection(const QStringList &paths) {
    return !paths.isEmpty() && std::ranges::all_of(paths, [](const QString &path) {
        return encryptedSuffix(path) && QFileInfo(path).isFile();
    });
}

namespace {
QLabel *note(const QString &text = {}) {
    auto *label = new QLabel;
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setText(text);
    return label;
}

struct Job {
    Action action;
    QStringList options;
    QString source;
    QString destination;
    QStringList members;
    bool protectKey = false;
    bool requirePq = false;
};

// One job publishes one result. Both processes of a protected key operation
// and the archive writer, if used, must succeed before publication.
class Operation final : public QDialog {
public:
    Operation(QWidget *parent, const Job &job) : QDialog(parent), job(job) {
        setWindowTitle(parent->windowTitle());
        setObjectName("ageOperation");
        auto *layout = K1::dialogLayout(this);
        auto *page = new QWidget;
        auto *body = new QVBoxLayout(page);
        body->setContentsMargins(0, 0, 0, 0);
        const auto name = QFileInfo(job.destination.isEmpty() ? job.source : job.destination).fileName();
        body->addWidget(note(tr("Processing %1…").arg(name)));
        auto *progress = new QProgressBar;
        progress->setRange(0, 0);
        body->addWidget(progress);
        body->addWidget(message);
        body->addWidget(prompt);
        prompt->setBuddy(reply);
        reply->setObjectName("ageReply");
        reply->setEchoMode(QLineEdit::Password);
        reply->setInputMethodHints(Qt::ImhHiddenText | Qt::ImhSensitiveData | Qt::ImhNoPredictiveText);
        reply->setContextMenuPolicy(Qt::NoContextMenu);
        body->addWidget(reply);
        body->addWidget(reveal);
        body->addStretch();
        layout->addWidget(scrollPage(page), 1);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
        buttons->addButton(submit, QDialogButtonBox::ActionRole);
        layout->addWidget(buttons);
        for (auto *button : findChildren<QPushButton *>())
            button->setAutoDefault(false);
        reply->hide();
        reveal->hide();
        submit->hide();
        message->hide();
        prompt->hide();
        connect(buttons, &QDialogButtonBox::rejected, this, &Operation::reject);
        connect(reply, &QLineEdit::returnPressed, submit, &QPushButton::click);
        connect(submit, &QPushButton::clicked, this, &Operation::answer);
        connect(reveal, &QCheckBox::toggled, this, [this](bool visible) {
            reply->setEchoMode(visible ? QLineEdit::Normal : QLineEdit::Password);
        });
        connect(&reader, &QSocketNotifier::activated, this, &Operation::readTerminal);
        resizeForScreen(this, {500, 232});
        QTimer::singleShot(0, this, &Operation::start);
    }

    ~Operation() override {
        stop = true;
        reader.setEnabled(false);
        for (auto *child : {&process, &producer}) {
            child->disconnect(this);
            if (child->state() != QProcess::NotRunning) {
                // Each tool and its plugins share a private process group.
                if (child->processId() > 0)
                    ::kill(-pid_t(child->processId()), SIGKILL);
                child->kill();
                child->waitForFinished();
            }
        }
        if (writer)
            writer->wait();
        if (master >= 0)
            ::close(master);
        if (slave >= 0)
            ::close(slave);
    }

    QString error;
    QString warning;
    QString publicKey;
    QJsonObject metadata;

private:
    const Job &job;
    QProcess process, producer;
    QThread *writer = nullptr;
    std::atomic_bool stop = false;
    QString archiveError;
    int pending = 0;
    QString folder;
    std::unique_ptr<Files::CopyDirectory> directory;
    QTemporaryFile output;
    QByteArray sourceStamp;
    QByteArray diagnostic;
    int master = -1;
    int slave = -1;
    QSocketNotifier reader{QSocketNotifier::Read, this};
    QByteArray terminal;
    QLabel *message = note();
    QLabel *prompt = note();
    QLineEdit *reply = new QLineEdit;
    QCheckBox *reveal = new QCheckBox(tr("Show generated passphrase"));
    QPushButton *submit = new QPushButton(tr("Continue"));
    bool choice = false;
    bool generated = false;

    void fail(const QString &reason) {
        error = reason;
        reject();
    }

    // age opens /dev/tty independently of the data stream. Keep echo off
    // even between prompts. Never send a secret via argv, the environment,
    // standard input, a clipboard or a terminal history widget.
    bool openTerminal() {
        termios state{};
        if (::openpty(&master, &slave, nullptr, nullptr, nullptr) != 0
            || ::fcntl(master, F_SETFL, O_NONBLOCK) < 0
            || ::fcntl(master, F_SETFD, FD_CLOEXEC) < 0
            || ::fcntl(slave, F_SETFD, FD_CLOEXEC) < 0
            || ::tcgetattr(slave, &state) != 0)
            return false;
        state.c_lflag &= ~(ECHO | ECHONL);
        if (::tcsetattr(slave, TCSANOW, &state) != 0)
            return false;
        reader.setSocket(master);
        reader.setEnabled(true);
        return true;
    }

    void readTerminal() {
        char buffer[4096];
        for (;;) {
            const auto count = ::read(master, buffer, sizeof buffer);
            if (count < 0 && errno == EINTR)
                continue;
            if (count <= 0)
                break;
            terminal.append(buffer, count);
            if (terminal.size() > 65536)
                return fail(tr("The age prompt was too long."));
        }
        // age clears its last prompt with CRLF, cursor up and erase line.
        const auto clear = terminal.lastIndexOf("\033[K");
        if (clear >= 0)
            terminal.remove(0, clear + 3);
        const QByteArray prefix = "age: using autogenerated passphrase \"";
        if (terminal.startsWith(prefix)) {
            const auto end = terminal.indexOf('"', prefix.size());
            if (end < 0)
                return;
            generated = true;
            reply->setReadOnly(true);
            reply->setText(QString::fromUtf8(terminal.constData() + prefix.size(), end - prefix.size()));
            terminal.fill(0);
            terminal.clear();
            reveal->show();
            prompt->setText(tr("Record this passphrase before saving. You will need it to decrypt the file."));
            submit->setText(tr("I saved the passphrase"));
        } else {
            if (!terminal.endsWith(' ') || generated)
                return;
            const auto text = QString::fromUtf8(terminal).trimmed();
            choice = text.contains("(press [1]") && text.contains("or [2]");
            if (text.startsWith("Enter passphrase (leave empty"))
                prompt->setText(tr("Enter a passphrase or leave it blank to let age generate one."));
            else if (text == "Confirm passphrase:")
                prompt->setText(tr("Enter the passphrase again."));
            else if (text == "Enter passphrase:")
                prompt->setText(tr("Enter the passphrase to decrypt this file."));
            else if (text.startsWith("Enter passphrase for ") && text.contains('"'))
                prompt->setText(tr("Enter the passphrase for %1.").arg(text.sliced(text.indexOf('"')).chopped(1)));
            else
                prompt->setText(text);
        }
        prompt->show();
        reply->show();
        submit->show();
        if (generated)
            reveal->setFocus();
        else
            reply->setFocus();
    }

    void answer() {
        if (reply->isHidden())
            return;
        if (generated) {
            generated = false;
            reveal->hide();
        } else {
            if (choice && reply->text() != "1" && reply->text() != "2") {
                message->setText(tr("Enter 1 or 2 to answer the plugin."));
                message->show();
                return;
            }
            auto bytes = reply->text().toUtf8();
            // Canonical terminal input interprets some control bytes as
            // editing or signal characters. Reject rather than change a key.
            if (bytes.size() > 4095 || std::ranges::any_of(bytes, [](unsigned char ch) {
                    return ch < 32 || ch == 127;
                })) {
                bytes.fill(0);
                message->setText(tr("Enter a single line of up to 4095 bytes."));
                message->show();
                return;
            }
            if (!choice)
                bytes += '\r';
            const auto count = ::write(master, bytes.constData(), bytes.size());
            bytes.fill(0);
            if (count != bytes.size())
                return fail(tr("Could not send the reply to age."));
            terminal.clear();
        }
        reply->clear();
        reply->hide();
        prompt->hide();
        message->hide();
        submit->hide();
        if (!pending)
            publish();
    }

    bool prepareOutput() {
        const QFileInfo file(job.destination);
        folder = file.dir().canonicalPath();
        if (folder.isEmpty() || !Files::validName(file.fileName()))
            return false;
        directory = std::make_unique<Files::CopyDirectory>(folder);
        if (!directory->matches(folder))
            return false;
        output.setFileTemplate(directory->path() + "/.luna-age-XXXXXX");
        struct stat st{};
        return output.open() && ::fstat(output.handle(), &st) == 0 && (st.st_mode & 077) == 0;
    }

    void start() {
        if (!job.source.isEmpty()) {
            sourceStamp = Files::identity(job.source);
            if (sourceStamp.isEmpty() || !QFileInfo(job.source).isFile())
                return fail(tr("Cannot open %1.").arg(job.source));
        }
        if (job.action == Action::Inspect) {
            const auto program = componentExecutable(Component::AgeInspect);
            if (program.isEmpty())
                return fail(tr("Install age-inspect with age to read file details."));
            launch(process, program, {"--json", "--", job.source});
            return;
        }
        if (Files::exists(job.destination))
            return fail(tr("Choose a new file name. The destination already exists."));
        if (!prepareOutput())
            return fail(tr("Choose a writable folder that supports private files."));
        const auto age = componentExecutable(Component::Age);
        if ((job.action != Action::Keygen || job.protectKey) && !openTerminal())
            return fail(tr("Could not open a private terminal for age."));
        if (job.action == Action::Keygen) {
            const auto keygen = componentExecutable(Component::AgeKeygen);
            if (keygen.isEmpty())
                return fail(tr("Install age-keygen with age to manage keys."));
            const bool convert = !job.source.isEmpty();
            if (job.protectKey) {
                producer.setStandardOutputProcess(&process);
                if (convert) {
                    launch(process, keygen, {"-y"});
                    launch(producer, age, {"--decrypt", "--", job.source});
                } else {
                    launch(process, age, {"--encrypt", "--passphrase"});
                    launch(producer, keygen, job.options);
                }
            } else {
                launch(process, keygen, convert ? QStringList{"-y", "--", job.source} : job.options);
            }
            return;
        }
        if (job.members.isEmpty()) {
            launch(process, age, job.options + QStringList{"--", job.source});
            return;
        }

        // Stream the existing archive engine into age. No plaintext archive
        // is written to disk. A closed consumer must only stop this writer.
        int pipeEnds[2];
        if (::pipe2(pipeEnds, O_CLOEXEC) < 0)
            return fail(tr("Could not start the archive stream."));
        launch(process, age, job.options, pipeEnds[0]);
        ::close(pipeEnds[0]);
        ++pending;
        writer = QThread::create([this, fd = pipeEnds[1]] {
            sigset_t blocked;
            sigemptyset(&blocked);
            sigaddset(&blocked, SIGPIPE);
            pthread_sigmask(SIG_BLOCK, &blocked, nullptr);
            Files::Change change{Files::Action::Compress, {}, directory->path() + "/input.tar"};
            change.members = job.members;
            Archives::Task task{&stop};
            archiveError = Archives::create(change, QString("/proc/self/fd/%1").arg(fd), task);
            ::close(fd);
        });
        writer->setParent(this);
        connect(writer, &QThread::finished, this, [this] {
            if (!archiveError.isEmpty())
                return fail(archiveError);
            finished();
        });
        writer->start();
    }

    void launch(QProcess &child, const QString &program, const QStringList &args, int input = -1) {
        ++pending;
        auto env = QProcessEnvironment::systemEnvironment();
        env.remove("AGEDEBUG"); // plugin protocol traces can include file keys
        env.remove("AGE_PASSPHRASE");
        env.remove("AGE_PASSPHRASE_FD");
        if (job.requirePq)
            env.insert("AGE_PQC_REQUIRED", "YES");
        child.setProcessEnvironment(env);
        const bool finalOutput = &child == &process && job.action != Action::Inspect;
        const int file = finalOutput ? output.handle() : -1;
        if (finalOutput)
            child.setProcessChannelMode(QProcess::ForwardedOutputChannel);
        if (input >= 0)
            child.setInputChannelMode(QProcess::ForwardedInputChannel);
        const int tty = program == componentExecutable(Component::Age) ? slave : -1;
        child.setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors
                                       | QProcess::UnixProcessFlag::DisableCoreDumps);
        child.setChildProcessModifier([&child, tty, input, file] {
            if (::setsid() < 0 || (tty >= 0 && ::ioctl(tty, TIOCSCTTY, 0) < 0)
                || (input >= 0 && ::dup2(input, STDIN_FILENO) < 0)
                || (file >= 0 && ::dup2(file, STDOUT_FILENO) < 0))
                child.failChildProcessModifier("age", errno);
        });
        connect(&child, &QProcess::readyReadStandardError, this, [this, &child] {
            const auto bytes = child.readAllStandardError();
            diagnostic = (diagnostic + bytes).right(65536);
            if (bytes.contains(" plugin: ") || bytes.contains("waiting on ")) {
                message->setText(QString::fromUtf8(bytes.left(2048)).trimmed());
                message->show();
            }
        });
        connect(&child, &QProcess::errorOccurred, this, [this, program](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                fail(tr("Could not start %1.").arg(QFileInfo(program).fileName()));
        });
        connect(&child, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            if (code != 0 || status != QProcess::NormalExit)
                return fail(failure());
            finished();
        });
        child.start(program, args);
        child.closeWriteChannel();
    }

    QString failure() const {
        // Never echo untrusted input, key material or raw diagnostics.
        if (diagnostic.contains("passphrases didn't match"))
            return tr("The passphrases did not match. Try again.");
        if (diagnostic.contains("incorrect passphrase"))
            return tr("Incorrect passphrase. Try again.");
        if (diagnostic.contains("plugin not found"))
            return tr("Install the required age plugin and check your PATH.");
        if (diagnostic.contains("not passphrase-encrypted, identities are required"))
            return tr("Choose an identity file or plugin for this encrypted file.");
        if (diagnostic.contains("file is passphrase-encrypted but identities"))
            return tr("Remove the identities and plugins to decrypt with a passphrase.");
        if (diagnostic.contains("incompatible") || diagnostic.contains("not post-quantum"))
            return tr("Check the post-quantum setting. Use compatible recipients together.");
        if (diagnostic.contains("no space left"))
            return tr("There is not enough space on the destination drive.");
        if (job.action == Action::Inspect)
            return tr("age-inspect could not read the encrypted file.");
        if (job.action == Action::Keygen)
            return tr("Could not process the age key. Check the identity file and output folder.");
        if (job.action == Action::Decrypt)
            return tr("Decryption failed. Check the identities and the integrity of the encrypted file.");
        return tr("Encryption failed. Check the recipients, plugins and input files.");
    }

    void finished() {
        if (--pending > 0)
            return;
        if (job.action == Action::Inspect) {
            metadata = QJsonDocument::fromJson(process.readAllStandardOutput()).object();
            if (metadata.isEmpty())
                return fail(failure());
            accept();
            return;
        }
        if (master >= 0)
            readTerminal();
        if (!generated)
            publish();
    }

    void publish() {
        if (!job.source.isEmpty() && sourceStamp != Files::identity(job.source))
            return fail(tr("The input changed during the operation. Try again."));
        if (diagnostic.contains("future quantum computer"))
            warning = tr("age reported that this file lacks post-quantum protection.");
        if (diagnostic.contains("ignoring unsupported SSH key"))
            warning += " " + tr("age skipped unsupported SSH keys.");
        if (job.action == Action::Keygen) {
            if (job.source.isEmpty()) {
                for (const auto &line : diagnostic.split('\n'))
                    if (line.startsWith("Public key: age1"))
                        publicKey = QString::fromLatin1(line.mid(12)).trimmed();
            } else if (output.seek(0)) {
                // Read only the conversion result from our pinned descriptor.
                // The destination name may be replaced after publication.
                publicKey = QString::fromLatin1(output.read(1024 * 1024)).trimmed();
            }
        }
        const auto target = directory->path() + "/" + QFileInfo(job.destination).fileName();
        if (!directory->matches(folder) || QFileInfo(job.destination).dir().canonicalPath() != folder
            || (job.action != Action::Decrypt && output.size() == 0)
            || ::fsync(output.handle()) != 0)
            return fail(tr("Could not save the result. Check the destination and free space."));
        // Only materialize the temporary name now on filesystems with O_TMPFILE.
        const auto temporary = output.fileName();
        if (::renameat2(AT_FDCWD, QFile::encodeName(temporary), AT_FDCWD,
                        QFile::encodeName(target), RENAME_NOREPLACE) != 0)
            return fail(errno == EEXIST ? tr("Choose a new file name. The destination already exists.")
                                       : tr("Could not save the result. Check the destination and free space."));
        output.setAutoRemove(false);
        accept();
    }
};

QPushButton *removeButton(QTreeWidget *list) {
    auto *button = new QPushButton(art("remove"), QObject::tr("Remove"));
    button->setEnabled(false);
    QObject::connect(list, &QTreeWidget::itemSelectionChanged, button, [button, list] {
        button->setEnabled(!list->selectedItems().isEmpty());
    });
    QObject::connect(button, &QPushButton::clicked, list, [list] { qDeleteAll(list->selectedItems()); });
    new QShortcut(QKeySequence::Delete, list, [button] { button->click(); }, Qt::WidgetWithChildrenShortcut);
    return button;
}

QTreeWidget *itemList(const QString &name) {
    auto *list = new QTreeWidget;
    K1::rows(list, K1::buttonHeight);
    list->setAccessibleName(name);
    list->setHeaderHidden(true);
    list->setRootIsDecorated(false);
    list->setSelectionMode(QTreeWidget::ExtendedSelection);
    list->setMinimumHeight(72);
    list->setTextElideMode(Qt::ElideMiddle);
    return list;
}

// Keep the ordered -i/-j sequence on each page. Decryption identities must
// never silently become additional encryption recipients when changing tabs.
class Access final : public QWidget {
public:
    Access(const QString &folder, bool encrypt) : folder(folder) {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        auto *row = new QHBoxLayout;
        list = itemList(encrypt ? tr("Recipients") : tr("Identities"));
        list->setObjectName(encrypt ? "ageRecipients" : "ageIdentities");
        list->setColumnCount(2);
        list->setColumnWidth(0, 130);
        list->setMaximumHeight(78);
        layout->addWidget(list);
        layout->addLayout(buttons);
        if (encrypt) {
            auto *publicOptions = new QHBoxLayout;
            auto *key = new QPushButton(tr("Public keys…"));
            publicOptions->addWidget(key);
            connect(key, &QPushButton::clicked, this, &Access::publicKeys);
            publicOptions->addWidget(filesButton("-R", tr("Recipient files…"), tr("Recipient file")));
            buttons->addLayout(publicOptions);
        }
        buttons->addLayout(row, 1);
        row->addWidget(filesButton("-i", tr("Identity files…"), tr("Identity file")));
        auto *plugin = new QPushButton(tr("Plugin…"));
        row->addWidget(plugin);
        connect(plugin, &QPushButton::clicked, this, &Access::addPlugin);
        row->addStretch();
        row->addWidget(removeButton(list));
        layout->addWidget(note(encrypt
            ? tr("Each recipient can decrypt the file. Use age, SSH or plugin keys of the same security level.")
            : tr("For a passphrase, leave this list empty. Otherwise add age, SSH or plugin identities in order.")));
    }

    QStringList options() const {
        QStringList result;
        for (int i = 0; i < list->topLevelItemCount(); ++i) {
            const auto *item = list->topLevelItem(i);
            result << item->data(0, Qt::UserRole).toString() << item->text(1);
        }
        return result;
    }

    void setCompact(bool compact) {
        buttons->setDirection(compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    }

private:
    const QString folder;
    QTreeWidget *list;
    QBoxLayout *buttons = new QHBoxLayout;

    void add(const QString &option, const QString &type, const QString &value) {
        for (auto *item : list->findItems(value, Qt::MatchExactly, 1))
            if (item->data(0, Qt::UserRole) == option)
                return;
        auto *item = new QTreeWidgetItem(list, {type, value});
        item->setData(0, Qt::UserRole, option);
        item->setToolTip(1, value.toHtmlEscaped());
        list->setCurrentItem(item);
    }

    QPushButton *filesButton(const QString &option, const QString &label, const QString &type) {
        auto *button = new QPushButton(label);
        connect(button, &QPushButton::clicked, this, [this, option, label, type] {
            const auto paths = QFileDialog::getOpenFileNames(this, label, folder);
            for (const auto &path : paths)
                add(option, type, path);
        });
        return button;
    }

    void publicKeys() {
        QInputDialog dialog(this);
        dialog.setWindowTitle(tr("Add public keys"));
        dialog.setLabelText(tr("One public key per line (age1…, ssh-ed25519 or ssh-rsa)"));
        dialog.setOption(QInputDialog::UsePlainTextEditForTextInput);
        resizeForScreen(&dialog, {520, 270});
        if (dialog.exec() != QDialog::Accepted)
            return;
        QStringList keys;
        // Only public formats can reach -r. Drop free-form SSH comments.
        static const QRegularExpression publicKey(
            R"(^(age1[a-z0-9+._-]+|ssh-(?:ed25519|rsa)[ \t]+[A-Za-z0-9+/]+=*)(?:[ \t]+.*)?$)");
        for (const auto &line : dialog.textValue().split('\n')) {
            const auto value = line.trimmed();
            if (value.isEmpty() || value.startsWith('#'))
                continue;
            const auto match = publicKey.match(value);
            if (!match.hasMatch()) {
                QMessageBox::warning(this, dialog.windowTitle(),
                    tr("Use public keys here. Add private keys with Identity files."));
                return;
            }
            keys << match.captured(1);
        }
        for (const auto &key : keys)
            add("-r", tr("Public key"), key);
    }

    void addPlugin() {
        const auto name = QInputDialog::getText(this, tr("Add plugin"),
            tr("Name after age-plugin- for a plugin that needs no identity file (-j)")).trimmed();
        if (name.isEmpty())
            return;
        static const QRegularExpression valid("^[a-zA-Z0-9+._-]+$");
        if (!valid.match(name).hasMatch() || name.startsWith("AGE-", Qt::CaseInsensitive)
            || QStandardPaths::findExecutable("age-plugin-" + name).isEmpty()) {
            QMessageBox::warning(this, tr("Add plugin"), tr("Install the required age plugin and check your PATH."));
            return;
        }
        add("-j", tr("Plugin"), name);
    }
};

QString details(const QJsonObject &data) {
    QStringList types;
    for (const auto &value : data["stanza_types"].toArray())
        types << value.toString();
    const auto pq = data["postquantum"].toString();
    const auto yes = QObject::tr("Yes");
    const auto no = QObject::tr("No");
    const auto sizes = data["sizes"].toObject();
    auto bytes = [&](const char *field) { return QLocale().toString(sizes[field].toInteger()); };
    return QStringList{
        QObject::tr("Format: %1").arg(data["version"].toString()),
        QObject::tr("Recipient types: %1").arg(types.join(", ")),
        QObject::tr("Post-quantum: %1").arg(pq == "yes" ? yes : pq == "no" ? no : QObject::tr("Unknown")),
        QObject::tr("ASCII armor: %1").arg(data["armor"].toBool() ? yes : no),
        QObject::tr("Payload: %1 bytes").arg(bytes("min_payload")),
        QObject::tr("Header: %1 bytes").arg(bytes("header")),
        QObject::tr("Encryption overhead: %1 bytes").arg(bytes("overhead")),
        QObject::tr("Armor overhead: %1 bytes").arg(bytes("armor"))
    }.join('\n');
}

class Panel final : public QDialog {
public:
    Panel(QWidget *parent, Action action, const QString &folder, const QStringList &paths)
        : QDialog(parent), folder(QFileInfo(folder).isDir() ? folder : QDir::homePath()) {
        setObjectName("agePanel");
        setWindowTitle(tr("age Control Panel"));
        setWindowIcon(art("age"));
        auto *layout = K1::toolLayout(this);
        K1::band(layout, banner(), tabs, "age");
        tabs->setObjectName("ageActions");
        tabs->setExpanding(false);
        tabs->setUsesScrollButtons(true);
        for (const auto &[mode, label] : QList<QPair<Action, QString>>{
                 {Action::Encrypt, tr("Encrypt")}, {Action::Decrypt, tr("Decrypt")},
                 {Action::Keygen, tr("Keys")}, {Action::Inspect, tr("Inspect")}}) {
            const int index = tabs->addTab(label);
            tabs->setTabData(index, int(mode));
        }
        auto *content = new QWidget;
        auto *body = new QVBoxLayout(content);
        body->setContentsMargins(K1::inset, K1::inset, K1::inset, K1::inset);
        body->setSpacing(K1::gap);
        tabs->setTabIcon(0, art("lock"));
        tabs->setTabIcon(1, art("opened"));
        tabs->setTabIcon(2, art("settings"));
        tabs->setTabIcon(3, art("info"));
        panes->setSpacing(0);
        panes->addWidget(tabs);
        layout->addLayout(panes, 1);
        body->addWidget(inputs(), 1);
        body->addWidget(protection());
        body->addWidget(keyOptions());
        body->addWidget(destination());
        body->addWidget(json);
        result->setObjectName("ageResult");
        result->setReadOnly(true);
        result->setFont(K1::monoFont(K1::small));
        result->setMinimumHeight(110);
        result->setUndoRedoEnabled(false);
        body->addWidget(result, 2);
        panes->addWidget(scrollPage(content), 1);
        auto *footer = K1::footer(layout, tabs);
        status->setObjectName("ageStatus");
        footer->addWidget(status, 1);
        run->setObjectName("ageRun");
        footer->addWidget(run);
        auto *close = new QPushButton(tr("&Close"));
        footer->addWidget(close);
        for (auto *button : findChildren<QPushButton *>())
            button->setAutoDefault(false);
        connect(close, &QPushButton::clicked, this, &QDialog::reject);
        connect(run, &QPushButton::clicked, this, &Panel::execute);
        connect(tabs, &QTabBar::currentChanged, this, [this] {
            path->clear();
            refresh();
        });
        connect(json, &QCheckBox::toggled, this, &Panel::showDetails);
        connect(files->model(), &QAbstractItemModel::rowsRemoved, this, &Panel::refresh);
        if (action == Action::Panel && encryptedSelection(paths))
            action = Action::Decrypt;
        for (int i = 0; i < tabs->count(); ++i)
            if (tabs->tabData(i).toInt() == int(action))
                tabs->setCurrentIndex(i);
        if (action == Action::Keygen && paths.size() == 1 && QFileInfo(paths.first()).isFile()) {
            identity->setText(paths.first());
            keyType->setCurrentIndex(2);
        } else {
            addFiles(paths);
        }
        refresh();
        resizeForScreen(this, {900, 610});
        if (action == Action::Inspect && !paths.isEmpty())
            QTimer::singleShot(0, this, [this] {
                if (this->action() == Action::Inspect && reports.isEmpty())
                    execute();
            });
    }

private:
    const QString folder;
    QTabBar *tabs = K1::navigation();
    QLabel *hint = note();
    QGroupBox *input = new QGroupBox(tr("Input"));
    QTreeWidget *files = itemList(tr("Input files and folders"));
    QPushButton *addFolder = new QPushButton(art("folder"), tr("Add folder…"));
    QBoxLayout *panes = new QHBoxLayout;
    QBoxLayout *inputActions = new QHBoxLayout;
    QBoxLayout *encryptionOptions = new QHBoxLayout;
    QCheckBox *archive = new QCheckBox(tr("Combine into one TAR archive"));
    QCheckBox *armor = new QCheckBox(tr("ASCII armor (.age.txt)"));
    QGroupBox *access = new QGroupBox;
    QComboBox *method = new QComboBox;
    Access *recipients = new Access(folder, true);
    Access *identities = new Access(folder, false);
    QCheckBox *pq = new QCheckBox(tr("Require post-quantum protection"));
    QGroupBox *keys = new QGroupBox(tr("age keys"));
    QComboBox *keyType = new QComboBox;
    QCheckBox *protect = new QCheckBox;
    QWidget *keyInput = new QWidget;
    QLineEdit *identity = new QLineEdit;
    QWidget *output = new QWidget;
    QLabel *outputLabel = new QLabel;
    QLineEdit *path = new QLineEdit;
    QString automaticPath;
    bool directoryMode = false;
    bool working = false;
    QCheckBox *json = new QCheckBox(tr("Show JSON"));
    QPlainTextEdit *result = new QPlainTextEdit;
    QList<QPair<QString, QJsonObject>> reports;
    QLabel *status = note();
    QPushButton *run = new QPushButton;

    Action action() const { return Action(tabs->tabData(tabs->currentIndex()).toInt()); }
    bool converting() const { return keyType->currentIndex() == 2; }
    bool packing() const { return action() == Action::Encrypt && archive->isChecked(); }
    bool batch() const { return action() != Action::Keygen && !packing() && files->topLevelItemCount() > 1; }

    void resizeEvent(QResizeEvent *event) override {
        QDialog::resizeEvent(event);
        const bool side = width() >= K1::rail + 575;
        tabs->setShape(side ? QTabBar::RoundedWest : QTabBar::RoundedNorth);
        panes->setDirection(side ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
        const bool compact = width() < 575;
        const auto direction = compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
        inputActions->setDirection(direction);
        encryptionOptions->setDirection(direction);
        recipients->setCompact(compact);
        files->setColumnWidth(0, compact ? 140 : 215);
    }

    QWidget *banner() {
        auto *widget = new QWidget;
        widget->setObjectName("ageBanner");
        auto *row = K1::header(widget);
        auto *icon = new QLabel;
        icon->setPixmap(windowIcon().pixmap(40));
        row->addWidget(icon);
        auto *labels = new QVBoxLayout;
        auto *title = new QLabel(tr("age file encryption"));
        title->setObjectName("ageTitle");
        K1::headingLabel(title);
        labels->addWidget(title);
        labels->addWidget(hint);
        row->addLayout(labels, 1);
        return widget;
    }

    QWidget *inputs() {
        auto *layout = new QVBoxLayout(input);
        auto *row = new QHBoxLayout;
        auto *add = new QPushButton(art("file"), tr("Add files…"));
        K1::rows(files, K1::row);
        files->setObjectName("ageFiles");
        files->setColumnCount(2);
        files->setColumnWidth(0, 215);
        layout->addWidget(files);
        row->addWidget(add);
        row->addWidget(addFolder);
        row->addWidget(removeButton(files));
        row->addStretch();
        inputActions->addLayout(row, 1);
        inputActions->addWidget(archive);
        layout->addLayout(inputActions);
        connect(add, &QPushButton::clicked, this, [this] {
            addFiles(QFileDialog::getOpenFileNames(this, tr("Add files…"), folder));
        });
        connect(addFolder, &QPushButton::clicked, this, [this] {
            const auto dir = QFileDialog::getExistingDirectory(this, tr("Add folder…"), folder);
            if (!dir.isEmpty())
                addFiles({dir});
        });
        archive->setObjectName("ageArchive");
        connect(archive, &QCheckBox::clicked, this, &Panel::refresh);
        return input;
    }

    void addFiles(const QStringList &paths) {
        for (const auto &path : paths) {
            const auto file = QFileInfo(path).absoluteFilePath();
            if (!files->findItems(file, Qt::MatchExactly, 1).isEmpty())
                continue;
            const QFileInfo info(file);
            auto *item = new QTreeWidgetItem(files, {info.fileName(), file});
            item->setIcon(0, art(info.isDir() ? "folder" : encryptedSuffix(file) ? "age" : "file"));
            item->setToolTip(1, file.toHtmlEscaped());
        }
        if (files->topLevelItemCount() > 1)
            archive->setChecked(true);
        refresh();
    }

    QWidget *protection() {
        auto *layout = new QVBoxLayout(access);
        method->setObjectName("ageMethod");
        method->setAccessibleName(tr("Encryption method"));
        method->addItems({tr("Passphrase"), tr("Recipients, identities and plugins")});
        encryptionOptions->addWidget(method, 1);
        armor->setObjectName("ageArmor");
        encryptionOptions->addWidget(armor);
        layout->addLayout(encryptionOptions);
        layout->addWidget(recipients);
        layout->addWidget(identities);
        pq->setObjectName("ageRequirePq");
        layout->addWidget(pq);
        connect(method, &QComboBox::currentIndexChanged, this, &Panel::refresh);
        connect(armor, &QCheckBox::toggled, this, &Panel::refresh);
        return access;
    }

    QWidget *keyOptions() {
        auto *layout = new QVBoxLayout(keys);
        keyType->setObjectName("ageKeyType");
        keyType->setAccessibleName(tr("Key operation"));
        keyType->addItems({tr("Generate a post-quantum key (ML-KEM-768 + X25519)"),
                           tr("Generate a classic key (X25519)"), tr("Export public keys from an age identity file")});
        layout->addWidget(keyType);
        auto *row = new QHBoxLayout(keyInput);
        row->setContentsMargins(0, 0, 0, 0);
        identity->setObjectName("ageIdentity");
        identity->setPlaceholderText(tr("age identity file"));
        identity->setAccessibleName(identity->placeholderText());
        row->addWidget(identity, 1);
        auto *browse = new QPushButton(tr("Browse…"));
        row->addWidget(browse);
        layout->addWidget(keyInput);
        protect->setObjectName("ageProtectKey");
        layout->addWidget(protect);
        connect(browse, &QPushButton::clicked, this, [this] {
            const auto chosen = QFileDialog::getOpenFileName(this, tr("age identity file"), folder);
            if (!chosen.isEmpty())
                identity->setText(chosen);
        });
        connect(identity, &QLineEdit::textChanged, this, [this](const QString &file) {
            protect->setChecked(encryptedSuffix(file));
        });
        connect(keyType, &QComboBox::currentIndexChanged, this, [this] {
            path->clear();
            protect->setChecked(converting() && encryptedSuffix(identity->text()));
            refresh();
        });
        connect(protect, &QCheckBox::toggled, this, &Panel::refresh);
        return keys;
    }

    QWidget *destination() {
        auto *row = new QHBoxLayout(output);
        row->setContentsMargins(0, 0, 0, 0);
        path->setObjectName("ageOutput");
        outputLabel->setBuddy(path);
        auto *choose = new QPushButton(tr("Browse…"));
        row->addWidget(outputLabel);
        row->addWidget(path, 1);
        row->addWidget(choose);
        connect(choose, &QPushButton::clicked, this, [this] {
            const auto chosen = batch() ? QFileDialog::getExistingDirectory(this, outputLabel->text(), path->text())
                : QFileDialog::getSaveFileName(this, outputLabel->text(), path->text(), {}, nullptr,
                                               QFileDialog::DontConfirmOverwrite);
            if (!chosen.isEmpty())
                path->setText(chosen);
        });
        return output;
    }

    QString suggested(const QString &dir, const QString &source) const {
        QString name = QFileInfo(source).fileName();
        if (action() == Action::Keygen) {
            name = converting() ? "recipients.txt" : protect->isChecked() ? "key.txt.age" : "key.txt";
        } else if (action() == Action::Decrypt) {
            const auto suffix = encryptedSuffix(name);
            if (suffix && name.size() > suffix)
                name.chop(suffix);
            else
                name += ".decrypted";
        } else {
            if (packing())
                name = (files->topLevelItemCount() > 1 ? tr("Archive") : name) + ".tar";
            if (armor->isChecked()) {
                const auto base = QDir(dir).filePath(name);
                QString candidate = base + ".age.txt";
                for (int n = 2; Files::exists(candidate); ++n)
                    candidate = base + " (" + QString::number(n) + ").age.txt";
                return candidate;
            }
            name += ".age";
        }
        return Files::availableName(QDir(dir).filePath(name));
    }

    QStringList sources() const {
        QStringList paths;
        for (int i = 0; i < files->topLevelItemCount(); ++i)
            paths << files->topLevelItem(i)->text(1);
        return paths;
    }

    void refresh() {
        const bool encrypt = action() == Action::Encrypt;
        const bool decrypt = action() == Action::Decrypt;
        const bool inspect = action() == Action::Inspect;
        const bool keygen = action() == Action::Keygen;
        const auto paths = sources();
        const bool hasFolder = std::any_of(paths.cbegin(), paths.cend(), [](const QString &file) {
            return QFileInfo(file).isDir();
        });
        input->setVisible(!keygen);
        files->setMaximumHeight(encrypt && method->currentIndex() == 0 ? QWIDGETSIZE_MAX : 96);
        addFolder->setVisible(encrypt);
        archive->setVisible(encrypt);
        archive->setEnabled(!hasFolder);
        if (hasFolder)
            archive->setChecked(true);
        access->setVisible(encrypt || decrypt);
        access->setTitle(encrypt ? tr("Encryption method") : tr("Identities"));
        method->setVisible(encrypt);
        armor->setVisible(encrypt);
        recipients->setVisible(encrypt && method->currentIndex() == 1);
        identities->setVisible(decrypt);
        keys->setVisible(keygen);
        keyInput->setVisible(converting());
        protect->setText(converting() ? tr("The identity file is passphrase-protected")
                                      : tr("Protect the new identity with a passphrase"));
        json->setVisible(inspect);
        reports.clear();
        result->clear();
        result->setVisible(inspect || keygen);
        result->setAccessibleName(inspect ? tr("File details") : tr("Public keys"));
        result->setPlaceholderText(inspect ? tr("File details") : tr("Public keys"));
        output->setVisible(!inspect);
        outputLabel->setText(batch() ? tr("Output folder") : tr("Save as"));
        if (!inspect) {
            if (path->text() == automaticPath || directoryMode != batch() || path->text().isEmpty()) {
                automaticPath = batch() ? folder : suggested(folder, paths.value(0));
                if (!keygen && paths.isEmpty())
                    automaticPath.clear();
                path->setText(automaticPath);
            }
            directoryMode = batch();
            path->setCursorPosition(path->text().size());
        }
        if (keygen) {
            hint->setText(tr("Keep the identity file private. Share only the public keys shown below."));
            run->setText(converting() ? tr("Export public keys") : tr("Generate key"));
        } else if (inspect) {
            hint->setText(tr("View the header and estimated sizes without decrypting or verifying the contents."));
            run->setText(tr("Inspect"));
        } else if (decrypt) {
            hint->setText(tr("age detects ASCII armor. Decrypt archives to a TAR file, then open it in Explorer."));
            run->setText(tr("Decrypt"));
        } else {
            hint->setText(tr("Encrypt files individually or combine files and folders into a TAR archive."));
            run->setText(tr("Encrypt"));
        }
        run->setEnabled(keygen || !paths.isEmpty());
        status->clear();
    }

    void showDetails() {
        QStringList lines;
        QJsonArray items;
        for (const auto &[name, data] : reports) {
            if (json->isChecked())
                items.append(QJsonObject{{"file", name}, {"metadata", data}});
            else
                lines << name + "\n" + details(data);
        }
        if (!items.isEmpty()) {
            const auto doc = items.size() == 1 ? QJsonDocument(reports.first().second) : QJsonDocument(items);
            result->setPlainText(QString::fromUtf8(doc.toJson()));
        } else {
            result->setPlainText(lines.join("\n\n"));
        }
    }

    void execute() {
        if (working)
            return;
        QScopedValueRollback guard(working, true);
        const auto mode = action();
        QStringList paths = sources();
        QStringList options;
        const bool inspect = mode == Action::Inspect;
        const bool keygen = mode == Action::Keygen;
        if (inspect && !requireComponent(this, Component::AgeInspect))
            return;
        if (keygen) {
            if (!requireComponent(this, Component::AgeKeygen))
                return;
            paths = QStringList{converting() ? identity->text() : QString()};
            if (converting() && !QFileInfo(paths.first()).isAbsolute())
                return status->setText(tr("Select an age identity file."));
            options << (keyType->currentIndex() == 0 ? "-pq=true" : "-pq=false");
        } else if (mode == Action::Encrypt) {
            if (method->currentIndex() == 0)
                options << "--passphrase";
            else
                options = recipients->options();
            if (options.isEmpty())
                return status->setText(tr("Add a public key, recipient file, identity or plugin."));
            options.prepend("--encrypt");
            if (armor->isChecked())
                options << "--armor";
        } else if (mode == Action::Decrypt) {
            options << "--decrypt" << identities->options();
        }
        if (!inspect && (!QFileInfo(path->text()).isAbsolute() || (batch() && !QFileInfo(path->text()).isDir())))
            return status->setText(tr("Choose a valid output path."));
        if (!packing() && !keygen) {
            for (const auto &source : paths)
                if (!QFileInfo(source).isFile())
                    return status->setText(tr("Select files for this operation."));
        }
        reports.clear();
        result->clear();
        status->clear();
        QStringList completed;
        QStringList warnings;
        const auto members = packing() ? paths : QStringList();
        if (packing())
            paths = QStringList{QString()};
        for (const auto &source : paths) {
            const auto target = inspect ? QString() : batch() ? suggested(path->text(), source) : path->text();
            const Job job{mode, options, source, target, members, keygen && protect->isChecked(),
                          (mode == Action::Encrypt || mode == Action::Decrypt) && pq->isChecked()};
            Operation operation(this, job);
            if (operation.exec() != Accepted) {
                QString reason = operation.error.isEmpty() ? tr("Canceled.") : operation.error;
                if (!completed.isEmpty()) {
                    // A batch commits one file at a time. Keep only unfinished
                    // inputs queued, even when the last item becomes a single job.
                    const auto destination = path->text();
                    files->model()->removeRows(0, completed.size());
                    automaticPath = batch() ? destination : target;
                    path->setText(automaticPath);
                    reason += " " + tr("Already saved: %1").arg(QLocale().toString(completed.size()));
                }
                status->setText(reason);
                return;
            }
            if (inspect) {
                reports.append({source, operation.metadata});
                showDetails();
            } else {
                completed << target;
                if (!operation.warning.isEmpty() && !warnings.contains(operation.warning))
                    warnings << operation.warning;
                if (keygen)
                    result->setPlainText(operation.publicKey);
            }
        }
        if (!completed.isEmpty()) {
            const auto saved = completed.size() == 1 ? tr("Saved %1").arg(QFileInfo(completed.first()).fileName())
                : tr("Saved files: %1").arg(QLocale().toString(completed.size()));
            status->setText((QStringList{saved} + warnings).join(" "));
            if (!batch()) {
                automaticPath = suggested(QFileInfo(path->text()).absolutePath(), paths.value(0));
                path->setText(automaticPath);
            }
        }
    }
};

}

void show(QWidget *parent, Action action, const QString &folder, const QStringList &paths) {
    if (requireComponent(parent, Component::Age))
        Panel(parent, action, folder, paths).exec();
}
}
