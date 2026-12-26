#include "clamav.h"
#include "k1.h"
#include "skin.h"
#include "control.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QSaveFile>
#include <QSpinBox>
#include <QTabWidget>
#include <unistd.h>

namespace ClamAV {
namespace {
// sudoedit supplies an unprivileged copy. Keep unedited directives, comments,
// duplicate entries and unknown options byte-for-byte.
struct Configuration {
    QByteArrayList lines;
    QMap<QString, QStringList> original, changes;

    explicit Configuration(const QByteArray &data) : lines(data.split('\n')) {
        for (const auto &line : lines) {
            const auto text = QString::fromUtf8(line).trimmed();
            const auto key = name(line);
            if (key.isEmpty() || key.startsWith('#'))
                continue;
            auto value = text.mid(key.size()).trimmed();
            if (value.startsWith('"') && value.endsWith('"'))
                value = value.mid(1, value.size() - 2);
            original[key] << value;
        }
    }

    void watch(const QStringList &selected) {
        changes["OnAccessIncludePath"] = selected;
        const auto account = original.value("User").value(0);
        auto excluded = original.value("OnAccessExcludeUname");
        if (!selected.isEmpty() && !account.isEmpty() && !excluded.contains(account))
            changes["OnAccessExcludeUname"] = excluded << account;
        if (!selected.isEmpty() && !original.contains("LocalSocket") && !original.contains("TCPSocket"))
            changes["LocalSocket"] = {"/run/clamav/clamd.ctl"};
    }

    static QString name(const QByteArray &line) {
        return QString::fromUtf8(line).simplified().section(' ', 0, 0);
    }

