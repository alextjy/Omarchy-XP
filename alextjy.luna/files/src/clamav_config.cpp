#include "clamav.h"
#include "skin.h"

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
        auto *body = new QVBoxLayout(this);
        auto *page = new QWidget;
        auto *form = new QFormLayout(page);
        if (daemon) {
            auto *tabs = new QTabWidget;
            tabs->addTab(folders(), tr("Monitored folders"));
            tabs->addTab(page, tr("On-access scanning"));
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
            tabs->addTab(engine, tr("Scan engine (clamd)"));
            auto *options = new QFormLayout(engine);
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
            body->addWidget(page);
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
        body->addWidget(hint);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
        body->addWidget(buttons);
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
        resizeForScreen(this, {490, daemon ? 368 : 300});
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
            config.changes["OnAccessIncludePath"] = selected;
            // Exclude clamd itself when enabling watches on a fresh install.
            const auto account = config.original.value("User").value(0);
            auto excluded = config.original.value("OnAccessExcludeUname");
            if (!selected.isEmpty() && !account.isEmpty() && !excluded.contains(account))
                config.changes["OnAccessExcludeUname"] = excluded << account;
            if (!selected.isEmpty() && !config.original.contains("LocalSocket") && !config.original.contains("TCPSocket"))
                config.changes["LocalSocket"] = {"/run/clamav/clamd.ctl"};
        });
        return page;
    }

    Configuration &config;
};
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
