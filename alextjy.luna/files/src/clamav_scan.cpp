#include "clamav.h"
#include "k1.h"
#include "skin.h"

#include <span>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>

namespace ClamAV {
QStringList quickFolders() {
    QStringList paths;
    for (auto id : {QStandardPaths::DownloadLocation, QStandardPaths::DesktopLocation,
                    QStandardPaths::DocumentsLocation}) {
        const auto directory = QStandardPaths::writableLocation(id);
        if (directory.isEmpty())
            continue;
        QDir dir(directory);
        if (dir.exists() && !dir.canonicalPath().isEmpty())
            paths << dir.canonicalPath();
    }
    paths.removeDuplicates();
    return paths;
}

namespace {
enum Mode { Quick, Home, Full, Folder, File };

struct Option {
    const char *flag, *label;
    bool enabled = false;
};

const Option checks[] = {
    {"recursive", "Include subfolders", true},
    {"cross-fs", "Cross filesystem boundaries", true},
    {"allmatch", "Find all matches in each file"},
    {"detect-pua", "Potentially unwanted applications"},
    {"detect-structured", "Sensitive personal data"},
    {"heuristic-alerts", "Heuristic analysis", true},
    {"phishing-sigs", "Phishing signatures", true},
    {"phishing-scan-urls", "Phishing links", true},
    {"alert-encrypted", "Encrypted archives and documents"},
    {"alert-macros", "Office macros"},
    {"alert-broken", "Broken executables"},
    {"alert-broken-media", "Broken media"},
    {"alert-exceeds-max", "Files exceeding scan limits"},
    {"alert-phishing-ssl", "Mismatched HTTPS links"},
    {"alert-phishing-cloak", "Disguised links"},
    {"official-db-only", "Official signatures only"}
};
const Option formats[] = {
    {"scan-archive", "Archives", true}, {"scan-mail", "Email", true},
    {"scan-pdf", "PDF", true}, {"scan-html", "HTML", true},
    {"scan-ole2", "Office (OLE2)", true}, {"scan-xmldocs", "XML documents", true},
    {"scan-pe", "Windows executables", true}, {"scan-elf", "Linux executables", true},
    {"scan-image", "Images", true}, {"scan-image-fuzzy-hash", "Image similarity", true},
    {"scan-onenote", "OneNote", true}, {"scan-swf", "Flash", true},
    {"scan-hwp3", "Hangul (HWP3)", true}, {"normalize", "Normalize text and scripts", true}
};
const Option limits[] = {
    {"max-filesize", "File size (MiB)"}, {"max-scansize", "Data per archive (MiB)"},
    {"max-files", "Files per archive"}, {"max-recursion", "Archive nesting"},
    {"max-dir-recursion", "Folder depth"}, {"max-scantime", "Time per file (ms)"}
};

QSettings preferences() {
    return QSettings(QSettings::IniFormat, QSettings::UserScope, "alextjy.luna", "clamav");
}
}

QJsonObject controlScan(QJsonObject changes, bool reset) {
    auto prefs = preferences();
    QJsonObject values;
    for (const auto options : {std::span<const Option>(checks), std::span<const Option>(formats)})
        for (const auto &option : options) {
            values.insert(option.flag, prefs.value(option.flag, option.enabled).toBool());
            if (reset) changes.insert(option.flag, option.enabled);
        }
    for (const auto &limit : limits) {
        values.insert(limit.flag, prefs.value(limit.flag).toInt());
        if (reset) changes.insert(limit.flag, 0);
    }
    if (prefs.status() != QSettings::NoError)
        return {{"error", "corrupt"}};
    for (auto it = changes.begin(); it != changes.end(); ++it) {
        if (!values.contains(it.key()) || values.value(it.key()).type() != it.value().type())
            return {{"error", "invalid"}};
        if (it.value().isDouble() && (it.value().toInt(-1) < 0 || it.value().toInt() > 10000000))
            return {{"error", "invalid"}};
    }
    for (auto it = changes.begin(); it != changes.end(); ++it)
        prefs.setValue(it.key(), it.value().toVariant());
    prefs.sync();
    if (prefs.status() != QSettings::NoError) return {{"error", "save"}};
    return changes.isEmpty() ? values : controlScan({});
}

QStringList scanOptions() {
    auto prefs = preferences();
    QStringList args{"--stdout", "--follow-dir-symlinks=0", "--follow-file-symlinks=0"};
    auto addOptions = [&](const auto &group) {
        for (const auto &option : group) {
            const bool enabled = prefs.value(option.flag, option.enabled).toBool();
            if (enabled != option.enabled || QLatin1StringView(option.flag) == "recursive")
                args << "--" + QString(option.flag) + (enabled ? "=yes" : "=no");
        }
    };
    addOptions(checks);
    addOptions(formats);
    for (const auto &limit : limits) {
        const int n = prefs.value(limit.flag).toInt();
        if (n > 0)
            args << "--" + QString(limit.flag) + "=" + QString::number(n)
                    + (QString(limit.flag).endsWith("size") ? "M" : "");
    }
    return args;
}

Scan::Scan() {
    process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(K1::pad, K1::inset, K1::pad, K1::pad);
    settings = new QGroupBox(tr("Scan target"));
    auto *grid = new QGridLayout(settings);
    mode = new QComboBox;
    mode->addItems({tr("Quick scan"), tr("Home folder"), tr("Full system"), tr("Custom folder"), tr("Single file")});
    path = new QLineEdit;
    mode->setAccessibleName(tr("Scan target"));
    auto *browse = new QPushButton(tr("Browse…"));
    auto *optionsButton = new QPushButton(tr("Scan options…"));
    grid->addWidget(mode, 0, 0, 1, 2);
    grid->addWidget(path, 1, 0, 1, 2);
    grid->addWidget(browse, 1, 2);
    grid->addWidget(optionsButton, 0, 2);
    grid->setColumnStretch(1, 1);
    layout->addWidget(settings);
    connect(mode, &QComboBox::currentIndexChanged, this, &Scan::targets);
    connect(browse, &QPushButton::clicked, this, [this] {
        const bool file = mode->currentIndex() == File;
        const QString selected = file ? QFileDialog::getOpenFileName(this, tr("Single file"))
                                      : QFileDialog::getExistingDirectory(this, tr("Custom folder"));
        if (!selected.isEmpty()) {
            mode->setCurrentIndex(file ? File : Folder);
            path->setText(selected);
        }
    });
    connect(optionsButton, &QPushButton::clicked, this, &Scan::options);
    targets();

    auto *buttons = new QHBoxLayout;
    start = new QPushButton(tr("Start scan"));
    start->setIcon(art("play"));
    cancel = new QPushButton(tr("Stop scan"));
    cancel->setEnabled(false);
    summary = new QLabel(tr("Ready to scan"));
    summary->setWordWrap(true);
    results = new QPushButton(tr("Review threats"));
    results->setEnabled(false);
    buttons->addWidget(start);
    buttons->addWidget(cancel);
    buttons->addWidget(summary, 1);
    buttons->addWidget(results);
    layout->addLayout(buttons);
    progress = new QProgressBar;
    progress->setTextVisible(false);
    progress->setValue(0);
    layout->addWidget(progress);
    output = new QPlainTextEdit;
    output->setAccessibleName(tr("Detections, errors and the scan summary appear here."));
    output->setReadOnly(true);
    output->setFont(K1::monoFont(K1::small));
    output->setPlaceholderText(tr("Detections, errors and the scan summary appear here."));
    layout->addWidget(output, 1);
    auto *footer = new QHBoxLayout;
    auto *save = new QPushButton(tr("Save report…"));
    auto *virusTotal = new QPushButton("VirusTotal…");
    virusTotal->hide();
    connect(mode, &QComboBox::currentIndexChanged, this, [virusTotal](int index) {
        virusTotal->setVisible(index == File);
    });
    connect(virusTotal, &QPushButton::clicked, this, [this] { emit checkFile(path->text()); });
    agent = new QPushButton(tr("Ask Agent…"));
    agent->setEnabled(false);
    auto *permissions = new QLabel(tr("Files are scanned with your account permissions."));
    permissions->setWordWrap(true);
    permissions->setProperty("k1", "caption");
    footer->addWidget(permissions, 1);
    footer->addWidget(virusTotal);
    footer->addWidget(agent);
    footer->addWidget(save);
    layout->addLayout(footer);
    save->setEnabled(false);
    connect(output, &QPlainTextEdit::textChanged, save, [this, save] {
        save->setEnabled(!output->document()->isEmpty());
    });
    connect(save, &QPushButton::clicked, this, [this] {
        const auto file = QFileDialog::getSaveFileName(this, tr("Save report…"), "ClamAV.txt");
        if (file.isEmpty())
            return;
        QSaveFile report(file);
        const auto text = output->toPlainText().toUtf8();
        if (!report.open(QIODevice::WriteOnly) || report.write(text) != text.size() || !report.commit())
            QMessageBox::warning(this, windowTitle(), report.errorString());
    });
    connect(results, &QPushButton::clicked, this, &Scan::review);
    connect(agent, &QPushButton::clicked, this, [this] {
        askAgent(this, {{"source", "ClamAV"}, {"scan", summary->text()},
                        {"signatures", QJsonArray::fromStringList(signatures)}});
    });
    connect(start, &QPushButton::clicked, this, &Scan::startScan);
    stopDeadline.setSingleShot(true);
    connect(&stopDeadline, &QTimer::timeout, process, &QProcess::kill);
    connect(cancel, &QPushButton::clicked, this, [this] {
        phase = Phase::Stopping;
        cancel->setEnabled(false);
        stopDeadline.start(2000);
        process->terminate();
    });
    connect(process, &QProcess::readyRead, this, [this] { readOutput(false); });
    connect(process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        finish(status == QProcess::NormalExit ? code : -1);
    });
    connect(process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            output->appendPlainText(process->errorString());
            finish(-1);
        }
    });
}