    QByteArray updated() const {
        QByteArrayList result;
        for (const auto &line : lines)
            if (!changes.contains(name(line)))
                result.append(line);
        if (!result.isEmpty() && result.last().isEmpty())
            result.removeLast();
        for (auto [key, values] : changes.asKeyValueRange()) {
            for (const auto &value : values) {
                const auto arg = value.contains(' ') ? '"' + value + '"' : value;
                result.append((key + " " + arg).toUtf8());
            }
        }
        return result.join('\n') + '\n';
    }
};

class Settings final : public QDialog {
public:
    Settings(Configuration &config, bool daemon) : config(config) {
        setWindowTitle(daemon ? tr("Protection settings…") : tr("Update settings…"));
        setWindowIcon(art("clamav"));
        auto *body = K1::toolLayout(this);
        auto *page = new QWidget;
        auto *form = new QFormLayout(page);
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        form->setVerticalSpacing(K1::row - K1::buttonHeight);
        auto *tabs = daemon ? K1::pages() : nullptr;
        if (daemon) {
            tabs->addTab(scrollPage(folders()), art("folders"), tr("Monitored folders"));
            tabs->addTab(scrollPage(page), art("find"), tr("On-access scanning"));
            body->addWidget(tabs);
            auto *prevention = check(form, "OnAccessPrevention", tr("Block access to infected files"));
            prevention->setEnabled(!config.original.contains("OnAccessMountPath"));
            check(form, "OnAccessExtraScanning", tr("Scan new and moved files"));
            auto *deny = check(form, "OnAccessDenyOnError", tr("Block access on scan errors"));
            deny->setEnabled(prevention->isEnabled() && prevention->isChecked());
            connect(prevention, &QCheckBox::toggled, deny, &QCheckBox::setEnabled);
            sizeLimit(form, "OnAccessMaxFileSize", tr("On-access file size limit"));
            number(form, "OnAccessMaxThreads", tr("On-access threads"), 256);
            number(form, "OnAccessRetryAttempts", tr("Retries"), 100, 0);
            number(form, "OnAccessCurlTimeout", tr("Connection timeout (ms)"), 600000);
            auto *engine = new QWidget;
            auto *options = new QFormLayout(engine);
            options->setRowWrapPolicy(QFormLayout::WrapLongRows);
            options->setVerticalSpacing(K1::row - K1::buttonHeight);
            tabs->addTab(scrollPage(engine), art("settings"), tr("Scan engine (clamd)"));
            number(options, "MaxThreads", tr("Engine threads"), 512);
            number(options, "MaxQueue", tr("Queue size"), 100000);
            number(options, "SelfCheck", tr("Database check interval (s)"), 86400, 0);
            sizeLimit(options, "MaxFileSize", tr("File size limit"));
            sizeLimit(options, "MaxScanSize", tr("Archive scan limit"));
            check(options, "DetectPUA", tr("Potentially unwanted applications"));
            check(options, "AlertEncrypted", tr("Encrypted archives and documents"));
            check(options, "AlertOLE2Macros", tr("Office macros"));
            check(options, "LogTime", tr("Include timestamps in logs"));
        } else {
            body->addWidget(scrollPage(page));
            number(form, "Checks", tr("Checks per day"), 50);
            number(form, "MaxAttempts", tr("Download attempts"), 100);
            number(form, "ConnectTimeout", tr("Connection timeout (s)"), 3600);
            number(form, "ReceiveTimeout", tr("Download timeout (s)"), 3600);
            check(form, "TestDatabases", tr("Test downloaded databases"), true);
            check(form, "ScriptedUpdates", tr("Incremental updates"), true);
            check(form, "CompressLocalDatabase", tr("Compress local databases"));
            check(form, "LogTime", tr("Include timestamps in logs"));
            check(form, "LogVerbose", tr("Verbose logging"));
        }
        auto *hint = new QLabel(tr("Restart the affected services to apply changes."));
        hint->setWordWrap(true);
        auto *footer = K1::footer(body, tabs);
        footer->addWidget(hint, 1);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
        footer->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, this, [this] {
            for (auto *edit : findChildren<QLineEdit *>()) {
                if (!edit->hasAcceptableInput()) {
                    QMessageBox::warning(this, windowTitle(), tr("Enter a valid value or clear it to use the default."));
                    edit->setFocus();
                    return;
                }
            }
            accept();
        });
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        resizeForScreen(this, {daemon ? 816 : 546, 490});
    }

private:
    QCheckBox *check(QFormLayout *layout, const QString &key, const QString &label, bool fallback = false) {
        const QString value = config.original.value(key).value(0).toLower();
        const bool enabled = value.isEmpty() ? fallback : QStringList{"1", "true", "yes", "on"}.contains(value);
        auto *box = new QCheckBox(label);
        box->setToolTip(key);
        box->setChecked(enabled);
        layout->addRow(box);
        connect(this, &QDialog::accepted, box, [this, box, key, enabled] {
            if (box->isChecked() != enabled)
                config.changes[key] = {box->isChecked() ? "yes" : "no"};
        });
        return box;
    }

    void sizeLimit(QFormLayout *layout, const QString &key, const QString &label) {
        const auto original = config.original.value(key).value(0);
        auto *edit = new QLineEdit(original);
        edit->setPlaceholderText(tr("Bytes, K or M (e.g. 100M)"));
        edit->setToolTip(key);
        edit->setValidator(new QRegularExpressionValidator(QRegularExpression(R"((?:\d{1,10}[KkMm]?)?)"), edit));
        layout->addRow(label, edit);
        connect(this, &QDialog::accepted, edit, [this, edit, key, original] {
            if (edit->text() != original)
                config.changes[key] = edit->text().isEmpty() ? QStringList{} : QStringList{edit->text()};
        });
    }

    void number(QFormLayout *layout, const QString &key, const QString &label, int maximum, int minimum = 1) {
        auto *box = new QSpinBox;
        box->setRange(minimum - 1, maximum);
        box->setSpecialValueText(tr("ClamAV default"));
        box->setToolTip(key);
        box->setValue(config.original.value(key).value(0, "-1").toInt());
        layout->addRow(label, box);
        connect(this, &QDialog::accepted, box, [this, box, key, before = box->value()] {
            if (box->value() != before)
                config.changes[key] = box->value() == box->minimum() ? QStringList{} : QStringList{QString::number(box->value())};
        });
    }

