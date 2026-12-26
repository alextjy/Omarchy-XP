#include "explorer.h"
#include "clamav.h"
#include "components.h"
#include "fileprogress.h"
#include "k1.h"
#include "language.h"
#include "scanjob.h"

#include <QAccessible>
#include <QClipboard>
#include <QDialog>
#include <QDropEvent>
#include <QFile>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressBar>
#include <QProcess>
#include <QScrollArea>
#include <QScrollBar>
#include <QSaveFile>
#include <QSemaphore>
#include <QSplitter>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTextLayout>
#include <QThreadPool>
#include <QToolButton>
#include <QTreeWidget>
#include <QtConcurrentRun>
#include <QtTest>

using Files::Action;

class ExplorerTests : public QObject {
    Q_OBJECT
    QTemporaryDir sandbox;

    static void save(const QString &path, const QByteArray &data) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(data), data.size());
    }

    static QPushButton *buttonWithText(QWidget *parent, const QString &text) {
        for (auto *button : parent->findChildren<QPushButton *>())
            if (button->text() == text)
                return button;
        return nullptr;
    }

    static void snapshot(Explorer &window, const QString &name) {
        const auto directory = qEnvironmentVariable("LUNA_SCREENSHOTS");
        if (!directory.isEmpty()) {
            QTest::qWait(150);
            QVERIFY(window.grab().save(directory + "/" + name + ".png"));
        }
    }

