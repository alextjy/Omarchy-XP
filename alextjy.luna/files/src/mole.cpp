#include "explorer.h"
#include "components.h"

#include <QDialog>
#include <QDir>
#include <QFontDatabase>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QStringDecoder>

namespace {
void report(QWidget *parent, const QString &program, const QStringList &arguments) {
    auto *window = new QDialog(parent);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setWindowTitle("Mole — mo " + arguments.join(' '));
    window->setWindowIcon(art("settings"));
    resizeForScreen(window, {660, 460});
    auto *layout = new QVBoxLayout(window);
    auto *output = new QPlainTextEdit;
    output->setAccessibleName(window->windowTitle());
    output->setReadOnly(true);
    output->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    output->setMaximumBlockCount(20000);
    layout->addWidget(output);
    auto *bottom = new QHBoxLayout;
    auto *status = new QLabel(QObject::tr("Working…"));
    bottom->addWidget(status, 1);
    auto *close = new QPushButton(QObject::tr("&Close"));
    bottom->addWidget(close);
    layout->addLayout(bottom);
    QObject::connect(close, &QPushButton::clicked, window, &QDialog::close);

    auto *process = new QProcess(window);
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("NO_COLOR", "1");
    process->setProcessEnvironment(environment);
    process->setWorkingDirectory(QDir::homePath());
    process->setProcessChannelMode(QProcess::MergedChannels);
    QObject::connect(process, &QProcess::readyRead, output,
                     [process, output, decode = QStringDecoder(QStringDecoder::System)]() mutable {
        QTextCursor cursor(output->document());
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(decode(process->readAll()));
    });
    QObject::connect(process, &QProcess::errorOccurred, status, [process, status] {
        status->setText(process->errorString());
    });
    QObject::connect(process, &QProcess::finished, status, [status](int exitCode, QProcess::ExitStatus state) {
        status->setText(state == QProcess::NormalExit && exitCode == 0
            ? QObject::tr("Finished") : QObject::tr("Mole exited with code %1.").arg(exitCode));
    });
    QObject::connect(window, &QDialog::finished, process, [process] {
        if (process->state() != QProcess::NotRunning)
            process->kill();
    });
    window->show();
    process->start(program, arguments, QIODevice::ReadOnly);
}
}

QAction *Explorer::moleMenuEntry() const {
    return componentExecutable(Component::Mole).isEmpty() ? mole : moleMenu->menuAction();
}

QMenu *Explorer::buildMoleMenu() {
    auto *menu = new QMenu("Mole", this);
    menu->setIcon(art("settings"));
    auto add = [this, menu](const QString &title, const QStringList &args) {
        const auto command = QStringList{"mo"} + args;
        auto *action = menu->addAction(title + "\t" + command.join(' '));
        action->setData(args);
        connect(action, &QAction::triggered, this, [this, args] {
            if (!requireComponent(this, Component::Mole))
                return;
            const auto program = componentExecutable(Component::Mole);
            const bool preview = args.contains("--dry-run") && args.first() != "uninstall";
            if (preview || args == QStringList{"history"} || args == QStringList{"--version"}) {
                report(this, program, args);
                return;
            }

            auto arguments = args;
            if (args.value(0) == "analyze") {
                const auto folder = analysisPath();
                if (folder.isEmpty())
                    return;
                arguments << folder;
            }
            // These two commands apply changes immediately, before a TUI can ask.
            const bool clean = args == QStringList{"clean"};
            const bool optimize = args == QStringList{"optimize"};
            if (clean || optimize) {
                const auto question = clean ? tr("Run mo clean to remove caches and empty the Recycle Bin?")
                                            : tr("Run mo optimize to refresh caches and optimize browser databases?");
                if (QMessageBox::question(this, "Mole", question, QMessageBox::Yes | QMessageBox::No,
                                          QMessageBox::No) != QMessageBox::Yes)
                    return;
            }
            // Pass the directory as a separate argument, even for quotes or newlines.
            QStringList terminal;
            if (clean || optimize || args.contains("--list") || args.value(0) == "purge")
                terminal << "--hold";
            terminal << "-e" << program << arguments;
            if (!QProcess::startDetached("xdg-terminal-exec", terminal, QDir::homePath()))
                warning(tr("Cannot open the default terminal for Mole."));
        });
    };
    add(tr("Analyze this folder"), {"analyze"});
    add(tr("System monitor"), {"status"});
    add(tr("Operation history"), {"history"});
    menu->addSeparator();
    add(tr("Preview cleanup"), {"clean", "--dry-run"});
    add(tr("Preview optimization"), {"optimize", "--dry-run"});
    add(tr("Preview project cleanup"), {"purge", "--dry-run"});
    add(tr("Preview application removal"), {"uninstall", "--dry-run"});
    menu->addSeparator();
    add(tr("Clean caches and trash…"), {"clean"});
    add(tr("Optimize system…"), {"optimize"});
    add(tr("Clean project builds…"), {"purge"});
    add(tr("Uninstall applications…"), {"uninstall"});
    menu->addSeparator();
    add(tr("Protected caches"), {"clean", "--whitelist"});
    add(tr("Project folders"), {"purge", "--paths"});
    add(tr("List installed applications"), {"uninstall", "--list"});
    add(tr("Main menu"), {});
    add(tr("Mole version"), {"--version"});
    return menu;
}
