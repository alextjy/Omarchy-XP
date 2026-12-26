#include "diskusage.h"
#include "explorer.h"
#include "treemap.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QInputDialog>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeWidget>
#include <QtTest>
#include <sys/stat.h>
#include <unistd.h>

using namespace DiskUsage;

class StorageTests final : public QObject {
    Q_OBJECT
    QTemporaryDir sandbox;
    QByteArray originalPath = qgetenv("PATH");

    static void save(const QString &path, const QByteArray &content) {
        QVERIFY(QDir().mkpath(QFileInfo(path).path()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }

    static void showTools(Explorer &window) {
        auto *toggle = window.findChild<QToolButton *>("toggleToolbar");
        QVERIFY(toggle && toggle->isVisible());
        if (!toggle->isChecked())
            QTest::mouseClick(toggle, Qt::LeftButton);
        QVERIFY(toggle->isChecked());
    }

    static QToolButton *tool(Explorer &window, const QString &title) {
        for (auto *button : window.findChildren<QToolButton *>())
            if (button->text() == title)
                return button;
        return nullptr;
    }

    static QAction *command(QMenu *menu, const QStringList &args) {
        for (auto *action : menu->actions())
            if (!action->isSeparator() && action->data().toStringList() == args)
                return action;
        return nullptr;
    }

    static void snapshot(QWidget *window, const QString &name) {
        const auto directory = qEnvironmentVariable("LUNA_SCREENSHOTS");
        if (!directory.isEmpty()) {
            QTest::qWait(50);
            QVERIFY(window->grab().save(directory + "/" + name + ".png"));
        }
    }

private slots:
    void initTestCase() {
        QVERIFY(sandbox.isValid());
        qputenv("XDG_DATA_HOME", sandbox.filePath("data").toUtf8());
        qputenv("XDG_CONFIG_HOME", sandbox.filePath("config").toUtf8());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, sandbox.path());
        applySkin();
    }

    void cleanup() {
        qputenv("PATH", originalPath);
    }

    void veraCryptVolumes() {
        const auto listing = VeraCrypt::parseListing(
            "1: '/tmp/test file''s.hc' /dev/mapper/veracrypt1 '/media/a b'\n"
            "2: /tmp/中文.hc /dev/loop3 - \n3: /dev/sdc1  -  - \n", {}, 0);
        QVERIFY(listing.error.isEmpty());
        QCOMPARE(listing.volumes.size(), 3);
        QCOMPARE(listing.volumes.first().path, "/tmp/test file's.hc");
        QCOMPARE(listing.volumes.first().mount, "/media/a b");
        QCOMPARE(listing.volumes.at(1).path, "/tmp/中文.hc");
        QVERIFY(listing.volumes.at(1).mount.isEmpty());
        QVERIFY(listing.volumes.last().device.isEmpty());
        QVERIFY(VeraCrypt::parseListing({}, "Error: No volumes mounted.\n", 1).error.isEmpty());
        QVERIFY(!VeraCrypt::parseListing({}, "Volume discovery failed", 1).error.isEmpty());
        const QByteArray row = "1: /data/file.hc /dev/mapper/veracrypt1 /media/veracrypt1\n";
        for (const auto &bad : {row + row, row + "invalid", row + "3: /data/file - relative"}) {
            const auto failed = VeraCrypt::parseListing(bad, {}, 0);
            QVERIFY(!failed.error.isEmpty());
            QVERIFY(failed.volumes.isEmpty());
        }
        VeraCrypt::Destination target;
        QVERIFY(!VeraCrypt::checkDestination({1, "/tmp/test.hc", "/dev/mapper/veracrypt1", sandbox.path()},
                                              target).isEmpty());
        QVERIFY(target.folder.isEmpty());
    }

    void pinnedVolumeCopy() {
        const auto source = sandbox.filePath("copy source");
        const auto folder = sandbox.filePath("mounted");
        save(source + "/sample.txt", "contents");
        QVERIFY(QDir().mkdir(folder));
        Files::Change copy{Files::Action::Copy, source, folder + "/copy", Files::identity(source)};
        copy.directory = std::make_shared<Files::CopyDirectory>(folder);
        const auto result = Files::apply({copy});
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
        QCOMPARE(result.created, QStringList{copy.to});
        QCOMPARE(result.undo.first().from, copy.to);
        QVERIFY(!result.undo.first().directory);
        QVERIFY(QFileInfo::exists(copy.to + "/sample.txt"));
        QVERIFY(QFileInfo::exists(source + "/sample.txt"));

        // Reusing the mount path must not redirect a delayed copy.
        QVERIFY(QDir().rename(folder, folder + "-old"));
        QVERIFY(QDir().mkdir(folder));
        QVERIFY(!Files::apply({copy}).error.isEmpty());
        QVERIFY(QDir(folder).isEmpty());
    }

    void privacyActions() {
        const auto dir = sandbox.filePath("privacy");
        const auto file = dir + "/报告 'one'.AGE.txt";
        const auto vault = dir + "/Vacation";
        const auto marker = vault + "/vault.cryptomator";
        save(file, "encrypted");
        save(marker, "vault");
        save(vault + "/masterkey.cryptomator", "masterkey");
        save(dir + "/other.age", "binary");
        QVERIFY(QDir().mkdir(dir + "/folder.age"));
        QCOMPARE(fileEntry(QFileInfo(file)).icon, "age");
        QCOMPARE(fileEntry(QFileInfo(marker)).icon, "cryptomator");
        QVERIFY(Privacy::openFile(file) == Privacy::Action{Age::Action::Decrypt});
        QVERIFY(Privacy::openFile(dir + "/other.age") == Privacy::Action{Age::Action::Decrypt});
        QVERIFY(Privacy::openFile(marker) == Privacy::Action{Cryptomator::Action::Open});
        QVERIFY(Privacy::openFile(vault + "/masterkey.cryptomator") == Privacy::Action{Cryptomator::Action::Open});
        save(vault + "/VAULT.cryptomator", "case-sensitive");
        QVERIFY(!Privacy::openFile(vault + "/VAULT.cryptomator"));
        QVERIFY(!Privacy::openFile(dir + "/folder.age"));
        QVERIFY(!Privacy::openFile(dir + "/missing.age"));
        QVERIFY(Privacy::isVaultFolder(vault));
        QVERIFY(!Privacy::isVaultFolder(dir));

        qputenv("PATH", dir.toUtf8());
        Explorer window(dir);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        showTools(window);
        auto *button = window.findChild<QToolButton *>("privacy");
        auto *menu = window.findChild<QMenu *>("privacyMenu");
        QVERIFY(button && menu && button->menu() == menu);
        window.resize(480, 320);
        QTRY_VERIFY(button->isVisible() && button->parentWidget()->rect().contains(button->geometry()));
        auto *age = menu->findChild<QMenu *>("ageMenu");
        auto *vaults = menu->findChild<QMenu *>("vaultMenu");
        QVERIFY(age && vaults && menu->findChild<QMenu *>("volumeMenu"));
        const auto actionNamed = [](QMenu *menu, const QString &name) -> QAction * {
            for (auto *action : menu->actions())
                if (action->text() == name)
                    return action;
            return nullptr;
        };
        auto *decrypt = actionNamed(age, "Decrypt with age…");
        auto *unlock = actionNamed(vaults, "Unlock and open vault…");
        QVERIFY(decrypt && unlock);
        auto *view = window.findChild<IconView *>();
        auto *catalog = window.findChild<Catalog *>();
        QVERIFY(view && catalog);
        QTRY_COMPARE(catalog->rowCount(), 4);
        const auto center = view->visualRect(catalog->find(file)).center();
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, center);
        QTRY_VERIFY(decrypt->isEnabled());
        QVERIFY(!unlock->isEnabled());

        bool opened = false;
        QTimer::singleShot(0, &window, [&] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            opened = dialog->objectName() == "privacyPanel";
            snapshot(dialog, "privacy");
            dialog->resize(405, 242);
            snapshot(dialog, "privacy-small");
            dialog->reject();
        });
        QTest::mouseClick(button, Qt::LeftButton);
        QVERIFY(opened);

