#include "filechooser.h"
#include "k1.h"
#include "addressedit.h"
#include "operations.h"
#include "skin.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDir>
#include <QFormLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QMimeDatabase>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace {
QString decodePath(QByteArray bytes) {
    if (bytes.endsWith('\0'))
        bytes.chop(1);
    const auto path = QFile::decodeName(bytes);
    return bytes.contains('\0') || QFile::encodeName(path) != bytes ? QString() : path;
}

bool accessible(const QString &path) {
    const QFileInfo folder(path);
    return path.startsWith('/') && folder.isDir() && folder.isReadable() && folder.isExecutable();
}

QString buttonText(const QString &label, bool mnemonic) {
    QString result;
    for (int i = 0; i < label.size(); ++i) {
        if (label[i] == '_' && i + 1 < label.size()) {
            if (label[i + 1] == '_') {
                ++i;
                result += '_';
            } else if (mnemonic) {
                result += '&';
            }
        } else {
            if (mnemonic && label[i] == '&')
                result += '&';
            result += label[i];
        }
    }
    return result;
}

QLabel *labelFor(const QString &title, QWidget *widget) {
    auto *label = new QLabel(title);
    label->setTextFormat(Qt::PlainText);
    label->setBuddy(widget);
    widget->setAccessibleName(title);
    return label;
}
}

FileChooser::FileChooser(Mode mode, const QString &title, const QVariantMap &options)
    : mode(mode), folders(mode == SaveFiles || (mode == Open && options.value("directory").toBool())) {
    qDBusRegisterMetaType<Rule>();
    qDBusRegisterMetaType<Filter>();
    qDBusRegisterMetaType<Option>();
    qDBusRegisterMetaType<QList<Option>>();

    if (mode == SaveFiles) {
        const auto names = qdbus_cast<QByteArrayList>(options.value("files"));
        if (names.isEmpty())
            return;
        for (const auto &bytes : names) {
            const auto file = decodePath(bytes);
            if (!Files::validName(file)) {
                files.clear();
                return;
            }
            files.append(file);
        }
    }

    const auto action = mode == Open ? (folders ? tr("Select folder") : tr("Open")) : tr("Save");
    setWindowTitle(title.isEmpty() ? action : title);
    setWindowIcon(art(folders ? "folder" : "opened"));
    auto *layout = K1::toolLayout(this);
    buildBrowser(layout, mode == Open && options.value("multiple").toBool());
    addChoices(layout, options.value("choices"));

    auto *bottom = new QFrame;
    bottom->setProperty("k1", "footer");
    auto *fields = new QGridLayout(bottom);
    fields->setContentsMargins(K1::pad, K1::inset, K1::pad, K1::inset);
    layout->addWidget(bottom);
    fields->setColumnStretch(1, 1);
    fields->setHorizontalSpacing(K1::gap);
    name = new QLineEdit;
    name->setObjectName("fileName");
    name->setClearButtonEnabled(true);
    fields->addWidget(labelFor(folders ? tr("Folder name") : tr("File name"), name), 0, 0);
    fields->addWidget(name, 0, 1);
    if (folders)
        name->setPlaceholderText(tr("Current folder"));
    // Accessible text replacement can bypass textEdited. Keep the new value
    // when clearing a previous selection synchronously emits selectionChanged.
    connect(name, &QLineEdit::textChanged, this, [this] {
        if (syncingName)
            return;
        QScopedValueRollback guard(syncingName, true);
        view->clearSelection();
        status->clear();
    });

    if (!folders) {
        types = new QComboBox;
        types->setObjectName("fileTypes");
        types->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        filters = qdbus_cast<QList<Filter>>(options.value("filters"));
        const auto current = qdbus_cast<Filter>(options.value("current_filter"));
        if (filters.isEmpty() && !current.second.isEmpty())
            filters.append(current);
        for (const auto &filter : std::as_const(filters))
            types->addItem(filter.first);
        if (filters.isEmpty())
            types->addItem(tr("All files"));
        types->setCurrentIndex(qMax(0, int(filters.indexOf(current))));
        types->setEnabled(filters.size() > 1);
        fields->addWidget(labelFor(mode == Save ? tr("Save as type") : tr("Files of type"), types), 1, 0);
        fields->addWidget(types, 1, 1);
        connect(types, &QComboBox::currentIndexChanged, this, &FileChooser::refresh);
    } else if (mode == SaveFiles) {
        auto *list = new QLineEdit(files.join(", "));
        list->setReadOnly(true);
        list->setCursorPosition(0);
        list->setToolTip(Qt::convertFromPlainText(files.join('\n')));
        fields->addWidget(labelFor(tr("File name"), list), 1, 0);
        fields->addWidget(list, 1, 1);
    }
    const auto label = options.value("accept_label").toString();
    const auto shown = label.isEmpty() ? action : label;
    auto *confirm = new QPushButton(buttonText(fontMetrics().elidedText(shown, Qt::ElideRight, 178), true));
    confirm->setObjectName("confirm");
    confirm->setDefault(true);
    confirm->setMinimumWidth(88);
    confirm->setMaximumWidth(200);
    const auto plainLabel = buttonText(shown, false);
    confirm->setAccessibleName(plainLabel);
    confirm->setToolTip(Qt::convertFromPlainText(plainLabel));
    auto *cancel = new QPushButton(tr("Cancel"));
    cancel->setAutoDefault(false);
    fields->addWidget(confirm, 0, 2);
    fields->addWidget(cancel, 1, 2);
    connect(confirm, &QPushButton::clicked, this, &FileChooser::submit);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(this, &QDialog::finished, &scanner, &ScanJob::cancel);

    auto start = decodePath(options.value("current_folder").toByteArray());
    if (mode == Save) {
        const QFileInfo current(decodePath(options.value("current_file").toByteArray()));
        auto suggested = options.value("current_name").toString();
        if (current.isAbsolute() && accessible(current.absolutePath())) {
            start = current.absolutePath();
            if (suggested.isEmpty())
                suggested = current.fileName();
        }
        if (Files::validName(suggested))
            name->setText(suggested);
    }
    navigate(accessible(start) ? start : QDir::homePath());
    if (mode == Save) {
        name->setFocus();
        name->setSelection(0, QFileInfo(name->text()).completeBaseName().size());
    }
    resizeForScreen(this, {900, 610});
}