    QWidget *folders() {
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        auto *list = new QListWidget;
        K1::rows(list, K1::row);
        list->setAccessibleName(tr("Monitored folders"));
        const auto paths = config.original.value("OnAccessIncludePath");
        list->addItems(paths);
        layout->addWidget(list, 1);
        auto *buttons = new QHBoxLayout;
        auto *add = new QPushButton(tr("Add folder…"));
        auto *remove = new QPushButton(tr("Remove folder"));
        buttons->addWidget(add);
        buttons->addWidget(remove);
        buttons->addStretch();
        layout->addLayout(buttons);
        const bool mounts = config.original.contains("OnAccessMountPath");
        if (mounts) {
            list->addItems(config.original.value("OnAccessMountPath"));
            add->setEnabled(false);
            layout->addWidget(new QLabel(tr("Mounted filesystems are configured in clamd.conf.")));
        }
        remove->setEnabled(false);
        connect(list, &QListWidget::currentRowChanged, remove, [remove, mounts](int row) {
            remove->setEnabled(row >= 0 && !mounts);
        });
        connect(remove, &QPushButton::clicked, list, [list] { delete list->takeItem(list->currentRow()); });
        connect(add, &QPushButton::clicked, this, [this, list] {
            const auto path = QFileDialog::getExistingDirectory(this, tr("Add folder…"));
            if (path.isEmpty())
                return;
            if (path == "/" || path.contains(QRegularExpression(R"(["\x00-\x1f])"))) {
                QMessageBox::warning(this, windowTitle(), tr("Choose a subfolder with a valid name."));
                return;
            }
            if (list->findItems(path, Qt::MatchExactly).isEmpty())
                list->addItem(path);
        });
        connect(this, &QDialog::accepted, list, [this, list, paths, mounts] {
            if (mounts)
                return;
            QStringList selected;
            for (int i = 0; i < list->count(); ++i)
                selected << list->item(i)->text();
            if (selected == paths)
                return;
            config.watch(selected);
        });
        return page;
    }

    Configuration &config;
};
}

