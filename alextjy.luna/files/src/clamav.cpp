#include "language.h"
#include "clamav.h"
#include "control.h"
#include "components.h"
#include "skin.h"
#include "terminal.h"
#include "virustotal.h"

#include <QApplication>
#include <QCheckBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDeadlineTimer>
#include <QDialog>
#include <QDir>
#include <QGroupBox>
#include <QJsonDocument>
#include <QJsonArray>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTimer>
#include <QTemporaryFile>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <algorithm>
#include <sys/stat.h>

namespace ClamAV {

void History::readLine(QString line, QDateTime time) {
    line = line.trimmed();
    const bool found = line.endsWith(" FOUND");
    if (!found && !line.contains(" updated"))
        return;

    // LogTime uses ctime in the local timezone. The on-access log may
    // omit timestamps entirely. Keep such entries explicitly undated.
    const auto separator = line.indexOf(" -> ");
    if (separator > 0 && separator <= 32) {
        const auto stamp = line.left(separator).simplified();
        auto parsed = QLocale::c().toDateTime(stamp, "ddd MMM d HH:mm:ss yyyy");
        if (!parsed.isValid())
            parsed = QDateTime::fromString(stamp, Qt::ISODate);
        if (parsed.isValid()) {
            time = parsed;
            line.remove(0, separator + 4);
        }
    }
    if (found) {
        line.chop(6);
        const auto split = line.lastIndexOf(": ");
        if (split > 0 && split + 2 < line.size())
            detections.append({time, line.left(split), line.mid(split + 2)});
    } else {
        static const QRegularExpression success(R"(^[\w-]+\.(?:cld|cvd) updated\b)");
        if (success.match(line).hasMatch() && time.isValid() && time > updated)
            updated = time;
    }
}

void History::readJournal(const QByteArray &data) {
    for (const auto &line : data.split('\n')) {
        const auto record = QJsonDocument::fromJson(line).object();
        const auto micros = record.value("__REALTIME_TIMESTAMP").toString().toLongLong();
        readLine(record.value("MESSAGE").toString(),
                 micros > 0 ? QDateTime::fromSecsSinceEpoch(micros / 1000000) : QDateTime{});
    }
}

void History::sortAndMerge() {
    std::stable_sort(detections.begin(), detections.end(), [](const auto &a, const auto &b) {
        return a.time > b.time;
    });
    // clamd, clamonacc and journald often record the same detection.
    QList<Detection> recent;
    for (const auto &item : std::as_const(detections)) {
        const bool duplicate = std::any_of(recent.cbegin(), recent.cend(), [&](const Detection &other) {
            return item.path == other.path && item.threat == other.threat &&
                   (!item.time.isValid() || item.time == other.time);
        });
        if (!duplicate)
            recent.append(item);
        if (recent.size() == 50)
            break;
    }
    detections = std::move(recent);
}

int History::recentDetections(const QDateTime &now) const {
    const auto since = now.addSecs(-24 * 60 * 60);
    // clamonacc can omit timestamps. Keep those warnings visible while
    // the event is still in the monitor's recent history.
    return std::count_if(detections.cbegin(), detections.cend(), [&](const Detection &item) {
        return (!item.time.isValid() || (item.time >= since && item.time <= now)) && !handled.contains(item.key());
    });
}

namespace {
enum class State { Unknown, Missing, Stopped, Starting, Running, Failed };
const QString daemonUnit = "clamav-daemon.service";
const QString scannerUnit = "clamav-clamonacc.service";
const QString updaterUnit = "clamav-freshclam.service";
const QString timerUnit = "clamav-freshclam-once.timer";
const QString onceUnit = "clamav-freshclam-once.service";

struct Report {
    QHash<QString, State> states;
    QHash<QString, QString> startup;
    bool installed = false, readable = false, partial = false;
    QString version, databaseVersion, journal;
    QStringList paths;
    QDateTime modified;
    History history;

    State state(const QString &unit) const { return states.value(unit, State::Unknown); }

