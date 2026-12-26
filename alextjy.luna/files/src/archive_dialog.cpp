#include "archives.h"
#include "k1.h"
#include "archive_dialog.h"
#include "fileprogress.h"
#include "preview.h"
#include "explorer.h"
#include "language.h"

#include <QDialogButtonBox>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMimeData>
#include <QPointer>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTimer>
#include <QShortcut>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QtConcurrentRun>
#include <algorithm>
#include <optional>

using Files::Action;
using Files::Change;

namespace {
QLineEdit *folderField(QFormLayout *form, const QString &label, const QString &initial) {
    auto *row = new QHBoxLayout;
    auto *input = new QLineEdit(initial);
    input->setAccessibleName(label);
    auto *browse = new QPushButton(QObject::tr("Browse…"));
    browse->setAutoDefault(false);
    QObject::connect(browse, &QPushButton::clicked, input, [input, label] {
        const QFileInfo path(input->text());
        const auto folder = QFileDialog::getExistingDirectory(input, label,
            path.isDir() ? path.filePath() : path.absolutePath());
        if (!folder.isEmpty())
            input->setText(folder);
    });
    row->addWidget(input);
    row->addWidget(browse);
    form->addRow(label, row);
    return input;
}

QString extractFolder(const QString &path) {
    return Files::availableName(QFileInfo(path).dir().filePath(Archives::baseName(path)));
}

enum { PathRole = Qt::UserRole, PreviewRole, SortRole, EncryptedRole };

class TreeItem final : public QTreeWidgetItem {
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &other) const override {
        const int column = treeWidget()->sortColumn();
        if (column >= 1 && column <= 3)
            return data(column, SortRole).toLongLong() < other.data(column, SortRole).toLongLong();
        return QTreeWidgetItem::operator<(other);
    }
};

void addItem(QTreeWidget *tree, const Archives::Item &item, QHash<QString, QTreeWidgetItem *> &folders,
             const QJsonObject &icons) {
    // ZIP files often omit the directory entries. Build those parents on demand.
    auto *parent = tree->invisibleRootItem();
    const auto parts = item.path.split('/');
    QString path;
    for (const auto &part : parts) {
        if (!path.isEmpty())
            path += '/';
        path += part;
        const bool directory = path != item.path || item.directory;
        auto *node = folders.value(path);
        if (!node) {
            node = new TreeItem(parent, {part});
            node->setIcon(0, art(directory ? locationIcon(path, icons) : "file"));
            node->setData(0, PathRole, path);
            node->setData(0, PreviewRole, !directory && !item.link);
            node->setToolTip(0, path);
            node->setData(0, Qt::AccessibleDescriptionRole, path);
            if (directory)
                folders.insert(path, node);
        }
        // Extracting a folder also reads its encrypted descendants.
        if (item.encrypted)
            node->setData(0, EncryptedRole, true);
        parent = node;
    }
    if (!item.directory && item.size >= 0)
        parent->setText(1, prettySize(item.size));
    if (item.packed >= 0 && !item.directory)
        parent->setText(2, prettySize(item.packed));
    if (item.modified) {
        const auto modified = QDateTime::fromSecsSinceEpoch(item.modified);
        parent->setText(3, QLocale().toString(modified, QLocale::ShortFormat));
        parent->setToolTip(3, QLocale().toString(modified, QLocale::LongFormat));
    }
    parent->setText(4, item.method);
    parent->setToolTip(4, item.method);
    parent->setText(5, item.crc);
    if (item.encrypted)
        parent->setText(6, QObject::tr("Yes"));
    parent->setData(1, SortRole, item.size);
    parent->setData(2, SortRole, item.packed);
    parent->setData(3, SortRole, item.modified);
    for (int column : {1, 2})
        parent->setTextAlignment(column, Qt::AlignRight | Qt::AlignVCenter);
}
}

Change ArchiveDialog::quick(const QStringList &sources, const QString &extension) {
    const QFileInfo first(sources.first());
    auto stem = first.fileName();
    if (!first.isDir() && stem.endsWith(".7z.001", Qt::CaseInsensitive))
        stem = Archives::baseName(stem);
    else if (!first.isDir() && !first.completeBaseName().isEmpty())
        stem = first.completeBaseName();
    const auto target = Files::availableName(first.dir().filePath(stem + extension));
    return {Action::Compress, sources.first(), target, {}, {}, sources};
}