void Scan::targets() {
    const auto selection = mode->currentIndex();
    path->setAccessibleName(mode->currentText());
    path->setReadOnly(selection < Folder);
    path->setText(selection == Quick ? quickFolders().join("   ·   ") :
                  selection == Home ? QDir::homePath() : selection == Full ? "/" : "");
    path->setToolTip(path->text());
    path->setCursorPosition(0);
}

void Scan::options() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Scan options"));
    auto *body = K1::toolLayout(&dialog);
    resizeForScreen(&dialog, {810, 500});
    auto *tabs = K1::pages();
    body->addWidget(tabs);
    auto prefs = preferences();
    QHash<QCheckBox *, bool> defaults;
    auto addChecks = [&](const QString &title, const auto &group) {
        auto *page = new QWidget;
        auto *grid = new QGridLayout(page);
        int i = 0;
        for (const auto &option : group) {
            auto *check = new QCheckBox(tr(option.label));
            check->setToolTip("--" + QString(option.flag));
            check->setChecked(prefs.value(option.flag, option.enabled).toBool());
            defaults.insert(check, option.enabled);
            grid->addWidget(check, i / 2, i % 2);
            ++i;
            connect(&dialog, &QDialog::accepted, check, [&, check, option] {
                prefs.setValue(option.flag, check->isChecked());
            });
        }
        grid->setRowStretch((i + 1) / 2, 1);
        tabs->addTab(scrollPage(page), art(tabs->count() ? "file" : "find"), title);
    };
    addChecks(tr("Detection"), checks);
    addChecks(tr("File types"), formats);
    auto *page = new QWidget;
    auto *form = new QFormLayout(page);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setVerticalSpacing(K1::row - K1::buttonHeight);
    tabs->addTab(scrollPage(page), art("settings"), tr("Limits"));
    for (const auto &limit : limits) {
        auto *value = new QSpinBox;
        value->setRange(0, 10000000);
        value->setSpecialValueText(tr("ClamAV default"));
        value->setValue(prefs.value(limit.flag).toInt());
        value->setToolTip("--" + QString(limit.flag));
        form->addRow(tr(limit.label), value);
        connect(&dialog, &QDialog::accepted, value, [&, value, limit] {
            prefs.setValue(limit.flag, value->value());
        });
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel |
                                          QDialogButtonBox::RestoreDefaults);
    buttons->button(QDialogButtonBox::RestoreDefaults)->setText(tr("Restore defaults"));
    K1::footer(body, tabs)->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, &dialog, [&] {
        for (auto [check, enabled] : defaults.asKeyValueRange())
            check->setChecked(enabled);
        for (auto *value : tabs->findChildren<QSpinBox *>())
            value->setValue(0);
    });
    dialog.exec();
}

