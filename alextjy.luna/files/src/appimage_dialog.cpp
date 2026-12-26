#include "package_browser.h"
#include "k1.h"
#include "skin.h"

#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace {
QFormLayout *optionsPage(QTabWidget *tabs, const QString &title) {
    auto *page = new QWidget;
    auto *form = new QFormLayout(page);
    form->setContentsMargins(K1::pad, K1::group, K1::pad, K1::group);
    form->setVerticalSpacing(K1::gap);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setFormAlignment(Qt::AlignTop);
    const QStringList icons{"programs", "play", "settings"};
    tabs->addTab(scrollPage(page), art(icons.value(tabs->count())), title);
    return form;
}

QLabel *note(const QString &text = {}) {
    auto *label = new QLabel;
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setText(text);
    return label;
}

QLineEdit *pathField(const QString &path = {}) {
    auto *field = new QLineEdit(path);
    field->setReadOnly(true);
    field->setCursorPosition(0);
    return field;
}
}

bool PackageBrowser::configureAppImage(const QJsonObject &installed, const QString &path, const QByteArray &identity) {
    const bool editing = !installed.isEmpty();
    QDialog dialog(this);
    dialog.setWindowTitle(editing ? tr("AppImage settings") : tr("Install AppImage"));
    dialog.setWindowIcon(art("programs"));
    auto *layout = K1::toolLayout(&dialog);
    auto *tabs = K1::pages();
    layout->addWidget(tabs);

    auto *general = optionsPage(tabs, tr("General"));
    auto *icon = new QLabel;
    icon->setPixmap(art("app").pixmap(40));
    auto *iconRow = new QHBoxLayout;
    auto *choose = new QPushButton(tr("Change icon…"));
    auto *original = new QPushButton(tr("Use original"));
    original->setEnabled(false);
    iconRow->addWidget(choose);
    iconRow->addWidget(original);
    iconRow->addStretch();
    general->addRow(icon, iconRow);
    auto *name = new QLineEdit;
    name->setMaxLength(256);
    general->addRow(tr("Name"), name);
    if (!editing) {
        auto *file = pathField(path);
        file->setToolTip(Qt::convertFromPlainText(path));
        file->setCursorPosition(path.size());
        general->addRow(tr("File"), file);
    }
    auto *location = pathField();
    general->addRow(tr("Install location"), location);
    auto *source = pathField();
    general->addRow(tr("Updates"), source);
    auto *mode = new QComboBox;
    mode->addItem(tr("Follow global update settings"), "default");
    mode->addItem(tr("Check for updates, install manually"), "manual");
    mode->addItem(tr("Update from file only"), "file");
    mode->setAccessibleName(tr("Update method"));
    general->addRow(QString(), mode);
    auto *desktop = new QCheckBox(tr("Add a desktop shortcut"));
    auto *startup = new QCheckBox(tr("Start when I log in"));
    general->addRow(QString(), desktop);
    general->addRow(QString(), startup);
    if (!editing)
        general->addRow(note(tr("A copy will be added to the Start menu. The original file is kept.")));

    auto *launch = optionsPage(tabs, tr("Launch"));
    auto *terminal = new QComboBox;
    terminal->addItem(QString(), "auto");
    terminal->addItem(tr("Always run in a terminal"), "always");
    terminal->addItem(tr("Run without a terminal"), "never");
    launch->addRow(tr("Terminal"), terminal);
    auto *directory = new QLineEdit;
    directory->setPlaceholderText(tr("Default working directory"));
    directory->setMaxLength(4096);
    auto *browse = new QPushButton(tr("Browse…"));
    auto *folders = new QHBoxLayout;
    folders->addWidget(directory, 1);
    folders->addWidget(browse);
    directory->setAccessibleName(tr("Start in"));
    launch->addRow(tr("Start in"), folders);
    auto *arguments = new QLineEdit;
    arguments->setMaxLength(4096);
    arguments->setPlaceholderText("--ozone-platform=wayland");
    launch->addRow(tr("Arguments"), arguments);
    launch->addRow(QString(), note(tr("Use quotes around arguments containing spaces.")));
    auto *environment = new QPlainTextEdit;
    environment->setTabChangesFocus(true);
    environment->setPlaceholderText("QT_QPA_PLATFORM=wayland");
    environment->setFixedHeight(environment->fontMetrics().lineSpacing() * 5 + 12);
    launch->addRow(tr("Environment"), environment);
    launch->addRow(QString(), note(tr("Enter one NAME=value per line. The shortcut stores these values as plain text.")));

    auto *presets = optionsPage(tabs, tr("Preset"));
    auto *apply = new QPushButton(tr("Apply general preset"));
    apply->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    presets->addRow(apply);
    auto *presetInfo = note();
    presets->addRow(presetInfo);
    auto *save = new QCheckBox(editing ? tr("Save as the general preset")
                                       : tr("Save as the general preset after installation"));
    presets->addRow(save);
    presets->addRow(note(tr("New installations will use this desktop shortcut preference, terminal mode and update method.")));
    auto *include = new QCheckBox(tr("Include arguments and environment variables"));
    include->setEnabled(false);
    presets->addRow(include);
    auto *defaults = new QPushButton(tr("Restore defaults"));
    defaults->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    presets->addRow(defaults);
    presets->addRow(note(tr("To clear the preset, restore defaults and save them as the general preset.")));
    for (auto *button : {choose, original, browse, apply, defaults})
        button->setAutoDefault(false);

    auto *status = note(tr("Reading AppImage…"));
    status->setProperty("k1", "caption");
    status->setContentsMargins(K1::pad, K1::tight, K1::pad, K1::tight);
    status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(status);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *confirm = buttons->button(QDialogButtonBox::Ok);
    confirm->setText(editing ? tr("Save") : tr("Install"));
    confirm->setDefault(true);
    K1::footer(layout, tabs)->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(save, &QCheckBox::toggled, include, &QCheckBox::setEnabled);
    connect(browse, &QPushButton::clicked, &dialog, [&] {
        const auto folder = QFileDialog::getExistingDirectory(&dialog, tr("Start in"), directory->text());
        if (!folder.isEmpty())
            directory->setText(folder);
    });
    QByteArray customIcon;
    QPixmap embeddedIcon;
    connect(choose, &QPushButton::clicked, &dialog, [&] {
        const auto fileName = QFileDialog::getOpenFileName(&dialog, tr("Change icon…"), {},
            tr("Images (*.png *.jpg *.jpeg *.ico *.webp)"));
        if (fileName.isEmpty())
            return;
        const auto image = readImage(fileName, {256, 256});
        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);
        if (image.isNull() || !image.save(&buffer, "PNG")) {
            status->setText(tr("Could not read this icon. Choose another image."));
            return;
        }
        customIcon = buffer.data().toBase64();
        icon->setPixmap(QPixmap::fromImage(image).scaled(40, 40, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        original->setEnabled(true);
        status->clear();
    });
    connect(original, &QPushButton::clicked, &dialog, [&] {
        customIcon.clear();
        icon->setPixmap(embeddedIcon);
        original->setEnabled(false);
    });
    QJsonObject preset, defaultOptions;
    QString revision;
    bool hadShortcut = false;
    auto loadOptions = [&](const QJsonObject &values) {
        if (values.contains("desktop"))
            desktop->setChecked(values["desktop"].toBool());
        if (values.contains("updates"))
            mode->setCurrentIndex(mode->findData(values["updates"].toString()));
        if (values.contains("terminal"))
            terminal->setCurrentIndex(terminal->findData(values["terminal"].toString()));
        if (values.contains("arguments"))
            arguments->setText(values["arguments"].toString());
        if (values.contains("environment"))
            environment->setPlainText(values["environment"].toString());
    };
    connect(apply, &QPushButton::clicked, &dialog, [&] {
        loadOptions(preset);
        status->setText(tr("General preset loaded."));
        tabs->setCurrentIndex(0);
    });
    connect(defaults, &QPushButton::clicked, &dialog, [&] {
        loadOptions(defaultOptions);
        include->setChecked(false);
        status->setText(tr("Using installation defaults."));
    });

    QProcess helper;
    QTimer timeout;
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, &helper, &QProcess::kill);
    bool reading = true;
    auto run = [&](const QStringList &args) {
        tabs->setEnabled(false);
        confirm->setEnabled(false);
        timeout.start(20000);
        helper.start("python3", QStringList{"-B", packageHelper("appimages.py")} + args, QIODevice::ReadOnly);
    };
    auto finished = [&](bool ok) {
        timeout.stop();
        if (!ok) {
            const auto error = QString::fromUtf8(helper.readAllStandardError()).trimmed().left(300);
            status->setText(error.isEmpty() ? tr("Could not read the AppImage installation options.") : error);
            tabs->setEnabled(!reading);
            confirm->setEnabled(!reading);
            return;
        }
        if (!reading) {
            dialog.accept();
            return;
        }
        const auto data = QJsonDocument::fromJson(helper.readAllStandardOutput()).object();
        if (!data.contains("name") || (editing && (!data["options"].isObject() || !data["revision"].isString()))) {
            status->setText(tr("Could not read the AppImage installation options."));
            return;
        }
        reading = false;
        name->setText(data["name"].toString());
        const auto version = data["version"].toString();
        if (!version.isEmpty())
            general->insertRow(2, tr("Version"), pathField(version));
        location->setText(data["location"].toString());
        location->setCursorPosition(0);
        location->setToolTip(Qt::convertFromPlainText(location->text()));
        source->setText(data["source"].toString());
        source->setCursorPosition(0);
        source->setToolTip(Qt::convertFromPlainText(source->text()));
        mode->setEnabled(data["online"].toBool());
        auto iconPreview = [](const QByteArray &encoded) {
            QPixmap image;
            if (image.loadFromData(QByteArray::fromBase64(encoded), "PNG"))
                return image.scaled(40, 40, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            return art("app").pixmap(40);
        };
        embeddedIcon = iconPreview(data["icon"].toString().toLatin1());
        customIcon = data["customIcon"].toString().toLatin1();
        icon->setPixmap(customIcon.isEmpty() ? embeddedIcon : iconPreview(customIcon));
        original->setEnabled(!customIcon.isEmpty());
        terminal->setItemText(0, data["terminal"].toBool() ? tr("App default (terminal)") : tr("App default (window)"));
        preset = data["preset"].toObject();
        defaultOptions = data["defaults"].toObject();
        apply->setEnabled(!preset.isEmpty());
        const auto warning = data["warning"].toString();
        status->setText(warning);
        if (preset.isEmpty())
            presetInfo->setText(warning.isEmpty() ? tr("No general preset has been saved.") : warning);
        else if (preset.contains("arguments") || preset.contains("environment"))
            presetInfo->setText(tr("This preset also replaces launch arguments and environment variables."));
        else
            presetInfo->setText(tr("This preset keeps your launch arguments and environment variables."));
        if (editing) {
            revision = data["revision"].toString();
            const auto options = data["options"].toObject();
            loadOptions(options);
            hadShortcut = desktop->isChecked();
            startup->setChecked(options["autostart"].toBool());
            directory->setText(options["directory"].toString());
        } else if (!preset.isEmpty()) {
            loadOptions(preset);
            status->setText(tr("General preset loaded."));
        }
        tabs->setEnabled(true);
        confirm->setEnabled(true);
        name->setFocus();
    };
    connect(&helper, &QProcess::finished, &dialog, [&](int code, QProcess::ExitStatus result) {
        finished(code == 0 && result == QProcess::NormalExit);
    });
    connect(&helper, &QProcess::errorOccurred, &dialog, [&](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finished(false);
    });
    std::unique_ptr<QTemporaryFile> draft;
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const QJsonObject options{{"desktop", desktop->isChecked()}, {"autostart", startup->isChecked()},
            {"terminal", terminal->currentData().toString()}, {"updates", mode->currentData().toString()},
            {"directory", directory->text()}, {"arguments", arguments->text()},
            {"environment", environment->toPlainText()}, {"customIcon", !customIcon.isEmpty()}};
        QJsonObject request{{"name", name->text().trimmed()}, {"options", options},
            {"icon", QString::fromLatin1(customIcon)}, {"savePreset", save->isChecked()},
            {"includeLaunch", include->isChecked()}};
        if (editing) {
            request.insert("revision", revision);
            request.insert("hadShortcut", hadShortcut);
        }
        const auto bytes = QJsonDocument(request).toJson(QJsonDocument::Compact);
        // Reopening a removed QTemporaryFile can recreate it with the process
        // umask. Each validation gets a new private file, including retries.
        draft = std::make_unique<QTemporaryFile>();
        if (!draft->open() || !draft->setPermissions(QFile::ReadOwner | QFile::WriteOwner)
            || draft->write(bytes) != bytes.size() || !draft->flush()) {
            status->setText(draft->errorString());
            draft.reset();
            return;
        }
        QStringList args{"validate", draft->fileName()};
        draft->close();
        if (editing)
            args << installed["name"].toString() << installed["version"].toString();
        run(args);
    });
    if (editing)
        run({"settings", installed["name"].toString(), installed["version"].toString()});
    else
        run({"preview", path, QString::fromLatin1(identity)});
    resizeForScreen(&dialog, {800, 540});
    const auto result = dialog.exec();
    helper.disconnect(&dialog);
    if (helper.state() != QProcess::NotRunning)
        helper.kill();
    if (result != QDialog::Accepted || !draft)
        return false;
    imageOptions = std::move(draft);
    return true;
}