namespace {
class CreateDialog final : public QDialog {
public:
    CreateDialog(QWidget *parent, const QStringList &sources);
    Change change;
};

CreateDialog::CreateDialog(QWidget *parent, const QStringList &sources)
    : QDialog(parent), change(ArchiveDialog::quick(sources, ".zip")) {
    const auto initial = change.to;
    const QFileInfo first(sources.first());
    auto *dialog = this;
    dialog->setWindowTitle(tr("Create Archive"));
    dialog->setMinimumWidth(370);
    dialog->setWindowIcon(art("archive"));
    auto *layout = K1::toolLayout(dialog);
    auto *tabs = K1::pages();
    layout->addWidget(tabs, 1);
    auto *general = new QWidget;
    auto *form = new QFormLayout(general);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setVerticalSpacing(K1::row - K1::buttonHeight);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *name = new QLineEdit(QFileInfo(initial).fileName());
    name->setObjectName("archiveName");
    auto *format = new QComboBox;
    for (const auto &extension : Archives::formats())
        format->addItem(extension.mid(1).toUpper(), extension);
    form->addRow(tr("Name"), name);
    form->addRow(tr("Format"), format);
    auto *level = new QComboBox;
    form->addRow(tr("Compression level"), level);
    auto *folder = folderField(form, tr("Save files in"), first.absolutePath());
    auto *verify = new QCheckBox(tr("Test archive after creating"));
    form->addRow("", verify);
    tabs->addTab(scrollPage(general), art("archive"), tr("General"));

    auto *options = new QWidget;
    auto *advanced = new QFormLayout(options);
    advanced->setRowWrapPolicy(QFormLayout::WrapLongRows);
    advanced->setVerticalSpacing(K1::row - K1::buttonHeight);
    advanced->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *password = new QLineEdit;
    auto *confirm = new QLineEdit;
    password->setEchoMode(QLineEdit::Password);
    confirm->setEchoMode(QLineEdit::Password);
    advanced->addRow(tr("Password"), password);
    advanced->addRow(tr("Confirm password"), confirm);
    auto *show = new QCheckBox(tr("Show password"));
    auto *hideNames = new QCheckBox(tr("Encrypt file names"));
    auto *solid = new QCheckBox(tr("Create solid archive"));
    solid->setChecked(true);
    auto *volume = new QSpinBox;
    volume->setRange(0, 1024 * 1024);
    volume->setSuffix(" MiB");
    volume->setSpecialValueText(tr("Do not split"));
    volume->setObjectName("volumeSize");
    auto *security = new QHBoxLayout;
    security->addWidget(show);
    security->addWidget(hideNames);
    security->addStretch();
    advanced->addRow(security);
    advanced->addRow(tr("Volume size"), volume);
    advanced->addRow("", solid);
    tabs->addTab(scrollPage(options), art("lock"), tr("Password"));
    connect(show, &QCheckBox::toggled, dialog, [=](bool visible) {
        for (auto *edit : {password, confirm})
            edit->setEchoMode(visible ? QLineEdit::Normal : QLineEdit::Password);
    });
    auto *status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    auto *footer = K1::footer(layout, tabs);
    footer->addWidget(status, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto *create = buttons->addButton(tr("Create"), QDialogButtonBox::AcceptRole);
    create->setDefault(true);
    footer->addWidget(buttons);
    const auto destination = [=] {
        auto file = name->text();
        const auto extension = format->currentData().toString();
        if (!file.endsWith(extension, Qt::CaseInsensitive))
            file += extension;
        return QDir(folder->text()).filePath(file);
    };
    const auto validate = [=] {
        hideNames->setEnabled(format->currentData() == ".7z" && !password->text().isEmpty());
        if (!hideNames->isEnabled())
            hideNames->setChecked(false);
        QString error;
        if (!Files::validName(name->text()))
            error = tr("Enter a name without slashes.");
        else if (!QDir::isAbsolutePath(folder->text()) || !QFileInfo(folder->text()).isDir())
            error = tr("Invalid destination.");
        else if (Files::exists(destination()) || (volume->value() && Files::exists(Archives::volumeName(destination(), 1))))
            error = tr("An item with that name already exists.");
        else if (password->text() != confirm->text())
            error = tr("The passwords do not match.");
        else
            error = Archives::passwordError(password->text().toUtf8());
        create->setEnabled(error.isEmpty());
        status->setStyleSheet(error.isEmpty() ? QString() : QString("color: %1").arg(K1::danger));
        status->setText(error.isEmpty() ? tr("Selection: %1").arg(objectCount(sources.size())) : error);
    };
    const auto updateOptions = [=] {
        const auto extension = format->currentData().toString();
        const bool encryption = Archives::supportsEncryption(extension);
        const bool tar = extension == ".tar";
        const bool seven = extension == ".7z";
        tabs->setTabEnabled(1, encryption);
        tabs->setTabText(1, seven ? tr("Password and volumes") : tr("Password"));
        tabs->setTabToolTip(1, encryption ? QString() : tr("Password protection is available for ZIP and 7z."));
        hideNames->setVisible(seven);
        advanced->setRowVisible(volume, seven);
        advanced->setRowVisible(solid, seven);
        if (!seven)
            volume->setValue(0);
        if (!encryption)
            show->setChecked(false);
        show->setEnabled(encryption);
        const int previous = level->count() && level->isEnabled() ? level->currentData().toInt() : 5;
        level->clear();
        if (encryption || tar)
            level->addItem(tr("Store (no compression)"), 0);
        if (!tar) {
            level->addItem(tr("Fast"), 1);
            level->addItem(tr("Balanced"), 3);
            level->addItem(tr("Normal"), 5);
            level->addItem(tr("High"), 7);
            level->addItem(tr("Maximum"), 9);
            const int index = level->findData(previous);
            level->setCurrentIndex(index < 0 ? level->findData(5) : index);
        }
        level->setEnabled(!tar);
        for (auto *edit : {password, confirm}) {
            edit->setEnabled(encryption);
            if (!encryption)
                edit->clear();
        }
        password->setPlaceholderText(encryption ? tr("Optional (AES-256)") : tr("ZIP and 7z only"));
        validate();
    };
    connect(format, &QComboBox::currentIndexChanged, dialog, [=] {
        auto file = name->text();
        const auto extension = Archives::suffix(file);
        const auto next = format->currentData().toString();
        if (!name->isModified() && folder->text() == first.absolutePath()) {
            name->setText(QFileInfo(ArchiveDialog::quick(sources, next).to).fileName());
        } else {
            if (format->findData(extension) >= 0)
                file.chop(extension.size());
            name->setText(file + next);
            name->setModified(true);
        }
        updateOptions();
    });
    connect(name, &QLineEdit::textEdited, dialog, [=](const QString &text) {
        const int index = format->findData(Archives::suffix(text));
        if (index >= 0 && index != format->currentIndex()) {
            const QSignalBlocker block(format);
            format->setCurrentIndex(index);
            updateOptions();
        }
    });
    connect(name, &QLineEdit::textChanged, dialog, validate);
    connect(folder, &QLineEdit::textChanged, dialog, validate);
    connect(volume, &QSpinBox::valueChanged, dialog, [=](int size) {
        if (size && !name->isModified()) {
            const auto firstPart = Archives::volumeName(destination(), 1);
            if (Files::exists(firstPart))
                name->setText(QFileInfo(Files::availableName(firstPart)).fileName().chopped(4));
        }
        validate();
    });
    connect(password, &QLineEdit::textChanged, dialog, validate);
    connect(confirm, &QLineEdit::textChanged, dialog, validate);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, dialog, [=, this] {
        change.to = destination();
        change.compressionLevel = level->currentData().toInt();
        change.passphrase = password->text().toUtf8();
        change.archive.encryptNames = hideNames->isChecked();
        change.archive.solid = solid->isChecked();
        change.archive.volumeSize = qint64(volume->value()) * 1024 * 1024;
        change.archive.verify = verify->isChecked();
        dialog->accept();
    });
    updateOptions();
    name->setFocus();
    name->setSelection(0, name->text().size() - 4);
    resizeForScreen(dialog, {530, qMax(350, dialog->sizeHint().height())});
}

QComboBox *conflictOptions() {
    auto *choice = new QComboBox;
    choice->addItem(QObject::tr("Keep both (rename automatically)"), int(Files::Conflict::KeepBoth));
    choice->addItem(QObject::tr("Skip existing items"), int(Files::Conflict::Skip));
    choice->addItem(QObject::tr("Replace files, keep both folders"), int(Files::Conflict::ReplaceFiles));
    return choice;
}

QList<Change> extraction(const QStringList &sources, bool here, const QString &destination = {}) {
    QList<Change> changes;
    QStringList reserved;
    for (const auto &path : sources) {
        auto folder = destination.isEmpty() ? QFileInfo(path).absolutePath() : destination;
        if (!here) {
            folder = Files::availableName(QDir(folder).filePath(Archives::baseName(path)), reserved);
            reserved.append(folder);
        }
        changes.append({QFileInfo(folder).isDir() ? Action::ExtractHere : Action::Extract,
                        path, folder, Files::identity(path)});
    }
    return changes;
}

Files::Result run(QWidget *parent, QList<Change> changes) {
    Files::Result result;
    while (!changes.isEmpty()) {
        FileProgress progress(parent, changes);
        const auto part = progress.run();
        result.completed += part.completed;
        result.created += part.created;
        if (!part.passwordRequired) {
            result.error = part.error;
            break;
        }
        changes.remove(0, part.completed);
        if (!ArchiveDialog::askPassword(parent, changes.first()))
            break;
    }
    if (!result.error.isEmpty()) {
        QMessageBox error(QMessageBox::Warning, QObject::tr("Compress and Extract"), result.error, QMessageBox::Ok, parent);
        error.setTextFormat(Qt::PlainText);
        error.exec();
    }
    return result;
}
}