        bool asked = false;
        QTimer::singleShot(0, &window, [&] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (auto *prompt = qobject_cast<QMessageBox *>(dialog))
                asked = prompt->text().contains("age") && prompt->defaultButton() == prompt->button(QMessageBox::No);
            if (dialog)
                dialog->reject();
        });
        QTest::mouseDClick(view->viewport(), Qt::LeftButton, {}, center);
        QVERIFY(asked);
        QCOMPARE(QDir(dir).entryList(QDir::Files).size(), 2);
        const auto vaultCenter = view->visualRect(catalog->find(vault)).center();
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, vaultCenter);
        QTRY_VERIFY(unlock->isEnabled());
        QVERIFY(!decrypt->isEnabled());
        QString selectedVault;
        QTimer::singleShot(0, &window, [&] {
            if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                if (auto *path = dialog->findChild<QLineEdit *>("vaultPath"))
                    selectedVault = path->text();
                dialog->reject();
            }
        });
        QTest::mouseDClick(view->viewport(), Qt::LeftButton, {}, vaultCenter);
        QCOMPARE(selectedVault, vault);
    }

    void volumeActions() {
        const auto dir = sandbox.filePath("volume actions");
        const auto file = dir + "/My 'disk'.HC";
        const auto bin = sandbox.filePath("volume-bin");
        save(file, "container");
        save(bin + "/veracrypt", R"(#!/bin/sh
case "$1" in
    --text)
        echo "Error: No volumes mounted." >&2
        exit 1
        ;;
    --load-preferences)
        printf '%s\n' "$@" > "$0.args"
        ;;
