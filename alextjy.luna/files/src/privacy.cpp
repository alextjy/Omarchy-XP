#include "privacy.h"
#include "components.h"
#include "explorer.h"
#include "language.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QResizeEvent>

namespace Privacy {

bool isVaultFolder(const QString &path) {
    return QFileInfo(path).isDir() && !Cryptomator::vaultFile(path).isEmpty();
}

std::optional<Action> openFile(const QString &path) {
    const QFileInfo file(path);
    if (path.isEmpty() || !file.isFile())
        return {};
    if (Age::encryptedSuffix(path))
        return Age::Action::Decrypt;
    if (Cryptomator::markers.contains(file.fileName()) && !file.isSymLink())
        return Cryptomator::Action::Open;
    if (VeraCrypt::isContainer(path))
        return VeraCrypt::Action::Open;
    return {};
}

namespace {
class Panel final : public QDialog {
public:
    Panel(QWidget *parent, const QString &folder, const QStringList &paths)
        : QDialog(parent), folder(folder), paths(paths) {
        setObjectName("privacyPanel");
        setWindowTitle(tr("Encryption and Privacy"));
        setWindowIcon(art("lock"));
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        auto *header = new QWidget;
        header->setObjectName("privacyHeader");
        header->setStyleSheet(R"(
            #privacyHeader { background: qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 white,stop:0.6 white,stop:1 #d6e7ff);
                             border-bottom: 1px solid #7ba2e7; }
            QLabel { color: #003399; font-weight: bold; }
        )");
        auto *context = new QHBoxLayout(header);
        context->setContentsMargins(14, 10, 14, 10);
        auto *lock = new QLabel;
        lock->setPixmap(windowIcon().pixmap(24));
        context->addWidget(lock);
        auto *selection = new QLabel;
        selection->setTextFormat(Qt::PlainText);
        selection->setWordWrap(true);
        selection->setMinimumWidth(0);
        selection->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        if (paths.isEmpty())
            selection->setText(tr("Choose what to protect"));
        else if (paths.size() == 1)
            selection->setText(tr("Selected item: %1").arg(QFileInfo(paths.first()).fileName()));
        else
            selection->setText(itemCount(paths.size()));
        context->addWidget(selection, 1);
        layout->addWidget(header);

        auto *content = new QWidget;
        content->setObjectName("privacyTools");
        content->setStyleSheet(R"(
            #privacyTools { background: white; }
            QLabel { color: #454545; }
            QLabel[heading="true"] { color: #003399; font-weight: bold; }
            QFrame[divider="true"] { background: #d6e2f6; }
        )");
        tools = new QVBoxLayout(content);
        tools->setContentsMargins(16, 9, 16, 9);
        const auto path = paths.size() == 1 ? paths.first() : QString();
        addTool(Component::Age, "file", tr("Files (age)"), Age::Action::Panel,
                {tr("Encrypt…"), Age::Action::Encrypt}, {tr("Decrypt…"), Age::Action::Decrypt},
                Age::encryptedSelection(paths));
        addTool(Component::CryptomatorCli, "cryptomator", tr("Vaults (Cryptomator)"), Cryptomator::Action::Panel,
                paths.isEmpty() ? Choice{tr("New vault…"), Cryptomator::Action::Create}
                                : Choice{tr("Add to vault…"), Cryptomator::Action::Add},
                {tr("Unlock…"), Cryptomator::Action::Open}, !Cryptomator::vaultFile(path).isEmpty());
        addTool(Component::VeraCrypt, "veracrypt", tr("Volumes (VeraCrypt)"), VeraCrypt::Action::Panel,
                paths.isEmpty() ? Choice{tr("New volume…"), VeraCrypt::Action::Create}
                                : Choice{tr("Add to volume…"), VeraCrypt::Action::Add},
                {tr("Mount…"), VeraCrypt::Action::Open}, VeraCrypt::isContainer(path) && QFileInfo(path).isFile());
        int width = 0;
        for (auto *button : primaryButtons)
            width = std::max(width, button->sizeHint().width());
        for (auto *button : primaryButtons)
            button->setMinimumWidth(width);
        layout->addWidget(scrollPage(content), 1);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
        buttons->button(QDialogButtonBox::Close)->setText(tr("&Close"));
        buttons->setContentsMargins(10, 8, 10, 8);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(buttons);
        resizeForScreen(this, {590, 315});
    }

    Files::MountedDestination target;

private:
    const QString folder;
    const QStringList paths;
    QVBoxLayout *tools;
    QList<QBoxLayout *> rows;
    QList<QPushButton *> primaryButtons;

    void resizeEvent(QResizeEvent *event) override {
        QDialog::resizeEvent(event);
        const bool compact = event->size().width() < (paths.isEmpty() ? 500 : 395);
        for (auto *row : rows)
            row->setDirection(compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    }

    struct Choice {
        QString label;
        Action action;
    };

    void addTool(Component component, const QString &icon, const QString &title, Action panel,
                 const Choice &protect, const Choice &open, bool encrypted) {
        if (!rows.isEmpty()) {
            auto *line = new QFrame;
            line->setFixedHeight(1);
            line->setProperty("divider", true);
            tools->addWidget(line);
        }
        auto *row = new QHBoxLayout;
        row->setSpacing(10);
        rows.append(row);
        tools->addLayout(row, 1);
        auto *identity = new QHBoxLayout;
        auto *image = new QLabel;
        image->setPixmap(art(icon).pixmap(32));
        identity->addWidget(image);
        auto *info = new QVBoxLayout;
        info->setSpacing(3);
        auto *name = new QLabel(title);
        name->setProperty("heading", true);
        name->setWordWrap(true);
        info->addWidget(name);
        auto *status = new QLabel;
        status->setWordWrap(true);
        const auto refresh = [component, status] {
            status->setText(componentExecutable(component).isEmpty() ? tr("Install on first use") : tr("Ready to use"));
        };
        refresh();
        info->addWidget(status);
        identity->addLayout(info, 1);
        row->addLayout(identity, 1);
        auto *controls = new QHBoxLayout;
        controls->setSpacing(10);
        row->addLayout(controls);
        const auto button = [&](const QString &text, Action action) {
            auto *control = new QPushButton(text);
            control->setAccessibleName(title + " " + text);
            control->setAutoDefault(false);
            controls->addWidget(control);
            connect(control, &QPushButton::clicked, this, [this, action, refresh] {
                target = Privacy::show(this, action, folder, paths);
                if (!target.folder.isEmpty())
                    accept();
                else
                    refresh();
            });
            return control;
        };
        const auto &choice = encrypted ? open : protect;
        primaryButtons.append(button(choice.label, choice.action));
        if (paths.isEmpty())
            button(open.label, open.action);
        button(tr("Manage…"), panel);
    }
};
}

Files::MountedDestination show(QWidget *parent, Action action, const QString &folder, const QStringList &paths) {
    if (auto *age = std::get_if<Age::Action>(&action)) {
        Age::show(parent, *age, folder, paths);
        return {};
    }
    if (auto *vault = std::get_if<Cryptomator::Action>(&action)) {
        if (*vault == Cryptomator::Action::Desktop && paths.size() != 1)
            return Cryptomator::show(parent, *vault, folder);
        return Cryptomator::show(parent, *vault, folder, paths);
    }
    if (auto *volume = std::get_if<VeraCrypt::Action>(&action)) {
        if (*volume == VeraCrypt::Action::Panel && (paths.size() != 1 || !VeraCrypt::isContainer(paths.first())))
            return VeraCrypt::show(parent, *volume, folder);
        return VeraCrypt::show(parent, *volume, folder, paths);
    }
    Panel panel(parent, folder, paths);
    return panel.exec() == QDialog::Accepted ? panel.target : Files::MountedDestination{};
}
}

void Explorer::buildPrivacyMenu(QMenu *tools) {
    const auto selection = [this] { return current.folder() ? selectedPaths() : QStringList{}; };
    privacy = command(tr("Encryption and Privacy"), "lock", {}, [this, selection] {
        managePrivacy({}, selection());
    });
    privacyMenu = tools->addMenu(privacy->icon(), privacy->text());
    privacyMenu->setObjectName("privacyMenu");
    privacyMenu->addAction(art("lock"), tr("Encryption Control Panel"), privacy, &QAction::trigger);
    privacyMenu->addSeparator();
    privacySelection = new QActionGroup(this);
    privacySelection->setExclusive(false);
    privacyFile = new QActionGroup(this);
    privacyFile->setExclusive(false);
    const auto add = [this](QMenu *menu, const QString &label, const QString &icon,
                            Privacy::Action action, QActionGroup *group = nullptr) {
        auto *item = menu->addAction(art(icon), label, this, [this, action, group] {
            managePrivacy(action, group ? selectedPaths() : QStringList());
        });
        if (group)
            group->addAction(item);
        return item;
    };

    auto *age = privacyMenu->addMenu(art("file"), tr("Files (age)"));
    age->setObjectName("ageMenu");
    age->addAction(art("settings"), tr("age Control Panel"), this, [this, selection] {
        managePrivacy(Age::Action::Panel, selection());
    });
    add(age, tr("Encrypt with age…"), "lock", Age::Action::Encrypt, privacySelection);
    add(age, tr("Decrypt with age…"), "opened", Age::Action::Decrypt, privacyFile);
    add(age, tr("Inspect encrypted file…"), "properties", Age::Action::Inspect, privacyFile);
    age->addSeparator();
    add(age, tr("Manage age keys…"), "settings", Age::Action::Keygen);

    auto *vault = privacyMenu->addMenu(art("cryptomator"), tr("Vaults (Cryptomator)"));
    vault->setObjectName("vaultMenu");
    vault->addAction(art("settings"), tr("Cryptomator Control Panel"), this, [this, selection] {
        managePrivacy(Cryptomator::Action::Panel, selection());
    });
    newMenu->addAction(add(vault, tr("Cryptomator vault…"), "newfolder", Cryptomator::Action::Create));
    openVault = vault->addAction(art("opened"), tr("Unlock and open vault…"), this, [this] {
        managePrivacy(Cryptomator::Action::Open, selectedPaths());
    });
    vault->addSeparator();
    add(vault, tr("Add to new vault…"), "add", Cryptomator::Action::Create, privacySelection);
    add(vault, tr("Add to existing vault…"), "copyto", Cryptomator::Action::Add, privacySelection);
    vault->addSeparator();
    vault->addAction(art("cryptomator"), tr("Open Cryptomator…"), this, [this, selection] {
        managePrivacy(Cryptomator::Action::Desktop, selection());
    });

    auto *volume = privacyMenu->addMenu(art("veracrypt"), tr("Volumes (VeraCrypt)"));
    volume->setObjectName("volumeMenu");
    volume->addAction(art("settings"), tr("VeraCrypt Control Panel"), this, [this, selection] {
        managePrivacy(VeraCrypt::Action::Panel, selection());
    });
    newMenu->addAction(add(volume, tr("VeraCrypt volume…"), "veracrypt", VeraCrypt::Action::Create));
    openVolume = volume->addAction(art("opened"), tr("Mount and open with VeraCrypt…"), this, [this] {
        managePrivacy(VeraCrypt::Action::Open, selectedPaths());
    });
    volume->addSeparator();
    add(volume, tr("Add to new encrypted volume…"), "add", VeraCrypt::Action::Create, privacySelection);
    add(volume, tr("Add to existing encrypted volume…"), "copyto", VeraCrypt::Action::Add, privacySelection);
}