bool ArchiveDialog::askPassword(QWidget *parent, Change &change) {
    QInputDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Compress and Extract"));
    dialog.setWindowIcon(art("archive"));
    dialog.setTextEchoMode(QLineEdit::Password);
    const auto name = QFileInfo(change.from).fileName();
    dialog.setLabelText(change.passphrase.isEmpty() ? QObject::tr("Enter the password for %1").arg(name)
                                                   : QObject::tr("Incorrect password or damaged archive.") + "\n" + name);
    if (auto *label = dialog.findChild<QLabel *>())
        label->setTextFormat(Qt::PlainText);
    if (dialog.exec() != QDialog::Accepted || dialog.textValue().isEmpty())
        return false;
    change.passphrase = dialog.textValue().toUtf8();
    return true;
}

void ArchiveDialog::test(QWidget *parent, const QStringList &paths) {
    QList<Change> changes;
    for (const auto &path : paths)
        changes.append({Action::TestArchive, path, {}, Files::identity(path)});
    if (run(parent, changes).completed == changes.size())
        QMessageBox::information(parent, QObject::tr("Test Archive"), QObject::tr("No errors found."));
}

QList<Change> ArchiveDialog::extractTo(QWidget *parent, const QStringList &paths) {
    if (paths.isEmpty())
        return {};
    QDialog dialog(parent);
    dialog.setWindowIcon(art("archive"));
    dialog.setWindowTitle(QObject::tr("Extract Files…"));
    auto *form = new QFormLayout(&dialog);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    const bool batch = paths.size() > 1;
    const auto initial = batch ? QFileInfo(paths.first()).absolutePath() : extractFolder(paths.first());
    auto *folder = folderField(form, QObject::tr("Extract to"), initial);
    auto *separate = new QCheckBox(QObject::tr("Extract to Separate Folders"));
    separate->setChecked(batch);
    form->addRow("", separate);
    form->setRowVisible(separate, batch);
    auto *conflict = conflictOptions();
    form->addRow(QObject::tr("If names match"), conflict);
    auto *key = new QLineEdit;
    key->setEchoMode(QLineEdit::Password);
    form->addRow(QObject::tr("Password"), key);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto *extract = buttons->addButton(QObject::tr("Extract All"), QDialogButtonBox::AcceptRole);
    extract->setDefault(true);
    form->addRow(buttons);
    const auto validate = [=] {
        const QFileInfo target(QDir::cleanPath(folder->text()));
        const bool existing = target.isDir();
        const bool canCreate = !batch && !Files::exists(target.filePath()) && target.dir().exists();
        extract->setEnabled(target.isAbsolute() && (existing || canCreate));
        conflict->setEnabled(existing && !separate->isChecked());
    };
    QObject::connect(folder, &QLineEdit::textChanged, &dialog, validate);
    QObject::connect(separate, &QCheckBox::toggled, &dialog, validate);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    validate();
    resizeForScreen(&dialog, {485, dialog.sizeHint().height()});
    if (dialog.exec() != QDialog::Accepted)
        return {};
    auto changes = extraction(paths, !separate->isChecked(), QDir::cleanPath(folder->text()));
    for (auto &change : changes) {
        change.passphrase = key->text().toUtf8();
        if (conflict->isEnabled())
            change.archive.conflict = Files::Conflict(conflict->currentData().toInt());
    }
    return changes;
}

