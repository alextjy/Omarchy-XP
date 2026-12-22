#include "updates.h"
#include "package_browser.h"
#include "skin.h"
#include "terminal.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDateTime>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QShortcut>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QUuid>
#include <QVBoxLayout>

namespace {
const QString service = "org.alextjy.LunaUpdates";

QString reportPath() {
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/alextjy.luna-updates.json";
}

bool validReport(const QJsonObject &report) {
    for (const auto &source : packageSources) {
        if (!corePackageSources.contains(source) && !report.contains(source))
            continue;
        const auto group = report.value(source).toObject();
        if (!group.value("error").isString() || !group.value("items").isArray())
            return false;
        for (const auto &item : group.value("items").toArray()) {
            const auto row = item.toArray();
            if (row.size() != 3 || !row[0].isString() || !row[1].isString() || !row[2].isString())
                return false;
        }
    }
    return true;
}

bool barActive() {
    QFile config(QDir::homePath() + "/.config/omarchy/shell.json");
    return config.open(QIODevice::ReadOnly) &&
           QJsonDocument::fromJson(config.readAll()).object().contains("alextjy.luna");
}

class UpdateWindow final : public QWidget {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.alextjy.LunaUpdates")
public:
    UpdateWindow() {
        setWindowTitle(tr("Omarchy XP Package Manager"));
        QApplication::setApplicationDisplayName(windowTitle());
        setWindowIcon(art("updates"));
        setMinimumSize(480, 270);
        resizeForScreen(this, {940, 620});
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);

        auto *banner = new QFrame;
        banner->setObjectName("banner");
        banner->setStyleSheet(R"(
            QFrame#banner { background: qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 white,stop:0.65 white,stop:1 #d6e7ff);
                            border-bottom: 1px solid #7ba2e7; }
            QLabel { color: #215dc6; }
            QLabel#headline { color: #003399; font-size: 18px; font-weight: bold; }
        )");
        auto *top = new QHBoxLayout(banner);
        top->setContentsMargins(14, 8, 14, 8);
        top->setSpacing(8);
        top->addWidget(icon);
        auto *titles = new QVBoxLayout;
        titles->setSpacing(3);
        headline->setObjectName("headline");
        headline->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        subtitle->setWordWrap(true);
        titles->addWidget(headline);
        titles->addWidget(subtitle);
        top->addLayout(titles, 1);
        top->addWidget(refresh);
        auto *sources = new QMenu(bySource);
        sources->setToolTipsVisible(true);
        bySource->setMenu(sources);
        connect(sources, &QMenu::aboutToShow, this, [this, sources] {
            sources->clear();
            for (const auto &source : std::as_const(pending)) {
                const int size = report.value(source).toObject().value("items").toArray().size();
                auto *action = sources->addAction(browser->sourceIcon(source), tr("Update %1 (%2)").arg(sourceTitle(source)).arg(size),
                                                  this, [this, source] { install(source); });
                if (source == "Pacman" || (source == "Omarchy" && !devCheckoutOnly()))
                    action->setToolTip(tr("Pacman upgrades all repository packages together, including Omarchy."));
            }
        });
        top->addWidget(bySource);
        all->setIcon(art("updates"));
        top->addWidget(all);
        layout->addWidget(banner);

        pages->addWidget(browser);
        layout->addWidget(pages, 1);

        auto *bottom = new QFrame;
        bottom->setObjectName("bottom");
        bottom->setStyleSheet("QFrame#bottom { background: #ffffe1; border-top: 1px solid #aca899; }");
        auto *footer = new QHBoxLayout(bottom);
        footer->setContentsMargins(12, 6, 12, 6);
        footer->setSpacing(8);
        auto *info = new QLabel;
        info->setPixmap(art("info").pixmap(16));
        footer->addWidget(info);
        hint->setWordWrap(true);
        hint->setMinimumWidth(110);
        footer->addWidget(hint, 1);
        footer->addWidget(issues);
        footer->addWidget(transcript);
        footer->addWidget(toggle);
        footer->addWidget(dismiss);
        layout->addWidget(bottom);
        for (auto *label : {headline, subtitle, hint})
            label->setTextFormat(Qt::PlainText);

        connect(issues, &QPushButton::clicked, this, [this] {
            QMessageBox message(QMessageBox::Warning, tr("Errors"), {}, QMessageBox::Ok, this);
            message.setTextFormat(Qt::PlainText);
            message.setText(browser->issues().join("\n\n"));
            message.exec();
        });
        connect(browser, &PackageBrowser::packageRequested, this, &UpdateWindow::run);
        connect(browser, &PackageBrowser::statusChanged, this, [this] {
            controls();
            quitWhenIdle();
        });
        connect(refresh, &QPushButton::clicked, this, [this] {
            browser->refresh();
            check();
        });
        connect(new QShortcut(QKeySequence::Refresh, this), &QShortcut::activated, refresh, &QPushButton::click);
        connect(all, &QPushButton::clicked, this, [this] { install("all"); });
        connect(dismiss, &QPushButton::clicked, this, &QWidget::close);
        connect(toggle, &QPushButton::clicked, this, [this] {
            if (pages->currentWidget() == browser)
                pages->setCurrentWidget(terminal);
            else
                pages->setCurrentWidget(browser);
            controls();
        });
        connect(transcript, &QPushButton::clicked, this, [this] {
            if (pages->currentWidget() == history) {
                pages->setCurrentWidget(terminal);
                terminal->setFocus();
            } else {
                pages->setCurrentWidget(history);
                history->setFocus();
            }
            controls();
        });
        connect(&checker, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            checked(code == 0 && status == QProcess::NormalExit);
        });
        connect(&checker, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                checked(false);
        });