    State protection() const {
        if (!installed)
            return State::Missing;
        if (state(daemonUnit) == State::Running && state(scannerUnit) == State::Running)
            return State::Running;
        if (state(daemonUnit) == State::Unknown || state(scannerUnit) == State::Unknown)
            return State::Unknown;
        return State::Stopped;
    }
};

void services(Report &report, const QByteArray &data) {
    QString id, load, active, sub, startup;
    for (const auto &line : (data + "\n\n").split('\n')) {
        if (line.startsWith("Id=")) id = line.mid(3);
        if (line.startsWith("LoadState=")) load = line.mid(10);
        if (line.startsWith("ActiveState=")) active = line.mid(12);
        if (line.startsWith("SubState=")) sub = line.mid(9);
        if (line.startsWith("UnitFileState=")) startup = line.mid(14);
        if (!line.isEmpty())
            continue;
        State state = State::Unknown;
        if (load == "not-found") state = State::Missing;
        else if (active == "failed") state = State::Failed;
        else if (active == "activating") state = State::Starting;
        else if (active == "active" && (sub == "running" || id == timerUnit)) state = State::Running;
        else if (active == "inactive" || active == "deactivating") state = State::Stopped;
        if (!id.isEmpty()) {
            report.states.insert(id, state);
            report.startup.insert(id, startup);
        }
        id.clear();
        load.clear();
        active.clear();
        sub.clear();
        startup.clear();
    }
}

struct Config {
    QString directory, log;
    QStringList paths;

    explicit Config(const QString &fileName) {
        QFile file("/etc/clamav/" + fileName);
        if (!file.open(QIODevice::ReadOnly))
            return;
        for (const auto &line : file.read(256 * 1024).split('\n')) {
            const auto text = QString::fromUtf8(line).trimmed();
            if (text.isEmpty() || text.startsWith('#'))
                continue;
            static const QRegularExpression whitespace(R"(\s)");
            const auto split = text.indexOf(whitespace);
            if (split < 1)
                continue;
            const auto key = text.left(split);
            auto path = text.mid(split).trimmed();
            if (path.startsWith('"') && path.endsWith('"'))
                path = path.mid(1, path.size() - 2);
            if (!path.startsWith('/'))
                continue;
            if (key == "DatabaseDirectory") directory = path;
            if (key == "LogFile" || key == "UpdateLogFile") log = path;
            if (key == "OnAccessIncludePath" || key == "OnAccessMountPath") paths.append(path);
        }
    }
};

bool readLog(History &history, const QString &path) {
    QFile file(path);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly))
        return false;
    constexpr int limit = 512 * 1024;
    if (file.size() > limit) {
        if (!file.seek(file.size() - limit))
            return false;
        file.readLine(limit);
    }
    const auto lines = file.read(limit).split('\n');
    struct stat info{};
    ::fstat(file.handle(), &info);
    auto position = file.pos() + 1;
    for (auto it = lines.crbegin(); it != lines.crend(); ++it) {
        position -= it->size() + 1;
        const auto count = history.detections.size();
        history.readLine(QString::fromUtf8(*it));
        // Two identical undated entries at different log offsets are
        // separate alerts, even if the earlier one was dismissed.
        if (count < history.detections.size() && !history.detections.last().time.isValid())
            history.detections.last().origin = QString::number(info.st_ino) + "/" + QString::number(position);
    }
    return file.error() == QFile::NoError;
}