void FileChooser::buildBrowser(QVBoxLayout *layout, bool multiple) {
    auto *banner = new QFrame;
    auto *bar = K1::header(banner);
    layout->addWidget(banner);
    auto tool = [bar](const QString &title, const QString &icon, const QKeySequence &key) {
        auto *button = new QToolButton;
        button->setIcon(art(icon));
        button->setIconSize({20, 20});
        button->setMinimumHeight(K1::buttonHeight);
        button->setAccessibleName(title);
        button->setToolTip(title + " (" + key.toString() + ")");
        button->setShortcut(key);
        bar->addWidget(button);
        return button;
    };
    back = tool(tr("Back"), "back", QKeySequence("Alt+Left"));
    up = tool(tr("Up"), "up", QKeySequence("Alt+Up"));
    connect(back, &QToolButton::clicked, this, [this] {
        if (history.size() < 2 || !canEnter(history.at(history.size() - 2)))
            return;
        history.removeLast();
        showFolder();
    });
    connect(up, &QToolButton::clicked, this, [this] { navigate(QFileInfo(currentFolder()).absolutePath()); });
    address = new AddressEdit;
    address->setAccessibleName(tr("Address"));
    bar->addWidget(address, 1);
    connect(address, &AddressEdit::navigate, this, &FileChooser::navigate);
    connect(address, &AddressEdit::openTab, this, &FileChooser::navigate);
    new QShortcut(QKeySequence("Ctrl+L"), this, address, &AddressEdit::editPath);
    for (const auto key : {Qt::Key_Return, Qt::Key_Enter}) {
        auto *enter = new QShortcut(key, address);
        enter->setContext(Qt::WidgetShortcut);
        connect(enter, &QShortcut::activated, this, [this] {
            auto path = address->text();
            if (path == "~" || path.startsWith("~/"))
                path.replace(0, 1, QDir::homePath());
            navigate(QDir(currentFolder()).absoluteFilePath(path));
        });
    }
    connect(tool(tr("New Folder"), "newfolder", QKeySequence("Ctrl+Shift+N")),
            &QToolButton::clicked, this, &FileChooser::newFolder);
    auto *refreshKey = new QShortcut(QKeySequence::Refresh, this);
    connect(refreshKey, &QShortcut::activated, this, &FileChooser::refresh);

    auto *browser = new QHBoxLayout;
    browser->setSpacing(0);
    layout->addLayout(browser, 1);
    places = K1::railArea();
    places->setFixedWidth(K1::rail);
    auto *panel = K1::railLayout(places);
    const auto icons = folderIcons();
    const auto addPlace = [this, &icons](QVBoxLayout *group, const QString &path) {
        auto *link = Sidebar::link(group, locationName(path), locationIcon(path, icons),
                                   [this, path] { navigate(path); });
        link->setToolTip(Qt::convertFromPlainText(path));
        link->setAccessibleName(locationName(path));
        link->setIconSize({20, 20});
        link->setAccessibleDescription(path);
    };
    const auto paths = favoritePaths();
    if (!paths.isEmpty()) {
        auto *favorites = K1::railGroup(panel, tr("Favorites"));
        for (const auto &path : paths)
            if (path.startsWith('/'))
                addPlace(favorites, path);
    }
    auto *local = K1::railGroup(panel, locationName(computer));
    if (!paths.contains(QDir::homePath()))
        addPlace(local, QDir::homePath());
    addPlace(local, "/");
    panel->addStretch();
    browser->addWidget(places);
    view = new QTreeView;
    view->setAccessibleName(tr("Files and folders"));
    view->setModel(catalog);
    view->setRootIsDecorated(false);
    view->setUniformRowHeights(true);
    view->setTextElideMode(Qt::ElideMiddle);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setSelectionMode(multiple ? QAbstractItemView::ExtendedSelection : QAbstractItemView::SingleSelection);
    view->setSortingEnabled(true);
    view->sortByColumn(Catalog::Name, Qt::AscendingOrder);
    view->hideColumn(Catalog::Folder);
    view->header()->setStretchLastSection(false);
    view->header()->setSectionResizeMode(Catalog::Name, QHeaderView::Stretch);
    view->setColumnWidth(Catalog::Size, 84);
    view->setColumnWidth(Catalog::Type, 118);
    view->setColumnWidth(Catalog::Modified, 172);
    view->header()->setMinimumSectionSize(72);
    K1::rows(view, K1::row);
    browser->addWidget(view, 1);
    connect(view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &FileChooser::selected);
    // Return also triggers the dialog's default button. Handle it only once,
    // before a directory change clears the previous selection.
    for (const auto key : {Qt::Key_Return, Qt::Key_Enter})
        new QShortcut(key, view, this, &FileChooser::submit, Qt::WidgetShortcut);
    connect(view, &QTreeView::doubleClicked, this, [this](const QModelIndex &index) {
        const auto file = catalog->at(index.row()).file;
        if (file.isDir())
            navigate(file.filePath());
        else
            submit();
    });

    auto *strip = new QHBoxLayout;
    strip->setContentsMargins(K1::pad, K1::tight, K1::pad, K1::tight);
    layout->addLayout(strip);
    status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setProperty("k1", "caption");
    status->setWordWrap(true);
    status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    strip->addWidget(status, 1);
    if (mode == Open) {
        readOnly = new QCheckBox(tr("Open read-only"));
        strip->addWidget(readOnly);
    }
    hidden = new QCheckBox(tr("Hidden files"));
    hidden->setChecked(QSettings(QSettings::IniFormat, QSettings::UserScope, "alextjy.luna", "files")
                       .value("hidden", false).toBool());
    hidden->setShortcut(QKeySequence("Ctrl+H"));
    connect(hidden, &QCheckBox::toggled, this, &FileChooser::refresh);
    strip->addWidget(hidden);
}