void Explorer::createArchive(const QString &quickFormat) {
    const auto sources = selectedPaths();
    if (busy || sources.isEmpty() || !current.folder())
        return;
    if (!quickFormat.isEmpty()) {
        perform({ArchiveDialog::quick(sources, quickFormat)});
        return;
    }
    auto *dialog = new CreateDialog(this, sources);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog] { perform({dialog->change}); });
    dialog->open();
}

void Explorer::extractArchives(bool here) {
    perform(extraction(selectedPaths(), here));
}

namespace {
class ArchiveManager final : public QDialog {
public:
    ArchiveManager(QWidget *parent, const QString &path);
    ~ArchiveManager() override { stop->store(true); }
    void reload();
    std::function<void(const Change &)> submitEdit;
    Change change;

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    enum class ListingPhase { Reading, Locked, Failed, Ready };
    void load();
    void showListing(const Archives::Listing &result);
    void appendBatch();
    void rememberFolders();
    void restoreFolders();
    void updateActions();
    void filterItems();
    void extract(bool selectedOnly);
    void preview();
    void test();
    void renameMember();
    void edit(const QStringList &additions, const QStringList &removals = {});
    QStringList selection() const;
    QToolButton *tool(QHBoxLayout *bar, const QString &label, const QString &icon);
    QTreeWidget *tree = new QTreeWidget;
    QLineEdit *filter = new QLineEdit;
    QTimer filterDelay;
    static constexpr int batchSize = 384;
    const QJsonObject icons = folderIcons();
    const std::shared_ptr<std::atomic_bool> stop = std::make_shared<std::atomic_bool>(false);
    QList<Archives::Item> pending;
    QHash<QString, QTreeWidgetItem *> folders;
    // A filter and any intervening reloads share the original expansion.
    // An empty snapshot means the user collapsed every folder.
    std::optional<QSet<QString>> savedExpansion;
    qsizetype position = 0;
    QLineEdit *folder;
    QLineEdit *password = new QLineEdit;
    QComboBox *conflict = conflictOptions();
    QFormLayout *form = new QFormLayout;
    QLabel *status = new QLabel;
    QToolButton *view;
    QToolButton *check;
    QToolButton *add;
    QToolButton *addFolder;
    QToolButton *remove;
    QAction *rename;
    QPushButton *all;
    QPushButton *selected;
    QPushButton *unlock = new QPushButton(tr("Unlock"));
    QString summary;
    ListingPhase phase = ListingPhase::Reading;
    bool encrypted = false;
    const bool editable;
};

QToolButton *ArchiveManager::tool(QHBoxLayout *bar, const QString &label, const QString &icon) {
    auto *button = new QToolButton;
    button->setIcon(art(icon));
    button->setIconSize({24, 24});
    button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    button->setText(label);
    button->setToolTip(label);
    button->setAccessibleName(label);
    button->setMinimumWidth(36);
    bar->addWidget(button);
    return button;
}

ArchiveManager::ArchiveManager(QWidget *parent, const QString &path)
    : QDialog(parent), change{Action::Extract, path, {}, Files::identity(path)},
      editable(Archives::formats().contains(Archives::suffix(path)) && !QFileInfo(path).isSymLink()) {
    setObjectName("archiveManager");
    setWindowIcon(art("archive"));
    setWindowTitle(QFileInfo(path).fileName() + " - " + tr("Compress and Extract"));
    setAcceptDrops(editable);
    auto *layout = K1::toolLayout(this);
    auto *banner = new QFrame;
    auto *bar = K1::header(banner);
    // The icon toolbar can shrink before Qt delivers the compact resize event.
    banner->setMinimumHeight(K1::row);
    bar->setContentsMargins(K1::gap, K1::tight, K1::gap, K1::tight);
    bar->setSpacing(K1::tight);
    add = tool(bar, tr("Add Files"), "add");
    addFolder = tool(bar, tr("Add Folder"), "newfolder");
    view = tool(bar, tr("View"), "find");
    check = tool(bar, tr("Test"), "properties");
    remove = tool(bar, tr("Delete"), "remove");
    for (auto *button : {add, addFolder, remove})
        button->setVisible(editable);
    filter->addAction(art("find"), QLineEdit::LeadingPosition);
    filter->setPlaceholderText(tr("Find files (Ctrl+F)"));
    filter->setAccessibleName(filter->placeholderText());
    filter->setObjectName("archiveSearch");
    filter->setClearButtonEnabled(true);
    filter->setMinimumWidth(112);
    bar->addSpacing(K1::gap);
    bar->addWidget(filter, 1);
    layout->addWidget(banner);
    K1::rows(tree, K1::row);
    tree->setMinimumSize(300, 76);
    tree->setAccessibleName(tr("Files and folders"));
    tree->setAccessibleDescription(path);
    tree->setHeaderLabels({tr("Name"), tr("Size"), tr("Packed"), tr("Date Modified"),
                           tr("Method"), "CRC32", tr("Encrypted")});
    tree->setUniformRowHeights(true);
    tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    // Keep the names readable even when the metadata needs to scroll.
    tree->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    tree->setTextElideMode(Qt::ElideMiddle);
    tree->header()->setMinimumSectionSize(64);
    tree->setColumnWidth(0, 272);
    tree->setColumnWidth(1, 83);
    tree->setColumnWidth(2, 83);
    tree->setColumnWidth(3, 146);
    tree->setColumnWidth(4, 110);
    tree->setColumnWidth(5, 83);
    tree->setColumnWidth(6, 78);
    tree->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(tree, 1);
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    status->setProperty("k1", "caption");
    status->setContentsMargins(K1::inset, 0, K1::inset, 0);
    status->setMinimumHeight(status->fontMetrics().lineSpacing() + 2);
    layout->addWidget(status);
    folder = folderField(form, tr("Extract to"), extractFolder(path));
    conflict->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    form->addRow(tr("If names match"), conflict);
    password->setEchoMode(QLineEdit::Password);
    password->setAccessibleName(tr("Password"));
    auto *security = new QHBoxLayout;
    auto *show = new QCheckBox(tr("Show password"));
    security->addWidget(password, 1);
    security->addWidget(show);
    security->addWidget(unlock);
    form->addRow(tr("Password"), security);
    form->setRowVisible(security, false);
    form->setVerticalSpacing(K1::tight);
    form->setContentsMargins(K1::inset, K1::tight, K1::inset, K1::tight);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    layout->addLayout(form);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    buttons->button(QDialogButtonBox::Close)->setText(tr("&Close"));
    all = buttons->addButton(tr("Extract All"), QDialogButtonBox::ActionRole);
    selected = buttons->addButton(tr("Extract Selected"), QDialogButtonBox::ActionRole);
    auto *actions = K1::footer(layout);
    actions->setContentsMargins(K1::inset, K1::tight, K1::inset, K1::tight);
    actions->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(all, &QPushButton::clicked, this, [this] { extract(false); });
    connect(selected, &QPushButton::clicked, this, [this] { extract(true); });
    connect(check, &QToolButton::clicked, this, &ArchiveManager::test);
    connect(view, &QToolButton::clicked, this, &ArchiveManager::preview);
    connect(tree, &QTreeWidget::itemDoubleClicked, this, [this] {
        if (view->isEnabled())
            preview();
    });
    connect(add, &QToolButton::clicked, this, [this] {
        edit(QFileDialog::getOpenFileNames(this, tr("Add Files"), QFileInfo(change.from).absolutePath()));
    });
    connect(addFolder, &QToolButton::clicked, this, [this] {
        const auto path = QFileDialog::getExistingDirectory(this, tr("Add Folder"), QFileInfo(change.from).absolutePath());
        if (!path.isEmpty())
            edit({path});
    });
    connect(remove, &QToolButton::clicked, this, [this] {
        const auto names = selection();
        if (!names.isEmpty() && QMessageBox::question(this, tr("Compress and Extract"),
            tr("Delete %1 from this archive?").arg(itemCount(names.size())),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
            edit({}, names);
    });
    rename = tree->addAction(tr("Rena&me"), QKeySequence(Qt::Key_F2), this, &ArchiveManager::renameMember);
    rename->setShortcutContext(Qt::WidgetShortcut);
    connect(tree, &QWidget::customContextMenuRequested, this, [this](const QPoint &point) {
        if (!tree->itemAt(point))
            return;
        QMenu menu(this);
        menu.addAction(view->icon(), view->text(), view, &QToolButton::click)->setEnabled(view->isEnabled());
        menu.addAction(art("archive"), selected->text(), selected, &QPushButton::click)->setEnabled(selected->isEnabled());
        if (editable) {
            menu.addAction(rename);
            menu.addAction(remove->icon(), remove->text(), remove, &QToolButton::click)->setEnabled(remove->isEnabled());
        }
        menu.exec(tree->viewport()->mapToGlobal(point));
    });
    connect(show, &QCheckBox::toggled, this, [this](bool visible) {
        password->setEchoMode(visible ? QLineEdit::Normal : QLineEdit::Password);
    });
    connect(unlock, &QPushButton::clicked, this, &ArchiveManager::load);
    connect(tree, &QTreeWidget::itemSelectionChanged, this, &ArchiveManager::updateActions);
    connect(password, &QLineEdit::textChanged, this, &ArchiveManager::updateActions);
    filterDelay.setSingleShot(true);
    connect(&filterDelay, &QTimer::timeout, this, &ArchiveManager::filterItems);
    connect(filter, &QLineEdit::textChanged, this, [this] {
        if (position > batchSize && !filter->text().isEmpty()) {
            tree->clearSelection();
            filterDelay.start(150);
        } else {
            filterItems();
        }
    });
    auto *find = new QShortcut(Qt::Key_Return, filter, [this] {
        if (filterDelay.isActive())
            filterItems();
        for (QTreeWidgetItemIterator it(tree, QTreeWidgetItemIterator::NotHidden); *it; ++it) {
            if ((*it)->data(0, PathRole).toString().contains(filter->text().trimmed(), Qt::CaseInsensitive)) {
                tree->setCurrentItem(*it);
                tree->scrollToItem(*it);
                tree->setFocus();
                return;
            }
        }
    });
    const QList<QKeySequence> enterKeys{Qt::Key_Return, Qt::Key_Enter};
    find->setKeys(enterKeys);
    find->setContext(Qt::WidgetShortcut);
    find->setAutoRepeat(false);
    new QShortcut(QKeySequence::Find, this, [this] { filter->setFocus(); filter->selectAll(); });
    auto *close = new QShortcut(Qt::Key_Space, tree, [this] { reject(); });
    close->setContext(Qt::WidgetShortcut);
    close->setAutoRepeat(false);
    auto *del = new QShortcut(QKeySequence::Delete, tree, [this] { remove->click(); });
    del->setContext(Qt::WidgetShortcut);
    auto *enter = new QShortcut(Qt::Key_Return, tree, [this] {
        const auto selection = tree->selectedItems();
        if (view->isEnabled())
            view->click();
        else if (selection.size() == 1 && selection.first()->childCount())
            selection.first()->setExpanded(!selection.first()->isExpanded());
    });
    enter->setKeys(enterKeys);
    enter->setContext(Qt::WidgetShortcut);
    enter->setAutoRepeat(false);
    new QShortcut(QKeySequence::Refresh, this, this, &ArchiveManager::reload);
    connect(this, &QDialog::finished, this, [this] { stop->store(true); });
    resizeForScreen(this, {845, 500});
    load();
}

void ArchiveManager::resizeEvent(QResizeEvent *event) {
    QDialog::resizeEvent(event);
    const bool compact = height() < 340 || width() < 560;
    for (auto *button : {add, addFolder, view, check, remove}) {
        button->setToolButtonStyle(compact ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextUnderIcon);
        button->setIconSize(compact ? QSize(20, 20) : QSize(24, 24));
        button->setMinimumWidth(compact ? 36 : 54);
    }
}

void ArchiveManager::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Escape) {
        if (event->isAutoRepeat())
            return;
        if (filter->hasFocus() || (tree->hasFocus() && !filter->text().isEmpty())) {
            filter->clear();
            tree->setFocus();
            return;
        }
    }
    QDialog::keyPressEvent(event);
}

void ArchiveManager::reload() {
    if (phase == ListingPhase::Reading)
        return;
    change = {Action::Extract, change.from, {}, Files::identity(change.from)};
    load();
}

void ArchiveManager::load() {
    if (phase == ListingPhase::Ready)
        rememberFolders();
    phase = ListingPhase::Reading;
    filterDelay.stop();
    tree->setSortingEnabled(false);
    folders.clear();
    tree->clear();
    summary = tr("Reading archive…");
    updateActions();
    auto *job = new QFutureWatcher<Archives::Listing>(this);
    connect(job, &QFutureWatcherBase::finished, this, [this, job] {
        if (!stop->load())
            showListing(job->result());
        job->deleteLater();
    });
    job->setFuture(QtConcurrent::run([path = change.from, key = password->text().toUtf8(), stop = stop] {
        return Archives::list(path, stop.get(), key);
    }));
}

void ArchiveManager::showListing(const Archives::Listing &result) {
    encrypted = result.encrypted;
    form->setRowVisible(form->rowCount() - 1, encrypted);
    password->setReadOnly(result.error.isEmpty() && result.encryptedNames);
    if (!result.error.isEmpty()) {
        phase = result.encryptedNames ? ListingPhase::Locked : ListingPhase::Failed;
        summary = result.encryptedNames && password->text().isEmpty()
            ? tr("Enter the password to see file names.") : result.error;
        updateActions();
        if (phase == ListingPhase::Locked) {
            unlock->setDefault(true);
            password->setFocus();
            password->selectAll();
        }
        return;
    }

    qint64 size = 0;
    bool hasPacked = false, hasMethod = false, hasCrc = false;
    for (const auto &item : result.items) {
        if (!item.directory && item.size > 0 && size <= INT64_MAX - item.size)
            size += item.size;
        hasPacked |= item.packed >= 0;
        hasMethod |= !item.method.isEmpty();
        hasCrc |= !item.crc.isEmpty();
    }
    tree->setColumnHidden(2, !hasPacked);
    tree->setColumnHidden(4, !hasMethod);
    tree->setColumnHidden(5, !hasCrc);
    tree->setColumnHidden(6, !encrypted);
    summary = objectCount(result.items.size());
    if (size > 0)
        summary += "    " + tr("Unpacked %1").arg(prettySize(size));
    if (!change.from.endsWith(".7z.001", Qt::CaseInsensitive))
        summary += "    " + tr("Packed %1").arg(prettySize(QFileInfo(change.from).size()));
    pending = result.items;
    position = 0;
    tree->setEnabled(false);
    appendBatch();
}

void ArchiveManager::appendBatch() {
    if (stop->load())
        return;
    const auto end = qMin<qsizetype>(pending.size(), position + batchSize);
    tree->setUpdatesEnabled(false);
    while (position < end)
        addItem(tree, pending.at(position++), folders, icons);
    tree->setUpdatesEnabled(true);
    if (position < pending.size()) {
        status->setText(tr("Reading archive…") + "  " + QString::number(position) + " / " + QString::number(pending.size()));
        QTimer::singleShot(0, this, &ArchiveManager::appendBatch);
        return;
    }
    pending.clear();
    if (!savedExpansion)
        tree->sortItems(0, Qt::AscendingOrder);
    tree->setSortingEnabled(true);
    if (savedExpansion)
        restoreFolders();
    else if (tree->topLevelItemCount() == 1)
        tree->expandItem(tree->topLevelItem(0));
    phase = ListingPhase::Ready;
    tree->setEnabled(true);
    all->setDefault(true);
    updateActions();
    if (!filter->text().trimmed().isEmpty())
        filterItems();
    if (encrypted && !password->isReadOnly())
        password->setFocus();
    else
        tree->setFocus();
}

void ArchiveManager::updateActions() {
    const bool loaded = phase == ListingPhase::Ready;
    const bool passwordReady = !encrypted || !password->text().isEmpty();
    const auto items = tree->selectedItems();
    filter->setEnabled(loaded);
    unlock->setVisible(phase == ListingPhase::Locked);
    unlock->setEnabled(phase == ListingPhase::Locked && passwordReady);
    password->setEnabled(phase != ListingPhase::Reading);
    all->setEnabled(loaded && passwordReady && tree->topLevelItemCount());
    check->setEnabled(loaded && passwordReady);
    const bool readable = passwordReady || std::none_of(items.cbegin(), items.cend(), [](const auto *item) {
        return item->data(0, EncryptedRole).toBool();
    });
    selected->setEnabled(loaded && readable && !items.isEmpty());
    view->setEnabled(selected->isEnabled() && items.size() == 1 && items.first()->data(0, PreviewRole).toBool());
    remove->setEnabled(editable && passwordReady && selected->isEnabled());
    rename->setEnabled(remove->isEnabled() && items.size() == 1);
    add->setEnabled(editable && loaded && passwordReady);
    addFolder->setEnabled(add->isEnabled());
    auto message = summary;
    if (loaded && !passwordReady && !selected->isEnabled())
        message += "    " + tr("Enter the password to extract files.");
    else if (!items.isEmpty())
        message += "    " + tr("Selection: %1").arg(objectCount(items.size()));
    status->setText(message);
}

void ArchiveManager::rememberFolders() {
    if (savedExpansion)
        return;
    savedExpansion.emplace();
    for (auto it = folders.cbegin(); it != folders.cend(); ++it)
        if (it.value()->isExpanded())
            savedExpansion->insert(it.key());
}

void ArchiveManager::restoreFolders() {
    for (auto it = folders.cbegin(); it != folders.cend(); ++it)
        it.value()->setExpanded(savedExpansion->contains(it.key()));
    savedExpansion.reset();
}

void ArchiveManager::filterItems() {
    filterDelay.stop();
    if (phase != ListingPhase::Ready)
        return;
    const auto query = filter->text().trimmed();
    if (!query.isEmpty())
        rememberFolders();
    tree->setUpdatesEnabled(false);
    tree->clearSelection();
    qsizetype matches = 0;
    for (QTreeWidgetItemIterator it(tree); *it; ++it) {
        auto *node = *it;
        const bool match = node->data(0, PathRole).toString().contains(query, Qt::CaseInsensitive);
        node->setHidden(!match);
        if (!match || query.isEmpty())
            continue;
        ++matches;
        for (auto *parent = node->parent(); parent; parent = parent->parent()) {
            parent->setHidden(false);
            parent->setExpanded(true);
        }
    }
    if (savedExpansion && query.isEmpty())
        restoreFolders();
    tree->setUpdatesEnabled(true);
    const auto count = matches == 1 ? tr("%1 match") : tr("%1 matches");
    status->setText(query.isEmpty() ? summary : count.arg(QLocale().toString(matches)));
}

QStringList ArchiveManager::selection() const {
    QStringList names;
    for (const auto *item : tree->selectedItems())
        names.append(item->data(0, PathRole).toString());
    return names;
}

void ArchiveManager::extract(bool selectedOnly) {
    const auto target = QDir::cleanPath(folder->text());
    const QFileInfo destination(target);
    if (!destination.isAbsolute() || (Files::exists(target) ? !destination.isDir() : !destination.dir().exists())) {
        status->setText(tr("Invalid destination."));
        folder->setFocus();
        return;
    }
    change.action = destination.isDir() ? Action::ExtractHere : Action::Extract;
    change.to = target;
    change.archive.conflict = Files::Conflict(conflict->currentData().toInt());
    if (selectedOnly) {
        change.members = selection();
        if (change.members.isEmpty())
            return;
    }
    change.passphrase = password->text().toUtf8();
    accept();
}

void ArchiveManager::test() {
    auto request = change;
    request.action = Action::TestArchive;
    request.passphrase = password->text().toUtf8();
    if (run(this, {request}).completed == 1)
        status->setText(tr("No errors found."));
}

void ArchiveManager::preview() {
    const auto paths = selection();
    if (paths.size() != 1 || !view->isEnabled())
        return;
    auto temp = std::make_shared<QTemporaryDir>();
    if (!temp->isValid()) {
        status->setText(temp->errorString());
        return;
    }
    auto request = change;
    request.to = temp->filePath("view");
    request.members = paths;
    request.passphrase = password->text().toUtf8();
    if (run(this, {request}).completed != 1)
        return;
    const auto path = QDir(request.to).filePath(paths.first());
    const QFileInfo file(path);
    if (!file.isFile() || file.isSymLink() || !file.canonicalFilePath().startsWith(QDir(request.to).canonicalPath() + "/"))
        return;
    if (auto *viewer = Preview::show(this, path))
        connect(viewer, &QDialog::destroyed, [temp] {});
}

void ArchiveManager::renameMember() {
    const auto paths = selection();
    if (paths.size() != 1 || !rename->isEnabled())
        return;
    const auto oldName = QFileInfo(paths.first()).fileName();
    bool accepted = false;
    const auto name = QInputDialog::getText(this, tr("Compress and Extract"), tr("Name"),
                                            QLineEdit::Normal, oldName, &accepted);
    if (!accepted || name == oldName)
        return;
    if (!Files::validName(name)) {
        status->setText(tr("Enter a name without slashes."));
        return;
    }
    change.archive.renameFrom = paths.first();
    change.archive.renameTo = name;
    edit({});
}

void ArchiveManager::edit(const QStringList &additions, const QStringList &removals) {
    if (!add->isEnabled() || (additions.isEmpty() && removals.isEmpty() && change.archive.renameFrom.isEmpty()))
        return;
    if (!additions.isEmpty()) {
        QSet<QString> names;
        for (const auto &path : additions)
            names.insert(QFileInfo(path).fileName());
        QStringList matches;
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            const auto name = tree->topLevelItem(i)->data(0, PathRole).toString();
            if (names.contains(name))
                matches.append(name);
        }
        if (!matches.isEmpty()) {
            QMessageBox confirm(QMessageBox::Question, tr("Compress and Extract"),
                tr("Merge folders and replace files with matching names?"), QMessageBox::Yes | QMessageBox::No, this);
            confirm.setTextFormat(Qt::PlainText);
            confirm.setInformativeText(tr("Files found only in the archive will be kept."));
            confirm.setDetailedText(matches.join('\n'));
            confirm.setDefaultButton(QMessageBox::No);
            if (confirm.exec() != QMessageBox::Yes)
                return;
            change.archive.conflict = Files::Conflict::ReplaceFiles;
        }
    }
    change.action = Action::UpdateArchive;
    change.passphrase = password->text().toUtf8();
    change.members = additions;
    change.archive.remove = removals;
    if (submitEdit) {
        submitEdit(change);
    } else {
        run(this, {change});
        reload();
    }
}