QJsonObject configControl(const QString &name, const QJsonObject &args, const QString &copy) {
    const bool daemon = name == "clamd";
    const auto path = copy.isEmpty() ? "/etc/clamav/" + name + ".conf" : copy;
    const QFileInfo info(path);
    if ((!daemon && name != "freshclam") || !info.isFile() || info.isSymLink() ||
        (!copy.isEmpty() && (info.ownerId() != getuid() || !getuid())))
        return {{"error", "invalid"}};
    QFile source(path);
    if (!source.open(QIODevice::ReadOnly)) return {{"error", "permission"}};
    const auto original = source.readAll();
    const auto revision = QString::fromLatin1(QCryptographicHash::hash(original, QCryptographicHash::Sha256).toHex());
    Configuration config(original);
    const auto patch = args.value("changes").toObject();
    if (args.contains("expected") && args.value("expected").toString() != revision)
        return {{"error", "conflict"}};
    const bool mounts = config.original.contains("OnAccessMountPath");
    QJsonObject options;
    auto option = [&](const QString &key, const QString &type, int low = 0, int high = 0) {
        QJsonObject spec{{"type", type}, {"values", QJsonArray::fromStringList(config.original.value(key))}};
        if (type == "integer") {
            spec.insert("minimum", low);
            spec.insert("maximum", high);
        }
        options.insert(key, spec);
    };
    option("LogTime", "boolean");
    if (daemon) {
        for (auto key : {"OnAccessExtraScanning", "OnAccessDenyOnError", "DetectPUA", "AlertEncrypted", "AlertOLE2Macros"})
            option(key, "boolean");
        if (!mounts) {
            option("OnAccessPrevention", "boolean");
            option("OnAccessIncludePath", "array");
        }
        for (auto key : {"OnAccessMaxFileSize", "MaxFileSize", "MaxScanSize"}) option(key, "size");
        option("OnAccessMaxThreads", "integer", 1, 256);
        option("OnAccessRetryAttempts", "integer", 0, 100);
        option("OnAccessCurlTimeout", "integer", 1, 600000);
        option("MaxThreads", "integer", 1, 512);
        option("MaxQueue", "integer", 1, 100000);
        option("SelfCheck", "integer", 0, 86400);
    } else {
        for (auto key : {"TestDatabases", "ScriptedUpdates", "CompressLocalDatabase", "LogVerbose"}) option(key, "boolean");
        option("Checks", "integer", 1, 50);
        option("MaxAttempts", "integer", 1, 100);
        option("ConnectTimeout", "integer", 1, 3600);
        option("ReceiveTimeout", "integer", 1, 3600);
    }
    for (auto it = patch.begin(); it != patch.end(); ++it) {
        const auto key = it.key();
        const auto spec = options.value(key).toObject();
        const auto type = spec.value("type").toString();
        const auto value = it.value();
        if (spec.isEmpty()) return {{"error", "invalid"}};
        if (value.isNull()) {
            config.changes[key] = {};
        } else if (type == "integer" && value.toInt(-1) >= spec.value("minimum").toInt() &&
                   value.toInt(-1) <= spec.value("maximum").toInt()) {
            config.changes[key] = {QString::number(value.toInt())};
        } else if (type == "boolean" && value.isBool()) {
            config.changes[key] = {value.toBool() ? "yes" : "no"};
        } else if (type == "size" && QRegularExpression(R"(^\d{1,10}[KkMm]?\z)").match(value.toString()).hasMatch()) {
            config.changes[key] = {value.toString()};
        } else if (type == "array" && value.isArray()) {
            QStringList paths;
            for (const auto &item : value.toArray()) {
                const auto folder = item.toString();
                if (folder.isEmpty() || folder == "/" || QFileInfo(folder).canonicalFilePath() != folder ||
                    !QFileInfo(folder).isDir() || paths.contains(folder) || folder.contains(QRegularExpression(R"(["\x00-\x1f])")))
                    return {{"error", "invalid"}};
                paths << folder;
            }
            config.watch(paths);
        } else return {{"error", "invalid"}};
    }
    if (!copy.isEmpty()) {
        if (!args.contains("expected") || patch.isEmpty()) return {{"error", "invalid"}};
        QSaveFile output(copy);
        const auto data = config.updated();
        if (!output.open(QIODevice::WriteOnly) || output.write(data) != data.size() || !output.commit())
            return {{"error", "save"}};
    }
    return {{"settings", options}, {"revision", revision}, {"changes", patch}};
}

int controlEditor(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly)) return 1;
    auto args = QJsonDocument::fromJson(input.readAll()).object();
    return configControl(argv[2], args, QFile::decodeName(argv[3])).contains("error") ? 1 : 0;
}

int editConfiguration(const QString &name, const QString &path) {
    const QFileInfo info(path);
    if ((name != "clamd" && name != "freshclam") || !info.isFile() || info.isSymLink() ||
        info.ownerId() != getuid() || !getuid())
        return 2;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return 1;
    Configuration config(file.readAll());
    file.close();
    Settings dialog(config, name == "clamd");
    if (dialog.exec() != QDialog::Accepted || config.changes.isEmpty())
        return 0;
    const auto data = config.updated();
    QSaveFile copy(path);
    if (!copy.open(QIODevice::WriteOnly) || copy.write(data) != data.size() || !copy.commit()) {
        QMessageBox::warning(nullptr, dialog.windowTitle(), copy.errorString());
        return 1;
    }
    return 0;
}
}