void FileChooser::resizeEvent(QResizeEvent *event) {
    QDialog::resizeEvent(event);
    const bool showPlaces = width() >= 590;
    places->setVisible(showPlaces);
    const auto available = contentsRect().width() - (showPlaces ? places->width() : 0) - 40;
    view->setColumnHidden(Catalog::Type, folders || available < 560);
    view->setColumnHidden(Catalog::Size, folders || available < 290);
    view->setColumnHidden(Catalog::Modified, available < (folders ? 345 : 435));
}

void FileChooser::addChoices(QVBoxLayout *layout, const QVariant &value) {
    if (!value.isValid())
        return;
    const auto argument = value.value<QDBusArgument>();
    if (argument.currentSignature() != "a(ssa(ss)s)")
        return;
    auto *content = new QWidget;
    auto *form = new QFormLayout(content);
    form->setContentsMargins(0, 0, 0, 0);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    argument.beginArray();
    while (!argument.atEnd()) {
        QString id, label, initial;
        QList<Option> options;
        argument.beginStructure();
        argument >> id >> label >> options >> initial;
        argument.endStructure();
        if (options.isEmpty()) {
            auto *check = new QCheckBox(label.replace("&", "&&"));
            check->setChecked(initial == "true");
            form->addRow(check);
            choices.append({id, check});
        } else {
            auto *combo = new QComboBox;
            for (const auto &[key, text] : std::as_const(options))
                combo->addItem(text, key);
            combo->setCurrentIndex(qMax(0, combo->findData(initial)));
            form->addRow(labelFor(label, combo), combo);
            choices.append({id, combo});
        }
    }
    argument.endArray();
    if (choices.isEmpty()) {
        delete content;
        return;
    }
    auto *area = scrollPage(content);
    area->setFixedHeight(qMin(96, form->sizeHint().height() + 4));
    layout->addWidget(area);
}

