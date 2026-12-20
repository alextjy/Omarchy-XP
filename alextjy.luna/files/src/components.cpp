#include "components.h"
#include "skin.h"
#include "terminal.h"

#include <QDir>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

namespace {
QString componentName(Component component) {
    switch (component) {
    case Component::ClamAV: return "ClamAV";
    case Component::Syncthing: return "Syncthing";
    case Component::Mole: return "Mole";
    case Component::VeraCrypt: return "VeraCrypt";
    }
    Q_UNREACHABLE();
}

class Installation final : public QDialog {
public:
    Installation(QWidget *parent, Component component) : QDialog(parent) {
        const auto name = componentName(component);
        setWindowTitle(tr("Install %1").arg(name));
        resizeForScreen(this, {650, 370});
        auto *layout = new QVBoxLayout(this);
        auto *status = new QLabel(tr("Installing %1…").arg(name));
        auto *terminal = new UpdateTerminal;
        auto *close = new QPushButton(tr("&Close"));
        close->setEnabled(false);
        layout->addWidget(status);
        layout->addWidget(terminal);
        layout->addWidget(close, 0, Qt::AlignRight);
        connect(close, &QPushButton::clicked, this, &QDialog::reject);
        connect(terminal, &UpdateTerminal::completed, this, [=, this](int code) {
            running = false;
            if (code == 0 && !componentExecutable(component).isEmpty()) {
                accept();
                return;
            }
            status->setText(tr("Could not install %1.").arg(name));
            close->setEnabled(true);
            close->setFocus();
        });
        QTimer::singleShot(0, terminal, [terminal, name] {
            const auto helper = QDir::home().filePath(".config/omarchy/themes/omarchy-xp/luna");
            terminal->run("python3", {"-B", helper, "component", name.toLower()});
        });
    }

    void reject() override {
        if (!running)
            QDialog::reject();
    }

private:
    bool running = true;
};
}

QString componentExecutable(Component component) {
    if (component == Component::Mole) {
        auto paths = qEnvironmentVariable("PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts);
        paths << QDir::home().filePath(".local/bin") << QDir::home().filePath(".local/state/omarchy/luna-mole");
        for (const auto *name : {"mole", "mo"}) {
            const auto path = QStandardPaths::findExecutable(name, paths);
            if (!path.isEmpty())
                return path;
        }
        return {};
    }
    if (component == Component::ClamAV) {
        const auto daemon = QStandardPaths::findExecutable("clamd");
        return daemon.isEmpty() ? QStandardPaths::findExecutable("clamscan") : daemon;
    }
    return QStandardPaths::findExecutable(componentName(component).toLower());
}

bool requireComponent(QWidget *parent, Component component) {
    if (!componentExecutable(component).isEmpty())
        return true;
    const auto name = componentName(component);
    QMessageBox prompt(QMessageBox::Question, QObject::tr("Install %1").arg(name),
                       QObject::tr("%1 is not installed. Install it now?").arg(name),
                       QMessageBox::Yes | QMessageBox::No, parent);
    prompt.setDefaultButton(QMessageBox::No);
    if (prompt.exec() != QMessageBox::Yes)
        return false;
    return Installation(parent, component).exec() == QDialog::Accepted;
}