        QFile file(reportPath());
        if (file.open(QIODevice::ReadOnly) && file.size() <= 4000000)
            report = QJsonDocument::fromJson(file.readAll()).object();
        if (lastCheck() <= 0 || lastCheck() > QDateTime::currentMSecsSinceEpoch() || !validReport(report))
            report = {};
        populate();
    }

    ~UpdateWindow() override {
        // A session shutdown can skip closeEvent. QProcess may emit finished
        // during destruction, after the report and other members are gone.
        checker.disconnect(this);
    }

public slots:
    Q_SCRIPTABLE void present() {
        if (isMinimized())
            showNormal();
        show();
        raise();
        activateWindow();
        if (!opened) {
            opened = true;
            browser->refresh();
        }
        if (report.isEmpty() || QDateTime::currentMSecsSinceEpoch() - lastCheck() > 300000)
            check();
    }

    Q_SCRIPTABLE void check() {
        startCheck(false);
    }

    Q_SCRIPTABLE void scheduledCheck() {
        startCheck(barActive());
    }

    Q_SCRIPTABLE QByteArray terminalRequest(const QString &instance, const QString &operation,
                                            const QByteArray &payload) {
        if (instance.isEmpty() || instance != qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE"))
            return R"({"error":"session"})";
        if (!installing)
            return R"({"error":"unavailable"})";
        if (operation == "packages.terminal") {
            QTextCursor cursor(history->document());
            cursor.movePosition(QTextCursor::End);
            cursor.setPosition(qMax(0, cursor.position() - 8192), QTextCursor::KeepAnchor);
            const QJsonObject state{{"revision", revision}, {"output", cursor.selection().toPlainText()}};
            return QJsonDocument(state).toJson(QJsonDocument::Compact);
        }
        const auto args = QJsonDocument::fromJson(payload).object();
        if (operation != "packages.input" || !args.value("confirm").toBool())
            return R"({"error":"permission"})";
        if (args.value("revision").toString() != revision)
            return R"({"error":"conflict"})";
        const auto bytes = args.value("text").toString().toUtf8();
        if (bytes.isEmpty() || bytes.size() > 4096 || bytes.contains('\0'))
            return R"({"error":"invalid"})";
        if (!terminal->writeInput(bytes))
            return R"({"error":"failed"})";
        return R"({"sent":true})";
    }

private:
    void startCheck(bool automatic) {
        if (installing || checking())
            return;
        checkState = CheckState::Running;
        controls();
        QStringList args{"-B", packageHelper("updates.py")};
        if (automatic)
            args << "--auto-update-appimages";
        checker.start("python3", args, QIODevice::ReadOnly);
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        fitBanner();
    }

    void changeEvent(QEvent *event) override {
        QWidget::changeEvent(event);
        if (event->type() == QEvent::ActivationChange && isActiveWindow() && installing &&
            pages->currentWidget() == terminal)
            terminal->setFocus();
    }

    void closeEvent(QCloseEvent *event) override {
        if (installing) {
            event->ignore();
            terminal->setFocus();
            showMinimized();
        } else if (idle()) {
            QApplication::quit();
        }
    }

private:
    // Install and remove commands can overlap a check. Only the last of
    // the two completions can start a fresh check against the new inventory.
    enum class CheckState { Idle, Running, Superseded, Failed };

    bool checking() const {
        return checkState == CheckState::Running || checkState == CheckState::Superseded;
    }

    bool idle() const {
        return !installing && !checking() && !browser->loading();
    }

    bool canUpdate() const {
        return idle() && checkState == CheckState::Idle;
    }

    void fitBanner() {
        const bool compact = height() < 400;
        icon->setVisible(width() >= 540);
        icon->setPixmap(art("updates").pixmap(compact ? 24 : 40));
        headline->setVisible(!compact || pages->currentWidget() != browser);
    }

    qint64 lastCheck() const { return report.value("checkedAt").toInteger(); }

    bool devCheckoutOnly() const {
        const auto items = report.value("Omarchy").toObject().value("items").toArray();
        return items.size() == 1 && items.first().toArray().first().toString() == "omarchy-dev-checkout";
    }

    void quitWhenIdle() {
        if (!isVisible() && idle())
            QApplication::quit();
    }

    void checked(bool success) {
        const auto output = checker.readAllStandardOutput();
        if (checkState == CheckState::Superseded) {
            checkState = CheckState::Idle;
            check();
            return;
        }
        auto result = QJsonDocument::fromJson(output).object();
        if (success && validReport(result)) {
            result.insert("checkedAt", QDateTime::currentMSecsSinceEpoch());
            report = result;
            checkState = CheckState::Idle;
        } else {
            checkState = CheckState::Failed;
        }
        // An in-flight check can outlive the theme-set hook that removed the bar.
        if (checkState == CheckState::Idle && barActive()) {
            QSaveFile file(reportPath());
            const auto bytes = QJsonDocument(report).toJson(QJsonDocument::Compact);
            if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
                checkState = CheckState::Failed;
        }
        if (opened && !result["AppImage"].toObject()["updated"].toArray().isEmpty())
            browser->refresh();
        populate();
        quitWhenIdle();
    }

    void populate() {
        count = 0;
        pending.clear();
        errors.clear();
        for (const auto &source : packageSources) {
            const auto group = report.value(source).toObject();
            const auto items = group["items"].toArray();
            count += items.size();
            if (!items.isEmpty())
                pending << source;
            if (!group["error"].toString().isEmpty())
                errors << sourceTitle(source);
        }
        browser->setReport(report);
        controls();
    }

    void controls() {
        const bool output = pages->currentWidget() != browser;
        const bool reading = history && pages->currentWidget() == history;
        issues->setVisible(!output && !browser->issues().isEmpty());
        issues->setToolTip(Qt::convertFromPlainText(browser->issues().join("\n")));
        transcript->setVisible(output);
        transcript->setText(reading ? tr("Interactive terminal") : tr("Full output"));
        const bool updatesEnabled = canUpdate();
        browser->enableUpdates(updatesEnabled);
        refresh->setEnabled(idle());
        toggle->setVisible(terminal && !installing);
        toggle->setText(output ? tr("Back to list") : tr("View output"));
        all->setVisible(!output);
        all->setEnabled(updatesEnabled && count > 0);
        bySource->setVisible(!output);
        bySource->setEnabled(all->isEnabled());
        dismiss->setText(installing ? tr("Minimize") : tr("&Close"));
        headline->setText(output ? outcome : tr("Package Manager"));
        headline->setToolTip(Qt::convertFromPlainText(headline->text()));
        fitBanner();
        QStringList status;
        if (!output)
            status << tr("%1 installed").arg(browser->installedCount());
        if (installing && reading)
            status << tr("Switch to the interactive terminal to respond to prompts.");
        else if (installing)
            status << tr("Type directly in the terminal when prompted.") << tr("Paste") + " Ctrl+Shift+V";
        else if (checking())
            status << tr("Checking for updates…");
        else if (checkState == CheckState::Failed)
            status << tr("Could not refresh the update list. Try again.");
        else if (!report.isEmpty()) {
            if (count)
                status << (count == 1 ? tr("1 update available") : tr("%1 updates available").arg(count));
            else if (errors.isEmpty())
                status << tr("Your system is up to date");
            if (!errors.isEmpty())
                status << tr("Update check incomplete");
            const auto time = QDateTime::fromMSecsSinceEpoch(lastCheck()).time();
            status << tr("Last checked %1").arg(QLocale().toString(time, QLocale::ShortFormat));
        }
        subtitle->setText(status.join("   ·   "));

        if (reading)
            hint->setText(tr("Select text to copy it with Ctrl+C."));
        else if (installing)
            hint->setText(tr("You can minimize this window while the command runs."));
        else if (output)
            hint->setText(tr("Scroll up to review the command output."));
        else
            hint->setText(browser->summary());
    }

    void install(const QString &source) {
        if (!canUpdate() || pending.isEmpty() || (source != "all" && !pending.contains(source)))
            return;
        QStringList args;
        if (source == "all")
            args << "all";
        const auto selection = source == "all" ? pending : QStringList{source};
        for (const auto &name : selection) {
            if (name != "AppImage")
                args << (name == "Omarchy" && devCheckoutOnly() ? "dev-only" : name);
        }
        if (selection.contains("AppImage")) {
            args << "package" << "update";
            const auto items = report["AppImage"].toObject()["items"].toArray();
            for (const auto &item : items) {
                const auto row = item.toArray();
                args << "AppImage" << row[0].toString() << row[1].toString() << row[2].toString();
            }
        }
        run(args, source == "all" ? tr("Installing all updates…") : tr("Updating %1…").arg(sourceTitle(source)));
    }

    void run(const QStringList &args, const QString &title) {
        if (installing || browser->loading())
            return;
        if (checking())
            checkState = CheckState::Superseded;
        delete history;
        delete terminal;
        terminal = new UpdateTerminal;
        terminal->setAccessibleName(tr("Interactive terminal"));
        // Invalidate delayed replies on new output, local typing and command changes.
        const auto advance = [this] { revision = QUuid::createUuid().toString(QUuid::WithoutBraces); };
        advance();
        connect(terminal, &UpdateTerminal::output, this, advance);
        connect(terminal, &UpdateTerminal::inputSent, this, advance);
        history = new TerminalOutput(terminal);
        pages->addWidget(terminal);
        pages->addWidget(history);
        pages->setCurrentWidget(terminal);
        installing = true;
        outcome = title;
        controls();
        connect(terminal, &UpdateTerminal::completed, this, [this](int code) {
            installing = false;
            outcome = code == 0 ? tr("Command finished") : tr("Command failed (exit code %1)").arg(code);
            browser->refresh();
            check();
            controls();
        });
        terminal->run("bash", QStringList{packageHelper("update")} + args);
    }

    QLabel *icon = new QLabel;
    QLabel *headline = new QLabel;
    QLabel *subtitle = new QLabel;
    QLabel *hint = new QLabel;
    QPushButton *refresh = new QPushButton(tr("Refresh"));
    QPushButton *issues = new QPushButton(tr("Errors"));
    QPushButton *bySource = new QPushButton(tr("Update by source") + "  ▾");
    QPushButton *toggle = new QPushButton;
    QPushButton *transcript = new QPushButton;
    QPushButton *all = new QPushButton(tr("Update all"));
    QPushButton *dismiss = new QPushButton;
    QStackedWidget *pages = new QStackedWidget;
    PackageBrowser *browser = new PackageBrowser;
    bool opened = false;
    UpdateTerminal *terminal = nullptr;
    QString revision;
    TerminalOutput *history = nullptr;
    QProcess checker;
    QJsonObject report;
    QStringList pending;
    QStringList errors;
    QString outcome;
    int count = 0;
    CheckState checkState = CheckState::Idle;
    bool installing = false;
};
}

