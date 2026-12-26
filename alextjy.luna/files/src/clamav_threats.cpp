#include "language.h"
#include "k1.h"
#include "skin.h"
#include "clamav.h"

#include <QComboBox>
#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QDir>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ClamAV {
QString dataDirectory() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/alextjy.luna/clamav";
}

namespace {
enum Filter { Pending, Isolated, Handled };

QByteArray serialize(const Detection &item) {
    QJsonObject value{{"time", item.time.toString(Qt::ISODateWithMs)}, {"path", item.path}, {"threat", item.threat}};
    if (!item.origin.isEmpty())
        value.insert("origin", item.origin);
    return QJsonDocument(value).toJson(QJsonDocument::Compact);
}

Detection parse(const QByteArray &data) {
    const auto value = QJsonDocument::fromJson(data).object();
    return {QDateTime::fromString(value["time"].toString(), Qt::ISODateWithMs),
            value["path"].toString(), value["threat"].toString(), value["origin"].toString()};
}

bool privateDirectory(const QString &path) {
    const QFileInfo info(path);
    if (!info.exists() && !QDir().mkdir(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
        return false;
    struct stat st{};
    return ::lstat(QFile::encodeName(path), &st) == 0 && S_ISDIR(st.st_mode) &&
           st.st_uid == getuid() && !(st.st_mode & 0077);
}

bool prepareStorage() {
    const auto path = dataDirectory();
    return QDir().mkpath(QFileInfo(path).absolutePath()) && privateDirectory(path);
}

QSettings records() {
    return QSettings(dataDirectory() + "/history.ini", QSettings::IniFormat);
}

QString location(const Detection &item) {
    return dataDirectory() + "/" + item.key();
}
}

QList<Detection> isolatedItems() {
    QList<Detection> result;
    QDir root(dataDirectory());
    for (const auto &name : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Time)) {
        const auto path = root.filePath(name);
        QFile metadata(path + "/record.json");
        if (name.size() != 64 || !QFileInfo(path + "/file").isFile() || !metadata.open(QIODevice::ReadOnly))
            continue;
        const auto item = parse(metadata.read(65536));
        if (item.key() == name)
            result.append(item);
    }
    return result;
}

namespace {
bool regular(const QString &path, struct stat &info) {
    return QDir::isAbsolutePath(path) && !path.contains(QChar::Null) &&
           !path.contains('\n') && !path.contains('\r') && QFileInfo(path).canonicalFilePath() == path &&
           ::lstat(QFile::encodeName(path), &info) == 0 && S_ISREG(info.st_mode) &&
           info.st_uid == getuid() && info.st_nlink == 1;
}

bool unchanged(const QString &path, const struct stat &before) {
    struct stat after{};
    return regular(path, after) && before.st_dev == after.st_dev && before.st_ino == after.st_ino &&
           before.st_ctim.tv_sec == after.st_ctim.tv_sec && before.st_ctim.tv_nsec == after.st_ctim.tv_nsec;
}
}

bool confirmDetection(const Detection &item, const std::function<bool()> &cancelled) {
    // Recheck log entries before changing a file or submitting it for analysis.
    QProcess check;
    auto args = scanOptions();
    if (!args.contains("--allmatch=yes"))
        args << "--allmatch=yes";
    check.start("clamscan", args + QStringList{"--", item.path}, QIODevice::ReadOnly);
    QDeadlineTimer deadline(180000);
    while (check.state() != QProcess::NotRunning && !check.waitForFinished(200)) {
        if (deadline.hasExpired() || (cancelled && cancelled())) {
            check.kill();
            check.waitForFinished(1000);
            return false;
        }
    }
    return check.exitStatus() == QProcess::NormalExit && check.exitCode() == 1 &&
           check.readAllStandardOutput().split('\n').contains((item.path + ": " + item.threat + " FOUND").toUtf8());
}

QString handle(const Detection &item, const QString &action, bool isolated) {
    if (!prepareStorage())
        return QObject::tr("Cannot access the private ClamAV folder.");
    const auto dir = location(item);
    const auto payload = dir + "/file";
    const auto metadata = dir + "/record.json";
    if (action != "dismiss" && action != "reopen") {
        const auto source = isolated ? payload : item.path;
        struct stat info{};
        if ((isolated && !privateDirectory(dir)) || !regular(source, info) ||
            (!isolated && source.startsWith(dataDirectory() + "/")))
            return QObject::tr("Select a regular file you own. The file may have moved or already been quarantined.");
        if (!isolated && (!confirmDetection(item) || !unchanged(source, info)))
            return QObject::tr("The detection could not be confirmed on this file. Scan it again.");
        if (action == "quarantine") {
            if (!privateDirectory(dir))
                return QObject::tr("Cannot create the quarantine folder.");
            QSaveFile file(metadata);
            const auto json = serialize(item);
            if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.commit())
                return file.errorString();
        }
        const auto target = isolated ? item.path : payload;
        const auto parent = QFileInfo(target).absolutePath();
        if (action == "restore" && (QDir(parent).canonicalPath() != parent ||
                                    !QDir::isAbsolutePath(target) || target.contains(QChar::Null)))
            return QObject::tr("The original folder is missing or has changed.");
        if (!unchanged(source, info))
            return QObject::tr("The file changed. Scan it again.");
        if (action == "delete") {
            if (::unlink(QFile::encodeName(source)) != 0)
                return qt_error_string(errno);
        } else if (::renameat2(AT_FDCWD, QFile::encodeName(source), AT_FDCWD,
                               QFile::encodeName(target), RENAME_NOREPLACE) != 0) {
            const auto error = qt_error_string(errno);
            if (!isolated && !QFile::exists(payload)) {
                QFile::remove(metadata);
                QDir().rmdir(dir);
            }
            return error;
        }
        if (isolated) {
            QFile::remove(metadata);
            QDir().rmdir(dir);
        }
    }
    auto settings = records();
    const auto key = "handled/" + item.key();
    if (action == "reopen" || action == "restore")
        settings.remove(key);
    else
        settings.setValue(key, action);
    settings.sync();
    return settings.status() == QSettings::NoError ? QString() : QObject::tr("Could not save the action history.");
}

