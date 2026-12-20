#include "cryptomator.h"
#include "components.h"
#include "language.h"
#include "skin.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QRadioButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QShortcut>
#include <QSpinBox>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <climits>

namespace Cryptomator {
namespace {
class Panel final : public QDialog {
public:
    Panel(QWidget *parent, Action action, const QString &folder, const QStringList &paths)
        : QDialog(parent), folder(folder.isEmpty() ? QDir::homePath() : folder) {
        setObjectName("cryptomatorPanel");
        setWindowTitle(tr("Cryptomator Control Panel"));
        setWindowIcon(art("cryptomator"));
        resizeForScreen(this, {730, 535});
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        auto *body = new QVBoxLayout(content);
        body->setContentsMargins(0, 0, 0, 0);
        body->setSpacing(0);
        buildHeader(body);
        auto *controls = new QVBoxLayout;
        controls->setContentsMargins(12, 9, 12, 9);
        controls->setSpacing(8);
        buildList(controls);
        buildForm(controls);
        body->addLayout(controls, 1);
        auto *page = scrollPage(content);
        layout->addWidget(page, 1);
        auto *footer = new QHBoxLayout;
        footer->setContentsMargins(12, 2, 12, 10);
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        status->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        status->setAccessibleName(tr("Vault status"));
        footer->addWidget(status, 1);
        footer->addWidget(closeButton);
        layout->addLayout(footer);
        connect(closeButton, &QPushButton::clicked, this, &Panel::reject);
        connect(&watcher, &QFutureWatcher<Result>::finished, this, &Panel::finished);
        new QShortcut(QKeySequence::Refresh, this, [this] {
            if (!busy)
                refresh();
        });
        for (auto *button : findChildren<QPushButton *>())
            button->setAutoDefault(false);

        existing->setChecked(true);
        if (action == Action::Create || action == Action::Add)
            selectSources(paths);
        else if (paths.size() == 1 && (action == Action::Open || !vaultFile(paths.first()).isEmpty()))
            path->setText(paths.first());
        else if (!vaultFile(folder).isEmpty())
            path->setText(folder);
        if (action == Action::Create)
            create->setChecked(true);
        refresh();
        if (action == Action::Open && path->text().isEmpty()) {
            QTimer::singleShot(0, browse, &QPushButton::click);
        } else if (action == Action::Open) {
            if (auto session = byPath(); session.ready) {
                QTimer::singleShot(0, this, [this, session] { use(session); });
                return;
            }
            password->setFocus();
        } else if (action == Action::Add && list->topLevelItemCount()) {
            list->setFocus();
        } else {
            path->setFocus();
        }
        QTimer::singleShot(0, this, [this, page] {
            if (auto *scroll = qobject_cast<QScrollArea *>(page); scroll && focusWidget())
                scroll->ensureWidgetVisible(focusWidget());
        });
    }

    Files::MountedDestination target;

    ~Panel() override {
        if (cancel)
            cancel->store(true);
    }

    void reject() override {
        if (!busy) {
            QDialog::reject();
        } else if (cancel) {
            cancel->store(true);
            closeButton->setEnabled(false);
            status->setText(tr("Cancelling…"));
        }
    }

private:
    void resizeEvent(QResizeEvent *event) override {
        QDialog::resizeEvent(event);
        const auto direction = event->size().width() < 540 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
        actions->setDirection(direction);
        mode->setDirection(direction);
    }