esac
)");
        QVERIFY(QFile::setPermissions(bin + "/veracrypt", QFile::ReadOwner | QFile::ExeOwner));
        qputenv("PATH", bin.toUtf8() + ":" + originalPath);
        Explorer window(dir);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *view = window.findChild<IconView *>();
        auto *catalog = window.findChild<Catalog *>();
        auto *menu = window.findChild<QMenu *>("volumeMenu");
        QVERIFY(view && catalog && menu);
        QTRY_COMPARE(catalog->rowCount(), 1);
        QCOMPARE(catalog->at(0).icon, "veracrypt");
        const auto center = view->visualRect(catalog->find(file)).center();
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, center);
        const auto actions = menu->actions();
        for (const auto *label : {"Add to new encrypted volume…", "Add to existing encrypted volume…"}) {
            const auto entry = std::find_if(actions.cbegin(), actions.cend(), [=](QAction *a) { return a->text() == label; });
            QVERIFY(entry != actions.cend());
            QTRY_VERIFY((*entry)->isEnabled());
        }

        // A successful helper exit alone is insufficient to open a folder.
        bool checked = false;
        QTimer observe;
        connect(&observe, &QTimer::timeout, &window, [&] {
            auto *panel = window.findChild<QDialog *>("veraCryptPanel");
            if (!panel)
                return;
            for (auto *label : panel->findChildren<QLabel *>()) {
                if (label->text() == "The requested volume is not mounted.") {
                    observe.stop();
                    checked = true;
                    snapshot(panel, "veracrypt");
                    panel->reject();
                    break;
                }
            }
        });
        QTimer::singleShot(4000, &window, [&] {
            if (auto *panel = window.findChild<QDialog *>("veraCryptPanel"))
                panel->reject();
        });
        observe.start(30);
        QTest::mouseDClick(view->viewport(), Qt::LeftButton, {}, center);
        QVERIFY(checked);
        QFile args(bin + "/veracrypt.args");
        QVERIFY(args.open(QIODevice::ReadOnly));
        QCOMPARE(args.readAll(), ("--load-preferences\n--mount\n" + file + "\n").toUtf8());
        QVERIFY(catalog->find(file).isValid());
    }

    void accounting() {
        const auto dir = sandbox.filePath("sizes");
        save(dir + "/.hidden/item", "abcdef");
        save(dir + "/中文/normal", QByteArray(8192, 'x'));
        const auto original = QFile::encodeName(dir + "/中文/normal");
        QVERIFY(!::link(original, QFile::encodeName(dir + "/中文/duplicate")));
        QVERIFY(QFile::link(dir, dir + "/loop"));
        QFile sparse(dir + "/sparse");
        QVERIFY(sparse.open(QIODevice::WriteOnly));
        QVERIFY(sparse.resize(128 * 1024 * 1024));
        sparse.close();
        const auto tree = DiskUsage::scan(dir, true);
        QVERIFY(tree->error.isEmpty());
        QCOMPARE(tree->nodes.front().folders, 2);
        QCOMPARE(tree->nodes.front().files, 4);
        const int folder = tree->find(dir + "/中文");
        const int file = tree->find(dir + "/中文/normal");
        QVERIFY(folder > 0 && file > 0);
        QCOMPARE(tree->path(file), dir + "/中文/normal");
        const auto &subtree = tree->nodes[folder];
        QCOMPARE(subtree.apparent, 8192);
        struct stat st;
        QVERIFY(!::stat(original, &st));
        QCOMPARE(subtree.allocated, st.st_blocks * 512);
        QCOMPARE(tree->nodes.front().apparent, 8192 + 6 + sparse.size() + QFile::encodeName(dir).size());
        QVERIFY(!tree->nodes[tree->find(dir + "/loop")].directory());
        const auto visible = DiskUsage::scan(dir, false);
        QCOMPARE(visible->nodes.front().files, 3);
        QCOMPARE(visible->find(dir + "/.hidden"), -1);
        QCOMPARE(rankedItems(*tree, 0, Metric::Size, true).first(), tree->find(dir + "/sparse"));
        QCOMPARE(rankedItems(*tree, 0, Metric::Files, false).first(), folder);
        QCOMPARE(rankedItems(*tree, 0, Metric::Size, false, "NORm"), QList<int>{file});
        QVERIFY(!tree->canRemove(0));
        QVERIFY(tree->canRemove(file));
        QSet<int> marks;
        toggleMark(*tree, marks, file);
        toggleMark(*tree, marks, folder);
        QCOMPARE(marks, QSet<int>{folder});
        toggleMark(*tree, marks, file);
        QVERIFY(marks.isEmpty());
        QVERIFY(tree->unchanged(file));
        QVERIFY(QFile::remove(tree->path(file)));
        save(tree->path(file), "replacement");
        QVERIFY(!tree->unchanged(file));
        QVERIFY(!DiskUsage::scan(dir + "/missing", true)->error.isEmpty());
        QPromise<Snapshot> canceled;
        canceled.start();
        canceled.future().cancel();
        QVERIFY(!DiskUsage::scan(dir, true, &canceled));
    }

    void diskTree() {
        const auto dir = sandbox.filePath("Workspace");
        const auto project = dir + "/Projects";
        save(project + "/src/explorer.cpp", QByteArray(45000, 'a'));
        save(project + "/src/disktree.cpp", QByteArray(14000, 'b'));
        save(project + "/build/explorer", QByteArray(126000, 'c'));
        save(project + "/CMakeLists.txt", "project(test)");
        save(project + "/.git/objects/index", QByteArray(43000, 'd'));
        save(dir + "/Pictures/Beach.jpg", QByteArray(160000, 'e'));
        save(dir + "/Pictures/East coast.jpg", QByteArray(90000, 'f'));
        save(dir + "/Documents/report.pdf", QByteArray(102000, 'g'));
        save(dir + "/.cache/index", QByteArray(90000, 'h'));
        save(dir + "/Sync/archive.zip", QByteArray(68000, 'i'));
        save(dir + "/Music/track.mp3", QByteArray(36000, 'j'));
        const auto tree = DiskUsage::scan(dir, true);
        const auto candidates = rankedItems(*tree, 0, Metric::Size, true, {}, true);
        QCOMPARE(candidates, QList<int>({tree->find(project + "/build"), tree->find(dir + "/.cache")}));
        Explorer window(dir);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        showTools(window);
        auto *button = tool(window, "DiskTree");
        auto *mole = tool(window, "Mole");
        QVERIFY(button && mole);
        snapshot(&window, "storage-toolbar");
        button->click();
        auto *dialog = window.findChild<QDialog *>("diskTreeWindow");
        QVERIFY(dialog);
        auto *list = dialog->findChild<QTreeView *>("diskItems");
        auto *map = dialog->findChild<Treemap *>();
        auto *address = dialog->findChild<QLineEdit *>("diskTreeAddress");
        auto *mode = dialog->findChild<QComboBox *>("diskMetric");
        auto *filter = dialog->findChild<QLineEdit *>("diskFilter");
        QVERIFY(list && map && address && mode && filter);
        QTRY_COMPARE(list->model()->rowCount(), 6);
        QCOMPARE(address->text(), dir);
        snapshot(dialog, "disktree");
        QTest::mouseClick(map, Qt::LeftButton, {}, {15, 11});
        QVERIFY(list->currentIndex().isValid());
        map->zoomBy(2.0, map->rect().center());
        QTest::keyClick(map, Qt::Key_0, Qt::ControlModifier);
        QTest::keyClick(map, Qt::Key_T);
        QCOMPARE(mode->currentIndex(), 1);
        QCOMPARE(list->model()->index(0, 0).data().toString(), "Projects");
        list->setCurrentIndex(list->model()->index(0, 0));
        QTest::keyClick(map, Qt::Key_Return);
        QCOMPARE(address->text(), project);
        QTest::keyClick(map, Qt::Key_Backspace);
        QCOMPARE(address->text(), dir);
        QTest::keyClick(map, Qt::Key_Left, Qt::AltModifier);
        QCOMPARE(address->text(), project);
        QTest::keyClick(map, Qt::Key_Right, Qt::AltModifier);
        QCOMPARE(address->text(), dir);
        QTest::keyClick(map, Qt::Key_Slash);
        filter->setText("diskTree");
        QTRY_COMPARE(list->model()->rowCount(), 1);
        QTest::keyClick(filter, Qt::Key_Return);
        list->setFocus();
        QTest::keyClick(list, Qt::Key_Space);
        auto *review = dialog->findChild<QPushButton *>("reviewMarks");
        QVERIFY(review->isEnabled());
        bool reviewed = false;
        QTimer::singleShot(0, dialog, [&] {
            auto *panel = qobject_cast<QDialog *>(qApp->activeModalWidget());
            auto *items = panel ? panel->findChild<QTreeWidget *>() : nullptr;
            reviewed = items && items->topLevelItemCount() == 1
                && items->topLevelItem(0)->text(0) == project + "/src/disktree.cpp";
            if (panel)
                panel->reject();
        });
        review->click();
        QVERIFY(reviewed);
        dialog->findChild<QPushButton *>("reveal")->click();
        auto *catalog = window.findChild<Catalog *>();
        QTRY_VERIFY(catalog->find(project + "/src/disktree.cpp").isValid());
        QTRY_COMPARE(window.findChild<IconView *>("icons")->currentIndex().data().toString(), "disktree.cpp");
        QTimer::singleShot(0, dialog, [&] {
            auto *panel = qobject_cast<QDialog *>(qApp->activeModalWidget());
            if (!panel)
                return;
            QTimer::singleShot(0, dialog, [] {
                if (auto *box = qobject_cast<QMessageBox *>(qApp->activeModalWidget()))
                    box->button(QMessageBox::Yes)->click();
            });
            panel->accept();
        });
        review->click();
        QTRY_VERIFY(!QFile::exists(project + "/src/disktree.cpp"));
        QTRY_VERIFY(dialog->isEnabled());
        QTRY_COMPARE(list->model()->rowCount(), 6);
        dialog->close();
        for (auto *action : window.actions())
            if (action->shortcut() == QKeySequence::Undo)
                action->trigger();
        QTRY_VERIFY(QFile::exists(project + "/src/disktree.cpp"));
        window.resize(480, 320);
        QTest::qWait(30);
        snapshot(&window, "storage-narrow");
        QVERIFY(mole->isVisible() && mole->geometry().right() < mole->parentWidget()->width());
        button->click();
        window.findChild<QDialog *>("diskTreeWindow")->close();
    }

    void mountedDrive() {
        const auto dir = sandbox.filePath("mounts");
        const auto first = dir + "/first";
        const auto second = dir + "/second";
        QVERIFY(QDir().mkpath(first));
        save(second + "/photo.png", "content");
        auto disks = diskEntries(R"({"blockdevices":[{"kname":"example","type":"disk","size":512}]})");
        disks.first().mounts = {first, second};
        saveFavorites({dir});
        Explorer window(computer);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTRY_VERIFY(window.findChild<Catalog *>()->rowCount() > 0);
        auto *model = window.findChild<Catalog *>();
        model->replace(disks, {computer});
        window.findChild<IconView *>("icons")->setCurrentIndex(model->index(0, 0));
        bool choseVolume = false;
        QTimer::singleShot(0, &window, [&] {
            auto *choose = qobject_cast<QInputDialog *>(qApp->activeModalWidget());
            if (choose) {
                choseVolume = choose->comboBoxItems() == disks.first().mounts;
                choose->setTextValue(second);
                choose->accept();
            }
        });
        tool(window, "DiskTree")->click();
        QVERIFY(choseVolume);
        auto *tree = window.findChild<QDialog *>("diskTreeWindow");
        QVERIFY(tree);
        QTRY_COMPARE(tree->findChild<QTreeView *>("diskItems")->model()->rowCount(), 1);
        QCOMPARE(tree->findChild<QLineEdit *>("diskTreeAddress")->text(), second);
        tree->close();
    }

    void moleCommands() {
        const auto dir = sandbox.filePath("mole");
        const auto target = dir + "/目录 & ' $name";
        QVERIFY(QDir().mkpath(target));
        const auto bin = sandbox.filePath("bin");
        const auto log = sandbox.filePath("arguments");
        save(bin + "/mole", "#!/bin/sh\nprintf '%s\\n' \"$@\"\n");
        save(bin + "/xdg-terminal-exec", "#!/bin/sh\nprintf '%s\\n' \"$@\" > '" + log.toUtf8() + "'\n");
        for (const auto &file : {"mole", "xdg-terminal-exec"})
            QVERIFY(QFile::setPermissions(bin + "/" + file, QFile::ReadOwner | QFile::ExeOwner));
        qputenv("PATH", bin.toUtf8());
        Explorer window(dir);
        window.show();
        auto *list = window.findChild<IconView *>("icons");
        auto *catalog = window.findChild<Catalog *>();
        QTRY_VERIFY(catalog->find(target).isValid());
        list->setCurrentIndex(catalog->find(target));
        auto *menu = tool(window, "Mole")->menu();
        QVERIFY(menu);
        auto *analyze = command(menu, {"analyze"});
        auto *preview = command(menu, {"clean", "--dry-run"});
        auto *clean = command(menu, {"clean"});
        QVERIFY(analyze && preview && clean);
        preview->trigger();
        auto *output = window.findChild<QPlainTextEdit *>();
        QVERIFY(output);
        QTRY_COMPARE(output->toPlainText(), "clean\n--dry-run\n");
        output->window()->close();
        QTimer::singleShot(0, &window, [] {
            if (auto *box = qobject_cast<QMessageBox *>(qApp->activeModalWidget()))
                box->button(QMessageBox::No)->click();
        });
        clean->trigger();
        QVERIFY(!QFile::exists(log));
        analyze->trigger();
        QTRY_VERIFY(QFileInfo(log).size() > 0);
        QFile arguments(log);
        QVERIFY(arguments.open(QIODevice::ReadOnly));
        QCOMPARE(arguments.readAll(), ("-e\n" + bin + "/mole\nanalyze\n" + target + "\n").toUtf8());
    }
};

QTEST_MAIN(StorageTests)
#include "storage_tests.moc"