void collect(QPromise<Report> &job, bool details) {
    Report report;
    auto query = [&job](const QString &program, const QStringList &args) {
        QProcess process;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("LC_ALL", "C");
        process.setProcessEnvironment(env);
        if (job.isCanceled())
            return QByteArray{};
        process.start(program, args, QIODevice::ReadOnly);
        QDeadlineTimer deadline(2500);
        while (process.state() != QProcess::NotRunning && !process.waitForFinished(100)) {
            if (deadline.hasExpired() || job.isCanceled()) {
                process.kill();
                process.waitForFinished(500);
                return QByteArray{};
            }
        }
        if (process.exitStatus() != QProcess::NormalExit || process.error() == QProcess::FailedToStart)
            return QByteArray{};
        // journalctl --grep exits with 1 when no entries match.
        if (program == "journalctl" && process.exitCode() == 1 && process.readAllStandardError().isEmpty())
            return QByteArray("");
        return process.exitCode() == 0 ? process.readAllStandardOutput() : QByteArray{};
    };

    services(report, query("systemctl", {"show", "--property=Id,LoadState,ActiveState,SubState,UnitFileState",
        daemonUnit, scannerUnit, updaterUnit, timerUnit, onceUnit}));
    report.installed = report.state(daemonUnit) == State::Running || !componentExecutable(Component::ClamAV).isEmpty();
    if (!details && !report.installed) {
        job.addResult(std::move(report));
        return;
    }
    const Config daemon("clamd.conf"), fresh("freshclam.conf");
    if (details) {
        report.paths = daemon.paths;
        auto directory = daemon.directory.isEmpty() ? fresh.directory : daemon.directory;
        if (directory.isEmpty())
            directory = "/var/lib/clamav";
        for (const auto &file : QDir(directory).entryInfoList({"*.cld", "*.cvd"}, QDir::Files))
            report.modified = std::max(report.modified, file.lastModified());
    }
    if (details && report.installed) {
        const auto version = QString::fromUtf8(query("clamscan", {"--version"})).trimmed().split('/');
        report.version = version.value(0);
        report.databaseVersion = version.value(1);
        report.journal = QString::fromUtf8(query("journalctl", {"--system", "--no-pager", "--output=short-iso",
            "-u", daemonUnit, "-u", scannerUnit, "-u", updaterUnit, "-u", onceUnit, "-n", "100"}));
    }

    const auto journal = query("journalctl", {"--system", "--no-pager", "--output=json", "--output-fields=MESSAGE",
        "-u", "clamav-daemon.service", "-u", "clamav-clamonacc.service", "-u", "clamav-freshclam.service",
        "-u", "clamav-freshclam-once.service", "-n", "120", "--grep", R"( FOUND$|\.(cld|cvd) updated\b)"});
    if (job.isCanceled())
        return;
    report.history.readJournal(journal);
    const bool access = readLog(report.history, "/var/log/clamav/clamonacc.log");
    const bool engine = readLog(report.history, daemon.log.isEmpty() ? "/var/log/clamav/clamd.log" : daemon.log);
    readLog(report.history, fresh.log.isEmpty() ? "/var/log/clamav/freshclam.log" : fresh.log);
    report.readable = access || engine || !journal.isNull();
    report.partial = !access || !engine || journal.isNull();
    report.history.sortAndMerge();
    report.history.loadLocal();
    job.addResult(std::move(report));
}

QString description(State state) {
    switch (state) {
    case State::Running: return QObject::tr("Running");
    case State::Starting: return QObject::tr("Starting");
    case State::Stopped: return QObject::tr("Stopped");
    case State::Failed: return QObject::tr("Failed");
    case State::Missing: return QObject::tr("Service missing");
    default: return QObject::tr("Unknown");
    }
}