    const QString folder;
    QWidget *content = new QWidget;
    QLabel *notice = new QLabel;
    QLabel *status = new QLabel;
    QPushButton *closeButton = new QPushButton(tr("&Close"));
    QTreeWidget *list = new QTreeWidget;
    QHBoxLayout *actions = new QHBoxLayout;
    QHBoxLayout *mode = new QHBoxLayout;
    QPushButton *openButton = new QPushButton(tr("&Open"));
    QPushButton *add = new QPushButton(tr("Add files…"));
    QPushButton *manage = new QPushButton(tr("Manage in Desktop…"));
    QPushButton *lockButton = new QPushButton(tr("&Lock"));
    QRadioButton *existing = new QRadioButton(tr("Unlock vault"));
    QRadioButton *create = new QRadioButton(tr("Create vault"));
    QLineEdit *path = new QLineEdit;
    QPushButton *browse = new QPushButton(tr("Choose folder…"));
    QPushButton *file = new QPushButton(tr("Select file…"));
    QLineEdit *password = new QLineEdit;
    QLineEdit *confirmation = new QLineEdit;
    QLabel *confirmLabel = new QLabel(tr("Confirm password"));
    QCheckBox *mountAfter = new QCheckBox(tr("Unlock after creation"));
    QCheckBox *readOnly = new QCheckBox(tr("Read-only"));
    QPushButton *optionsButton = new QPushButton(tr("Mount options…"));
    QPushButton *submit = new QPushButton;
    QString existingPath;
    QString newPath;
    Options options;
    QList<Session> volumes;
    QFutureWatcher<Result> watcher;
    std::shared_ptr<std::atomic_bool> cancel;
    bool busy = false;
    bool locking = false;

