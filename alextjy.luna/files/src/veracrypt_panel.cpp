#include "veracrypt.h"
#include "components.h"
#include "language.h"
#include "skin.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <sys/stat.h>

namespace VeraCrypt {
namespace {
class Panel final : public QDialog {
public:
    Panel(QWidget *parent, Action action, const QString &folder, const QStringList &paths)
        : QDialog(parent), folder(folder), program(componentExecutable(Component::VeraCrypt)) {
        setObjectName("veraCryptPanel");
        setWindowTitle(tr("Omarchy XP Encrypted Volumes"));
        setWindowIcon(art("veracrypt"));
        resizeForScreen(this, {750, 485});
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        layout->setMenuBar(menus);
        auto *banner = new QWidget;
        banner->setObjectName("volumeBanner");
        banner->setStyleSheet(R"(
            #volumeBanner { background: qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 white,stop:0.6 white,stop:1 #d6e7ff);
                            border-bottom: 1px solid #7ba2e7; }
            QLabel { color: #215dc6; }
            QLabel#volumeTitle { color: #003399; font-size: 17px; font-weight: bold; }
        )");
        auto *header = new QHBoxLayout(banner);
        header->setContentsMargins(14, 9, 14, 9);
        auto *icon = new QLabel;
        icon->setPixmap(windowIcon().pixmap(40));
        header->addWidget(icon);
        auto *labels = new QVBoxLayout;
        auto *headline = new QLabel(tr("Encrypted volumes"));
        headline->setObjectName("volumeTitle");
        labels->addWidget(headline);
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        labels->addWidget(status);
        header->addLayout(labels, 1);
        native->setToolTip(tr("Create hidden or device volumes, organize favorites, run benchmarks and edit preferences."));
        header->addWidget(native);
        connect(native, &QPushButton::clicked, this, &Panel::launch);
        layout->addWidget(banner);

        auto *body = new QVBoxLayout(content);
        body->setContentsMargins(12, 10, 12, 10);
        body->setSpacing(8);
        buildList(body);
        buildMount(body);
        buildMenus();
        layout->addWidget(scrollPage(content), 1);
        auto *footer = new QHBoxLayout;
        footer->setContentsMargins(12, 0, 12, 10);
        footer->addWidget(notice, 1);
        footer->addWidget(close);
        notice->setTextFormat(Qt::PlainText);
        notice->setWordWrap(true);
        layout->addLayout(footer);
        connect(close, &QPushButton::clicked, this, &QDialog::reject);
        new QShortcut(QKeySequence::Refresh, this, [this] { refresh(); });
        for (auto *button : findChildren<QPushButton *>())
            button->setAutoDefault(false);
        const bool copying = action == Action::Create || action == Action::Add;
        selectSources(copying ? paths : QStringList());
        if (!copying && !paths.isEmpty())
            path->setText(paths.first());

        QTimer::singleShot(0, this, [this, action] {
            if (action == Action::Create) {
                create();
                return;
            }
            if (action == Action::Open) {
                mount();
                return;
            }
            refresh();
        });
    }

    Destination target;

    ~Panel() override {
        if (process) {
            process->disconnect(this);
            process->kill();
            process->waitForFinished(1000);
        }
    }

    void reject() override {
        if (!interactive)
            QDialog::reject();
    }

private:
    const QString folder;
    const QString program;
    QTemporaryDir queryConfig;
    QList<Volume> volumes;
    QProcess *process = nullptr;
    bool interactive = false;
    QMenuBar *menus = new QMenuBar;
    QPushButton *native = new QPushButton(tr("Open VeraCrypt…"));
    QPushButton *close = new QPushButton(tr("&Close"));
    QWidget *content = new QWidget;
    QLabel *status = new QLabel;
    QLabel *notice = new QLabel;
    QTreeWidget *list = new QTreeWidget;
    QPushButton *open = new QPushButton(tr("&Open"));
    QPushButton *add = new QPushButton(tr("Add files…"));
    QPushButton *properties = new QPushButton(tr("Properties"));
    QPushButton *unmount = new QPushButton(tr("Dismount"));
    QPushButton *all = new QPushButton(tr("Dismount all"));
    QLineEdit *path = new QLineEdit;
    QPushButton *mountButton = new QPushButton(tr("Mount and open"));
    QCheckBox *readOnly = new QCheckBox(tr("Read-only"));
    QSpinBox *slot = new QSpinBox;
    QString mountPoint;
    QStringList mountFlags;

    void buildList(QVBoxLayout *body) {
        list->setObjectName("mountedVolumes");
        list->setAccessibleName(tr("Mounted volumes"));
        list->setRootIsDecorated(false);
        list->setAlternatingRowColors(true);
        list->setSelectionMode(QAbstractItemView::SingleSelection);
        list->setTextElideMode(Qt::ElideMiddle);
        list->setMinimumHeight(105);
        list->setHeaderLabels({tr("Slot"), tr("Volume file or device"), tr("Mount point"), tr("Free space")});
        list->header()->setStretchLastSection(false);
        list->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        list->header()->setSectionResizeMode(1, QHeaderView::Stretch);
        list->header()->setSectionResizeMode(2, QHeaderView::Interactive);
        list->setColumnWidth(2, 175);
        list->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
        body->addWidget(list, 1);
        connect(list, &QTreeWidget::itemSelectionChanged, this, &Panel::selectionChanged);
        connect(list, &QTreeWidget::itemActivated, this, [this] { open->click(); });
        auto *row = new QHBoxLayout;
        for (auto *button : {open, add, properties, unmount, all})
            row->addWidget(button);
        auto *refreshButton = new QPushButton(tr("Refresh"));
        row->addStretch();
        row->addWidget(refreshButton);
        body->addLayout(row);
        connect(refreshButton, &QPushButton::clicked, this, [this] { refresh(); });
        connect(open, &QPushButton::clicked, this, &Panel::openSelected);
        connect(properties, &QPushButton::clicked, this, [this] {
            command({"--volume-properties", selectedPath()});
        });
        connect(unmount, &QPushButton::clicked, this, [this] {
            const auto selected = selectedPath();
            if (!selected.isEmpty())
                command({"--dismount", selected});
        });
        connect(all, &QPushButton::clicked, this, [this] {
            if (QMessageBox::question(this, windowTitle(), tr("Dismount all VeraCrypt volumes?"),
                                      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
                command({"--dismount"});
        });
        auto *addMenu = new QMenu(add);
        add->setMenu(addMenu);
        addMenu->addAction(tr("Add files…"), this, [this] {
            addSources(QFileDialog::getOpenFileNames(this, tr("Add files…"), folder));
        });
        addMenu->addAction(tr("Add folder…"), this, [this] {
            const auto source = QFileDialog::getExistingDirectory(this, tr("Add folder…"), folder);
            if (!source.isEmpty())
                addSources({source});
        });
        selectionChanged();
    }

    void buildMount(QVBoxLayout *body) {
        auto *box = new QGroupBox(tr("Volume file or device"));
        auto *form = new QVBoxLayout(box);
        auto *choose = new QHBoxLayout;
        path->setObjectName("volumePath");
        path->setAccessibleName(box->title());
        path->setPlaceholderText(tr("Select a container or enter a device path"));
        choose->addWidget(path, 1);
        auto *browse = new QPushButton(tr("Select file…"));
        auto *device = new QPushButton(tr("Select device…"));
        choose->addWidget(browse);
        choose->addWidget(device);
        form->addLayout(choose);
        connect(browse, &QPushButton::clicked, this, [this] { chooseFile(false); });
        connect(device, &QPushButton::clicked, this, [this] { chooseFile(true); });
        connect(path, &QLineEdit::returnPressed, this, &Panel::mount);
        auto *options = new QHBoxLayout;
        auto *label = new QLabel(tr("Slot"));
        slot->setRange(0, 64);
        slot->setSpecialValueText(tr("Auto"));
        slot->setAccessibleName(label->text());
        label->setBuddy(slot);
        options->addWidget(label);
        options->addWidget(slot);
        options->addWidget(readOnly);
        auto *advanced = new QPushButton(tr("Mount options…"));
        options->addWidget(advanced);
        connect(advanced, &QPushButton::clicked, this, &Panel::editMountOptions);
        options->addStretch();
        auto *newVolume = new QPushButton(tr("Create volume…"));
        options->addWidget(newVolume);
        options->addWidget(mountButton);
        form->addLayout(options);
        body->addWidget(box);
        mountButton->setObjectName("mountVolume");
        mountButton->setToolTip(tr("Set PIM, keyfiles, hidden volume protection and mount options in VeraCrypt."));
        connect(newVolume, &QPushButton::clicked, this, &Panel::create);
        connect(mountButton, &QPushButton::clicked, this, &Panel::mount);
    }

    void editMountOptions() {
        QDialog dialog(this);
        dialog.setWindowTitle(tr("Mount options"));
        auto *layout = new QVBoxLayout(&dialog);
        auto *label = new QLabel(tr("Mount point"));
        auto *point = new QLineEdit(mountPoint);
        point->setPlaceholderText(tr("Select automatically"));
        point->setClearButtonEnabled(true);
        label->setBuddy(point);
        auto *browse = new QPushButton(tr("Choose folder…"));
        auto *row = new QHBoxLayout;
        row->addWidget(point, 1);
        row->addWidget(browse);
        layout->addWidget(label);
        layout->addLayout(row);
        connect(browse, &QPushButton::clicked, &dialog, [&dialog, point] {
            const auto chosen = QFileDialog::getExistingDirectory(&dialog, dialog.windowTitle(), point->text());
            if (!chosen.isEmpty())
                point->setText(chosen);
        });

        const QList<QPair<QString, QString>> options{
            {"headerbak", tr("Use the embedded backup header")},
            {"system", tr("Mount a partition within the scope of system encryption")},
            {"nokernelcrypto", tr("Disable kernel cryptographic services")},
            {"kernelntfs", tr("Use the kernel NTFS driver when available")},
            {"timestamp", tr("Allow the container modification time to change")}
        };
        QStringList flags = mountFlags;
        for (const auto &[flag, text] : options) {
            auto *box = new QCheckBox(text);
            box->setChecked(flags.contains(flag));
            layout->addWidget(box);
            connect(box, &QCheckBox::toggled, &dialog, [&flags, flag](bool on) {
                if (on)
                    flags.append(flag);
                else
                    flags.removeAll(flag);
            });
        }
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        resizeForScreen(&dialog, {445, dialog.sizeHint().height()});
        if (dialog.exec() == QDialog::Accepted) {
            mountFlags = flags;
            mountPoint = point->text();
        }
    }

    void buildMenus() {
        menus->setNativeMenuBar(false);
        auto *volume = menus->addMenu(tr("Volumes"));
        volume->addAction(art("veracrypt"), tr("Create volume…"), this, &Panel::create);
        volume->addAction(tr("Hidden volume or device in VeraCrypt…"), this, [this] {
            status->setText(tr("Choose Create Volume in VeraCrypt to start the wizard."));
            launch();
        });
        volume->addSeparator();
        volume->addAction(tr("Auto-mount devices"), this, [this] { command({"--auto-mount=devices"}); });
        volume->addAction(tr("Mount favorite volumes"), this, [this] { command({"--auto-mount=favorites"}); });
        volume->addSeparator();
        volume->addAction(tr("Change password, PIM or keyfiles…"), this, [this] {
            const auto file = chosenPath();
            if (!file.isEmpty())
                changePassword(this, file);
        });
        volume->addAction(tr("Back up volume header…"), this, [this] { header("--backup-headers"); });
        volume->addAction(tr("Restore volume header…"), this, [this] { header("--restore-headers"); });
        auto *tools = menus->addMenu(tr("&Tools"));
        tools->addAction(tr("Generate keyfiles…"), this, [this] { command({"--create-keyfile"}); });
        tools->addAction(tr("Manage security token keyfiles…"), this, [this] { command({"--list-token-keyfiles"}); });
        tools->addAction(tr("Run self-tests"), this, [this] { command({"--test"}); });
        tools->addSeparator();
        tools->addAction(tr("VeraCrypt settings, favorites and benchmarks…"), this, &Panel::launch);
        auto *help = menus->addMenu(tr("&Help"));
        help->addAction(tr("VeraCrypt command reference"), this, [this] { command({"--help"}); });
        help->addAction(tr("About VeraCrypt"), this, [this] { command({"--version"}); });
    }

    void launch() {
        if (!QProcess::startDetached(program, {}))
            status->setText(tr("Could not start VeraCrypt."));
    }

    void selectSources(const QStringList &sources) {
        target = {};
        target.sources = sources;
        target.sources.removeDuplicates();
        for (const auto &source : std::as_const(target.sources))
            target.identities << Files::identity(source);
        const bool copying = !sources.isEmpty();
        readOnly->setChecked(false);
        readOnly->setEnabled(!copying);
        open->setText(copying ? tr("Add here") : tr("&Open"));
        mountButton->setText(copying ? tr("Mount and add") : tr("Mount and open"));
        add->setVisible(!copying);
        notice->setText(copying ? tr("Copy %1 into the selected volume. Original files stay in place.")
                                      .arg(itemCount(target.sources.size()))
                                : tr("PIM, keyfiles and hidden volume protection are available when mounting."));
        notice->setToolTip(Qt::convertFromPlainText(target.sources.join('\n')));
    }

    void addSources(const QStringList &paths) {
        if (!paths.isEmpty()) {
            selectSources(paths);
            openSelected();
        }
    }

    QString selectedPath() const {
        auto *item = list->currentItem();
        return item ? item->text(1) : QString();
    }

    void selectionChanged() {
        const auto *item = list->currentItem();
        const bool mounted = item && !item->text(2).isEmpty();
        open->setEnabled(mounted);
        add->setEnabled(mounted);
        properties->setEnabled(item);
        unmount->setEnabled(item);
        all->setEnabled(list->topLevelItemCount() > 0);
    }

    void display(const Listing &listing) {
        const auto previous = selectedPath();
        volumes = listing.volumes;
        const QSignalBlocker block(list);
        list->clear();
        for (const auto &volume : std::as_const(volumes)) {
            QString available;
            if (!volume.mount.isEmpty()) {
                const QStorageInfo info(volume.mount);
                if (info.isReady() && info.rootPath() == volume.mount)
                    available = info.isReadOnly() ? tr("Read-only") : prettySize(info.bytesAvailable());
            }
            auto *item = new QTreeWidgetItem(list, {QString::number(volume.slot), volume.path, volume.mount, available});
            item->setIcon(1, windowIcon());
            for (int i : {1, 2})
                item->setToolTip(i, Qt::convertFromPlainText(item->text(i)));
            item->setToolTip(0, Qt::convertFromPlainText(volume.device));
            if (previous == volume.path)
                list->setCurrentItem(item);
        }
        if (!list->currentItem() && volumes.size() == 1)
            list->setCurrentItem(list->topLevelItem(0));
        selectionChanged();
        if (!listing.error.isEmpty())
            status->setText(listing.error);
        else if (volumes.isEmpty())
            status->setText(tr("No volumes mounted. Select a volume or create one."));
        else
            status->setText(tr("Select a mounted volume to open or manage it."));
    }

    bool chooseFile(bool device) {
        QFileDialog dialog(this, device ? tr("Select device…") : tr("Select file…"), device ? "/dev" : folder);
        dialog.setFileMode(QFileDialog::ExistingFile);
        if (device) {
            dialog.setOption(QFileDialog::DontUseNativeDialog);
            dialog.setFilter(dialog.filter() | QDir::System);
        }
        if (!dialog.exec() || dialog.selectedFiles().isEmpty())
            return false;
        path->setText(dialog.selectedFiles().first());
        return true;
    }

    QString chosenPath() {
        if (path->text().isEmpty() && !chooseFile(false))
            return {};
        const QFileInfo file(path->text());
        const auto name = file.canonicalFilePath();
        struct stat st;
        if (name.isEmpty() || name.contains('\n') || name.contains('\r') || ::stat(QFile::encodeName(name), &st)
            || (!S_ISREG(st.st_mode) && !S_ISBLK(st.st_mode))) {
            status->setText(tr("Select an existing file or block device."));
            return {};
        }
        return name;
    }

    void header(const QString &operation) {
        const auto file = chosenPath();
        if (!file.isEmpty())
            command({operation, file});
    }

    void create() {
        const auto created = createContainer(this, folder, target.sources);
        if (!created.isEmpty()) {
            path->setText(created);
            readOnly->setChecked(false);
            mount();
        } else {
            refresh();
        }
    }

    void openSelected() {
        const auto file = selectedPath();
        if (!file.isEmpty())
            refresh([this, file] { useMounted(file); });
    }

    const Volume *findVolume(const QString &file) const {
        for (const auto &volume : volumes)
            if (volume.path == file || QFileInfo(volume.path) == QFileInfo(file))
                return &volume;
        return nullptr;
    }

    void useMounted(const QString &file) {
        const auto *volume = findVolume(file);
        if (!volume) {
            status->setText(tr("The requested volume is not mounted."));
            return;
        }
        if (readOnly->isChecked() && !QStorageInfo(volume->mount).isReadOnly()) {
            status->setText(tr("This volume is mounted for writing. Dismount it before opening it read-only."));
            return;
        }
        const auto error = checkDestination(*volume, target);
        if (!error.isEmpty())
            status->setText(error);
        else
            accept();
    }

    void mount() {
        const auto file = chosenPath();
        if (file.isEmpty())
            return;
        refresh([this, file] {
            if (findVolume(file)) {
                useMounted(file);
                return;
            }
            QStringList arguments{"--mount"};
            auto flags = mountFlags;
            if (readOnly->isChecked())
                flags << "ro";
            if (!flags.isEmpty())
                arguments << "--mount-options=" + flags.join(',');
            if (slot->value())
                arguments << "--slot=" + QString::number(slot->value());
            arguments << file;
            if (!mountPoint.isEmpty()) {
                const QDir directory(mountPoint);
                const auto destination = directory.canonicalPath();
                if (directory.isRelative() || destination.isEmpty() || destination.contains('\n')
                    || destination.contains('\r') || !directory.isReadable()
                    || !directory.isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
                    status->setText(tr("Choose an empty mount folder or clear the mount point for automatic selection."));
                    return;
                }
                arguments << destination;
            }
            command(arguments, [this, file] { useMounted(file); });
        });
    }

    // Only one query or interactive command owns the panel at a time.
    // Always re-read the list after a command, even if it partially failed.
    void refresh(std::function<void()> ready = {}) {
        if (process)
            return;
        run({"--text", "--non-interactive", "--list"}, false, [this, ready](int code, QProcess *query) {
            const auto listing = parseListing(query->readAllStandardOutput(), query->readAllStandardError(), code);
            display(listing);
            if (listing.error.isEmpty() && ready)
                ready();
        });
    }

    void command(const QStringList &args, std::function<void()> ready = {}) {
        run(QStringList{"--load-preferences"} + args, true, [this, ready](int code, QProcess *) {
            refresh([this, ready, code] {
                if (code)
                    status->setText(tr("VeraCrypt cancelled or could not complete the operation."));
                else if (ready)
                    ready();
            });
        });
    }

    void run(const QStringList &args, bool gui, std::function<void(int, QProcess *)> done) {
        if (process)
            return;
        interactive = gui;
        content->setEnabled(false);
        menus->setEnabled(false);
        native->setEnabled(false);
        close->setEnabled(!gui);
        status->setText(gui ? tr("Finish or cancel the operation in VeraCrypt.") : tr("Reading mounted volumes…"));
        process = new QProcess(this);
        process->setStandardInputFile(QProcess::nullDevice());
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("LANG", gui ? QLocale().name() + ".UTF-8" : "C.UTF-8");
        environment.insert("LC_CTYPE", "C.UTF-8");
        if (!gui) {
            // --list localizes the empty-list error using stored preferences
            // even without --load-preferences. Query only the live mounts.
            environment.insert("LC_ALL", "C.UTF-8");
            if (queryConfig.isValid())
                environment.insert("XDG_CONFIG_HOME", queryConfig.path());
            QTimer::singleShot(8000, process, [query = process] { query->kill(); });
        }
        process->setProcessEnvironment(environment);
        const auto finish = [this, done](int code) {
            auto *completed = process;
            process = nullptr;
            interactive = false;
            content->setEnabled(true);
            menus->setEnabled(true);
            native->setEnabled(true);
            close->setEnabled(true);
            completed->deleteLater();
            if (code == -1)
                status->setText(tr("Could not start VeraCrypt."));
            else
                done(code, completed);
        };
        connect(process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                finish(-1);
        });
        connect(process, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus status) {
            finish(status == QProcess::NormalExit ? code : -2);
        });
        process->start(program, args);
    }
};
}

Destination show(QWidget *parent, Action action, const QString &folder, const QStringList &paths) {
    if (!requireComponent(parent, Component::VeraCrypt))
        return {};
    Panel panel(parent, action, folder, paths);
    return panel.exec() == QDialog::Accepted ? panel.target : Destination{};
}
}