class Panel final : public QDialog {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.alextjy.LunaClamAV")
public:
    Panel() : QDialog(nullptr, Qt::Window) {
        setWindowTitle(tr("ClamAV Control Panel"));
        setWindowIcon(art("clamav"));
        resizeForScreen(this, {795, 538});
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        auto *banner = new QFrame;
        banner->setObjectName("banner");
        banner->setStyleSheet(R"(
            QFrame#banner { background: qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 white,stop:0.65 white,stop:1 #d6e7ff);
                            border-bottom: 1px solid #7ba2e7; }
            QLabel { color: #215dc6; }
            QLabel#headline { color: #003399; font-size: 17px; font-weight: bold; }
        )");
        auto *top = new QHBoxLayout(banner);
        top->setContentsMargins(16, 10, 16, 10);
        auto *icon = new QLabel;
        icon->setPixmap(windowIcon().pixmap(48));
        top->addWidget(icon);
        auto *title = new QVBoxLayout;
        headline->setObjectName("headline");
        headline->setWordWrap(true);
        headline->setText(tr("Reading ClamAV status…"));
        title->addWidget(headline);
        version->setTextFormat(Qt::PlainText);
        title->addWidget(version);
        top->addLayout(title, 1);
        top->addWidget(review);
        top->addWidget(quick);
        layout->addWidget(banner);

        auto *body = new QVBoxLayout;
        body->setContentsMargins(12, 10, 12, 10);
        body->setSpacing(9);
        layout->addLayout(body, 1);
        body->addWidget(tabs, 1);
        setupProtection();
        tabs->addTab(scrollPage(protection), tr("Protection"));
        const int scanPage = tabs->addTab(scrollPage(scan), tr("Scan"));
        const int threatsPage = tabs->addTab(scrollPage(threats), tr("Threats"));
        const int virusTotalPage = tabs->addTab(scrollPage(virusTotal), "VirusTotal");
        tabs->addTab(journal, tr("Service log"));
        journal->setAccessibleName(tr("Service log"));
        tabs->setFocus();
        journal->setReadOnly(true);
        journal->setPlaceholderText(tr("No service log entries available."));
        auto *bottom = new QHBoxLayout;
        bottom->addWidget(lastRead, 1);
        bottom->addWidget(refresh);
        bottom->addWidget(closeButton);
        body->addLayout(bottom);
        for (auto *button : findChildren<QPushButton *>())
            button->setAutoDefault(false);
        auto showThreats = [this, threatsPage] {
            threats->showPending();
            tabs->setCurrentIndex(threatsPage);
        };
        connect(review, &QPushButton::clicked, this, showThreats);
        connect(scan, &Scan::review, this, showThreats);
        connect(quick, &QPushButton::clicked, this, [this, scanPage] {
            tabs->setCurrentIndex(scanPage);
            scan->quickScan();
        });
        connect(scan, &Scan::changed, this, &Panel::updateReport);
        connect(scan, &Scan::working, this, &Panel::setBusy);
        connect(threats, &Threats::working, this, &Panel::setBusy);
        auto checkFile = [this, virusTotalPage](const QString &path, const Detection &item) {
            tabs->setCurrentIndex(virusTotalPage);
            virusTotal->setFile(path, item);
        };
        connect(threats, &Threats::checkFile, this, checkFile);
        connect(scan, &Scan::checkFile, this, [checkFile](const QString &path) {
            checkFile(path, {});
        });
        connect(closeButton, &QPushButton::clicked, this, &QDialog::reject);
        connect(refresh, &QPushButton::clicked, this, &Panel::updateReport);
        refresh->setShortcut(Qt::Key_F5);
        connect(&timer, &QTimer::timeout, this, &Panel::updateReport);
        connect(&watcher, &QFutureWatcher<Report>::finished, this, [this] {
            if (!watcher.isCanceled())
                display(watcher.result());
            if (std::exchange(reportPhase, ReportPhase::Idle) == ReportPhase::RefreshQueued)
                updateReport();
            else
                refresh->setEnabled(true);
        });
    }

    ~Panel() override { watcher.cancel(); }

public slots:
    Q_SCRIPTABLE void present() {
        if (isMinimized())
            showNormal();
        show();
        raise();
        activateWindow();
        timer.start(15000);
        updateReport();
    }

    void reject() override {
        if (busy)
            showMinimized();
        else
            QDialog::reject();
    }

private:
    enum class ReportPhase { Idle, Reading, RefreshQueued };

    struct Service {
        QString unit, label;
        QLabel *state = new QLabel;
        QPushButton *start = new QPushButton(tr("Start"));
        QPushButton *stop = new QPushButton(tr("Stop"));
        QPushButton *restart = new QPushButton(tr("Restart"));
        QCheckBox *boot = new QCheckBox;
    };

    void setupProtection() {
        auto *body = new QVBoxLayout(protection);
        auto *services = new QGroupBox(tr("Services"));
        auto *grid = new QGridLayout(services);
        grid->setColumnStretch(0, 2);
        grid->setColumnStretch(1, 1);
        int row = 0;
        for (const auto &service : std::as_const(units)) {
            auto *name = new QLabel(service.label);
            name->setToolTip(service.unit);
            name->setWordWrap(true);
            grid->addWidget(name, row, 0);
            grid->addWidget(service.state, row, 1);
            grid->addWidget(service.start, row, 2);
            grid->addWidget(service.stop, row, 3);
            grid->addWidget(service.restart, row, 4);
            service.boot->setText(tr("Start at boot"));
            grid->addWidget(service.boot, row, 5);
            ++row;
            auto command = [this, service](const QString &verb) {
                QStringList args{verb, service.unit};
                if (service.unit == daemonUnit && verb == "stop")
                    args << "clamav-daemon.socket";
                if (service.unit == daemonUnit && verb == "restart" && scannerRunning)
                    args << scannerUnit;
                runCommand(service.label, args);
            };
            connect(service.start, &QPushButton::clicked, this, [command] { command("start"); });
            connect(service.stop, &QPushButton::clicked, this, [command] { command("stop"); });
            connect(service.restart, &QPushButton::clicked, this, [command] { command("restart"); });
            connect(service.boot, &QCheckBox::clicked, this, [command, service](bool checked) {
                service.boot->setChecked(!checked);
                command(checked ? "enable" : "disable");
            });
        }
        body->addWidget(services);
        auto *groups = new QHBoxLayout;
        body->addLayout(groups, 1);
        auto *locations = new QGroupBox(tr("Monitored folders"));
        paths->setAccessibleName(locations->title());
        groups->addWidget(locations, 1);
        auto *folders = new QVBoxLayout(locations);
        folders->addWidget(paths, 1);
        auto *configure = new QPushButton(tr("Protection settings…"));
        folders->addWidget(configure);
        connect(configure, &QPushButton::clicked, this, [this] {
            runCommand(tr("Protection settings…"), {}, "clamd");
        });

        auto *definitions = new QGroupBox(tr("Virus database"));
        groups->addWidget(definitions, 1);
        auto *details = new QGridLayout(definitions);
        details->addWidget(new QLabel(tr("Daily version")), 0, 0);
        details->addWidget(database, 0, 1);
        details->addWidget(new QLabel(tr("Last update")), 1, 0);
        details->addWidget(updated, 1, 1);
        database->setTextFormat(Qt::PlainText);
        details->setColumnStretch(1, 1);
        details->setRowStretch(2, 1);
        auto *actions = new QHBoxLayout;
        actions->addWidget(update);
        actions->addWidget(reload);
        details->addLayout(actions, 3, 0, 1, 2);
        auto *preferences = new QPushButton(tr("Update settings…"));
        details->addWidget(preferences, 4, 0, 1, 2);
        connect(preferences, &QPushButton::clicked, this, [this] {
            runCommand(tr("Update settings…"), {}, "freshclam");
        });
        connect(update, &QPushButton::clicked, this, [this] {
            if (updaterRunning)
                runCommand(tr("Request a FreshClam check"), {"kill", "--kill-whom=main", "--signal=SIGUSR1", updaterUnit});
            else
                runCommand(tr("Update now"), {"start", onceUnit});
        });
        connect(reload, &QPushButton::clicked, this, [this] {
            runCommand(tr("Reload database"), {"reload", daemonUnit});
        });
        protection->setEnabled(false);
    }

    void runCommand(const QString &title, const QStringList &args, const QString &edit = {}) {
        if (busy)
            return;
        setBusy(true);
        class CommandDialog final : public QDialog {
        public:
            using QDialog::QDialog;
            bool running = true;
            void reject() override {
                if (running)
                    showMinimized();
                else
                    QDialog::reject();
            }
        } dialog(this);
        resizeForScreen(&dialog, {660, 340});
        dialog.setWindowTitle(title);
        auto *layout = new QVBoxLayout(&dialog);
        auto *info = new QLabel(tr("Type directly in the terminal when prompted."));
        auto *console = new UpdateTerminal;
        auto *done = new QPushButton(tr("&Close"));
        done->setEnabled(false);
        done->setAutoDefault(false);
        layout->addWidget(info);
        layout->addWidget(console, 1);
        layout->addWidget(done, 0, Qt::AlignRight);
        connect(done, &QPushButton::clicked, &dialog, &QDialog::accept);
        connect(console, &UpdateTerminal::completed, &dialog, [info, done, edit, &dialog](int code) {
            dialog.running = false;
            if (code)
                info->setText(tr("Command failed (exit code %1)").arg(code));
            else if (!edit.isEmpty())
                info->setText(tr("Restart the affected services to apply changes."));
            else
                info->setText(tr("Command finished. Check the service log for details."));
            done->setEnabled(true);
            done->setFocus();
        });
        QTimer::singleShot(0, console, [console, edit, args] {
            if (!edit.isEmpty()) {
                auto binary = QCoreApplication::applicationFilePath();
                binary.replace("\\", "\\\\").replace(" ", "\\ ");
                console->run("env", {"SUDO_EDITOR=" + binary + " --clamav-config=" + edit,
                                     "sudoedit", "/etc/clamav/" + edit + ".conf"});
            } else {
                console->run("sudo", QStringList{"/usr/bin/systemctl", "--no-pager"} + args);
            }
        });
        dialog.exec();
        setBusy(false);
    }

    void setBusy(bool value) {
        busy = value;
        closeButton->setText(value ? tr("Minimize") : tr("&Close"));
        scan->setBusy(value);
        threats->setBusy(value);
        quick->setEnabled(!value);
        protection->setEnabled(!value);
        if (!value)
            updateReport();
    }

    void updateReport() {
        // Ownership lasts through delivery of finished(), even after the worker exits.
        if (reportPhase != ReportPhase::Idle) {
            reportPhase = ReportPhase::RefreshQueued;
            return;
        }
        reportPhase = ReportPhase::Reading;
        refresh->setEnabled(false);
        watcher.setFuture(QtConcurrent::run(collect, true));
    }

    void display(const Report &report) {
        const auto unknown = tr("Unknown");
        switch (report.protection()) {
        case State::Missing: headline->setText(tr("ClamAV is not installed")); break;
        case State::Running: headline->setText(tr("On-access scanning is running")); break;
        case State::Unknown: headline->setText(tr("On-access scanning status unknown")); break;
        default: headline->setText(tr("On-access scanning is inactive")); break;
        }
        version->setText(report.version.isEmpty() ? "ClamAV" : report.version);
        protection->setEnabled(!busy);
        scannerRunning = report.state(scannerUnit) == State::Running;
        updaterRunning = report.state(updaterUnit) == State::Running;
        for (const auto &service : std::as_const(units)) {
            const auto state = report.state(service.unit);
            const bool running = state == State::Running || state == State::Starting;
            const auto startup = report.startup.value(service.unit);
            service.state->setText(description(state));
            service.state->setStyleSheet(state == State::Running ? "color: #217323" :
                                        state == State::Failed ? "color: #ad1c10" : "");
            service.start->setEnabled(!running && state != State::Missing);
            service.stop->setEnabled(running);
            service.restart->setEnabled(state == State::Running);
            service.boot->setChecked(startup == "enabled");
            service.boot->setEnabled(startup == "enabled" || startup == "disabled");
        }
        update->setEnabled(report.state(onceUnit) != State::Starting && report.state(updaterUnit) != State::Starting);
        reload->setEnabled(report.state(daemonUnit) == State::Running);
        if (locations != report.paths || !paths->count()) {
            locations = report.paths;
            paths->clear();
            if (locations.isEmpty())
                paths->addItem(tr("No monitored folders configured."));
            else
                paths->addItems(locations);
        }
        database->setText(report.databaseVersion.isEmpty() ? unknown : report.databaseVersion);
        if (report.history.updated.isValid())
            updated->setText(displayTimestamp(report.history.updated.toLocalTime()));
        else if (report.modified.isValid())
            updated->setText(tr("%1 (file time)").arg(displayTimestamp(report.modified)));
        else
            updated->setText(unknown);
        const int count = report.history.recentDetections(QDateTime::currentDateTime());
        review->setText(count ? tr("Review threats (%1)").arg(count) : tr("Review threats"));
        review->setStyleSheet(count ? "color: #b21e15; font-weight: bold" : "");
        threats->display(report.history, report.readable, report.partial);
        if (journal->toPlainText() != report.journal) {
            journal->setPlainText(report.journal);
            journal->moveCursor(QTextCursor::End);
        }
        lastRead->setText(tr("Refreshed at %1 · Every 15 seconds").arg(displayTime(QTime::currentTime())));
    }

    QFutureWatcher<Report> watcher;
    QTimer timer;
    ReportPhase reportPhase = ReportPhase::Idle;
    bool busy = false, scannerRunning = false, updaterRunning = false;
    QLabel *headline = new QLabel, *version = new QLabel;
    QLabel *database = new QLabel, *updated = new QLabel, *lastRead = new QLabel;
    QPushButton *refresh = new QPushButton(tr("&Refresh")), *closeButton = new QPushButton(tr("&Close"));
    QPushButton *quick = new QPushButton(tr("Quick scan")), *review = new QPushButton(tr("Review threats"));
    QPushButton *update = new QPushButton(tr("Update now")), *reload = new QPushButton(tr("Reload database"));
    QTabWidget *tabs = new QTabWidget;
    QWidget *protection = new QWidget;
    Scan *scan = new Scan;
    Threats *threats = new Threats;
    VirusTotal *virusTotal = new VirusTotal;
    QPlainTextEdit *journal = new QPlainTextEdit;
    QStringList locations;
    QListWidget *paths = new QListWidget;
    QList<Service> units{{daemonUnit, tr("Scan engine (clamd)")}, {scannerUnit, tr("On-access scanner (clamonacc)")},
                         {updaterUnit, tr("Automatic updates (FreshClam)")}, {timerUnit, tr("Daily update timer")}};
};
}