    void buildHeader(QVBoxLayout *body) {
        auto *banner = new QWidget;
        banner->setObjectName("vaultBanner");
        banner->setStyleSheet(R"(
            #vaultBanner { background: qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 white,stop:0.6 white,stop:1 #d6e7ff);
                           border-bottom: 1px solid #7ba2e7; }
            QLabel { color: #215dc6; }
            QLabel#vaultTitle { color: #003399; font-size: 17px; font-weight: bold; }
        )");
        auto *header = new QHBoxLayout(banner);
        header->setContentsMargins(14, 9, 14, 9);
        auto *icon = new QLabel;
        icon->setPixmap(windowIcon().pixmap(40));
        header->addWidget(icon);
        auto *text = new QVBoxLayout;
        auto *title = new QLabel(tr("Cryptomator vaults"));
        title->setObjectName("vaultTitle");
        title->setWordWrap(true);
        text->addWidget(title);
        notice->setWordWrap(true);
        notice->setTextFormat(Qt::PlainText);
        text->addWidget(notice);
        header->addLayout(text, 1);
        auto *desktop = new QPushButton(tr("Cryptomator Desktop…"));
        desktop->setToolTip(tr("Manage vaults, passwords, recovery keys and advanced settings."));
        connect(desktop, &QPushButton::clicked, this, [this] { startCryptomatorDesktop(this); });
        header->addWidget(desktop);
        body->addWidget(banner);
    }

    void buildList(QVBoxLayout *body) {
        list->setObjectName("cryptomatorSessions");
        list->setAccessibleName(tr("Vaults unlocked by Luna"));
        list->setRootIsDecorated(false);
        list->setAlternatingRowColors(true);
        list->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
        list->setMinimumHeight(92);
        list->setSelectionMode(QAbstractItemView::SingleSelection);
        list->setTextElideMode(Qt::ElideMiddle);
        list->setHeaderLabels({tr("Vault folder"), tr("Mount point"), tr("Access")});
        list->header()->setStretchLastSection(false);
        list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        list->header()->setSectionResizeMode(1, QHeaderView::Stretch);
        list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        body->addWidget(list, 1);
        auto *primary = new QHBoxLayout;
        for (auto *button : {openButton, add, lockButton})
            primary->addWidget(button);
        primary->addStretch();
        auto *secondary = new QHBoxLayout;
        auto *refreshButton = new QPushButton(tr("Refresh"));
        secondary->addWidget(manage);
        secondary->addStretch();
        secondary->addWidget(refreshButton);
        actions->addLayout(primary);
        actions->addLayout(secondary);
        body->addLayout(actions);
        connect(list, &QTreeWidget::itemSelectionChanged, this, &Panel::selectionChanged);
        connect(list, &QTreeWidget::itemActivated, this, [this] { openButton->click(); });
        connect(openButton, &QPushButton::clicked, this, [this] { use(selected()); });
        connect(refreshButton, &QPushButton::clicked, this, [this] { refresh(); });
        connect(lockButton, &QPushButton::clicked, this, [this] {
            const auto session = selected();
            if (session.id.isEmpty())
                return;
            locking = true;
            begin(tr("Locking vault…"));
            watcher.setFuture(QtConcurrent::run([session] {
                Result result;
                result.error = Cryptomator::lock(session);
                return result;
            }));
        });
        connect(manage, &QPushButton::clicked, this, [this] {
            const auto marker = vaultFile(selected().vault);
            if (marker.isEmpty())
                status->setText(tr("Select a vault folder, vault.cryptomator or masterkey.cryptomator."));
            else
                startCryptomatorDesktop(this, marker);
        });
        auto *menu = new QMenu(add);
        add->setMenu(menu);
        menu->addAction(tr("Add files…"), this, [this] {
            addSources(QFileDialog::getOpenFileNames(this, tr("Add files…"), folder));
        });
        menu->addAction(tr("Add folder…"), this, [this] {
            const auto source = QFileDialog::getExistingDirectory(this, tr("Add folder…"), folder);
            if (!source.isEmpty())
                addSources({source});
        });
    }

    void buildForm(QVBoxLayout *body) {
        auto *box = new QGroupBox;
        auto *form = new QGridLayout(box);
        auto *choices = new QHBoxLayout;
        choices->addWidget(existing);
        choices->addWidget(create);
        choices->addStretch();
        mode->addLayout(choices);
        mode->addWidget(mountAfter);
        auto *desktop = new QPushButton(tr("Open vault in Desktop…"));
        desktop->setToolTip(tr("Manage vaults, passwords, recovery keys and advanced settings."));
        mode->addWidget(desktop);
        form->addLayout(mode, 0, 0, 1, 3);
        auto *pathLabel = new QLabel(tr("Vault folder"));
        pathLabel->setBuddy(path);
        path->setObjectName("vaultPath");
        path->setClearButtonEnabled(true);
        form->addWidget(pathLabel, 1, 0);
        form->addWidget(path, 1, 1);
        auto *buttons = new QHBoxLayout;
        buttons->addWidget(browse);
        buttons->addWidget(file);
        form->addLayout(buttons, 1, 2);
        password->setObjectName("vaultPassword");
        confirmation->setObjectName("confirmVaultPassword");
        for (auto *edit : {password, confirmation}) {
            edit->setEchoMode(QLineEdit::Password);
            edit->setInputMethodHints(Qt::ImhHiddenText | Qt::ImhSensitiveData | Qt::ImhNoPredictiveText);
            connect(edit, &QLineEdit::returnPressed, this, [this, edit] {
                if (edit == password && create->isChecked())
                    confirmation->setFocus();
                else
                    submit->click();
            });
        }
        auto *passwordLabel = new QLabel(tr("Password"));
        passwordLabel->setBuddy(password);
        confirmLabel->setBuddy(confirmation);
        form->addWidget(passwordLabel, 2, 0);
        form->addWidget(password, 2, 1, 1, 2);
        form->addWidget(confirmLabel, 3, 0);
        form->addWidget(confirmation, 3, 1, 1, 2);
        auto *bottom = new QHBoxLayout;
        bottom->addWidget(readOnly);
        bottom->addWidget(optionsButton);
        bottom->addStretch();
        bottom->addWidget(submit);
        form->addLayout(bottom, 4, 0, 1, 3);
        form->setColumnStretch(1, 1);
        body->addWidget(box);
        submit->setObjectName("submitVault");
        mountAfter->setChecked(true);
        connect(existing, &QRadioButton::toggled, this, [this](bool unlock) {
            if (unlock)
                switchMode(false);
        });
        connect(create, &QRadioButton::toggled, this, [this](bool creating) {
            if (creating)
                switchMode(true);
        });
        connect(mountAfter, &QCheckBox::toggled, this, &Panel::updateForm);
        connect(optionsButton, &QPushButton::clicked, this, &Panel::editOptions);
        connect(path, &QLineEdit::returnPressed, password, qOverload<>(&QLineEdit::setFocus));
        connect(path, &QLineEdit::textChanged, this, [this] {
            password->clear();
            confirmation->clear();
        });
        connect(browse, &QPushButton::clicked, this, [this] {
            const auto chosen = create->isChecked()
                ? QFileDialog::getSaveFileName(this, tr("New vault folder"), path->text(), {}, nullptr,
                                               QFileDialog::DontConfirmOverwrite)
                : QFileDialog::getExistingDirectory(this, tr("Vault folder"), folder);
            if (!chosen.isEmpty()) {
                path->setText(chosen);
                password->setFocus();
            }
        });
        connect(file, &QPushButton::clicked, this, &Panel::chooseFile);
        connect(desktop, &QPushButton::clicked, this, [this] {
            if (path->text().isEmpty())
                chooseFile();
            if (path->text().isEmpty())
                return;
            const auto marker = vaultFile(chosenPath());
            if (marker.isEmpty())
                status->setText(tr("Select a vault folder, vault.cryptomator or masterkey.cryptomator."));
            else
                startCryptomatorDesktop(this, marker);
        });
        connect(create, &QRadioButton::toggled, desktop, &QWidget::setHidden);
        connect(submit, &QPushButton::clicked, this, &Panel::start);
    }

    void chooseFile() {
        const auto chosen = QFileDialog::getOpenFileName(this, tr("Select vault file"), folder,
            tr("Cryptomator vaults (vault.cryptomator masterkey.cryptomator)"));
        if (!chosen.isEmpty()) {
            path->setText(chosen);
            password->setFocus();
        }
    }

    void switchMode(bool creating) {
        if (creating) {
            existingPath = path->text();
            if (newPath.isEmpty())
                newPath = Files::availableName(QDir(folder).filePath(tr("New vault")));
            path->setText(newPath);
            path->setSelection(newPath.lastIndexOf('/') + 1, QFileInfo(newPath).fileName().size());
        } else {
            newPath = path->text();
            path->setText(existingPath);
        }
        password->clear();
        confirmation->clear();
        path->setPlaceholderText(creating ? tr("Enter a new folder name and location")
                                          : tr("Select a vault folder or a .cryptomator file"));
        browse->setText(creating ? tr("Save as…") : tr("Choose folder…"));
        file->setVisible(!creating);
        confirmation->setVisible(creating);
        confirmLabel->setVisible(creating);
        updateForm();
    }

    void updateForm() {
        const bool creating = create->isChecked();
        const bool copying = !target.sources.isEmpty();
        const bool mount = !creating || copying || mountAfter->isChecked();
        mountAfter->setVisible(creating && !copying);
        readOnly->setVisible(!copying && options.backend == Backend::Fuse);
        readOnly->setEnabled(mount);
        optionsButton->setEnabled(mount);
        if (creating)
            submit->setText(copying ? tr("Create and add") : mount ? tr("Create and unlock") : tr("Create vault"));
        else
            submit->setText(copying ? tr("Unlock and add") : options.backend == Backend::WebDav
                         ? tr("Start WebDAV") : tr("Unlock and open"));
        notice->setText(copying ? tr("Copy %1 into the vault. Original files stay in place.").arg(itemCount(target.sources.size()))
                                 : tr("Vaults stay unlocked after closing this panel. Return here to lock them."));
        notice->setToolTip(Qt::convertFromPlainText(target.sources.join('\n')));
    }

    void editOptions() {
        QDialog dialog(this);
        dialog.setWindowTitle(tr("Mount options"));
        auto *layout = new QVBoxLayout(&dialog);
        auto *page = new QWidget;
        auto *form = new QFormLayout(page);
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        auto *backend = new QComboBox;
        backend->addItems({tr("Local folder (FUSE)"), tr("WebDAV via GIO"), tr("Local WebDAV address")});
        backend->setCurrentIndex(int(options.backend));
        backend->setEnabled(target.sources.isEmpty());
        form->addRow(tr("Mount using"), backend);
        auto *point = new QLineEdit(options.mountPoint);
        point->setAccessibleName(tr("Mount point"));
        point->setPlaceholderText(tr("Select automatically"));
        point->setClearButtonEnabled(true);
        auto *choose = new QPushButton(tr("Choose folder…"));
        auto *row = new QHBoxLayout;
        row->addWidget(point, 1);
        row->addWidget(choose);
        form->addRow(tr("Mount point"), row);
        connect(choose, &QPushButton::clicked, &dialog, [point, &dialog] {
            const auto chosen = QFileDialog::getExistingDirectory(&dialog, tr("Mount point"), point->text());
            if (!chosen.isEmpty())
                point->setText(chosen);
        });
        auto *noExec = new QCheckBox(tr("Prevent programs from running in the vault"));
        noExec->setChecked(options.noExec);
        form->addRow(noExec);
        auto *port = new QSpinBox;
        port->setRange(0, 65535);
        port->setSpecialValueText(tr("Auto"));
        port->setValue(options.port);
        form->addRow(tr("Local port"), port);
        auto *warning = new QLabel(tr("WebDAV allows local applications to read and write unlocked files without a password."));
        warning->setWordWrap(true);
        form->addRow(warning);
        auto *length = new QSpinBox;
        length->setRange(0, INT_MAX);
        length->setSpecialValueText(tr("Auto"));
        length->setValue(options.nameLength);
        form->addRow(tr("Maximum plaintext filename length"), length);
        auto update = [=] {
            const bool fuse = backend->currentIndex() == int(Backend::Fuse);
            form->setRowVisible(row, fuse);
            form->setRowVisible(noExec, fuse);
            form->setRowVisible(port, !fuse);
            form->setRowVisible(warning, !fuse);
        };
        connect(backend, &QComboBox::currentIndexChanged, &dialog, update);
        update();
        layout->addWidget(scrollPage(page));
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        resizeForScreen(&dialog, {525, 210});
        if (!dialog.exec())
            return;
        options.backend = Backend(backend->currentIndex());
        options.mountPoint = point->text();
        options.noExec = noExec->isChecked();
        options.port = port->value();
        options.nameLength = length->value();
        updateForm();
    }

    Session selected() const {
        return volumes.value(list->indexOfTopLevelItem(list->currentItem()));
    }

    QString chosenPath() const {
        return path->text().isEmpty() ? QString() : QDir(folder).absoluteFilePath(path->text());
    }

    Session byPath() const {
        const auto marker = vaultFile(chosenPath());
        if (!marker.isEmpty()) {
            const auto folder = QFileInfo(marker).absolutePath();
            for (const auto &volume : volumes)
                if (volume.vault == folder)
                    return volume;
        }
        return {};
    }

    void selectionChanged() {
        const auto volume = selected();
        const bool copying = !target.sources.isEmpty();
        const bool writable = volume.ready && !volume.readOnly && volume.backend == Backend::Fuse;
        openButton->setEnabled(copying ? writable : volume.ready);
        openButton->setText(copying ? tr("Add to this vault") : volume.backend == Backend::WebDav
                          ? tr("Show address") : tr("&Open"));
        add->setVisible(!copying);
        add->setEnabled(writable);
        lockButton->setEnabled(!volume.id.isEmpty());
        manage->setEnabled(!volume.id.isEmpty());
    }

    void refresh(const QString &id = {}) {
        const auto previous = id.isEmpty() ? selected().id : id;
        volumes = sessions();
        const QSignalBlocker blocker(list);
        list->clear();
        for (const auto &volume : std::as_const(volumes)) {
            const auto access = !volume.ready ? tr("Unavailable") : volume.backend != Backend::Fuse
                ? QStringLiteral("WebDAV") : volume.readOnly ? tr("Read-only") : tr("Read/write");
            auto *item = new QTreeWidgetItem(list, {volume.vault, volume.point, access});
            item->setIcon(0, windowIcon());
            for (int column : {0, 1})
                item->setToolTip(column, Qt::convertFromPlainText(item->text(column)));
            if (volume.id == previous)
                list->setCurrentItem(item);
        }
        if (!list->currentItem() && volumes.size() == 1)
            list->setCurrentItem(list->topLevelItem(0));
        selectionChanged();
        status->setText(volumes.isEmpty() ? tr("No vaults unlocked by Luna.")
                                          : tr("Select an unlocked vault to open or lock it."));
    }

    void selectSources(const QStringList &sources) {
        target = {};
        target.sources = sources;
        target.sources.removeDuplicates();
        for (const auto &source : std::as_const(target.sources))
            target.identities.append(Files::identity(source));
        if (!target.sources.isEmpty()) {
            options.backend = Backend::Fuse;
            readOnly->setChecked(false);
            mountAfter->setChecked(true);
        }
        updateForm();
        selectionChanged();
    }

    void addSources(const QStringList &sources) {
        if (!sources.isEmpty()) {
            selectSources(sources);
            use(selected());
        }
    }

    void use(const Session &session) {
        if (busy || session.id.isEmpty())
            return;
        begin(tr("Checking vault mount…"));
        watcher.setFuture(QtConcurrent::run([session, pending = target] { return Cryptomator::open(session, pending); }));
    }

    void start() {
        if (busy)
            return;
        if (path->text().isEmpty()) {
            browse->click();
            return;
        }
        const bool creating = create->isChecked();
        const bool mounted = !creating && byPath().ready;
        if (!mounted && password->text().isEmpty()) {
            status->setText(tr("Enter the vault password."));
            password->setFocus();
            return;
        }
        if (creating && password->text() != confirmation->text()) {
            confirmation->clear();
            confirmation->setFocus();
            status->setText(tr("The passwords do not match."));
            return;
        }
        if (!mounted && !requireComponent(this, Component::CryptomatorCli))
            return;
        auto settings = options;
        settings.readOnly = readOnly->isChecked() && settings.backend == Backend::Fuse;
        if (settings.backend != Backend::Fuse) {
            settings.mountPoint.clear();
            settings.noExec = false;
        } else {
            settings.port = 0;
        }
        const Request request{componentExecutable(Component::CryptomatorCli), chosenPath(), settings,
                              creating, !creating || mountAfter->isChecked(), target};
        auto secret = mounted ? QByteArray() : password->text().toUtf8();
        cancel = std::make_shared<std::atomic_bool>(false);
        begin(creating ? tr("Creating vault…") : tr("Unlocking vault…"));
        watcher.setFuture(QtConcurrent::run([request, secret = std::move(secret), stop = cancel]() mutable {
            return Cryptomator::run(request, std::move(secret), *stop);
        }));
    }

    void begin(const QString &message) {
        busy = true;
        password->clear();
        confirmation->clear();
        content->setEnabled(false);
        closeButton->setEnabled(bool(cancel));
        closeButton->setText(cancel ? tr("Cancel") : tr("&Close"));
        status->setText(message);
    }

    void finished() {
        const auto result = watcher.result();
        const bool locked = locking;
        locking = false;
        busy = false;
        cancel.reset();
        content->setEnabled(true);
        closeButton->setEnabled(true);
        closeButton->setText(tr("&Close"));
        if (!result.created.isEmpty()) {
            existing->setChecked(true);
            path->setText(result.created);
            newPath.clear();
        }
        refresh(result.session.id);
        if (!result.error.isEmpty()) {
            status->setText(result.created.isEmpty() ? result.error : tr("Vault created. %1").arg(result.error));
            if (!locked)
                password->setFocus();
        } else if (locked) {
            status->setText(tr("Vault locked."));
        } else if (!result.target.folder.isEmpty()) {
            target = result.target;
            accept();
        } else if (result.session.backend == Backend::WebDav) {
            status->setText(result.session.point);
        } else if (!result.created.isEmpty()) {
            status->setText(tr("Vault created."));
        }
    }
};
}

Files::MountedDestination show(QWidget *parent, Action action, const QString &folder, const QStringList &paths) {
    if (action == Action::Desktop) {
        startCryptomatorDesktop(parent, paths.size() == 1 ? vaultFile(paths.first()) : QString());
        return {};
    }
    Panel panel(parent, action, folder, paths);
    return panel.exec() == QDialog::Accepted ? panel.target : Files::MountedDestination{};
}
}