private slots:
    void initTestCase() {
        QVERIFY(sandbox.isValid());
        qputenv("XDG_DATA_HOME", sandbox.filePath("data").toUtf8());
        qputenv("XDG_CONFIG_HOME", sandbox.filePath("config").toUtf8());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, sandbox.path());
        applySkin();
        QVERIFY(!art("folder").pixmap(48).isNull());
    }

    void transfers() {
        const auto src = sandbox.filePath("source");
        const auto dst = sandbox.filePath("target");
        QVERIFY(QDir().mkdir(src));
        save(src + "/document.txt", "original");
        QVERIFY(QFile::link(src + "/missing", src + "/link"));
        QPromise<Files::Result> progress;
        progress.start();
        auto result = Files::apply({{Action::Copy, src, dst}}, &progress);
        QCOMPARE(progress.future().progressValue(), progress.future().progressMaximum());
        progress.finish();
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
        QVERIFY(QFileInfo(dst + "/link").isSymLink());
        QCOMPARE(scan({dst}, false).size(), 2);
        QVERIFY(!Files::apply({{Action::Copy, src, dst}}).error.isEmpty());
        QVERIFY(!Files::apply({{Action::Copy, src, src + "/child"}}).error.isEmpty());
        QVERIFY(!Files::apply({{Action::Move, dst, src}}).error.isEmpty());
        QVERIFY(!Files::apply({{Action::NewFile, {}, dst + "/link"}}).error.isEmpty());
        QVERIFY(!Files::validName("../test"));
        QVERIFY(!Files::validName("."));
        QVERIFY(Files::validName(".hidden"));
        auto moved = Files::apply({{Action::Move, dst + "/document.txt", dst + "/moved"}});
        QCOMPARE(moved.completed, 1);
        QCOMPARE(Files::apply(moved.undo).completed, 1);
        const auto copied = Files::apply({{Action::Copy, dst + "/document.txt", dst + "/draft"}});
        QCOMPARE(copied.completed, 1);
        save(dst + "/draft", "my changes");
        QVERIFY(!Files::apply(copied.undo).error.isEmpty());
        QVERIFY(QFile::exists(dst + "/draft"));
        QCOMPARE(Files::apply({{Action::Erase, dst, {}, Files::identity(dst)}}).completed, 1);
        QVERIFY(!QFileInfo::exists(dst));
        QVERIFY(QFileInfo::exists(src + "/document.txt"));
    }

    void trashAndRestore() {
        const QString path = sandbox.filePath("测试 & #%.txt");
        save(path, "recover me");
        const auto trashed = Files::apply({{Action::Trash, path, {}}});
        QVERIFY2(trashed.error.isEmpty(), qPrintable(trashed.error));
        QVERIFY(!QFile::exists(path));
        QCOMPARE(trashed.undo.size(), 1);
        const auto item = trashed.undo.first();
        QVERIFY(QFile::exists(trashInfo(item.from)));
        const auto entries = scan({recycleBin}, false);
        QVERIFY(std::any_of(entries.begin(), entries.end(), [&](const Entry &e) { return e.original == path; }));
        save(path, "replacement");
        QVERIFY(!Files::apply(trashed.undo).error.isEmpty());
        QVERIFY(QFile::remove(path));
        QCOMPARE(Files::apply(trashed.undo).completed, 1);
        QVERIFY(!QFile::exists(trashInfo(item.from)));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), "recover me");
    }

    void replacement() {
        const auto source = sandbox.filePath("original");
        const auto dest = sandbox.filePath("existing");
        save(source, "new");
        save(dest, "old");
        const auto initial = Files::identity(dest);
        Files::Change change{Action::Copy, source, dest, {}, initial};
        auto result = Files::apply({change});
        QCOMPARE(result.completed, 1);
        QCOMPARE(result.undo.size(), 2);
        QCOMPARE(Files::apply(result.undo).completed, 2);
        QFile file(dest);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), "old");
        file.close();
        // The original decision to replace is stale after restoration.
        save(dest, "changed externally");
        QVERIFY(!Files::apply({change}).error.isEmpty());
        change.replace = Files::identity(dest);
        change.expected = "source has changed";
        QVERIFY(!Files::apply({change}).error.isEmpty());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), "changed externally");
    }

    void cancelReplacement() {
        const auto folder = sandbox.filePath("cancel-copy");
        QVERIFY(QDir().mkpath(folder));
        const auto oldPath = qgetenv("PATH");
        const auto restore = qScopeGuard([oldPath] { qputenv("PATH", oldPath); });
        const auto script = folder + "/cp";
        // Pause halfway through an ordinary file, even on a reflink-capable disk.
        save(script, "#!/bin/sh\nprintf half > \"$4\"\nexec sleep 10\n");
        QVERIFY(QFile::setPermissions(script, QFile::ReadOwner | QFile::ExeOwner | QFile::WriteOwner));
        qputenv("PATH", folder.toUtf8() + ":" + oldPath);
        const auto source = folder + "/source";
        const auto target = folder + "/target";
        const auto first = folder + "/first";
        save(source, "halfmore");
        save(target, "original");
        const auto stamp = Files::identity(target);
        const Files::Change replace{Action::Copy, source, target, {}, stamp};
        FileProgress progress(nullptr, {{Action::NewFile, {}, first}, replace});
        progress.start();
        QTRY_VERIFY(progress.isVisible());
        auto *bar = progress.findChild<QProgressBar *>();
        QVERIFY(bar);
        QTRY_COMPARE(bar->value() * 4, bar->maximum() * 3);
        QCOMPARE(Files::identity(target), stamp);
        QTest::keyClick(&progress, Qt::Key_Escape);
        QTRY_VERIFY(progress.job.isFinished());
        const auto result = progress.job.result();
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
        QCOMPARE(result.completed, 1);
        QCOMPARE(result.created, QStringList{first});
        QCOMPARE(Files::identity(target), stamp);
        QVERIFY(QDir(folder).entryList({".luna-copy-*"}, QDir::Dirs | QDir::Hidden).isEmpty());
        QCOMPARE(Files::apply(result.undo).completed, 1);
        QVERIFY(!Files::exists(first));

        // A third party changes the target between staging and publication.
        save(script, "#!/bin/sh\nprintf new > \"$4\"\nprintf edited > \"${3%/*}/target\"\n");
        const auto changed = Files::apply({replace});
        QVERIFY(!changed.error.isEmpty());
        QVERIFY(changed.undo.isEmpty());
        QFile file(target);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), "edited");
    }

    void zippedFolder() {
        const auto folder = sandbox.filePath("folder to zip");
        const auto file = sandbox.filePath("@file.txt");
        const auto zip = sandbox.filePath("folder.zip");
        const auto unpacked = sandbox.filePath("unpacked");
        QVERIFY(QDir().mkdir(folder));
        save(folder + "/中文.txt", "sample");
        save(file, "sample");
        auto packed = Files::apply({{Action::Compress, folder, zip, {}, {}, {folder, file}}});
        QVERIFY2(packed.error.isEmpty(), qPrintable(packed.error));
        auto extracted = Files::apply({{Action::Extract, zip, unpacked}});
        QVERIFY2(extracted.error.isEmpty(), qPrintable(extracted.error));
        QVERIFY(QFile::exists(unpacked + "/folder to zip/中文.txt"));
        QVERIFY(QFile::exists(unpacked + "/@file.txt"));
        QVERIFY(!Files::apply({{Action::Extract, file, sandbox.filePath("invalid")}}).error.isEmpty());
        QVERIFY(!QFile::exists(sandbox.filePath("invalid")));
    }

    void pausedArchive_data() {
        QTest::addColumn<bool>("cancel");
        QTest::newRow("resume") << false;
        QTest::newRow("cancel") << true;
    }

    void pausedArchive() {
        QFETCH(bool, cancel);
        const auto path = sandbox.filePath(QTest::currentDataTag());
        const auto archive = path + ".zip";
        save(path, "sample");
        FileProgress progress(nullptr, {{Action::Compress, path, archive, {}, {}, {path}}});

        // Request a pause before the first archive checkpoint, even for a tiny input.
        auto *pool = QThreadPool::globalInstance();
        const int threads = pool->maxThreadCount();
        pool->setMaxThreadCount(1);
        QSemaphore gate;
        auto blocker = QtConcurrent::run([&gate] { gate.acquire(); });
        const auto cleanup = qScopeGuard([&] {
            progress.reject();
            gate.release();
            blocker.waitForFinished();
            progress.job.waitForFinished();
            pool->setMaxThreadCount(threads);
        });
        progress.start();
        // Exercise both sides of the delayed progress display.
        if (cancel)
            QTRY_VERIFY(progress.isVisible());
        auto *pause = buttonWithText(&progress, "Pause");
        QVERIFY(pause);
        auto *speed = progress.findChild<QLabel *>("archiveSpeed");
        QVERIFY(speed);
        pause->click();
        QTRY_VERIFY(progress.isVisible());
        QCOMPARE(pause->text(), "Resume");
        QCOMPARE(speed->text(), "Paused");
        gate.release();
        QTRY_VERIFY(progress.job.isSuspended());
        QVERIFY(!Files::exists(archive));
        if (cancel) {
            QTest::keyClick(&progress, Qt::Key_Escape);
            QVERIFY(pause->isHidden());
            QVERIFY(!pause->isEnabled());
        } else {
            pause->click();
            QCOMPARE(pause->text(), "Pause");
        }
        QVERIFY(speed->text().isEmpty());
        QTRY_VERIFY(progress.job.isFinished());
        QVERIFY(!progress.job.isCanceled());
        const auto result = progress.job.result();
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
        QCOMPARE(result.completed, cancel ? 0 : 1);
        QCOMPARE(Files::exists(archive), !cancel);
    }

    void retryArchiveRefresh() {
        const auto folder = sandbox.filePath("refresh-folder");
        const auto path = sandbox.filePath("refresh.zip");
        QVERIFY(QDir().mkdir(folder));
        save(folder + "/note.txt", "sample");
        QCOMPARE(Files::apply({{Action::Compress, folder, path, {}, {}, {folder}}}).completed, 1);
        Explorer window(path);
        window.show();
        QTRY_VERIFY(window.findChild<QDialog *>("archiveManager"));
        auto *manager = window.findChild<QDialog *>("archiveManager");
        auto *tree = manager->findChild<QTreeWidget *>();
        auto *filter = manager->findChild<QLineEdit *>("archiveSearch");
        QTRY_COMPARE(tree->topLevelItemCount(), 1);
        QTRY_VERIFY(manager->isActiveWindow());
        tree->collapseAll();
        filter->setText("note");
        QVERIFY(tree->topLevelItem(0)->isExpanded());

        QVERIFY(QFile::rename(path, path + ".away"));
        QTest::keyClick(tree, Qt::Key_F5);
        QVERIFY(!filter->isEnabled());
        QLabel *status = nullptr;
        for (auto *label : manager->findChildren<QLabel *>())
            if (label->text() == "Reading archive…")
                status = label;
        QVERIFY(status);
        QTRY_VERIFY(status->text() != "Reading archive…");
        QVERIFY(!filter->isEnabled());
        QCOMPARE(tree->topLevelItemCount(), 0);
        QVERIFY(QFile::rename(path + ".away", path));
        QTest::keyClick(manager, Qt::Key_F5);
        QTRY_VERIFY(filter->isEnabled());
        QCOMPARE(tree->topLevelItemCount(), 1);
        QVERIFY(tree->topLevelItem(0)->isExpanded());
        QTest::keyClick(tree, Qt::Key_Escape);
        QVERIFY(filter->text().isEmpty());
        QVERIFY(!tree->topLevelItem(0)->isExpanded());
    }

    void retryArchiveUnlock() {
        const auto file = sandbox.filePath("private.txt");
        const auto path = sandbox.filePath("locked.7z");
        save(file, "sample");
        Files::Change pack{Action::Compress, file, path, {}, {}, {file}};
        pack.passphrase = "example";
        pack.archive.encryptNames = true;
        const auto result = Files::apply({pack});
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error));

        Explorer window(path);
        window.show();
        QTRY_VERIFY(window.findChild<QDialog *>("archiveManager"));
        auto *manager = window.findChild<QDialog *>("archiveManager");
        auto *unlock = buttonWithText(manager, "Unlock");
        auto *extract = buttonWithText(manager, "Extract All");
        auto *tree = manager->findChild<QTreeWidget *>();
        QLineEdit *password = nullptr;
        for (auto *edit : manager->findChildren<QLineEdit *>())
            if (edit->echoMode() == QLineEdit::Password)
                password = edit;
        QVERIFY(unlock && extract && password);
        QTRY_VERIFY(unlock->isVisible());
        QVERIFY(!unlock->isEnabled());
        password->setText("wrong");
        unlock->click();
        QVERIFY(!password->isEnabled());
        QTRY_VERIFY(unlock->isEnabled());
        QVERIFY(!extract->isEnabled());
        QCOMPARE(tree->topLevelItemCount(), 0);
        password->setText("example");
        QTest::keyClick(password, Qt::Key_Return);
        QTRY_VERIFY(extract->isEnabled());
        QCOMPARE(tree->topLevelItemCount(), 1);
        QVERIFY(password->isReadOnly());
        QVERIFY(unlock->isHidden());
    }

    void overlappingScans() {
        ScanJob scanner;
        QStringList progress;
        QList<std::optional<int>> results;
        auto start = [&](QPromise<int> &promise) {
            promise.start();
            promise.setProgressRange(0, 2);
            scanner.start(promise.future(), [&](const QString &text) { progress.append(text); },
                          [&](std::optional<int> result) { results.append(result); });
        };

        // A finished worker may still have progress and a result queued for the GUI.
        QPromise<int> queued, previous, current;
        start(queued);
        queued.setProgressValueAndText(2, "old");
        queued.addResult(42);
        queued.finish();
        start(previous);
        start(current);
        QVERIFY(previous.isCanceled());
        previous.finish();
        current.setProgressValueAndText(2, "new");
        QTRY_VERIFY(progress.contains("new"));
        QVERIFY(!progress.contains("old"));
        QVERIFY(results.isEmpty());
        QVERIFY(scanner.isRunning());
        current.addResult(0);
        current.finish();
        QTRY_COMPARE(results.size(), 1);
        QVERIFY(results.first() == 0);
        QVERIFY(!scanner.isRunning());

        QPromise<int> stopped;
        start(stopped);
        scanner.cancel();
        QVERIFY(stopped.isCanceled());
        QVERIFY(scanner.isRunning());
        stopped.finish();
        QTRY_COMPARE(results.size(), 2);
        QVERIFY(!results.last());
        QVERIFY(!scanner.isRunning());
    }

    void search() {
        const auto root = sandbox.filePath("search");
        QVERIFY(QDir().mkpath(root + "/under"));
        save(root + "/under/photo.txt", "HELLO");
        save(root + "/.hidden.txt", "hello");
        save(root + "/under/photo.txt.bak", "hello");
        QVERIFY(QFile::link(root, root + "/under/cycle"));
        QCOMPARE(scan({root, "*.txt", "hello"}, false).size(), 1);
        QCOMPARE(scan({root, "photo", {}, false}, false).size(), 0);
        QCOMPARE(scan({root, "*.txt", "hello"}, true).size(), 2);
    }

    void stopAndReplaceSearch() {
        const auto root = sandbox.filePath("replace-search");
        QVERIFY(QDir().mkdir(root));
        save(root + "/before.txt", "old");
        save(root + "/after.txt", "new");
        Explorer window(root);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *catalog = window.findChild<Catalog *>();
        auto *count = window.findChild<QLabel *>("itemCount");
        auto *pattern = window.findChild<QLineEdit *>("pattern");
        auto *stop = buttonWithText(&window, "Stop");
        QVERIFY(stop);
        QTRY_COMPARE(catalog->rowCount(), 2);
        QTest::keyClick(window.focusWidget(), Qt::Key_N, Qt::ControlModifier | Qt::ShiftModifier);
        auto *icons = window.findChild<IconView *>();
        QTRY_VERIFY(icons->findChild<QLineEdit *>());
        QTest::keyClick(icons->findChild<QLineEdit *>(), Qt::Key_Escape);
        QVERIFY(QFileInfo(root + "/New Folder").isDir());
        QTest::keyClick(window.focusWidget(), Qt::Key_F3);
        pattern->setText("before");
        QTest::keyClick(pattern, Qt::Key_Return);
        QVERIFY(stop->isEnabled());
        stop->click();
        QVERIFY(!stop->isEnabled());
        QCOMPARE(count->text(), "Cancelling…");
        QTRY_COMPARE(count->text(), "Search stopped.");
        QCOMPARE(catalog->rowCount(), 0);

        // Completing an undo in this pane must not restart a stopped search.
        QTest::keyClick(window.focusWidget(), Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(!QFileInfo::exists(root + "/New Folder"));
        QTRY_VERIFY(!window.findChild<QDialog *>("fileProgress"));
        QCOMPARE(count->text(), "Search stopped.");

        // Start a replacement before the cancelled scan can deliver its final event.
        QTest::keyClick(window.focusWidget(), Qt::Key_F5);
        QVERIFY(stop->isEnabled());
        QTest::keyClick(window.focusWidget(), Qt::Key_Escape);
        QVERIFY(!stop->isEnabled());
        pattern->setText("after");
        QTest::keyClick(pattern, Qt::Key_Return);
        QVERIFY(stop->isEnabled());
        QTRY_COMPARE(catalog->rowCount(), 1);
        QCOMPARE(catalog->at(0).name, "after.txt");
        QVERIFY(!stop->isEnabled());
    }

    void dragAndDrop() {
        const auto root = sandbox.filePath("drop");
        const auto target = root + "/target";
        QVERIFY(QDir().mkpath(target));
        save(root + "/sample.txt", "abc");
        Explorer window(root);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *icons = window.findChild<IconView *>("icons");
        auto *catalog = window.findChild<Catalog *>();
        QTRY_COMPARE(catalog->rowCount(), 2);
        auto drop = [root](QWidget *area, const QPoint &point,
                           Qt::KeyboardModifiers keys, Qt::DropAction expected) {
            QVERIFY(area->rect().contains(point));
            QMimeData mime;
            mime.setUrls({QUrl::fromLocalFile(root + "/sample.txt")});
            const auto possible = Qt::CopyAction | Qt::MoveAction | Qt::LinkAction;
            QVERIFY(area->acceptDrops());
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
            QDragEnterEvent enter(QPointF(point), possible, &mime, Qt::LeftButton, keys);
#else
            QDragEnterEvent enter(point, possible, &mime, Qt::LeftButton, keys);
#endif
            QApplication::sendEvent(area, &enter);
            QVERIFY(enter.isAccepted());
            QDropEvent release(point, possible, &mime, Qt::LeftButton, keys);
            QApplication::sendEvent(area, &release);
            QVERIFY(release.isAccepted());
            QCOMPARE(release.dropAction(), expected);
        };
        QSignalSpy refresh(catalog, &QAbstractItemModel::modelReset);
        drop(icons->viewport(), icons->visualRect(catalog->find(target)).center(), Qt::ControlModifier, Qt::CopyAction);
        QTRY_VERIFY(!refresh.isEmpty());
        QTRY_VERIFY(QFileInfo::exists(target + "/sample.txt"));
        QVERIFY(QFileInfo::exists(root + "/sample.txt"));
        QTRY_VERIFY(catalog->find(target).isValid());
        QTest::keyClick(icons, Qt::Key_E, Qt::ControlModifier | Qt::ShiftModifier);
        auto *tree = window.findChild<QTreeView *>("tree");
        QTRY_VERIFY(tree->isVisible());
        auto *folders = qobject_cast<QFileSystemModel *>(tree->model());
        QTRY_COMPARE(tree->currentIndex(), folders->index(root));
        tree->expand(folders->index(root));
        QTRY_VERIFY(folders->rowCount(folders->index(root)) > 0);
        QTRY_VERIFY(tree->visualRect(folders->index(target)).isValid());
        tree->scrollTo(folders->index(target));
        refresh.clear();
        const auto folder = tree->visualRect(folders->index(target)).intersected(tree->viewport()->rect());
        QVERIFY(folder.isValid());
        drop(tree->viewport(), folder.center(), Qt::ControlModifier | Qt::ShiftModifier, Qt::LinkAction);
        QTRY_VERIFY(QFileInfo(target + "/Shortcut to sample.txt").isSymLink());
        QCOMPARE(QFileInfo(target + "/Shortcut to sample.txt").symLinkTarget(), root + "/sample.txt");
        QTRY_VERIFY(!refresh.isEmpty());

        const auto other = root + "/other";
        QVERIFY(QDir().mkdir(other));
        QTRY_VERIFY(catalog->find(other).isValid());
        auto *tabs = window.findChild<QTabBar *>("locations");
        QTest::mouseClick(icons->viewport(), Qt::MiddleButton, {}, icons->visualRect(catalog->find(other)).center());
        QTRY_COMPARE(tabs->count(), 2);
        tabs->setCurrentIndex(0);
        QTRY_COMPARE(catalog->rowCount(), 3);
        icons->setCurrentIndex(catalog->find(root + "/sample.txt"));
        refresh.clear();
        drop(tabs, tabs->tabRect(1).center(), Qt::ControlModifier, Qt::CopyAction);
        QTRY_VERIFY(!refresh.isEmpty());
        QVERIFY(QFileInfo::exists(other + "/sample.txt"));
        QCOMPARE(tabs->currentIndex(), 0);
        QCOMPARE(icons->currentIndex().data().toString(), "sample.txt");
        tabs->setCurrentIndex(1);
        QTRY_COMPARE(catalog->rowCount(), 1);
        QTest::keyClick(icons, Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(!QFile::exists(other + "/sample.txt"));
        QVERIFY(QFileInfo::exists(root + "/sample.txt"));
    }

    void columnNavigationAndCustomSplit() {
        const auto root = sandbox.filePath("columns");
        const auto child = root + "/Design & art";
        const auto leaf = child + "/2026";
        QVERIFY(QDir().mkpath(leaf));
        save(leaf + "/design.txt", "K1");
        Explorer window(root);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *menu = window.findChild<QToolButton *>("mainMenu");
        auto *columns = window.findChild<QToolButton *>("columnButton");
        auto *split = window.findChild<QToolButton *>("layoutButton");
        auto *address = window.findChild<AddressEdit *>();
        auto *catalog = window.findChild<Catalog *>();
        QVERIFY(menu && columns && split && address && catalog);
        QCOMPARE(menu->menu()->actions(), window.findChild<QMenuBar *>()->actions());
        QTest::keyClick(&window, Qt::Key_F10);
        QTRY_VERIFY(menu->menu()->isVisible());
        QCOMPARE(menu->menu()->activeAction(), menu->menu()->actions().first());
        QTest::keyClick(menu->menu(), Qt::Key_Escape);
        QTRY_VERIFY(!menu->menu()->isVisible());
        QTRY_VERIFY(catalog->find(child).isValid());
        QTest::mouseClick(columns, Qt::LeftButton);
        auto *files = window.findChild<QListView *>("columnFiles");
        QVERIFY(files && files->isVisible() && files->hasFocus());
        files->setCurrentIndex(catalog->find(child));
        QTest::keyClick(files, Qt::Key_Right);
        QTRY_COMPARE(address->text(), child);
        QTRY_VERIFY(catalog->find(leaf).isValid());
        QTest::mouseClick(files->viewport(), Qt::LeftButton, {}, files->visualRect(catalog->find(leaf)).center());
        QTRY_COMPARE(address->text(), leaf);
        QTRY_COMPARE(catalog->rowCount(), 1);
        QTest::keyClick(files, Qt::Key_Left);
        QTRY_COMPARE(address->text(), child);
        QTRY_VERIFY(catalog->find(leaf).isValid());
        QTRY_COMPARE(files->currentIndex(), catalog->find(leaf));
        auto *custom = split->defaultAction()->menu()->findChild<QAction *>("customSplit");
        QVERIFY(custom);
        auto configure = [custom](bool accept) {
            QTimer::singleShot(0, [accept] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                const auto fields = dialog->findChildren<QSpinBox *>();
                if (fields.size() != 2)
                    dialog->reject();
                QCOMPARE(fields.size(), 2);
                fields.first()->setValue(5);
                fields.last()->setValue(3);
                dialog->done(accept ? QDialog::Accepted : QDialog::Rejected);
            });
            custom->trigger();
        };
        configure(false);
        QVERIFY(columns->isChecked());
        QCOMPARE(window.findChildren<Catalog *>().size(), 1);
        configure(true);
        QVERIFY(split->isChecked() && !columns->isChecked());
        const auto panes = window.findChildren<QWidget *>("fileArea");
        QCOMPARE(panes.size(), 5);
        QTRY_VERIFY(panes[3]->width() > panes[2]->width());
        QVERIFY(qAbs(panes[3]->width() - panes[4]->width()) <= 1);
        window.resize(480, 300);
        for (int i = 0; i < panes.size(); ++i)
            QTest::keyClick(window.focusWidget(), Qt::Key_F6);
        QTRY_VERIFY(window.rect().contains(split->mapTo(&window, split->rect().bottomRight())));
        QTest::mouseClick(columns, Qt::LeftButton);
        QTRY_COMPARE(window.findChildren<Catalog *>().size(), 1);
        QVERIFY(columns->isChecked());
    }

    void paneLayouts() {
        const auto root = sandbox.filePath("panes");
        const auto child = root + "/Design & art";
        QVERIFY(QDir().mkpath(child));
        save(root + "/first.txt", "first");
        save(child + "/second.txt", "second");
        Explorer window(root);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *address = window.findChild<AddressEdit *>();
        auto *filter = window.findChild<QLineEdit *>("filter");
        auto *button = window.findChild<QToolButton *>("layoutButton");
        QVERIFY(button && button->isVisible());
        const auto choose = [button](QSize grid) {
            for (auto *action : button->defaultAction()->menu()->actions()) {
                if (action->data().toSize() == grid) {
                    action->trigger();
                    return;
                }
            }
            QFAIL("Layout is missing");
        };
        auto *first = window.findChild<IconView *>();
        QTRY_COMPARE(first->model()->rowCount(), 2);
        QVERIFY(first->hasFocus());
        choose({2, 1});
        auto panes = window.findChildren<IconView *>();
        QCOMPARE(panes.size(), 2);
        panes.removeOne(first);
        auto *second = panes.first();
        QVERIFY(first != second && first->model() != second->model());
        QTRY_COMPARE(second->model()->rowCount(), 2);
        filter->setText("first");
        first->setCurrentIndex(first->model()->index(0, 0));
        QTest::keyClick(first, Qt::Key_F6);
        QTRY_VERIFY(second->hasFocus());
        QVERIFY(filter->text().isEmpty());
        auto *right = qobject_cast<Catalog *>(second->model());
        second->setCurrentIndex(right->find(child));
        QTest::keyClick(second, Qt::Key_Return);
        QTRY_COMPARE(address->text(), child);
        QTRY_COMPARE(right->rowCount(), 1);
        QCOMPARE(first->currentIndex().data().toString(), "first.txt");
        QTest::mouseMove(first->viewport(), {10, 10});
        QCOMPARE(address->text(), child);
        QTest::mouseClick(first->viewport(), Qt::LeftButton, {}, {10, 10});
        QCOMPARE(address->text(), root);
        QCOMPARE(filter->text(), "first");
        QTest::keyClick(first, Qt::Key_F6, Qt::ShiftModifier);
        QCOMPARE(address->text(), child);
        for (auto *action : window.findChildren<QAction *>())
            if (action->text() == "&Details")
                action->trigger();
        QVERIFY(first->isVisible() && !second->isVisible());
        choose({2, 2});
        QCOMPARE(window.findChildren<Catalog *>().size(), 4);
        snapshot(window, "panes");
        const auto rowSplitter = [&window]() -> QSplitter * {
            for (auto *split : window.findChildren<QSplitter *>())
                if (split->orientation() == Qt::Vertical)
                    return split;
            return nullptr;
        };
        QVERIFY(rowSplitter());
        rowSplitter()->setSizes({180, 320});
        QTest::keyClick(window.focusWidget(), Qt::Key_T, Qt::ControlModifier);
        QTRY_COMPARE(window.findChildren<Catalog *>().size(), 1);
        QCOMPARE(address->text(), child);
        QTest::keyClick(window.focusWidget(), Qt::Key_W, Qt::ControlModifier);
        QTRY_COMPARE(window.findChildren<Catalog *>().size(), 4);
        QVERIFY(rowSplitter());
        QTRY_VERIFY(rowSplitter()->sizes().first() < rowSplitter()->sizes().last());
        QCOMPARE(address->text(), child);
        QVERIFY(qobject_cast<QTreeView *>(window.focusWidget()));
        QTest::keyClick(window.focusWidget(), Qt::Key_Left, Qt::AltModifier);
        QCOMPARE(address->text(), root);
        QTest::keyClick(window.focusWidget(), Qt::Key_Right, Qt::AltModifier);
        QCOMPARE(address->text(), child);
        QTest::keyClick(window.focusWidget(), Qt::Key_F6, Qt::ShiftModifier);
        QCOMPARE(filter->text(), "first");
        QTRY_COMPARE(first->currentIndex().data().toString(), "first.txt");
        QTest::keyClick(first, Qt::Key_F6);
        for (QSize grid : {QSize(1, 4), QSize(1, 3), QSize(1, 2), QSize(3, 1), QSize(4, 1), QSize(1, 1)}) {
            choose(grid);
            const auto areas = window.findChildren<QWidget *>("fileArea");
            QCOMPARE(areas.size(), grid.width() * grid.height());
            QTRY_VERIFY(areas.last()->isVisible());
            QSet<int> columns;
            QSet<int> rows;
            for (auto *area : areas) {
                columns.insert(area->x());
                rows.insert(area->y());
            }
            QCOMPARE(columns.size(), grid.width());
            QCOMPARE(rows.size(), grid.height());
            QCOMPARE(address->text(), child);
        }
        window.resize(480, 300);
        choose({2, 2});
        QTRY_VERIFY(window.rect().contains(button->mapTo(&window, button->rect().bottomRight())));
        for (auto *area : window.findChildren<QWidget *>("fileArea")) {
            QVERIFY(area->width() > 0);
            QVERIFY(area->height() > 0);
        }
        snapshot(window, "panes-small");
    }

    void folderLayouts() {
        const auto root = sandbox.filePath("layout");
        const auto child = root + "/child";
        QVERIFY(QDir().mkpath(child));
        Explorer window(root);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *model = window.findChild<Catalog *>();
        QTRY_VERIFY(model->find(child).isValid());
        auto *icons = window.findChild<IconView *>();
        auto *address = window.findChild<AddressEdit *>();
        const auto initial = icons->mode;
        QVERIFY(window.showLayout("list"));
        QCOMPARE(icons->mode, View::List);
        QVERIFY(window.showLayout("tiles"));
        QCOMPARE(icons->mode, View::Tiles);
        QVERIFY(window.showLayout("columns"));
        auto *column = window.findChild<QListView *>("columnFiles");
        QVERIFY(column && column->isVisible() && column->model() == model);
        column->setCurrentIndex(model->find(child));
        QTest::keyClick(column, Qt::Key_Right);
        QTRY_COMPARE(address->text(), child);
        QTest::keyClick(column, Qt::Key_Left);
        QTRY_COMPARE(address->text(), root);
        QTRY_COMPARE(column->currentIndex(), model->find(child));
        QVERIFY(window.showLayout("split:5:3"));
        const auto panes = window.findChildren<QWidget *>("fileArea");
        QCOMPARE(panes.size(), 5);
        auto *rows = qobject_cast<QSplitter *>(panes.first()->parentWidget()->parentWidget());
        QVERIFY(rows);
        QCOMPARE(rows->orientation(), Qt::Vertical);
        QCOMPARE(rows->count(), 2);
        QCOMPARE(rows->widget(0)->findChildren<QWidget *>("fileArea").size(), 3);
        QCOMPARE(rows->widget(1)->findChildren<QWidget *>("fileArea").size(), 2);
        for (const auto *layout : {"split", "split:2:3", "split:65:2", "split:1:1", "split:3:0", "unknown"}) {
            QVERIFY(!window.showLayout(layout));
            QCOMPARE(window.findChildren<QWidget *>("fileArea"), panes);
        }
        window.resize(1060, 660);
        QVERIFY(window.showLayout("split:4:1"));
        const auto stacked = window.findChildren<IconView *>();
        QCOMPARE(stacked.size(), 4);
        for (auto *view : stacked) {
            QTRY_VERIFY(view->horizontalTiles());
            QTRY_VERIFY(view->gridSize().height() <= view->viewport()->height());
        }
        QVERIFY(window.showLayout("split:4:2"));
        for (auto *view : stacked)
            QTRY_VERIFY(!view->horizontalTiles());
        Explorer another(root);
        QCOMPARE(another.findChild<IconView *>()->mode, initial);
    }

    void searchTracksOtherPaneRename() {
        const auto root = sandbox.filePath("pane-search");
        const auto child = root + "/child";
        const auto before = child + "/before.txt";
        const auto after = child + "/after.txt";
        QVERIFY(QDir().mkpath(child));
        save(before, "sample");
        Explorer window(root);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *first = window.findChild<IconView *>();
        auto *results = window.findChild<Catalog *>();
        auto *layout = window.findChild<QToolButton *>("layoutButton");
        for (auto *action : layout->defaultAction()->menu()->actions())
            if (action->data().toSize() == QSize(2, 1))
                action->trigger();
        auto views = window.findChildren<IconView *>();
        QCOMPARE(views.size(), 2);
        views.removeOne(first);
        auto *second = views.first();
        auto *folder = qobject_cast<Catalog *>(second->model());
        QTRY_VERIFY(folder->find(child).isValid());

        QTest::keyClick(first, Qt::Key_F3);
        auto *pattern = window.findChild<QLineEdit *>("pattern");
        pattern->setText("*.txt");
        QTest::keyClick(pattern, Qt::Key_Return);
        QTRY_VERIFY(results->find(before).isValid());
        QTest::keyClick(window.focusWidget(), Qt::Key_F6);
        QTRY_VERIFY(second->hasFocus());
        second->setCurrentIndex(folder->find(child));
        QTest::keyClick(second, Qt::Key_Return);
        QTRY_VERIFY(folder->find(before).isValid());
        second->setCurrentIndex(folder->find(before));
        QTest::keyClick(second, Qt::Key_F2);
        QTRY_VERIFY(second->findChild<QLineEdit *>());
        auto *editor = second->findChild<QLineEdit *>();
        editor->setText("after.txt");
        QTest::keyClick(editor, Qt::Key_Return);
        QTRY_VERIFY(folder->find(after).isValid());
        QTRY_VERIFY(results->find(after).isValid());
        QVERIFY(!results->find(before).isValid());
        QVERIFY(second->hasFocus());
        QTest::keyClick(second, Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(folder->find(before).isValid());
        QTRY_VERIFY(results->find(before).isValid());
        QVERIFY(!results->find(after).isValid());
    }

    void moveBetweenPanes() {
        const auto root = sandbox.filePath("pane-drop");
        const auto target = root + "/target";
        QVERIFY(QDir().mkpath(target));
        save(root + "/move.txt", "move");
        Explorer window(root);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *button = window.findChild<QToolButton *>("layoutButton");
        for (auto *action : button->defaultAction()->menu()->actions())
            if (action->data().toSize() == QSize(1, 2))
                action->trigger();
        auto views = window.findChildren<IconView *>();
        QCOMPARE(views.size(), 2);
        if (!views.first()->hasFocus())
            views.swapItemsAt(0, 1);
        QVERIFY(views.first()->hasFocus());
        auto *from = qobject_cast<Catalog *>(views.first()->model());
        auto *to = qobject_cast<Catalog *>(views.last()->model());
        QTRY_COMPARE(from->rowCount(), 2);
        QTRY_COMPARE(to->rowCount(), 2);
        QTest::keyClick(views.first(), Qt::Key_F6);
        views.last()->setCurrentIndex(to->find(target));
        QTest::keyClick(views.last(), Qt::Key_Return);
        QTRY_COMPARE(to->rowCount(), 0);
        QTest::keyClick(views.last(), Qt::Key_F6);
        views.first()->setCurrentIndex(from->find(root + "/move.txt"));
        std::unique_ptr<QMimeData> data(from->mimeData(views.first()->selectionModel()->selectedIndexes()));
        auto *area = views.last()->viewport();
        const auto point = area->rect().center();
        const auto actions = Qt::MoveAction | Qt::CopyAction;
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
        QDragEnterEvent enter(QPointF(point), actions, data.get(), Qt::LeftButton, Qt::ShiftModifier);
#else
        QDragEnterEvent enter(point, actions, data.get(), Qt::LeftButton, Qt::ShiftModifier);
#endif
        QApplication::sendEvent(area, &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent release(point, actions, data.get(), Qt::LeftButton, Qt::ShiftModifier);
        QApplication::sendEvent(area, &release);
        QVERIFY(release.isAccepted());
        QCOMPARE(release.dropAction(), Qt::MoveAction);
        QTRY_VERIFY(to->find(target + "/move.txt").isValid());
        QTRY_VERIFY(!from->find(root + "/move.txt").isValid());
        QVERIFY(!QFile::exists(root + "/move.txt"));
        QCOMPARE(window.findChild<AddressEdit *>()->text(), root);
        QTest::keyClick(views.first(), Qt::Key_F6);
        QTest::keyClick(views.last(), Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(from->find(root + "/move.txt").isValid());
        QTRY_COMPARE(to->rowCount(), 0);
        QVERIFY(QFile::exists(root + "/move.txt"));
    }

    void remoteAddresses() {
        QCOMPARE(RemoteDrives::serverUrl("sftp", "user@example.org:2222/files"),
                 QUrl("sftp://user@example.org:2222/files"));
        QCOMPARE(RemoteDrives::serverUrl("ftp", "ftp://[::1]/a b").path(), "/a b");
        QCOMPARE(RemoteDrives::serverUrl("davs", "https://example.org/docs").scheme(), "davs");
        QCOMPARE(RemoteDrives::serverUrl("dav", "http://example.org/docs").scheme(), "dav");
        for (const auto &address : {"", "sftp://", "user:pass@example.org", "ftp://example.org",
                                    "host/?query", "host/#fragment", "host/%00", "host:65536"})
            QVERIFY(!RemoteDrives::serverUrl("sftp", address).isValid());
        QVERIFY(!RemoteDrives::serverUrl("dav", "https://example.org").isValid());
        QVERIFY(!RemoteDrives::serverUrl("file", "file:///tmp").isValid());
    }

    void rcloneOwnership() {
        const auto runtime = QString("/run/user/123");
        const auto mount = QByteArray("85 35 0:69 / /run/user/123/luna-rclone-abc123 rw shared:5 - fuse.rclone ");
        const auto device = QByteArray("luna-rclone-abc123:team%20S3%3Abucket%2Fdocs rw\n");
        const auto owned = mount + device;
        const auto drives = RemoteDrives::rcloneDrives(owned, runtime);
        QCOMPARE(drives.size(), 1);
        QCOMPARE(drives.first().name, "team S3:bucket/docs");
        QCOMPARE(drives.first().rcloneMountId, 85);
        QVERIFY(RemoteDrives::rcloneDrives(mount + "user:bucket rw\n", runtime).isEmpty());
        QVERIFY(RemoteDrives::rcloneDrives(mount + "luna-rclone-def456:other rw\n", runtime).isEmpty());
        QVERIFY(RemoteDrives::rcloneDrives(owned, "/run/user/456").isEmpty());
        const auto replacement = RemoteDrives::rcloneDrives("96" + owned.mid(2), runtime);
        QCOMPARE(replacement.size(), 1);
        QVERIFY(replacement.first() != drives.first());
        const auto overlay = QByteArray("96 85 0:70 / /run/user/123/luna-rclone-abc123 rw - tmpfs tmpfs rw\n");
        QVERIFY(RemoteDrives::rcloneDrives(owned + overlay, runtime).isEmpty());
        QVERIFY(RemoteDrives::rcloneDrives(overlay + owned, runtime).isEmpty());
    }

    void networkDrives() {
        const auto previous = qgetenv("XDG_RUNTIME_DIR");
        const auto originalPath = qgetenv("PATH");
        const auto restore = qScopeGuard([&] {
            qputenv("PATH", originalPath);
            if (previous.isNull())
                qunsetenv("XDG_RUNTIME_DIR");
            else
                qputenv("XDG_RUNTIME_DIR", previous);
        });
        QTemporaryDir runtime;
        QVERIFY(runtime.isValid());
        qputenv("XDG_RUNTIME_DIR", runtime.path().toUtf8());
        qputenv("PATH", runtime.path().toUtf8());
        const auto folder = runtime.filePath("gvfs/sftp:host=example.org,user=alice");
        QVERIFY(QDir().mkpath(folder));
        save(folder + "/file.txt", "remote");
        Explorer window(computer);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto find = [&window](const char *key, const QVariant &value) -> QToolButton * {
            for (auto *button : window.findChildren<QToolButton *>())
                if (button->property(key) == value)
                    return button;
            return nullptr;
        };
        QTRY_VERIFY(find("locationPath", folder));
        auto *mounted = find("locationPath", folder);
        QVERIFY(mounted->acceptDrops());
        QCOMPARE(mounted->text(), "SFTP · alice@example.org");
        mounted->click();
        QTRY_COMPARE(window.findChild<AddressEdit *>()->text(), folder);
        QCOMPARE(window.windowTitle(), "SFTP · alice@example.org");
        QTRY_COMPARE(window.findChild<Catalog *>()->rowCount(), 1);
        auto *button = find("text", "Connect to Server…");
        QVERIFY(button && button->isVisible());
        QTimer::singleShot(0, &window, [&] {
            auto *dialog = window.findChild<QDialog *>("connectServer");
            QVERIFY(dialog);
            const auto close = qScopeGuard([dialog] { dialog->reject(); });
            auto *protocol = dialog->findChild<QComboBox *>("protocol");
            auto *address = dialog->findChild<QLineEdit *>("serverAddress");
            auto *remote = dialog->findChild<QComboBox *>("remote");
            auto *status = dialog->findChild<QLabel *>("connectionStatus");
            auto *submit = dialog->findChild<QPushButton *>("connectButton");
            address->setText(QString("sftp://alice:%1@example.org").arg("private"));
            submit->click();
            QVERIFY(status->text().contains("Check the server address"));
            QVERIFY(!status->text().contains("private"));
            protocol->setCurrentIndex(protocol->findData("rclone"));
            QVERIFY(!submit->isEnabled());
            QVERIFY(status->text().contains("Install rclone"));

            const auto executable = runtime.filePath("rclone");
            save(executable, R"(#!/bin/sh
if [ "$1" = listremotes ]; then
    echo "team S3:"
    exit 0
fi
printf '%s\n' "$@" > "$XDG_RUNTIME_DIR/args"
echo "mount failed" >&2
exit 1
)");
            QVERIFY(QFile::setPermissions(executable, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
            protocol->setCurrentIndex(protocol->findData("ftp"));
            protocol->setCurrentIndex(protocol->findData("rclone"));
            QTRY_COMPARE(remote->currentText(), "team S3");
            address->setText("bucket/工作 folder");
            submit->click();
            QTRY_COMPARE(status->text(), "mount failed");
            QVERIFY(submit->isEnabled());
            QFile args(runtime.filePath("args"));
            QVERIFY(args.open(QIODevice::ReadOnly));
            const auto lines = QString::fromUtf8(args.readAll()).trimmed().split('\n');
            QCOMPARE(lines.first(), "mount");
            QCOMPARE(lines.at(lines.size() - 2), "team S3:bucket/工作 folder");
            QVERIFY(lines.last().startsWith(runtime.path() + "/luna-rclone-"));
            const auto device = QFileInfo(lines.last()).fileName() + ":" + QUrl::toPercentEncoding(lines.at(lines.size() - 2));
            QCOMPARE(lines.at(lines.indexOf("--devname") + 1), device);
            QCOMPARE(lines.at(lines.indexOf("--vfs-write-back") + 1), "0s");
            QVERIFY(!QFileInfo::exists(lines.last()));
            save(executable, R"(#!/bin/sh
printf '%s\n' "$@" > "$XDG_RUNTIME_DIR/pending"
exec /usr/bin/sleep 15
)");
            submit->click();
            QTRY_VERIFY(QFileInfo(runtime.filePath("pending")).size() > 0);
            QVERIFY(!submit->isEnabled());
        });
        button->click();
        QCOMPARE(window.findChild<AddressEdit *>()->text(), folder);
        QVERIFY(QDir(runtime.path()).entryList({"luna-rclone-*"}, QDir::Dirs).isEmpty());
        QVERIFY(QDir(runtime.path()).entryList({"luna-connect-*.lock"}, QDir::Files).isEmpty());

        const auto foreign = runtime.filePath("luna-rclone-foreign");
        QVERIFY(QDir().mkdir(foreign));
        const auto unmountHelper = runtime.filePath("fusermount3");
        save(unmountHelper, "#!/bin/sh\necho called > \"$XDG_RUNTIME_DIR/detached\"\n");
        QVERIFY(QFile::setPermissions(unmountHelper, QFile::ReadOwner | QFile::ExeOwner));
        QVERIFY(!RemoteDrives::disconnectDrive(&window, {foreign, "team S3:", 85}));
        QVERIFY(!QFile::exists(runtime.filePath("detached")));
        QVERIFY(QFileInfo(foreign).isDir());

        const auto gio = runtime.filePath("gio");
        save(gio, R"(#!/bin/sh
printf '%s\n' "$@" > "$XDG_RUNTIME_DIR/unmount"
)");
        QVERIFY(QFile::setPermissions(gio, QFile::ReadOwner | QFile::ExeOwner));
        QVERIFY(RemoteDrives::disconnectDrive(&window, RemoteDrives::mounted().first()));
        QFile unmount(runtime.filePath("unmount"));
        QVERIFY(unmount.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(unmount.readAll()), "mount\n-u\n" + folder + "\n");
    }

    void partialCutPaste() {
        const auto folder = sandbox.filePath("paste");
        const auto one = sandbox.filePath("one.txt");
        const auto two = sandbox.filePath("two.txt");
        QVERIFY(QDir().mkpath(folder));
        save(one, "first");
        save(two, "second");
        save(folder + "/one.txt", "existing");
        Explorer window(folder);
        window.show();
        auto *catalog = window.findChild<Catalog *>();
        auto *icons = window.findChild<IconView *>();
        QTRY_COMPARE(catalog->rowCount(), 1);
        auto *clipboard = QApplication::clipboard();
        auto *cut = new QMimeData;
        cut->setUrls({QUrl::fromLocalFile(one), QUrl::fromLocalFile(two)});
        cut->setData("application/x-kde-cutselection", "1");
        clipboard->setMimeData(cut);
        QTimer::singleShot(0, &window, [] {
            auto *conflict = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!conflict)
                return;
            for (auto *button : conflict->buttons()) {
                if (button->text() == "Skip") {
                    button->click();
                    return;
                }
            }
            conflict->reject();
        });
        QTest::keyClick(icons, Qt::Key_V, Qt::ControlModifier);
        QTRY_COMPARE(catalog->rowCount(), 2);
        QCOMPARE(clipboard->mimeData()->urls(), QList<QUrl>{QUrl::fromLocalFile(one)});
        QCOMPARE(clipboard->mimeData()->data("application/x-kde-cutselection"), "1");
        QVERIFY(QFile::exists(one));
        QVERIFY(!QFile::exists(two));
        QVERIFY(QFile::remove(folder + "/one.txt"));
        QTRY_COMPARE(catalog->rowCount(), 1);
        QTest::keyClick(icons, Qt::Key_V, Qt::ControlModifier);
        clipboard->setText("copied during the move");
        QTRY_COMPARE(catalog->rowCount(), 2);
        QVERIFY(!QFile::exists(one));
        QCOMPARE(clipboard->text(), "copied during the move");
    }

    void propertyRequestTargets_data() {
        QTest::addColumn<bool>("present");
        QTest::addColumn<bool>("filmstrip");
        QTest::newRow("requested file") << true << false;
        QTest::newRow("later selection") << false << false;
        QTest::newRow("filmstrip selection") << false << true;
    }

    void propertyRequestTargets() {
        QFETCH(bool, present);
        QFETCH(bool, filmstrip);
        const auto root = sandbox.filePath("properties-" + QString::fromLatin1(QTest::currentDataTag()));
        const auto existing = root + "/existing.png";
        QVERIFY(QDir().mkpath(root));
        QVERIFY(art("folder").pixmap(48).save(existing));

        Explorer window(root);
        QStringList dialogs;
        QTimer dismiss;
        connect(&dismiss, &QTimer::timeout, &window, [&] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (dialog && dialog->parentWidget() == &window) {
                dialogs.append(dialog->windowTitle());
                dialog->accept();
            }
        });
        dismiss.start(10);
        if (filmstrip)
            for (auto *action : window.findChildren<QAction *>())
                if (action->text() == "Filmstri&p")
                    action->trigger();
        // FileManager1 requests properties before the initial scan finishes.
        window.reveal({present ? existing : root + "/missing.png"}, true);
        window.show();
        auto *icons = window.findChild<IconView *>();
        auto *catalog = window.findChild<Catalog *>();
        QTRY_COMPARE(catalog->rowCount(), 1);
        QCOMPARE(icons->selectionModel()->hasSelection(), present || filmstrip);
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        icons->setCurrentIndex(catalog->find(existing));
        QSignalSpy refresh(catalog, &QAbstractItemModel::modelReset);
        QTest::keyClick(icons, Qt::Key_F5);
        QTRY_VERIFY(!refresh.isEmpty());
        QCOMPARE(dialogs, present ? QStringList{"existing.png Properties"} : QStringList{});
    }

    void consecutiveQuickViews() {
        const auto root = sandbox.filePath("quick-views");
        QVERIFY(QDir().mkpath(root));
        const QStringList files{"first.png", "second.png", "third.png"};
        for (const auto &name : files)
            QVERIFY(art("folder").pixmap(48).save(root + "/" + name));
        Explorer window(root);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *icons = window.findChild<IconView *>();
        auto *catalog = window.findChild<Catalog *>();
        QTRY_COMPARE(catalog->rowCount(), files.size());
        // Open all three before Qt delivers the first viewer's deferred delete.
        for (const auto &name : files) {
            icons->setCurrentIndex(catalog->find(root + "/" + name));
            QTest::keyClick(icons, Qt::Key_Return);
        }
        auto viewers = window.findChildren<QDialog *>("quickView");
        viewers.removeIf([](QDialog *viewer) { return !viewer->isVisible(); });
        QCOMPARE(viewers.size(), 1);
        QVERIFY(viewers.first()->windowTitle().startsWith(files.last()));
        QTRY_COMPARE(window.findChildren<QDialog *>("quickView").size(), 1);
        QTest::keyClick(viewers.first(), Qt::Key_Escape);
        QTRY_VERIFY(!window.findChild<QDialog *>("quickView"));
    }

    void queuedPictureNavigation() {
        const auto root = sandbox.filePath("queued-pictures");
        QVERIFY(QDir().mkdir(root));
        for (int i = 1; i <= 3; ++i) {
            QImage image(800 * i, 400, QImage::Format_RGB32);
            image.fill(Qt::blue);
            QVERIFY(image.save(root + "/" + QString::number(i) + ".png"));
        }
        Explorer window(root);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *icons = window.findChild<IconView *>();
        auto *catalog = window.findChild<Catalog *>();
        QTRY_COMPARE(catalog->rowCount(), 3);
        icons->setCurrentIndex(catalog->find(root + "/1.png"));
        QTest::keyClick(icons, Qt::Key_Space);
        auto *viewer = window.findChild<QDialog *>("quickView");
        QVERIFY(viewer);
        auto *picture = viewer->findChild<QLabel *>("picture");
        QToolButton *next = nullptr;
        for (auto *button : viewer->findChildren<QToolButton *>())
            if (button->text() == "Next picture")
                next = button;
        QVERIFY(next);
        // Both clicks precede publication of the sibling list and the first image.
        next->click();
        next->click();
        QTRY_COMPARE(picture->pixmap().width(), 2400);
        QVERIFY(viewer->windowTitle().startsWith("3.png"));
        QTRY_VERIFY(viewer->isActiveWindow());
        const auto fitted = picture->size();
        QVERIFY(fitted.width() < 2400);
        QTest::keyClick(viewer, Qt::Key_1, Qt::ControlModifier);
        QTRY_COMPARE(picture->width(), 2400);
        QTest::keyClick(viewer, Qt::Key_0, Qt::ControlModifier);
        QTRY_COMPARE(picture->size(), fitted);
        next->click();
        next->click();
        QTRY_COMPARE(picture->pixmap().width(), 1600);
        QVERIFY(viewer->windowTitle().startsWith("2.png"));
    }

    void pictureZoomResetsOnNextImage_data() {
        QTest::addColumn<bool>("multiple");
        QTest::newRow("next-image") << true;
        QTest::newRow("same-image") << false;
    }

    void pictureZoomResetsOnNextImage() {
        QFETCH(bool, multiple);
        const auto root = sandbox.filePath(QTest::currentDataTag());
        QVERIFY(QDir().mkpath(root));
        QImage image(160, 80, QImage::Format_RGB32);
        image.fill(Qt::blue);
        QVERIFY(image.save(root + "/first.png"));
        const QSize secondSize(120, 90);
        if (multiple)
            QVERIFY(image.scaled(secondSize).save(root + "/second.png"));
        Explorer window(root);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *icons = window.findChild<IconView *>();
        auto *catalog = window.findChild<Catalog *>();
        QTRY_COMPARE(catalog->rowCount(), multiple ? 2 : 1);
        icons->setCurrentIndex(catalog->find(root + "/first.png"));
        QTest::keyClick(icons, Qt::Key_Space);
        auto *viewer = window.findChild<QDialog *>("quickView");
        QVERIFY(viewer);
        QVERIFY(QTest::qWaitForWindowActive(viewer));
        auto *picture = viewer->findChild<QLabel *>("picture");
        QVERIFY(picture);
        QTRY_COMPARE(picture->pixmap().size(), image.size());
        QTest::keyClick(viewer, Qt::Key_Equal, Qt::ControlModifier);
        QTest::keyClick(viewer, Qt::Key_R, Qt::ControlModifier);
        QCOMPARE(picture->size(), image.size().transposed() * 1.25);
        QTest::keyClick(viewer, Qt::Key_Right);
        QTRY_COMPARE(picture->pixmap().size(), multiple ? secondSize : image.size());
        QCOMPARE(picture->size(), multiple ? secondSize : image.size().transposed() * 1.25);
    }

    void pictureTasks() {
        const auto root = sandbox.filePath("pictures");
        QVERIFY(QDir().mkpath(root));
        QVERIFY(art("computer").pixmap(48).save(root + "/first.png"));
        QVERIFY(art("folder").pixmap(48).save(root + "/second.png"));
        Explorer window(root);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *catalog = window.findChild<Catalog *>();
        QTRY_COMPARE(catalog->rowCount(), 2);
        QTest::qWait(30);
        bool viewed = false;
        for (auto *button : window.findChildren<QToolButton *>()) {
            if (button->text() != "View as a slide show" || !button->isVisible())
                continue;
            QTimer::singleShot(120, &window, [&] {
                auto *dialog = window.findChild<QDialog *>();
                if (!dialog)
                    return;
                viewed = dialog->windowTitle() == "Slide Show" && !dialog->findChild<QLabel *>()->pixmap().isNull();
                QTest::keyClick(dialog, Qt::Key_Right);
                QTest::keyClick(dialog, Qt::Key_Space);
                QTest::keyClick(dialog, Qt::Key_Escape);
                dialog->reject();
            });
            button->click();
            break;
        }
        QVERIFY(viewed);
    }

    void addressButtons() {
        const auto root = sandbox.filePath("Work & Play");
        const auto folder = root + "/子目录";
        QVERIFY(QDir().mkpath(folder));
        Explorer window(folder);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *address = window.findChild<AddressEdit *>();
        QVERIFY(address);
        auto segment = [&](const QString &path) -> QToolButton * {
            for (auto *part : address->findChildren<QToolButton *>())
                if (part->isVisible() && part->property("path").toString() == path)
                    return part;
            return nullptr;
        };
        QTRY_VERIFY(segment(folder));
        QVERIFY(segment(root));
        QCOMPARE(segment(folder)->accessibleName(), QStringLiteral("子目录"));
        QCOMPARE(segment(root)->accessibleName(), QStringLiteral("Work & Play"));
        auto choose = [](QWidget *target, const QPoint &point, const QString &label) {
            QTimer::singleShot(0, target, [label] {
                auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
                if (!menu)
                    return;
                for (auto *action : menu->actions()) {
                    if (action->text() == label) {
                        menu->setActiveAction(action);
                        QTest::keyClick(menu, Qt::Key_Return);
                        return;
                    }
                }
                menu->close();
            });
            QContextMenuEvent event(QContextMenuEvent::Mouse, point, target->mapToGlobal(point));
            QApplication::sendEvent(target, &event);
        };
        const QPoint blank(address->width() - 12, address->height() / 2);
        choose(segment(root), {4, 4}, "Copy path");
        QCOMPARE(QApplication::clipboard()->text(), root);
        choose(address, blank, "Copy current path");
        QCOMPARE(QApplication::clipboard()->text(), folder);
        const auto terminal = sandbox.filePath("xdg-terminal-exec");
        save(terminal, "#!/bin/sh\npwd > \"$0.directory\"\n");
        QVERIFY(QFile::setPermissions(terminal, QFile::ReadOwner | QFile::ExeOwner));
        const auto originalPath = qgetenv("PATH");
        const auto restorePath = qScopeGuard([originalPath] { qputenv("PATH", originalPath); });
        qputenv("PATH", sandbox.path().toUtf8());
        auto openTerminal = [&](QWidget *widget, const QPoint &point, const QString &directory) {
            choose(widget, point, "Open in terminal");
            QFile marker(terminal + ".directory");
            QTRY_COMPARE(marker.size(), directory.toUtf8().size() + 1);
            QVERIFY(marker.open(QIODevice::ReadOnly));
            QCOMPARE(marker.readAll(), directory.toUtf8() + '\n');
            QVERIFY(marker.remove());
        };
        openTerminal(segment(root), {4, 4}, root);
        openTerminal(address, blank, folder);
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTest::mouseClick(segment(root), Qt::LeftButton);
        QTRY_COMPARE(address->text(), root);
        QTest::mouseClick(address, Qt::LeftButton, {}, blank);
        QCOMPARE(address->selectedText(), root);
        QVERIFY(!segment(root));
        openTerminal(address, blank, root);
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        address->setFocus();
        address->setText(folder);
        QTest::keyClick(address, Qt::Key_Escape);
        QTRY_VERIFY(segment(root));
        QCOMPARE(address->text(), root);
        QTest::keyClick(window.findChild<IconView *>("icons"), Qt::Key_D, Qt::AltModifier);
        QCOMPARE(address->selectedText(), root);
        address->setText(folder);
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
        QTRY_VERIFY(segment(folder));
        choose(segment(root), {4, 4}, "Go to folder");
        QTRY_COMPARE(address->text(), root);
    }

    void headlessFolderViewMatchesExplorerActions() {
        QTemporaryDir config;
        QVERIFY(config.isValid());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, config.path());
        auto restore = qScopeGuard([this] {
            QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, sandbox.path());
        });
        const auto folder = sandbox.filePath("folder-options");
        QVERIFY(QDir().mkpath(folder));
        auto control = [&](const QJsonObject &changes) {
            QProcess worker;
            auto env = QProcessEnvironment::systemEnvironment();
            env.insert("XDG_CONFIG_HOME", config.path());
            env.insert("QT_QPA_PLATFORM", "no-display");
            worker.setProcessEnvironment(env);
            worker.start(QCoreApplication::applicationDirPath() + "/luna-files", {"--control"});
            const QJsonObject request{{"version", 1}, {"action", changes.isEmpty() ? "files.settings" : "files.configure"},
                                      {"arguments", QJsonObject{{"path", folder}, {"changes", changes}}}};
            worker.write(QJsonDocument(request).toJson());
            worker.closeWriteChannel();
            if (!worker.waitForFinished(10000) || worker.exitCode()) return QJsonObject{};
            return QJsonDocument::fromJson(worker.readAllStandardOutput()).object()["result"].toObject();
        };
        const auto initial = control({{"view", int(View::Details)}});
        QCOMPARE(initial["view"].toInt(), int(View::Details));
        {
            Explorer window(folder);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            QTRY_VERIFY(window.findChild<QTreeView *>("details")->isVisible());
            QAction *icons = nullptr;
            for (auto *action : window.findChildren<QAction *>())
                if (action->text().remove('&') == "Icons") icons = action;
            QVERIFY(icons);
            icons->trigger();
            QTRY_VERIFY(window.findChild<IconView *>("icons")->isVisible());
        }
        QCOMPARE(control({})["view"].toInt(), int(View::Icons));
        QCOMPARE(control({{"rememberViews", false}, {"view", int(View::Details)}})["view"].toInt(), int(View::Details));
        Explorer reopened(folder);
        reopened.show();
        QVERIFY(QTest::qWaitForWindowExposed(&reopened));
        QTRY_VERIFY(reopened.findChild<QTreeView *>("details")->isVisible());
    }

    void reorderButtons() {
        const auto first = sandbox.filePath("first");
        const auto last = sandbox.filePath("last");
        QVERIFY(QDir().mkpath(first));
        QVERIFY(QDir().mkpath(last));
        saveFavorites({first, last});
        QSettings settings(QSettings::IniFormat, QSettings::UserScope, "alextjy.luna", "files");
        settings.setValue("toolOrder", QStringList{"clamav", "archives", "diskTree", "mole", "veracrypt"});
        Explorer window(sandbox.path());
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto drag = [](QToolButton *from, QToolButton *to) {
            const auto end = from->mapFromGlobal(to->mapToGlobal(to->rect().center()));
            QTest::mousePress(from, Qt::LeftButton);
            QTest::mouseMove(from, end);
            QTest::mouseRelease(from, Qt::LeftButton, {}, end);
        };
        auto *archives = window.findChild<QToolButton *>("archives");
        QVERIFY(!window.findChild<QToolButton *>("clamav"));
        for (auto *action : window.findChildren<QAction *>())
            QVERIFY(!action->text().contains("ClamAV"));
        auto *diskTree = window.findChild<QToolButton *>("diskTree");
        auto *mole = window.findChild<QToolButton *>("mole");
        QVERIFY(archives && diskTree && mole);
        window.resize(480, 320);
        QTRY_VERIFY(diskTree->width() >= diskTree->iconSize().width() && diskTree->geometry().right() < window.width());
        drag(diskTree, archives);
        QTRY_VERIFY(diskTree->x() < archives->x());
        drag(mole, diskTree);
        QTRY_VERIFY(mole->x() < diskTree->x());
        QVERIFY(!settings.value("toolOrder").toStringList().contains("clamav"));
        const auto order = settings.value("toolOrder").toStringList();
        QCOMPARE(order.count("privacy"), 1);
        QVERIFY(!order.contains("veracrypt"));
        auto favorite = [&window](const QString &path) -> QToolButton * {
            for (auto *button : window.findChildren<QToolButton *>("link"))
                if (button->isVisible() && button->property("favoritePath") == path)
                    return button;
            return nullptr;
        };
        QTRY_VERIFY(favorite(first) && favorite(last) && favorite(last)->height() > QApplication::startDragDistance());
        drag(favorite(first), favorite(last));
        QCOMPARE(favoritePaths(), QStringList({last, first}));
        QCOMPARE(window.findChild<AddressEdit *>()->text(), sandbox.path());
        Explorer reopened(computer);
        reopened.show();
        QVERIFY(QTest::qWaitForWindowExposed(&reopened));
        QVERIFY(reopened.findChild<QToolButton *>("mole")->x() < reopened.findChild<QToolButton *>("diskTree")->x());
        auto *catalog = reopened.findChild<Catalog *>();
        QTRY_COMPARE(catalog->find(last).row(), 0);
        catalog->sort(Catalog::Name, Qt::AscendingOrder);
        QCOMPARE(catalog->find(first).row(), 0);
        settings.remove("toolOrder");
        settings.remove("favorites");
    }

    void missingComponents() {
        const auto bin = sandbox.filePath("no-components");
        QVERIFY(QDir().mkpath(bin));
        const auto previous = qgetenv("PATH");
        const auto restore = qScopeGuard([previous] { qputenv("PATH", previous); });
        qputenv("PATH", bin.toUtf8());
        Explorer window(sandbox.path());
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        for (const auto id : {"clamav", "syncthing", "mole", "veracrypt"}) {
            if (QString(id) == "mole" && !componentExecutable(Component::Mole).isEmpty())
                continue; // A user-level installation also works outside PATH.
            bool asked = false;
            QTimer::singleShot(0, &window, [&] {
                auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                if (!prompt)
                    return;
                asked = prompt->text().contains(id, Qt::CaseInsensitive) && prompt->button(QMessageBox::Yes)
                        && prompt->defaultButton() == prompt->button(QMessageBox::No);
                prompt->reject();
            });
            if (QString(id) == "clamav")
                QCOMPARE(ClamAV::run(), 0);
            else if (QString(id) == "veracrypt")
                window.findChild<QMenu *>("volumeMenu")->actions().first()->trigger();
            else
                QTest::mouseClick(window.findChild<QToolButton *>(id), Qt::LeftButton);
            QVERIFY(asked);
        }
        // A simulated successful installation resumes the action that requested it.
        save(bin + "/python3", "#!/bin/sh\n[ \"$3\" = component ] && [ \"$4\" = syncthing ] || exit 1\n"
                              "/usr/bin/cp \"$0\" \"$PATH/syncthing\"\n");
        QVERIFY(QFile::setPermissions(bin + "/python3", QFile::ReadOwner | QFile::ExeOwner));
        QTimer::singleShot(0, &window, [] {
            if (auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                prompt->button(QMessageBox::Yes)->click();
        });
        QTimer::singleShot(3000, &window, [] {
            if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
                dialog->reject();
        });
        QTest::mouseClick(window.findChild<QToolButton *>("syncthing"), Qt::LeftButton);
        QVERIFY(QFileInfo(bin + "/syncthing").isExecutable());
        QTRY_VERIFY(window.findChild<QDialog *>("syncthing"));
    }

    void navigation() {
        const auto root = sandbox.filePath("window");
        QVERIFY(QDir().mkpath(root + "/Folder"));
        save(root + "/Letter.txt", "abc");
        save(root + "/.hidden", "hidden");
        QVERIFY(art("computer").pixmap(48).save(root + "/picture.png"));
        Explorer window(root);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window, 1000));
        auto *icons = window.findChild<IconView *>("icons");
        auto *catalog = window.findChild<Catalog *>();
        auto *address = window.findChild<QComboBox *>("address");
        QVERIFY(icons && catalog && address);
        QTRY_COMPARE(catalog->rowCount(), 3);
        snapshot(window, "tiles");
        auto click = [icons, catalog, root](const QString &name) {
            const auto item = catalog->find(root + "/" + name);
            QVERIFY(item.isValid());
            const auto center = icons->visualRect(item).center();
            QTest::mouseClick(icons->viewport(), Qt::LeftButton, {}, center);
            QCOMPARE(icons->selectionModel()->selectedIndexes().first(), item);
        };
        click("Letter.txt");
        QTest::qWait(20);
        QTest::keyClick(icons, Qt::Key_C, Qt::ControlModifier);
        QTRY_VERIFY(QApplication::clipboard()->mimeData()->hasUrls());
        click("Folder");
        QCOMPARE(icons->selectionModel()->selectedIndexes().size(), 1);
        QTest::keyClick(icons, Qt::Key_Return);
        QTRY_COMPARE(address->currentText(), root + "/Folder");
        QTRY_COMPARE(catalog->rowCount(), 0);
        QCOMPARE(QApplication::clipboard()->mimeData()->urls().first().toLocalFile(), root + "/Letter.txt");
        QTest::keyClick(icons, Qt::Key_V, Qt::ControlModifier);
        QTRY_VERIFY(QFileInfo::exists(root + "/Folder/Letter.txt"));
        QTRY_COMPARE(catalog->rowCount(), 1);
        QVERIFY(window.isActiveWindow());
        for (auto *action : window.actions())
            if (action->text() == "&Undo")
                QVERIFY(action->isEnabled());
        QTest::keyClick(icons, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(catalog->rowCount(), 0);
        QVERIFY(QFileInfo::exists(root + "/Letter.txt"));
        QTest::keyClick(icons, Qt::Key_Left, Qt::AltModifier);
        QTRY_COMPARE(catalog->rowCount(), 3);
        QTest::keyClick(icons, Qt::Key_H, Qt::ControlModifier);
        QTRY_COMPARE(catalog->rowCount(), 4);
        QTest::keyClick(icons, Qt::Key_H, Qt::ControlModifier);
        QTRY_COMPARE(catalog->rowCount(), 3);

        QTest::keyClick(icons, Qt::Key_F3);
        auto *pattern = window.findChild<QLineEdit *>("pattern");
        QVERIFY(pattern->isVisible());
        auto *fields = window.findChild<QScrollArea *>("searchFields");
        QVERIFY(fields);
        QTRY_COMPARE(fields->verticalScrollBar()->maximum(), 0);
        snapshot(window, "search");
        pattern->setText("*.txt");
        QTest::keyClick(pattern, Qt::Key_Return);
        QTRY_COMPARE(catalog->rowCount(), 1);
        QCOMPARE(catalog->at(0).name, "Letter.txt");
        auto *details = window.findChild<QTreeView *>("details");
        QVERIFY(details->isVisible());
        QVERIFY(!details->isColumnHidden(Catalog::Folder));
        QTest::keyClick(details, Qt::Key_Backspace);
        QTRY_COMPARE(catalog->rowCount(), 3);
        QVERIFY(icons->isVisible());
        const auto added = root + "/after-search.txt";
        save(added, "external change");
        QTRY_VERIFY(catalog->find(added).isValid());
        QVERIFY(QFile::remove(added));
        QTRY_COMPARE(catalog->rowCount(), 3);
        QTest::keyClick(icons, Qt::Key_E, Qt::ControlModifier | Qt::ShiftModifier);
        auto *tree = window.findChild<QTreeView *>("tree");
        QVERIFY(tree->isVisible());
        snapshot(window, "folders");
        QTRY_VERIFY(tree->visualRect(tree->currentIndex()).intersects(tree->viewport()->rect()));
        QTest::keyClick(icons, Qt::Key_E, Qt::ControlModifier | Qt::ShiftModifier);
        icons->clearSelection();
        for (const auto &label : {"Filmstri&p", "T&humbnails", "Ico&ns", "&List", "&Details", "Tile&s"}) {
            auto *action = window.findChild<QActionGroup *>()->actions().first();
            for (auto *candidate : window.findChildren<QAction *>())
                if (candidate->text() == label)
                    action = candidate;
            QCOMPARE(action->text(), label);
            action->trigger();
            QTest::qWait(15);
            snapshot(window, QString(label).remove('&'));
            QCOMPARE(icons->currentIndex().data().toString(), "picture.png");
        }
        icons->selectAll();
        for (auto *action : window.findChildren<QAction *>())
            if (action->text() == "&Invert Selection")
                action->trigger();
        QVERIFY(!icons->selectionModel()->hasSelection());

        QTest::keyClick(icons, Qt::Key_N, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(QFileInfo(root + "/New Folder").isDir());
        QTRY_VERIFY(icons->findChild<QLineEdit *>());
        auto *editor = icons->findChild<QLineEdit *>();
        editor->setText("My Folder");
        QTest::keyClick(editor, Qt::Key_Return);
        QTRY_VERIFY(QFileInfo(root + "/My Folder").isDir());
        QTRY_VERIFY(catalog->find(root + "/My Folder").isValid());
        QTest::keyClick(icons, Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(catalog->find(root + "/New Folder").isValid());
        QTest::keyClick(icons, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(catalog->rowCount(), 3);
        QVERIFY(!QFileInfo::exists(root + "/New Folder"));
        QTest::keyClick(icons, Qt::Key_L, Qt::ControlModifier);
        address->setEditText(root + "/Folder");
        QTest::keyClick(address->lineEdit(), Qt::Key_Return);
        QTRY_COMPARE(address->currentData().toString(), root + "/Folder");
    }

    void filterAndSelection() {
        const auto root = sandbox.filePath("filter");
        QVERIFY(QDir().mkpath(root + "/other"));
        save(root + "/other/nested.txt", "excluded");
        save(root + "/工作.txt", "ab");
        save(root + "/Work.TXT", "a");
        save(root + "/Work.pdf", "larger");
        Explorer window(root);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *catalog = window.findChild<Catalog *>();
        auto *icons = window.findChild<IconView *>();
        auto *filter = window.findChild<QLineEdit *>("filter");
        auto *empty = window.findChild<QLabel *>("emptyState");
        QTRY_COMPARE(catalog->rowCount(), 4);
        const auto item = catalog->find(root + "/工作.txt");
        QCOMPARE(item.data(Qt::AccessibleTextRole).toString(), QStringLiteral("工作.txt"));
        QCOMPARE(item.data(Qt::AccessibleDescriptionRole).toString().section('\n', 0, 0), root + "/工作.txt");
        icons->setCurrentIndex(item);
        QTest::keyClick(icons, Qt::Key_Slash);
        QVERIFY(filter->hasFocus());
        filter->setText("*.txt");
        QCOMPARE(catalog->rowCount(), 2);
        QCOMPARE(catalog->totalCount(), 4);
        catalog->sort(Catalog::Size, Qt::DescendingOrder);
        QCOMPARE(icons->currentIndex(), catalog->index(0, 0));
        QCOMPARE(icons->currentIndex().data().toString(), "工作.txt");
        filter->setText("work.");
        QCOMPARE(catalog->rowCount(), 2);
        QVERIFY(!icons->selectionModel()->hasSelection());
        filter->setText("nothing");
        QVERIFY(empty->isVisible());
        filter->setText("工作");
        QVERIFY(!empty->isVisible());
        QTest::keyClick(filter, Qt::Key_Return);
        QVERIFY(icons->hasFocus());
        QTest::keyClick(icons, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(QApplication::clipboard()->text(), root + "/工作.txt");
        QTest::keyClick(icons, Qt::Key_Escape);
        QCOMPARE(catalog->rowCount(), 4);
        QCOMPARE(icons->currentIndex().data().toString(), "工作.txt");
        filter->setText("*.txt");
        save(root + "/new.txt", "test");
        QTRY_COMPARE(catalog->rowCount(), 3);
        QTest::keyClick(icons, Qt::Key_N, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(icons->findChild<QLineEdit *>());
        QVERIFY(filter->text().isEmpty());
        QCOMPARE(icons->currentIndex().data().toString(), "New Folder");
        QTest::keyClick(icons->findChild<QLineEdit *>(), Qt::Key_Escape);
    }

    void keyboardAndLayout() {
        const auto root = sandbox.filePath("keyboard");
        QVERIFY(QDir().mkpath(root + "/Folder.v2"));
        save(root + "/Draft.v2.txt", "draft");
        Explorer window(root);
        window.resize(480, 300);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *catalog = window.findChild<Catalog *>();
        auto *icons = window.findChild<IconView *>();
        auto *details = window.findChild<QTreeView *>("details");
        auto *sidebar = window.findChild<QStackedWidget *>("sidebar");
        auto *filter = window.findChild<QLineEdit *>("filter");
        QTRY_COMPARE(catalog->rowCount(), 2);
        QTest::keyClick(icons, Qt::Key_F9);
        QVERIFY(!sidebar->isVisible());
        QTest::keyClick(icons, Qt::Key_F9);
        QVERIFY(sidebar->isVisible());
        QTest::keyClick(icons, Qt::Key_F, Qt::ControlModifier);
        auto *pattern = window.findChild<QLineEdit *>("pattern");
        QTRY_VERIFY(pattern->hasFocus());
        pattern->setText("*.txt");
        QTest::keyClick(pattern, Qt::Key_Escape);
        QVERIFY(!pattern->isVisible());
        QTRY_VERIFY(icons->hasFocus());
        QTest::keyClick(icons, Qt::Key_F3);
        QCOMPARE(pattern->selectedText(), "*.txt");
        QTest::keyClick(pattern, Qt::Key_E, Qt::ControlModifier | Qt::ShiftModifier);
        auto *tree = window.findChild<QTreeView *>("tree");
        QTRY_VERIFY(tree->hasFocus());
        QTest::keyClick(tree, Qt::Key_Escape);
        QTRY_VERIFY(icons->hasFocus());
        QTest::keyClick(icons, Qt::Key_K, Qt::ControlModifier);
        QVERIFY(filter->hasFocus());
        filter->setText("draft");
        QTest::keyClick(filter, Qt::Key_Return);
        QTRY_VERIFY(icons->hasFocus());
        for (auto *area : {static_cast<QAbstractItemView *>(icons), static_cast<QAbstractItemView *>(details)}) {
            if (area == details) {
                for (auto *action : window.findChildren<QAction *>())
                    if (action->text() == "&Details")
                        action->trigger();
            }
            QVERIFY(area->isVisible());
            QCOMPARE(area->currentIndex().data().toString(), "Draft.v2.txt");
            QTest::keyClick(area, Qt::Key_F2);
            QTRY_VERIFY(area->findChild<QLineEdit *>());
            auto *editor = area->findChild<QLineEdit *>();
            QTRY_COMPARE(editor->selectedText(), "Draft.v2");
            QTest::keyClick(editor, Qt::Key_Escape);
            QTRY_VERIFY(!area->findChild<QLineEdit *>());
            QCOMPARE(filter->text(), "draft");
        }
        QTest::keyClick(details, Qt::Key_Escape);
        QCOMPARE(catalog->rowCount(), 2);
        details->setCurrentIndex(catalog->find(root + "/Folder.v2"));
        QTest::keyClick(details, Qt::Key_F2);
        QTRY_VERIFY(details->findChild<QLineEdit *>());
        auto *editor = details->findChild<QLineEdit *>();
        QCOMPARE(editor->selectedText(), "Folder.v2");
        QTest::keyClick(editor, Qt::Key_Escape);
    }

    void filteredRecycleBin() {
        const auto prefix = QFileInfo(sandbox.path()).fileName();
        const auto visible = sandbox.filePath(prefix + "-visible.txt");
        const auto hidden = sandbox.filePath(prefix + "-hidden.txt");
        save(visible, "restore");
        save(hidden, "keep in trash");
        const auto removed = Files::apply({{Action::Trash, visible, {}}, {Action::Trash, hidden, {}}});
        QCOMPARE(removed.completed, 2);
        Explorer window(recycleBin);
        window.show();
        auto *filter = window.findChild<QLineEdit *>("filter");
        auto *catalog = window.findChild<Catalog *>();
        filter->setText(QFileInfo(visible).fileName());
        QTRY_COMPARE(catalog->rowCount(), 1);
        const auto actions = window.actions();
        const auto empty = std::find_if(actions.cbegin(), actions.cend(), [](QAction *action) {
            return action->text() == "Empty Recycle Bin";
        });
        QVERIFY(empty != actions.cend());
        QVERIFY(!(*empty)->isEnabled());
        auto *restore = window.findChild<QToolButton *>("restoreItems");
        QVERIFY(restore && restore->isEnabled());
        QCOMPARE(restore->text(), "Restore visible items");
        restore->click();
        QTRY_VERIFY(QFile::exists(visible));
        QTRY_COMPARE(catalog->rowCount(), 0);
        QVERIFY(!QFile::exists(hidden));
        filter->setText(prefix);
        QCOMPARE(catalog->rowCount(), 1);
        QCOMPARE(catalog->at(0).original, hidden);
        filter->clear();
        QVERIFY((*empty)->isEnabled());
    }

    void switchTabsDuringUp() {
        const auto root = sandbox.filePath("up-and-switch");
        const auto child = root + "/second";
        QVERIFY(QDir().mkpath(root + "/first"));
        QVERIFY(QDir().mkdir(child));
        Explorer window(child);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *icons = window.findChild<IconView *>();
        auto *catalog = window.findChild<Catalog *>();
        auto *tabs = window.findChild<QTabBar *>("locations");
        QTest::keyClick(icons, Qt::Key_Backspace);
        QCOMPARE(window.findChild<AddressEdit *>()->text(), root);
        // Leave before the parent folder's scan can publish the selection.
        QTest::keyClick(icons, Qt::Key_T, Qt::ControlModifier);
        QCOMPARE(tabs->currentIndex(), 1);
        QTRY_COMPARE(catalog->rowCount(), 2);
        QVERIFY(!icons->selectionModel()->hasSelection());
        QTest::keyClick(icons, Qt::Key_Tab, Qt::ControlModifier);
        QCOMPARE(tabs->currentIndex(), 0);
        QTRY_COMPARE(catalog->rowCount(), 2);
        QVERIFY(icons->selectionModel()->isSelected(catalog->find(child)));
        QCOMPARE(icons->currentIndex(), catalog->find(child));
    }

    void tabHistory() {
        const auto root = sandbox.filePath("tabs");
        const auto child = root + "/Design & art";
        QVERIFY(QDir().mkpath(child + "/Drafts"));
        for (int i = 0; i < 60; ++i)
            save(root + "/Design " + QString::number(i) + ".txt", "x");
        save(root + "/Notes.md", "y");
        Explorer window(root);
        window.resize(720, 420);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *tabs = window.findChild<QTabBar *>("locations");
        auto *icons = window.findChild<IconView *>();
        auto *catalog = window.findChild<Catalog *>();
        auto *filter = window.findChild<QLineEdit *>("filter");
        auto *address = window.findChild<AddressEdit *>();
        QTRY_COMPARE(catalog->rowCount(), 62);
        QVERIFY(!tabs->isVisible());
        filter->setText("design");
        icons->setCurrentIndex(catalog->find(child));
        QTest::mouseClick(icons->viewport(), Qt::MiddleButton, {}, icons->visualRect(icons->currentIndex()).center());
        QTRY_COMPARE(catalog->rowCount(), 1);
        QCOMPARE(address->text(), child);
        QVERIFY(tabs->isVisible());
        QVERIFY(filter->text().isEmpty());
        icons->setCurrentIndex(catalog->index(0, 0));
        QTest::keyClick(icons, Qt::Key_Return);
        QTRY_COMPARE(address->text(), child + "/Drafts");
        QTest::keyClick(icons, Qt::Key_Tab, Qt::ControlModifier);
        QTRY_COMPARE(catalog->rowCount(), 61);
        QCOMPARE(filter->text(), "design");
        QCOMPARE(icons->currentIndex().data().toString(), "Design & art");
        icons->verticalScrollBar()->setValue(135);
        QCOMPARE(icons->verticalScrollBar()->value(), 135);
        QTest::keyClick(icons, Qt::Key_Tab, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(address->text(), child + "/Drafts");
        QTest::keyClick(icons, Qt::Key_Left, Qt::AltModifier);
        QTRY_COMPARE(address->text(), child);
        QTRY_COMPARE(catalog->rowCount(), 1);
        tabs->moveTab(1, 0);
        QCOMPARE(address->text(), child);
        QTest::keyClick(icons, Qt::Key_W, Qt::ControlModifier);
        QTRY_COMPARE(catalog->rowCount(), 61);
        QCOMPARE(icons->verticalScrollBar()->value(), 135);
        QCOMPARE(address->text(), root);
        QCOMPARE(tabs->count(), 1);
        QTest::keyClick(icons, Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(catalog->rowCount(), 1);
        QCOMPARE(address->text(), child);
        QTest::keyClick(icons, Qt::Key_Right, Qt::AltModifier);
        QTRY_COMPARE(address->text(), child + "/Drafts");
        QTest::keyClick(icons, Qt::Key_W, Qt::ControlModifier);
        QTRY_COMPARE(catalog->rowCount(), 61);
        QTest::keyClick(icons, Qt::Key_T, Qt::ControlModifier);
        QTRY_COMPARE(catalog->rowCount(), 62);
        QTest::mouseClick(tabs, Qt::MiddleButton, {}, tabs->tabRect(0).center());
        QCOMPARE(tabs->count(), 1);
        QVERIFY(filter->text().isEmpty());
        QCOMPARE(address->text(), root);
    }

    void backgroundNavigationKeys() {
        const auto folder = sandbox.filePath("background");
        QVERIFY(QDir().mkdir(folder));
        Explorer window(sandbox.path());
        window.show();
        QWidget foreground;
        foreground.show();
        QVERIFY(QTest::qWaitForWindowActive(&foreground));
        auto *icons = window.findChild<IconView *>();
        auto *address = window.findChild<AddressEdit *>();
        auto *filter = window.findChild<QLineEdit *>("filter");
        QTest::keyClick(icons, Qt::Key_L, Qt::ControlModifier);
        QCOMPARE(address->selectedText(), sandbox.path());
        QTest::keyClicks(address, folder);
        QTest::keyClick(address, Qt::Key_Return);
        QTRY_COMPARE(window.findChild<QComboBox *>("address")->currentData().toString(), folder);
        QTest::keyClick(icons, Qt::Key_Left, Qt::AltModifier);
        QTRY_COMPARE(address->text(), sandbox.path());
        QTest::keyClick(icons, Qt::Key_K, Qt::ControlModifier);
        QCOMPARE(window.focusWidget(), filter);
        QVERIFY(foreground.isActiveWindow());
    }

    void accessibleWindows() {
        Explorer window(computer);
        window.show();
        auto *root = QAccessible::queryAccessibleInterface(&window);
        QVERIFY(root);
        QCOMPARE(root->role(), QAccessible::Window);
        QCOMPARE(root->text(QAccessible::Name), window.windowTitle());
        window.setWindowTitle("Documents");
        QCOMPARE(root->text(QAccessible::Name), window.windowTitle());

        QWidget child(&window);
        auto *panel = QAccessible::queryAccessibleInterface(&child);
        QVERIFY(panel);
        QCOMPARE(panel->role(), QAccessible::Client);
        QDialog dialog(nullptr, Qt::Window);
        auto *prompt = QAccessible::queryAccessibleInterface(&dialog);
        QVERIFY(prompt);
        QCOMPARE(prompt->role(), QAccessible::Dialog);
    }

    void computerGroups() {
        const auto custom = sandbox.filePath("My favorite");
        QVERIFY(QDir().mkpath(custom));
        saveFavorites({custom});
        Explorer window(computer);
        window.show();
        auto *icons = window.findChild<IconView *>("icons");
        auto *catalog = window.findChild<Catalog *>();
        QTRY_VERIFY(catalog->rowCount() > 0);
        QTRY_VERIFY(icons->visualRect(catalog->index(0, 0)).top() >= 30);
        QTRY_VERIFY(catalog->rowCount() >= 1);
        QCOMPARE(catalog->at(0).path(), custom);
        QCOMPARE(catalog->at(0).group, "Favorites");
        saveFavorites({custom, sandbox.path()});
        QTRY_VERIFY(catalog->find(sandbox.path()).isValid());
        saveFavorites({custom});
        QTRY_VERIFY(!catalog->find(sandbox.path()).isValid());
        const auto disks = drives();
        if (disks.isEmpty())
            QSKIP("No hardware disks available in this environment");
        QTRY_VERIFY(catalog->find(disks.first().path()).isValid());
        const auto root = catalog->find(disks.first().path());
        QVERIFY(root.isValid());
        QVERIFY(catalog->at(root.row()).disk());
        QVERIFY(root.row() > 0);
        icons->setCurrentIndex(root);
        QAction *properties = nullptr;
        for (auto *action : window.actions())
            if (action->shortcut() == QKeySequence("Alt+Return"))
                properties = action;
        QVERIFY(properties);
        QTRY_VERIFY(properties->isEnabled());
        bool showedDrive = false;
        QTimer::singleShot(100, &window, [&] {
            auto *dialog = window.findChild<QDialog *>();
            if (!dialog)
                return;
            for (auto *label : dialog->findChildren<QLabel *>())
                if (label->text() == "Capacity")
                    showedDrive = true;
            const auto directory = qEnvironmentVariable("LUNA_SCREENSHOTS");
            if (!directory.isEmpty())
                dialog->grab().save(directory + "/drive.png");
            dialog->accept();
        });
        properties->trigger();
        QVERIFY(showedDrive);
        icons->clearSelection();
        window.resize(560, 390);
        QTest::qWait(60);
        snapshot(window, "narrow");
        QTest::keyClick(icons, Qt::Key_L, Qt::ControlModifier);
        auto *address = window.findChild<QComboBox *>("address");
        address->setEditText(sandbox.path());
        QTest::keyClick(address->lineEdit(), Qt::Key_Return);
        QTRY_VERIFY(catalog->rowCount() > 0);
        QTRY_VERIFY(icons->visualRect(catalog->index(0, 0)).top() < 30);
    }

    void scriptFonts() {
        const auto locale = QLocale();
        const auto restore = qScopeGuard([&] { QLocale::setDefault(locale); });
        const struct {
            QString code, family, text;
        } samples[] = {
            {"en", "Inter", "My Computer"},
            {"zh-CN", "Noto Sans CJK SC", "我的电脑"},
            {"zh-TW", "Noto Sans CJK TC", "我的電腦"},
            {"ar", "Noto Sans Arabic UI", "الإعدادات"},
            {"ur", "Noto Sans Arabic UI", "میرا کمپیوٹر"},
            {"bn", "Noto Sans Bengali UI", "আমার কম্পিউটার"},
            {"hi", "Noto Sans Devanagari UI", "मेरा कंप्यूटर"},
        };
        for (const auto &sample : samples) {
            QLocale::setDefault(QLocale(sample.code));
            auto font = K1::font(14);
            QCOMPARE(font.pixelSize(), 14);
            QCOMPARE(font.families().first(), QString("Inter"));
            QCOMPARE(font.families().last(), QString("sans-serif"));
            // Minimal CI images may have only DejaVu. Check actual shaping
            // wherever the script's system fonts are available.
            if (!QFontDatabase::hasFamily(sample.family))
                continue;
            QVERIFY2(font.families().contains(sample.family), qPrintable(sample.code));
            for (bool bold : {false, true}) {
                font.setBold(bold);
                QTextLayout layout(sample.text + " 123", font);
                layout.beginLayout();
                layout.createLine();
                layout.endLayout();
                const auto runs = layout.glyphRuns();
                QVERIFY(!runs.isEmpty());
                for (const auto &run : runs)
                    QVERIFY2(!run.glyphIndexes().contains(0), qPrintable(sample.code));
            }
        }
    }

    void languageChangesBetweenWindows() {
        const auto path = sandbox.filePath("config/omarchy/language");
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        const auto previous = qgetenv("OMARCHY_LANGUAGE_FILE");
        const auto locale = QLocale();
        const auto title = qApp->applicationDisplayName();
        const auto restore = qScopeGuard([&] {
            if (previous.isNull())
                qunsetenv("OMARCHY_LANGUAGE_FILE");
            else
                qputenv("OMARCHY_LANGUAGE_FILE", previous);
            QLocale::setDefault(locale);
            qApp->setApplicationDisplayName(title);
            K1::applyFont();
        });
        qunsetenv("OMARCHY_LANGUAGE_FILE");
        save(path, "zh-CN\n");
        {
            Language language;
            language.followChanges();
            QCOMPARE(locationName(computer), QString("我的电脑"));
            QCOMPARE(fileCount(1), QString("1 个文件"));
            {
                Explorer window(sandbox.path());
                window.show();
                const auto *menu = window.findChild<QMenuBar *>();
                QVERIFY(menu && !menu->actions().isEmpty());
                QCOMPARE(menu->actions().first()->text(), QString("文件(&F)"));
                snapshot(window, "zh-CN");
                QSaveFile change(path);
                QVERIFY(change.open(QIODevice::WriteOnly));
                change.write("zh-TW\n");
                QVERIFY(change.commit());
                QTest::qWait(80);
                QCOMPARE(locationName(computer), QString("我的电脑"));
                QVERIFY(window.close());
            }
            QTRY_COMPARE(locationName(computer), QString("我的電腦"));
            QCOMPARE(QLocale().territory(), QLocale::Taiwan);
            QVERIFY(qApp->styleSheet().contains(qApp->font().family()));
            if (QFontDatabase::hasFamily("Noto Sans CJK TC"))
                QVERIFY(qApp->styleSheet().contains("Noto Sans CJK TC"));
            QCOMPARE(fileCount(2), QString("2 個檔案"));
            {
                Explorer window(sandbox.path());
                const auto *menu = window.findChild<QMenuBar *>();
                QVERIFY(menu && !menu->actions().isEmpty());
                QCOMPARE(menu->actions().first()->text(), QString("檔案(&F)"));
                snapshot(window, "zh-TW");
            }
            QVERIFY(QFile::remove(path));
            QTRY_COMPARE(locationName(computer), QString("My Computer"));
            QCOMPARE(qApp->font().pixelSize(), K1::body);
            QCOMPARE(fileCount(1), QString("1 file"));
            QCOMPARE(fileCount(0), QString("0 files"));
            save(path, "pt-AO\n");
            QTRY_COMPARE(locationName(computer), QString("O meu computador"));
            save(path, "pt_BR.UTF-8\n");
            QTRY_COMPARE(locationName(computer), QString("Meu computador"));
            QCOMPARE(QLocale().territory(), QLocale::Brazil);
            save(path, "es-419\n");
            QTRY_COMPARE(locationName(computer), QString("Mi PC"));
            save(path, "es_Latn_ES.UTF-8\n");
            QTRY_COMPARE(QLocale().territory(), QLocale::Spain);
            QCOMPARE(locationName(computer), QString("Mi PC"));
            save(path, "unknown\n");
            QTRY_COMPARE(locationName(computer), QString("My Computer"));
        }
        const auto overridePath = sandbox.filePath("override");
        save(overridePath, "zh-TW\n");
        qputenv("OMARCHY_LANGUAGE_FILE", overridePath.toUtf8());
        Language overrideLanguage;
        QCOMPARE(locationName(computer), QString("我的電腦"));
    }
};

QTEST_MAIN(ExplorerTests)
#include "explorer_tests.moc"