void Scan::setBusy(bool busy) {
    settings->setEnabled(!busy);
    start->setEnabled(!busy);
}

void Scan::quickScan() {
    if (phase != Phase::Idle)
        return;
    mode->setCurrentIndex(Quick);
    startScan();
}

void Scan::startScan() {
    if (phase != Phase::Idle)
        return;
    QStringList paths = mode->currentIndex() == Quick ? quickFolders() : QStringList{path->text()};
    const QFileInfo target(paths.value(0));
    if (paths.isEmpty() || !target.isAbsolute() || target.isSymLink() ||
        (mode->currentIndex() == File ? !target.isFile() : !target.isDir())) {
        QMessageBox::warning(this, tr("Scan target"), tr("Select an existing file or folder."));
        return;
    }
    auto args = scanOptions();
    if (mode->currentIndex() == Full)
        args << "--exclude-dir=^/(dev|proc|sys|run)(/|$)";
    args << "--exclude-dir=^" + QRegularExpression::escape(dataDirectory()) + "(/|$)";
    args << "--" << paths;
    buffer.clear();
    matches.clear();
    signatures.clear();
    agent->setEnabled(false);
    lastScanned.clear();
    output->clear();
    results->setEnabled(false);
    scanned = found = 0;
    phase = Phase::Scanning;
    saveFailed = false;
    summary->setText(tr("Scanning"));
    progress->setRange(0, 0);
    cancel->setEnabled(true);
    emit working(true);
    process->start("clamscan", args, QIODevice::ReadOnly);
}