bool FileChooser::canEnter(const QString &path) {
    if (accessible(path))
        return true;
    warning(tr("Cannot open %1.").arg(path));
    return false;
}

void FileChooser::navigate(QString path) {
    path = QDir::cleanPath(path);
    if (!canEnter(path))
        return;
    if (path != currentFolder())
        history.append(path);
    showFolder();
}

void FileChooser::showFolder() {
    view->setAccessibleDescription(currentFolder());
    address->setLocation(currentFolder());
    back->setEnabled(history.size() > 1);
    up->setEnabled(currentFolder() != "/");
    view->setFocus();
    refresh();
}

void FileChooser::refresh() {
    const Location location{currentFolder()};
    const auto order = catalog->order();
    const auto rules = types ? filters.value(types->currentIndex()).second : QList<Rule>{};
    catalog->resetLocation(location, {}, order);
    if (mode != Save)
        name->clear();
    status->setText(tr("Reading folder…"));
    auto read = [location, order, rules, showHidden = hidden->isChecked(), folders = folders]
                (QPromise<QList<Entry>> &job) {
        auto rows = scan(location, showHidden, &job);
        QList<QRegularExpression> patterns;
        QStringList mimeTypes;
        for (const auto &[kind, value] : rules) {
            if (kind == 0)
                patterns.append(QRegularExpression::fromWildcard(value, Qt::CaseSensitive));
            else if (kind == 1)
                mimeTypes.append(value);
        }
        const QMimeDatabase database;
        rows.removeIf([&](const Entry &entry) {
            if (entry.file.isDir())
                return false;
            if (folders || job.isCanceled())
                return true;
            if (rules.isEmpty())
                return false;
            for (const auto &pattern : std::as_const(patterns))
                if (pattern.match(entry.name).hasMatch())
                    return false;
            if (!mimeTypes.isEmpty() && entry.file.isFile()) {
                const auto mime = database.mimeTypeForFile(entry.file);
                for (const auto &type : std::as_const(mimeTypes))
                    if (type == "*/*" || (type.endsWith("/*") ? mime.name().startsWith(type.chopped(1))
                                                               : mime.inherits(type)))
                        return false;
            }
            return true;
        });
        if (job.isCanceled())
            return;
        order.arrange(rows);
        job.addResult(std::move(rows));
    };
    scanner.start(QtConcurrent::run(read), [](const QString &) {},
                  [this, location, order](std::optional<QList<Entry>> rows) {
        if (!rows)
            return;
        catalog->replace(std::move(*rows), location, order);
        status->setText(catalog->rowCount() ? QString() : tr("No matching files or folders."));
    });
}

void FileChooser::newFolder() {
    auto *prompt = new QInputDialog(this);
    prompt->setAttribute(Qt::WA_DeleteOnClose);
    prompt->setWindowTitle(tr("New Folder"));
    prompt->setLabelText(tr("Folder name"));
    const auto folder = currentFolder();
    prompt->setTextValue(QFileInfo(Files::availableName(QDir(folder).filePath(tr("New Folder")))).fileName());
    connect(prompt, &QDialog::accepted, this, [this, prompt, folder] {
        // Request.Close can finish the chooser before Qt deletes its child dialogs.
        if (!isVisible() || folder != currentFolder())
            return;
        const auto text = prompt->textValue();
        if (!Files::validName(text))
            return warning(tr("Invalid destination."));
        if (!QDir(folder).mkdir(text))
            return warning(tr("Cannot create the folder."));
        navigate(QDir(folder).filePath(text));
    });
    prompt->open();
}