QString Detection::key() const {
    return QCryptographicHash::hash(serialize(*this), QCryptographicHash::Sha256).toHex();
}

bool saveDetections(const QList<Detection> &items) {
    if (!prepareStorage())
        return false;
    auto settings = records();
    for (const auto &item : items)
        settings.setValue("scans/" + item.key(), serialize(item));
    settings.sync();
    return settings.status() == QSettings::NoError;
}

void History::loadLocal() {
    auto settings = records();
    settings.beginGroup("handled");
    for (const auto &key : settings.childKeys())
        handled.insert(key, settings.value(key).toString());
    settings.endGroup();
    settings.beginGroup("scans");
    for (const auto &key : settings.childKeys()) {
        const auto item = parse(settings.value(key).toByteArray());
        if (!item.path.isEmpty() && item.key() == key)
            detections.append(item);
    }
    std::stable_sort(detections.begin(), detections.end(), [](const Detection &a, const Detection &b) {
        return a.time > b.time;
    });
}

Threats::Threats() {
    auto *body = new QVBoxLayout(this);
    auto *top = new QHBoxLayout;
    filter = new QComboBox;
    filter->addItems({tr("Pending threats"), tr("Quarantine"), tr("Handled detections")});
    top->addWidget(filter);
    note = new QLabel;
    note->setWordWrap(true);
    top->addWidget(note, 1);
    virusTotal = new QPushButton("VirusTotal…");
    agent = new QPushButton(tr("Ask Agent…"));
    top->addWidget(virusTotal);
    top->addWidget(agent);
    body->addLayout(top);
    table = new QTreeWidget;
    K1::rows(table, K1::row);
    table->setAccessibleName(tr("Threats"));
    table->setHeaderLabels({tr("Time"), tr("Threat"), tr("File"), tr("Status")});
    table->setRootIsDecorated(false);
    table->setUniformRowHeights(true);
    table->setTextElideMode(Qt::ElideMiddle);
    table->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->setColumnWidth(1, 215);
    table->header()->setStretchLastSection(false);
    table->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    table->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    body->addWidget(table, 1);
    auto *buttons = new QHBoxLayout;
    quarantine = new QPushButton(tr("Move to quarantine…"));
    restore = new QPushButton(tr("Restore file"));
    dismiss = new QPushButton;
    remove = new QPushButton(tr("Delete permanently…"));
    buttons->addWidget(quarantine);
    buttons->addWidget(restore);
    buttons->addWidget(dismiss);
    buttons->addStretch();
    buttons->addWidget(remove);
    body->addLayout(buttons);
    connect(filter, &QComboBox::currentIndexChanged, this, &Threats::populate);
    connect(table, &QTreeWidget::itemSelectionChanged, this, &Threats::controls);
    connect(virusTotal, &QPushButton::clicked, this, [this] {
        const auto item = rows.at(selectedRow());
        const bool isolated = filter->currentIndex() == Isolated || history.handled.value(item.key()) == "quarantine";
        emit checkFile(isolated ? location(item) + "/file" : item.path, item);
    });
    connect(agent, &QPushButton::clicked, this, [this] {
        const auto item = rows.at(selectedRow());
        const auto state = filter->currentIndex() == Isolated ? "quarantine" : history.handled.value(item.key(), "pending");
        askAgent(this, {{"source", "ClamAV"}, {"signature", detectionLabel(item.threat)},
                        {"time", item.time.toUTC().toString(Qt::ISODate)}, {"status", state}});
    });
    connect(dismiss, &QPushButton::clicked, this, [this] {
        apply(filter->currentIndex() == Pending ? "dismiss" : "reopen");
    });
    connect(quarantine, &QPushButton::clicked, this, [this] { apply("quarantine"); });
    connect(restore, &QPushButton::clicked, this, [this] { apply("restore"); });
    connect(remove, &QPushButton::clicked, this, [this] { apply("delete"); });
    populate();
}