QJsonObject control(const QString &operation, const QJsonObject &args) {
    if (operation == "clamav.analysis") return analysis(args.value("evidence").toObject());
    if (operation == "clamav.settings") return controlScan({});
    if (operation == "clamav.reset") return controlScan({}, true);
    if (operation == "clamav.configure") return controlScan(args.value("changes").toObject());
    if (operation == "clamav.scan" || operation == "clamav.quick") {
        const auto paths = operation == "clamav.quick" ? quickFolders() : QStringList{args.value("path").toString()};
        if (paths.isEmpty()) return {{"error", "unavailable"}};
        for (const auto &path : paths)
            if (!QDir::isAbsolutePath(path) || !QFileInfo::exists(path) || QFileInfo(path).isSymLink())
                return {{"error", "invalid"}};
        const auto destination = args.value("report").toString();
        if (args.contains("report") && !QDir::isAbsolutePath(destination)) return {{"error", "invalid"}};
        if (!destination.isEmpty() && QFileInfo::exists(destination)) return {{"error", "conflict"}};
        QProcess scan;
        scan.setProcessChannelMode(QProcess::MergedChannels);
        auto options = scanOptions();
        options << "--infected" << "--exclude-dir=^/(dev|proc|sys|run)(/|$)"
                << "--exclude-dir=^" + QRegularExpression::escape(dataDirectory()) + "(/|$)" << "--" << paths;
        scan.start("clamscan", options, QIODevice::ReadOnly);
        if (!scan.waitForFinished(-1) || scan.exitStatus() != QProcess::NormalExit || scan.exitCode() > 1)
            return {{"error", "failed"}};
        History hits;
        const auto output = scan.readAllStandardOutput();
        for (const auto &line : output.split('\n'))
            hits.readLine(QString::fromUtf8(line), QDateTime::currentDateTime());
        if (!hits.detections.isEmpty() && !saveDetections(hits.detections)) return {{"error", "save"}};
        if (!destination.isEmpty()) {
            QTemporaryFile file(QFileInfo(destination).dir().filePath(".luna-report-XXXXXX"));
            if (!file.open() || file.write(output) != output.size() || !file.flush() || !file.rename(destination))
                return {{"error", "save"}};
            file.setAutoRemove(false);
        }
        QJsonArray signatures;
        for (const auto &item : hits.detections) {
            if (signatures.size() == 25) break;
            const auto label = detectionLabel(item.threat);
            if (!signatures.contains(label)) signatures.append(label);
        }
        return {{"detections", hits.detections.size()}, {"infected", scan.exitCode() == 1},
                {"signatures", signatures}, {"report", QString::fromUtf8(output)}};
    }
    const auto report = QtConcurrent::run(collect, true).result();
    if (operation == "clamav.status") {
        QJsonObject services;
        const QStringList labels{"unknown", "missing", "stopped", "starting", "running", "failed"};
        for (const auto &unit : {daemonUnit, scannerUnit, updaterUnit, timerUnit, onceUnit}) {
            services.insert(unit, QJsonObject{{"state", labels.value(int(report.state(unit)))},
                                               {"startup", report.startup.value(unit)}});
        }
        return {{"services", services}, {"installed", report.installed}, {"version", report.version}, {"database", report.databaseVersion},
                {"paths", QJsonArray::fromStringList(report.paths)}, {"log", report.journal},
                {"partial", report.partial}, {"detections", report.history.detections.size()},
                {"readable", report.readable}, {"protection", labels.value(int(report.protection()))},
                {"recent", report.history.recentDetections(QDateTime::currentDateTime())},
                {"updated", report.history.updated.toString(Qt::ISODate)}};
    }
    QJsonArray items;
    const auto view = args.value("view").toString();
    const auto quarantine = isolatedItems();
    QList<Detection> detections;
    if (view == "quarantine") detections = quarantine;
    else if (view == "pending" || view == "handled") detections = report.history.filtered(view == "handled");
    else if (view.isEmpty()) detections = report.history.detections;
    else return {{"error", "invalid"}};
    QSet<QString> quarantined;
    for (const auto &item : quarantine) {
        quarantined.insert(item.key());
        if (view.isEmpty() && !detections.contains(item)) detections.append(item);
    }
    for (const auto &item : std::as_const(detections)) {
        const auto status = quarantined.contains(item.key()) ? QString("quarantine") : report.history.handled.value(item.key());
        if (operation == "clamav.handle" && args.value("id").toString() == item.key()) {
            const auto action = args.value("operation").toString();
            const bool isolated = status == "quarantine";
            const bool allowed = isolated ? action == "restore" || action == "delete"
                : status == "dismiss" ? action == "reopen"
                : status.isEmpty() && (action == "dismiss" || action == "quarantine" || action == "delete");
            if (!allowed) return {{"error", "conflict"}};
            const auto error = handle(item, action, isolated);
            if (!error.isEmpty()) return {{"error", "failed"}, {"detail", error}};
            return {{"completed", action}};
        }
        items.append(QJsonObject{{"id", item.key()}, {"path", item.path}, {"threat", item.threat},
                                 {"sample", quarantined.contains(item.key()) ? dataDirectory() + "/" + item.key() + "/file" : item.path},
                                 {"status", status}, {"time", item.time.toString(Qt::ISODate)}});
    }
    if (operation != "clamav.history") return {{"error", "unknown"}};
    return {{"items", items}};
}