QJsonObject packageTerminalControl(const QString &operation, const QJsonObject &args) {
    auto message = QDBusMessage::createMethodCall(service, "/", service, "terminalRequest");
    message << qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE") << operation
            << QJsonDocument(args).toJson(QJsonDocument::Compact);
    const QDBusReply<QByteArray> reply = QDBusConnection::sessionBus().call(message, QDBus::Block, 5000);
    if (!reply.isValid())
        return {{"error", "unavailable"}};
    return QJsonDocument::fromJson(reply.value()).object();
}

int runUpdates(bool showWindow, bool autoUpdateAppImages) {
    // Reuse a check already in flight, including across Omarchy Shell restarts.
    QApplication::setQuitOnLastWindowClosed(false);
    QApplication::setDesktopFileName("luna-updates");
    auto bus = QDBusConnection::sessionBus();
    UpdateWindow window;
    if (bus.isConnected()) {
        bus.registerObject("/", &window, QDBusConnection::ExportScriptableSlots);
        if (!bus.registerService(service)) {
            const auto method = showWindow ? "present" : autoUpdateAppImages ? "scheduledCheck" : "check";
            const auto message = QDBusMessage::createMethodCall(service, "/", service, method);
            return bus.call(message).type() == QDBusMessage::ErrorMessage ? 1 : 0;
        }
    }
    if (showWindow)
        window.present();
    else if (autoUpdateAppImages)
        window.scheduledCheck();
    else
        window.check();
    return QApplication::exec();
}

#include "updates.moc"