void Scan::readOutput(bool final) {
    buffer += process->readAll();
    QList<Detection> hits;
    QStringList lines;
    qsizetype offset = 0;
    while (offset < buffer.size()) {
        auto end = buffer.indexOf('\n', offset);
        if (end < 0 && !final)
            break;
        if (end < 0)
            end = buffer.size();
        const auto line = QString::fromUtf8(buffer.constData() + offset, end - offset).trimmed();
        offset = end + 1;
        if (line.endsWith(": OK")) {
            ++scanned;
            continue;
        }
        if (line.endsWith(" FOUND")) {
            if (matches.contains(line))
                continue;
            matches.insert(line);
            History history;
            history.readLine(line, QDateTime::currentDateTime());
            if (!history.detections.isEmpty()) {
                const auto &item = history.detections.first();
                hits.append(item);
                const auto signature = detectionLabel(item.threat);
                if (signatures.size() < 25 && !signatures.contains(signature))
                    signatures.append(signature);
                if (item.path != lastScanned)
                    ++scanned;
                lastScanned = item.path;
                ++found;
            }
        }
        if (!line.isEmpty())
            lines.append(line);
    }
    buffer.remove(0, offset);
    if (!lines.isEmpty())
        output->appendPlainText(lines.join('\n'));
    if (!hits.isEmpty()) {
        if (!saveDetections(hits))
            saveFailed = true;
        results->setEnabled(true);
        emit changed();
    }
    summary->setText((found == 1 ? tr("%1 scanned · %2 detection") : tr("%1 scanned · %2 detections"))
        .arg(QLocale().toString(scanned), QLocale().toString(found)));
}

void Scan::finish(int code) {
    stopDeadline.stop();
    const bool stopped = phase == Phase::Stopping;
    readOutput(true);
    cancel->setEnabled(false);
    progress->setRange(0, 100);
    const bool complete = !stopped && (code == 0 || code == 1);
    progress->setValue(complete ? 100 : 0);
    QString message = stopped ? tr("Scan stopped.") : complete ? tr("Scan finished") : tr("Scan failed");
    summary->setText(message + " · " + summary->text());
    agent->setEnabled(complete || scanned > 0);
    if (saveFailed)
        output->appendPlainText(tr("Could not save detections. Save the report before closing."));
    phase = Phase::Idle;
    emit working(false);
}
}