int printStatus() {
    const auto report = QtConcurrent::run(collect, false).result();
    QString status = "unknown";
    switch (report.protection()) {
    case State::Missing: status = "missing"; break;
    case State::Stopped: status = "inactive"; break;
    case State::Running: status = report.readable ? "running" : "unknown"; break;
    default: break;
    }
    const QJsonObject summary{{"status", status},
                              {"detections", report.history.recentDetections(QDateTime::currentDateTime())}};
    puts(QJsonDocument(summary).toJson(QJsonDocument::Compact).constData());
    return 0;
}

int run() {
    QApplication::setDesktopFileName("luna-clamav");
    QApplication::setApplicationDisplayName(QObject::tr("ClamAV Control Panel"));
    QApplication::setWindowIcon(art("clamav"));
    if (!requireComponent(nullptr, Component::ClamAV))
        return 0;
    Panel window;
    const QString service = "org.alextjy.LunaClamAV";
    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        bus.registerObject("/", &window, QDBusConnection::ExportScriptableSlots);
        if (!bus.registerService(service)) {
            const auto message = QDBusMessage::createMethodCall(service, "/", service, "present");
            return bus.call(message).type() == QDBusMessage::ErrorMessage ? 1 : 0;
        }
    }
    window.present();
    return QApplication::exec();
}
}

#include "clamav.moc"