void Threats::setBusy(bool value) {
    busy = value;
    controls();
}

int Threats::selectedRow() const {
    return table->indexOfTopLevelItem(table->selectedItems().value(0));
}

void Threats::controls() {
    const auto selection = filter->currentIndex();
    quarantine->setVisible(selection == Pending);
    restore->setVisible(selection == Isolated);
    dismiss->setVisible(selection != Isolated);
    dismiss->setText(selection == Pending ? tr("Dismiss this alert") : tr("Reopen alert"));
    remove->setVisible(selection != Handled);
    const auto *item = table->selectedItems().value(0);
    const bool ready = !busy && item;
    for (auto *button : {quarantine, restore, remove, agent})
        button->setEnabled(ready);
    const bool handled = selection == Handled;
    const auto action = handled && ready ? history.handled.value(item->data(0, Qt::UserRole).toString()) : QString();
    dismiss->setEnabled(ready && (!handled || action == "dismiss"));
    virusTotal->setEnabled(ready && action != "delete");
}

void Threats::showPending() {
    filter->setCurrentIndex(Pending);
}

void Threats::display(const History &data, bool logs, bool incomplete) {
    history = data;
    readable = logs;
    partial = incomplete;
    populate();
}

QList<Detection> History::filtered(bool includeHandled) const {
    QList<Detection> result;
    for (const auto &item : detections)
        if (handled.contains(item.key()) == includeHandled)
            result.append(item);
    return result;
}

void Threats::populate() {
    const auto selection = filter->currentIndex();
    table->setColumnHidden(3, selection != Handled);
    QList<Detection> next;
    if (selection == Isolated) {
        next = isolatedItems();
        note->setText(tr("Only files quarantined by this panel can be restored here."));
    } else {
        next = history.filtered(selection == Handled);
        QString message = next.isEmpty() ? tr("No matching detections.")
            : (next.size() == 1 ? tr("Showing %1 recent detection.") : tr("Showing %1 recent detections."))
                .arg(QLocale().toString(next.size()));
        if (!readable)
            message += " " + tr("Detection logs are unavailable.");
        else if (partial)
            message += " " + tr("Some logs are unavailable.");
        note->setText(message);
    }
    if (rows != next) {
        const auto *current = table->selectedItems().value(0);
        const auto selected = current ? current->data(0, Qt::UserRole).toString() : QString();
        table->clear();
        rows = next;
        for (const auto &item : std::as_const(rows)) {
            const auto time = item.time.isValid() ? displayTimestamp(item.time.toLocalTime()) : tr("Unknown");
            auto *row = new QTreeWidgetItem(table, {time, item.threat, item.path});
            const auto key = item.key();
            row->setData(0, Qt::UserRole, key);
            const auto metrics = table->fontMetrics();
            row->setSizeHint(0, QSize(metrics.horizontalAdvance(time) + 12, metrics.height() + 6));
            for (int col : {1, 2})
                row->setToolTip(col, "<qt>" + row->text(col).toHtmlEscaped() + "</qt>");
            if (key == selected)
                table->setCurrentItem(row);
        }
    }
    if (selection == Handled) {
        for (int i = 0; i < table->topLevelItemCount(); ++i) {
            auto *row = table->topLevelItem(i);
            const auto status = history.handled.value(row->data(0, Qt::UserRole).toString());
            row->setText(3, status == "delete" ? tr("Deleted") :
                            status == "quarantine" ? tr("Quarantined") : tr("Dismissed"));
        }
    }
    controls();
}

void Threats::apply(const QString &action) {
    const int row = selectedRow();
    if (busy || row < 0)
        return;
    const auto item = rows.at(row);
    const bool isolated = filter->currentIndex() == Isolated;
    QString prompt;
    if (action == "delete")
        prompt = tr("Permanently delete this file?");
    if (action == "quarantine")
        prompt = tr("Move this file to private quarantine?");
    if (action == "restore")
        prompt = tr("Restore this potentially dangerous file to its original folder?");
    if (!prompt.isEmpty()) {
        QMessageBox confirm(QMessageBox::Warning, tr("Threat"), prompt,
                            QMessageBox::Yes | QMessageBox::No, this);
        confirm.setTextFormat(Qt::PlainText);
        confirm.setInformativeText(item.threat + "\n" + item.path);
        confirm.setDefaultButton(QMessageBox::No);
        if (confirm.exec() != QMessageBox::Yes)
            return;
    }
    emit working(true);
    note->setText(tr("Processing detection…"));
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher] {
        const auto error = watcher->result();
        watcher->deleteLater();
        emit working(false);
        if (!error.isEmpty())
            QMessageBox::warning(this, tr("Threat"), error);
    });
    watcher->setFuture(QtConcurrent::run(handle, item, action, isolated));
}
}