QStringList FileChooser::selection() const {
    QStringList result;
    const auto rows = view->selectionModel()->selectedRows();
    for (const auto &index : rows)
        result.append(catalog->at(index.row()).path());
    return result;
}

void FileChooser::selected() {
    if (syncingName)
        return;
    const auto paths = selection();
    if (paths.isEmpty() && name->isModified())
        return;
    if (mode == Save && (paths.isEmpty() || QFileInfo(paths.first()).isDir()))
        return;
    QStringList names;
    for (const auto &path : paths)
        names.append(QFileInfo(path).fileName());
    QScopedValueRollback guard(syncingName, true);
    name->setText(names.join(", "));
    name->setCursorPosition(0);
}

void FileChooser::warning(const QString &message) {
    auto *box = new QMessageBox(QMessageBox::Warning, windowTitle(), message, QMessageBox::Ok, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setTextFormat(Qt::PlainText);
    box->open();
}

void FileChooser::submit() {
    const auto folder = currentFolder();
    auto paths = selection();
    if (paths.isEmpty()) {
        auto text = name->text();
        if (folders && text.isEmpty()) {
            paths.append(folder);
        } else if (text.isEmpty() || text.contains(QChar::Null)) {
            return warning(tr("Enter a valid name or select an item."));
        } else {
            if (text.startsWith("~/"))
                text.replace(0, 1, QDir::homePath());
            const auto target = QDir::cleanPath(QDir(folder).absoluteFilePath(text));
            if (!target.startsWith('/') || (text.endsWith('/') && !QFileInfo(target).isDir()))
                return warning(tr("Cannot open %1.").arg(target));
            paths.append(target);
        }
    }
    const auto &path = paths.first();
    if (!folders && paths.size() == 1 && QFileInfo(path).isDir())
        return navigate(path);
    if (mode == Open) {
        for (const auto &selected : std::as_const(paths)) {
            const QFileInfo file(selected);
            if (folders ? !accessible(selected) : !file.isFile() || !file.isReadable())
                return warning(tr("Cannot open %1.").arg(selected));
        }
        return complete(paths);
    }
    const auto destination = folders ? path : QFileInfo(path).absolutePath();
    if (!accessible(destination) || !QFileInfo(destination).isWritable())
        return warning(tr("Cannot save files in %1.").arg(destination));
    if (mode == SaveFiles) {
        QStringList targets;
        for (const auto &file : std::as_const(files))
            targets.append(Files::availableName(QDir(destination).filePath(file), targets));
        return complete(targets);
    }
    if (!Files::exists(path))
        return complete(paths);
    const QFileInfo existing(path);
    if (!existing.isFile() || !existing.isWritable())
        return warning(tr("Cannot replace %1.").arg(path));

    auto *box = new QMessageBox(QMessageBox::Question, windowTitle(), tr("%1 already exists.").arg(path),
                                QMessageBox::Cancel, this);
    box->setTextFormat(Qt::PlainText);
    box->setAttribute(Qt::WA_DeleteOnClose);
    auto *replace = box->addButton(tr("Replace"), QMessageBox::AcceptRole);
    box->setDefaultButton(QMessageBox::Cancel);
    connect(box, &QMessageBox::finished, this, [this, box, replace, folder, path, stamp = Files::identity(path)] {
        if (!isVisible() || folder != currentFolder() || box->clickedButton() != replace)
            return;
        if (stamp.isEmpty() || stamp != Files::identity(path))
            return warning(tr("This item has changed since the operation."));
        complete({path});
    });
    box->open();
}

void FileChooser::complete(const QStringList &paths) {
    for (const auto &path : paths)
        uris.append(QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded));
    accept();
}

QVariantMap FileChooser::results() const {
    QVariantMap result{{"uris", uris}};
    if (readOnly)
        result.insert("writable", !readOnly->isChecked());
    if (!filters.isEmpty())
        result.insert("current_filter", QVariant::fromValue(filters.at(types->currentIndex())));
    QList<Option> selected;
    for (const auto &[key, widget] : choices) {
        if (auto *combo = qobject_cast<QComboBox *>(widget))
            selected.append({key, combo->currentData().toString()});
        else
            selected.append({key, static_cast<QCheckBox *>(widget)->isChecked() ? "true" : "false"});
    }
    if (!selected.isEmpty())
        result.insert("choices", QVariant::fromValue(selected));
    return result;
}