void ArchiveManager::dragEnterEvent(QDragEnterEvent *event) {
    if (add->isEnabled() && event->mimeData()->hasUrls() && (event->possibleActions() & Qt::CopyAction)) {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}

void ArchiveManager::dropEvent(QDropEvent *event) {
    QStringList paths;
    for (const auto &url : event->mimeData()->urls()) {
        if (!url.isLocalFile())
            return;
        paths.append(url.toLocalFile());
    }
    event->setDropAction(Qt::CopyAction);
    event->accept();
    edit(paths);
}
}

void Explorer::showArchive(const QString &path) {
    if (busy) {
        warning(tr("An operation is already in progress."));
        return;
    }
    auto *dialog = new ArchiveManager(this, path);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->submitEdit = [this, dialog](const Change &request) {
        dialog->hide();
        perform({request}, false, [manager = QPointer<ArchiveManager>(dialog)] {
            if (manager) {
                manager->reload();
                manager->open();
            }
        });
    };
    connect(dialog, &QDialog::accepted, this, [this, dialog] { perform({dialog->change}); });
    dialog->open();
}

int ArchiveDialog::desktop(const QString &action, const QStringList &paths) {
    if (paths.isEmpty())
        return 1;
    QList<Change> changes;
    if (action == "archiveCreate") {
        CreateDialog dialog(nullptr, paths);
        if (dialog.exec() != QDialog::Accepted)
            return 2;
        changes.append(dialog.change);
    } else if (action == "archiveZip" || action == "archive7z") {
        changes.append(quick(paths, action == "archiveZip" ? ".zip" : ".7z"));
    } else if (action == "archiveExtractTo") {
        changes = extractTo(nullptr, paths);
        if (changes.isEmpty())
            return 2;
    } else if (action == "archiveExtractHere" || action == "archiveExtract") {
        changes = extraction(paths, action == "archiveExtractHere");
    } else if (action == "archiveTest") {
        test(nullptr, paths);
        return 0;
    } else if (action == "archiveOpen" && paths.size() == 1) {
        ArchiveManager dialog(nullptr, paths.first());
        if (dialog.exec() != QDialog::Accepted)
            return 2;
        changes.append(dialog.change);
    } else {
        return 1;
    }
    const auto result = run(nullptr, changes);
    for (const auto &path : result.created)
        puts(QJsonDocument(QJsonArray{path}).toJson(QJsonDocument::Compact).constData());
    return result.completed == changes.size() ? 0 : 2;
}
