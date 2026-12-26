#include "explorer.h"
#include "app_properties.h"
#include "archives.h"
#include "archive_dialog.h"
#include "clamav.h"
#include "components.h"
#include "localsend.h"
#include "localsend_web.h"
#include "send.h"
#include "mihomo.h"
#include "package_browser.h"
#include "preview.h"
#include "syncthing.h"
#include "tailscale.h"
#include "terminal.h"
#include "treemap.h"
#include "virustotal.h"

#include <unistd.h>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDBusConnectionInterface>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QTreeWidget>
#include <QProcess>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QInputDialog>
#include <QMessageBox>
#include <QMediaPlayer>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QPdfView>
#include <QPdfPageNavigator>
#include <QPdfWriter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QSslSocket>
#include <QStandardPaths>
#include <QTabBar>
#include <QTabWidget>
#include <QTableView>
#include <QTextBlock>
#include <QTextEdit>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QToolButton>
#include <QUrlQuery>
#include <QUuid>
#include <QtTest>
#include <QScreen>
#ifdef QT_WEBENGINEWIDGETS_LIB
#include <QWebEngineProfile>
#include <QWebEngineView>
#endif

class BrowserReceiver final : public QObject {
    Q_OBJECT
signals:
    void opened(const QUrl &url);
};
#include <algorithm>

class VirusTotalReply final : public QNetworkReply {
public:
    explicit VirusTotalReply(QObject *parent) : QNetworkReply(parent) {
        open(QIODevice::ReadOnly);
    }
    void respond(int code, const QByteArray &json = {}) {
        data = json;
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, code);
        setFinished(true);
        emit finished();
    }
    void abort() override { respond(0); }
private:
    qint64 readData(char *dest, qint64 count) override {
        if (data.isEmpty())
            return -1;
        const auto n = qMin<qint64>(count, data.size());
        memcpy(dest, data.constData(), n);
        data.remove(0, n);
        return n;
    }
    QByteArray data;
};

class VirusTotalNetwork final : public QNetworkAccessManager {
public:
    QList<QNetworkRequest> requests;
    QByteArray body;
    VirusTotalReply *reply = nullptr;
    QNetworkReply *createRequest(Operation, const QNetworkRequest &request, QIODevice *outgoing) override {
        requests << request;
        body = outgoing ? outgoing->readAll() : QByteArray();
        reply = new VirusTotalReply(this);
        return reply;
    }
};

class ToolsTests : public QObject {
    Q_OBJECT
    QTemporaryDir root;
    QString downloads;
    static void write(const QString &path, const QByteArray &body) {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(body), body.size());
    }
    static QByteArray read(const QString &path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            return {};
        return file.readAll();
    }

    static QPushButton *button(QWidget *parent, const QString &title) {
        if (parent)
            for (auto *button : parent->findChildren<QPushButton *>())
                if (button->text() == title && button->isVisible())
                    return button;
        return nullptr;
    }
    static QDialog *dialog(const QString &title) {
        for (auto *window : qApp->topLevelWidgets())
            if (window->isVisible() && window->windowTitle() == title)
                return qobject_cast<QDialog *>(window);
        return nullptr;
    }

    static bool enabledOnlyWithSelection(QAbstractItemView *view, QPushButton *action) {
        const auto index = view->currentIndex();
        if (!index.isValid() || !action || !action->isEnabled())
            return false;
        view->clearSelection();
        const bool disabled = view->currentIndex() == index && !action->isEnabled();
        view->selectionModel()->select(index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        return disabled && action->isEnabled();
    }

private slots:
    void initTestCase() {
        QVERIFY(root.isValid());
        downloads = root.filePath("inbox");
        qputenv("XDG_CONFIG_HOME", root.filePath("config").toUtf8());
        qputenv("XDG_DATA_HOME", root.filePath("data").toUtf8());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, root.path());
        write(root.filePath("config/user-dirs.dirs"), "XDG_DOWNLOAD_DIR=\"" + downloads.toUtf8() + "\"\n");
        QCOMPARE(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), downloads);
        applySkin();
    }

    void packageBrowser() {
        const auto bin = root.filePath("packages");
        const auto path = qgetenv("PATH");
        const auto restore = qScopeGuard([path] { qputenv("PATH", path); });
        write(bin + "/python3", R"sh(#!/bin/sh
if [ "$3" = installed ]; then
    echo '{"Pacman":{"items":[
        {"name":"lib","version":"2","size":"900 KiB","sizeBytes":921600,"automatic":true,"removable":true,
         "requiredBy":["app"],"optionalFor":["other"],"depends":["app"]},
        {"name":"unused","version":"1","automatic":true,"orphan":true,"removable":true}]},
        "AUR":{"items":[{"name":"app","version":"1","size":"2 MiB","sizeBytes":2097152,
         "description":"Video player","removable":true,"depends":["lib"]}]},
        "mise":{"items":[{"name":"app","version":"3"}]}}'
else
    echo '{"Pacman":{"items":[{"name":"lib","version":"2"},{"name":"editor","version":"4"}]}}'
fi
)sh");
        QVERIFY(QFile::setPermissions(bin + "/python3", QFile::ReadOwner | QFile::ExeOwner));
        qputenv("PATH", bin.toUtf8());
        PackageBrowser browser;
        auto report = QJsonDocument::fromJson(R"({"AUR":{"items":[["app","1","2"]]}})").object();
        browser.setReport(report);
        browser.show();
        QSignalSpy status(&browser, &PackageBrowser::statusChanged);
        for (int i = 0; i < 20; ++i)
            browser.refresh();
        QTRY_COMPARE(browser.installedCount(), 4);
        QCOMPARE(status.count(), 2);
        auto *table = browser.findChild<QTreeWidget *>("packages");
        auto *tabs = browser.findChild<QTabBar *>();
        tabs->setCurrentIndex(1);
        QCOMPARE(table->topLevelItemCount(), 1);
        QCOMPARE(table->currentItem()->text(3), "2");
        auto *updateDetails = browser.findChild<QTextEdit *>("updateDetails");
        QVERIFY(updateDetails && updateDetails->isReadOnly());
        QVERIFY(updateDetails->toPlainText().contains("1 → 2"));
        QVERIFY(updateDetails->toPlainText().contains("Video player"));
        QTRY_VERIFY(table->columnWidth(1) >= table->fontMetrics().horizontalAdvance(table->currentItem()->text(1)) + 4);
        for (auto *link : browser.findChildren<QToolButton *>("link"))
            if (link->isVisible())
                QTRY_VERIFY(link->width() >= link->sizeHint().width());
        QVERIFY(button(&browser, "Uninstall") && button(&browser, "Uninstall")->isEnabled());
        auto *tree = browser.findChild<QTreeWidget *>("depends");
        QCOMPARE(tree->topLevelItemCount(), 1);
        auto *lib = tree->topLevelItem(0);
        lib->setExpanded(true);
        QCOMPARE(lib->childCount(), 1);
        QVERIFY(lib->child(0)->text(0).contains("(cycle)"));
        QSignalSpy resets(table->model(), &QAbstractItemModel::modelReset);
        for (int i = 1; i <= 20; ++i) {
            report["checkedAt"] = i;
            browser.setReport(report);
        }
        QVERIFY(tree->topLevelItem(0)->isExpanded());
        QCOMPARE(resets.count(), 0);
        tree->itemActivated(tree->topLevelItem(0), 0);
        QVERIFY(!updateDetails->isVisible());
        QCOMPARE(browser.findChild<QTreeWidget *>("requiredBy")->topLevelItemCount(), 1);
        browser.refresh();
        QTRY_VERIFY(!browser.loading());
        QVERIFY(button(&browser, "Back"));
        button(&browser, "Back")->click();

        const auto fullSize = browser.size();
        browser.resize(488, 172);
        QToolButton *details = nullptr;
        for (auto *tool : browser.findChildren<QToolButton *>())
            if (tool->accessibleName() == "Package details") details = tool;
        QVERIFY(details && details->isVisible());
        QVERIFY(table->isVisible() && !tree->isVisible());
        details->click();
        QVERIFY(tree->isVisible() && !table->isVisible());
        QVERIFY(updateDetails->isVisible());
        QTest::keyClick(&browser, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(table->isVisible());
        QCOMPARE(table->currentItem()->text(0), "app");
        browser.resize(fullSize);

        tabs->setCurrentIndex(2);
        auto *search = browser.findChild<QLineEdit *>();
        search->setText("editor");
        QTest::keyClick(search, Qt::Key_Return);
        QTRY_COMPARE(table->topLevelItemCount(), 2);
        QCOMPARE(table->currentItem()->text(0), "editor");
        QVERIFY(button(&browser, "Install") && button(&browser, "Install")->isEnabled());
        table->setCurrentItem(table->topLevelItem(1));
        QCOMPARE(table->currentItem()->text(2), "2");
        QVERIFY(!button(&browser, "Install"));

        tabs->setCurrentIndex(0);
        QVERIFY(search->text().isEmpty());
        auto filter = [&](const QString &label) {
            for (auto *link : browser.findChildren<QToolButton *>("link")) {
                if (link->text() == label) {
                    link->click();
                    return;
                }
            }
            QFAIL("Missing package filter");
        };
        filter("Orphans");
        QCOMPARE(table->currentItem()->text(0), "unused");
        filter("All packages");
        search->setText("app player");
        QCOMPARE(table->currentItem()->text(1), "AUR / local");
        search->clear();
        table->sortByColumn(4, Qt::DescendingOrder);
        QCOMPARE(table->topLevelItem(0)->text(4), "2 MiB");
        QCOMPARE(table->topLevelItem(1)->text(4), "900 KiB");
        table->setCurrentItem(table->topLevelItem(1));
        QSignalSpy requests(&browser, &PackageBrowser::packageRequested);
        QString impact;
        bool cancelDefault = false;
        QTimer::singleShot(0, this, [&] {
            auto *preview = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!preview)
                return;
            if (auto *affected = preview->findChild<QPlainTextEdit *>())
                impact = affected->toPlainText();
            cancelDefault = button(preview, "Cancel") && button(preview, "Cancel")->isDefault();
            preview->reject();
        });
        button(&browser, "Uninstall")->click();
        QVERIFY(impact.contains("app") && impact.contains("other"));
        QVERIFY(cancelDefault);
        QVERIFY(requests.isEmpty());
        table->topLevelItem(0)->setSelected(true);
        browser.refresh();
        QTRY_VERIFY(!browser.loading());
        QCOMPARE(table->selectedItems().size(), 2);
        QVERIFY(button(&browser, "Uninstall (2)"));
        QTimer::singleShot(0, this, [&] {
            auto *preview = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!preview)
                return;
            if (auto *affected = preview->findChild<QPlainTextEdit *>())
                impact = affected->toPlainText();
            preview->accept();
        });
        button(&browser, "Uninstall (2)")->click();
        QVERIFY(!impact.contains("app") && impact.contains("other"));
        QCOMPARE(requests.size(), 1);
        auto args = requests.takeFirst().first().toStringList();
        QCOMPARE(args.size(), 8);
        QCOMPARE(args.mid(0, 2), QStringList({"package", "remove"}));
        QVERIFY(args.contains("Pacman") && args.contains("AUR"));
        filter("Pacman");
        filter("All sources");
        QCOMPARE(table->selectedItems().size(), 1);
        QCOMPARE(table->selectedItems().first()->text(0), "lib");

        tabs->setCurrentIndex(1);
        browser.setReport(QJsonDocument::fromJson(R"({
            "Pacman":{"items":[["lib","2","3"],["unused","1","2"]]},
            "AUR":{"items":[["app","1","2"]]}})").object());
        browser.enableUpdates(true);
        table->setCurrentItem(table->findItems("lib", Qt::MatchExactly).first());
        table->findItems("app", Qt::MatchExactly).first()->setSelected(true);
        QVERIFY(button(&browser, "Update (2)"));
        QVERIFY(updateDetails->toPlainText().contains("lib") && updateDetails->toPlainText().contains("2 → 3"));
        QVERIFY(updateDetails->toPlainText().contains("app") && updateDetails->toPlainText().contains("1 → 2"));
        int planned = 0;
        QTimer::singleShot(0, this, [&] {
            auto *preview = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!preview)
                return;
            if (auto *plan = preview->findChild<QTreeWidget *>())
                planned = plan->topLevelItemCount();
            preview->accept();
        });
        button(&browser, "Update (2)")->click();
        QCOMPARE(planned, 3);
        QCOMPARE(requests.size(), 1);
        QCOMPARE(requests.first().first().toStringList(),
                 QStringList({"Pacman", "package", "update", "AUR", "app", "1"}));
        tabs->setCurrentIndex(0);
        QCOMPARE(table->currentItem()->text(0), "lib");
        QCOMPARE(table->sortColumn(), 4);
        search->setText("editor");
        QVERIFY(button(&browser, "Search available packages"));
        button(&browser, "Search available packages")->click();
        QTRY_VERIFY(!browser.loading());
        QCOMPARE(tabs->currentIndex(), 2);
        QCOMPARE(table->currentItem()->text(0), "editor");

        // An update to the installed tab must not consume a pending search.
        search->setText("edit");
        QTest::keyClick(search, Qt::Key_Return);
        QVERIFY(browser.loading());
        tabs->setCurrentIndex(0);
        QTRY_VERIFY(!browser.loading());
        QCOMPARE(search->text(), "editor");
        tabs->setCurrentIndex(2);
        QCOMPARE(search->text(), "edit");
        QCOMPARE(table->topLevelItemCount(), 2);
        QCOMPARE(table->currentItem()->text(0), "editor");

        filter("Pacman");
        QTest::keyClick(search, Qt::Key_Return);
        QVERIFY(browser.loading());
        filter("AUR / local");
        QTRY_VERIFY(!browser.loading());
        QCOMPARE(table->topLevelItemCount(), 0);
        filter("Pacman");
        QTest::keyClick(search, Qt::Key_Return);
        search->setText("changed");
        QTRY_VERIFY(!browser.loading());
        QCOMPARE(table->topLevelItemCount(), 0);
        QTest::keyClick(search, Qt::Key_Return);
        QTRY_COMPARE(table->topLevelItemCount(), 2);
    }

    void packageUpdateDetails() {
        const auto bin = root.filePath("flatpak");
        const auto path = qgetenv("PATH");
        const auto restore = qScopeGuard([path] { qputenv("PATH", path); });
        write(bin + "/python3", R"sh(#!/bin/sh
echo '{"Flatpak":{"items":[{"name":"user:org.example.Editor/x86_64/stable","version":"1","removable":true}]}}'
)sh");
        QVERIFY(QFile::setPermissions(bin + "/python3", QFile::ReadOwner | QFile::ExeOwner));
        qputenv("PATH", bin.toUtf8());
        PackageBrowser browser;
        browser.resize(800, 460);
        browser.show();
        browser.refresh();
        QTRY_COMPARE(browser.installedCount(), 1);
        QSignalSpy requests(&browser, &PackageBrowser::packageRequested);
        browser.setReport(QJsonDocument::fromJson(R"({
            "Pacman":{"items":[["editor","4","5"]],"error":"offline"},
            "Flatpak":{"items":[["user:org.example.Editor/x86_64/stable","abc","def"]],
                       "details":[{"repository":"flathub","description":"<b>Text & graphics</b>","installedVersion":"1",
                                   "downloadSize":"4 MB","installedSize":"9 MB"}]}})").object());
        browser.findChild<QTabBar *>()->setCurrentIndex(1);
        auto *table = browser.findChild<QTreeWidget *>("packages");
        auto *search = browser.findChild<QLineEdit *>();
        auto *details = browser.findChild<QTextEdit *>("updateDetails");
        search->setText("FlatHub def graphics");
        QCOMPARE(table->currentItem()->text(2), "abc");
        QCOMPARE(table->currentItem()->text(3), "def");
        QVERIFY(details->isVisible());
        const auto text = details->toPlainText();
        QVERIFY(text.contains("abc → def") && text.contains("Flatpak / flathub"));
        QVERIFY(text.contains("Version 1"));
        QVERIFY(text.contains("<b>Text & graphics</b>"));
        QVERIFY(text.contains("Download size 4 MB") && text.contains("Size after update 9 MB"));
        QVERIFY(!browser.issues().isEmpty());
        browser.enableUpdates(true);
        QTimer::singleShot(0, this, [] { static_cast<QDialog *>(QApplication::activeModalWidget())->accept(); });
        button(&browser, "Update")->click();
        QCOMPARE(requests.size(), 1);
        QCOMPARE(requests.takeFirst().first().toStringList().last(), "1");
        search->clear();
        browser.setReport(QJsonDocument::fromJson(R"({"Pacman":{"items":[["editor","4","6"]]}})").object());
        QVERIFY(details->toPlainText().contains("4 → 6"));
        QVERIFY(!details->toPlainText().contains("flathub"));
        QVERIFY(requests.isEmpty());
    }

    void appImageActions() {
        const auto bin = root.filePath("appimages");
        const auto path = qgetenv("PATH");
        const auto restore = qScopeGuard([path] { qputenv("PATH", path); });
        write(bin + "/python3", R"sh(#!/bin/sh
if [ "$3" = preview ]; then
    echo '{"name":"Editor","version":"2.0","terminal":true,"source":"Update source: example.org","online":true,
           "defaults":{"desktop":false,"terminal":"auto","updates":"default","arguments":"","environment":""},
           "preset":{"desktop":true,"terminal":"never","updates":"manual","arguments":"--example","environment":"TEST=abc"}}'
    exit 0
fi
if [ "$3" = settings ]; then
    [ "$4" = Sample ] && [ "$5" = v1 ] || exit 1
    echo '{"name":"Sample","version":"v1","revision":"r1","online":true,"customIcon":"YQ==",
           "options":{"desktop":false,"terminal":"always","autostart":true,"directory":"/work",
                      "arguments":"--keep","environment":"TEST=app","customIcon":true,"updates":"file"},
           "preset":{"desktop":true,"terminal":"never","updates":"manual"}}'
    exit 0
fi
if [ "$3" = validate ]; then
    test -s "$4"
    exit
fi
echo '{"AppImage":{"items":[{"name":"Sample","version":"v1","removable":true,"updatable":true}]}}'
)sh");
        QVERIFY(QFile::setPermissions(bin + "/python3", QFile::ReadOwner | QFile::ExeOwner));
        qputenv("PATH", bin.toUtf8());
        const auto file = downloads + "/My editor 2.0.appimage";
        write(file, "test");
        const auto cleanup = qScopeGuard([file] { QFile::remove(file); });
        PackageBrowser browser;
        browser.resize(940, 480);
        browser.show();
        browser.refresh();
        QTRY_COMPARE(browser.installedCount(), 1);
        QSignalSpy requests(&browser, &PackageBrowser::packageRequested);
        QToolButton *add = nullptr;
        for (auto *tool : browser.findChildren<QToolButton *>()) {
            if (tool->text() == "Install AppImage…") add = tool;
            if (tool->text() == "AppImage") tool->click();
        }
        QVERIFY(add && add->isVisible() && add->isEnabled());
        QVERIFY(button(&browser, "Edit settings…"));
        QVERIFY(button(&browser, "Update from file…"));
        QVERIFY(button(&browser, "Uninstall"));
        QVERIFY(!button(&browser, "Update"));
        bool cancel = true;
        auto chooseFile = [this, file, &cancel] {
            auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            if (!dialog) return;
            dialog->selectFile(file);
            QTimer::singleShot(0, this, [&cancel] {
                if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                    box->button(QMessageBox::Ok)->click();
                    return;
                }
                auto *prompt = ToolsTests::dialog("Install AppImage");
                QVERIFY(prompt);
                QTimer::singleShot(5000, prompt, &QDialog::reject);
                auto *install = button(prompt, "Install");
                QVERIFY(install);
                QTRY_VERIFY_WITH_TIMEOUT(install->isEnabled(), 2000);
                auto *tabs = prompt->findChild<QTabWidget *>();
                QVERIFY(tabs);
                auto *desktop = tabs->currentWidget()->findChild<QCheckBox *>();
                QVERIFY(desktop && desktop->isChecked());
                auto *update = tabs->currentWidget()->findChild<QComboBox *>();
                QCOMPARE(update->currentData().toString(), "manual");
                tabs->setCurrentIndex(1);
                auto *terminal = tabs->currentWidget()->findChild<QComboBox *>();
                QCOMPARE(terminal->currentData().toString(), "never");
                auto *environment = tabs->currentWidget()->findChild<QPlainTextEdit *>();
                QCOMPARE(environment->toPlainText(), "TEST=abc");
                tabs->setCurrentIndex(2);
                auto *save = tabs->currentWidget()->findChild<QCheckBox *>();
                QVERIFY(save && !save->isChecked());
                save->click();
                if (cancel) {
                    button(prompt, "Restore defaults")->click();
                    QVERIFY(!desktop->isChecked());
                    QCOMPARE(update->currentData().toString(), "default");
                    QCOMPARE(terminal->currentData().toString(), "auto");
                    QVERIFY(environment->toPlainText().isEmpty());
                    prompt->reject();
                    return;
                }
                install->click();
            });
            static_cast<QDialog *>(dialog)->accept();
        };
        QTimer::singleShot(0, this, [] {
            if (auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget()))
                dialog->reject();
        });
        add->click();
        QVERIFY(requests.isEmpty());
        QTimer::singleShot(0, this, chooseFile);
        button(&browser, "Update from file…")->click();
        QCOMPARE(requests.size(), 1);
        const auto identity = QString::fromLatin1(Files::identity(file));
        QCOMPARE(requests.takeFirst().first().toStringList(),
                 QStringList({"package", "replace", "AppImage", "Sample", "v1", file, identity}));
        auto *tabs = browser.findChild<QTabBar *>();
        tabs->setCurrentIndex(2);
        QVERIFY(!browser.findChild<QLineEdit *>()->isVisible());
        QVERIFY(add->isVisible());
        QTimer::singleShot(0, this, chooseFile);
        add->click();
        QVERIFY(requests.isEmpty());
        QCOMPARE(tabs->currentIndex(), 2);
        cancel = false;
        QTimer::singleShot(0, this, chooseFile);
        add->click();
        QCOMPARE(requests.size(), 1);
        const auto args = requests.takeFirst().first().toStringList();
        QCOMPARE(args.size(), 7);
        QCOMPARE(args.mid(0, 6), QStringList({"package", "install", "AppImage", file, identity, "--options"}));
        const auto request = QJsonDocument::fromJson(read(args.last())).object();
        QCOMPARE(request["name"].toString(), "Editor");
        QVERIFY(request["savePreset"].toBool() && !request["includeLaunch"].toBool());
        QCOMPARE(request["options"].toObject()["arguments"].toString(), "--example");
        QCOMPARE(request["options"].toObject()["environment"].toString(), "TEST=abc");
        browser.refresh();
        QTRY_VERIFY(!browser.loading());
        QVERIFY(!QFile::exists(args.last()));
        QCOMPARE(tabs->currentIndex(), 0);

        auto edit = [&cancel] {
            auto *prompt = ToolsTests::dialog("AppImage settings");
            QVERIFY(prompt);
            QTimer::singleShot(5000, prompt, &QDialog::reject);
            auto *save = button(prompt, "Save");
            QVERIFY(save);
            QTRY_VERIFY_WITH_TIMEOUT(save->isEnabled(), 2000);
            auto *tabs = prompt->findChild<QTabWidget *>();
            auto *general = tabs->currentWidget();
            auto *name = general->findChild<QLineEdit *>();
            QCOMPARE(name->text(), "Sample");
            name->setText("New name");
            auto *mode = general->findChild<QComboBox *>();
            QCOMPARE(mode->currentData().toString(), "file");
            const auto checks = general->findChildren<QCheckBox *>();
            QCOMPARE(checks.size(), 2);
            QVERIFY(!checks.first()->isChecked() && checks.last()->isChecked());
            QVERIFY(button(prompt, "Use original")->isEnabled());
            tabs->setCurrentIndex(2);
            auto *apply = button(prompt, "Apply general preset");
            QVERIFY(apply && apply->isEnabled());
            apply->click();
            QCOMPARE(tabs->currentIndex(), 0);
            QCOMPARE(name->text(), "New name");
            QVERIFY(checks.first()->isChecked() && checks.last()->isChecked());
            QCOMPARE(mode->currentData().toString(), "manual");
            QVERIFY(button(prompt, "Use original")->isEnabled());
            if (cancel) {
                button(prompt, "Use original")->click();
                QVERIFY(!button(prompt, "Use original")->isEnabled());
                prompt->reject();
            } else {
                save->click();
            }
        };
        cancel = true;
        QTimer::singleShot(0, this, edit);
        button(&browser, "Edit settings…")->click();
        QVERIFY(requests.isEmpty());
        cancel = false;
        QTimer::singleShot(0, this, edit);
        button(&browser, "Edit settings…")->click();
        QCOMPARE(requests.size(), 1);
        const auto editArgs = requests.takeFirst().first().toStringList();
        QCOMPARE(editArgs.mid(0, 6), QStringList({"package", "configure", "AppImage", "Sample", "v1", "--options"}));
        QVERIFY(editArgs.last() != args.last());
        const auto shared = QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup
                          | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther;
        QVERIFY(!(QFile::permissions(editArgs.last()) & shared));
        const auto changes = QJsonDocument::fromJson(read(editArgs.last())).object();
        QCOMPARE(changes["name"].toString(), "New name");
        QCOMPARE(changes["revision"].toString(), "r1");
        QCOMPARE(changes["icon"].toString(), "YQ==");
        QVERIFY(!changes["savePreset"].toBool() && !changes["hadShortcut"].toBool());
        const auto options = changes["options"].toObject();
        QVERIFY(options["desktop"].toBool() && options["autostart"].toBool() && options["customIcon"].toBool());
        QCOMPARE(options["updates"].toString(), "manual");
        QCOMPARE(options["terminal"].toString(), "never");
        QCOMPARE(options["directory"].toString(), "/work");
        QCOMPARE(options["arguments"].toString(), "--keep");
        QCOMPARE(options["environment"].toString(), "TEST=app");
        browser.refresh();
        QTRY_VERIFY(!browser.loading());
        QVERIFY(!QFile::exists(editArgs.last()));

        browser.setReport(QJsonDocument::fromJson(R"({"AppImage":{"items":[["Sample","v1","v2"]]}})").object());
        browser.enableUpdates(true);
        tabs->setCurrentIndex(1);
        browser.resize(488, 172);
        QVERIFY(button(&browser, "Edit settings…"));
        QVERIFY(button(&browser, "Update from file…"));
        QVERIFY(button(&browser, "Update"));
        QTimer::singleShot(0, this, [] {
            if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
                dialog->accept();
        });
        button(&browser, "Update")->click();
        QCOMPARE(requests.size(), 1);
        QCOMPARE(requests.takeFirst().first().toStringList(),
                 QStringList({"package", "update", "AppImage", "Sample", "v1", "v2"}));
        browser.setReport(QJsonDocument::fromJson(R"({"AppImage":{"items":[["Sample","v0","v2"]]}})").object());
        QVERIFY(!button(&browser, "Update"));
    }

    void shortcutProperties() {
        const auto target = root.filePath("Program Files/App=Test.AppImage");
        const auto marker = root.filePath("ran");
        write(target, "#!/bin/sh\ntouch \"" + marker.toUtf8() + "\"\n");
        QVERIFY(QFile::setPermissions(target, QFile::ReadOwner | QFile::ExeOwner));
        const auto shortcut = root.filePath("data/applications/test-shortcut.desktop");
        const auto command = "env SAMPLE=1 \"" + target + "\" %U";
        write(shortcut, "[Desktop Entry]\nType=Application\nName=Test App\nExec=" + command.toUtf8() + "\n");

        const auto originalTitle = QApplication::applicationDisplayName();
        for (bool available : {true, false}) {
            if (!available)
                QVERIFY(QFile::remove(target));
            QStringList labels, fields;
            bool canLocate = false;
            QTimer::singleShot(0, this, [&] {
                auto *properties = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!properties) return;
                for (auto *label : properties->findChildren<QLabel *>())
                    labels << label->text();
                for (auto *edit : properties->findChildren<QLineEdit *>())
                    fields << edit->text();
                auto *find = button(properties, "Find Target…");
                canLocate = find && find->isEnabled();
                properties->reject();
            });
            const int result = showAppProperties("test-shortcut");
            QApplication::setApplicationDisplayName(originalTitle);
            QCOMPARE(result, 0);
            QVERIFY(labels.contains(available ? "AppImage" : "Target unavailable"));
            QVERIFY(fields.contains(command));
            QVERIFY(fields.contains(shortcut));
            QVERIFY(fields.contains(target));
            QCOMPARE(canLocate, available);
            QVERIFY(!QFileInfo::exists(marker));
        }
    }

    void folderNamesAndIcons() {
        QCOMPARE(locationName(QDir::homePath()), QFileInfo(QDir::homePath()).fileName());
        QCOMPARE(locationName(downloads + "/"), "inbox");
        QCOMPARE(locationIcon(downloads), "download");
        QCOMPARE(locationName(computer), "My Computer");
        QCOMPARE(locationName(recycleBin), "Recycle Bin");
        const auto parent = root.filePath("folders");
        const QHash<QString, QString> samples{
            {"Documents", "documents"}, {"Downloads", "download"}, {"pRoJeCtS", "projects"},
            {"圖片", "pictures"}, {"My Pictures", "pictures"}, {"项目", "projects"}, {"音乐", "music"}, {"Videos", "videos"},
            {"Templates", "templates"}, {"Backups", "backups"}, {"Bookmarks", "favorites"},
            {"Apps", "applications"}, {"Public", "shared"}, {"A & B  ", "folder"}};
        for (const auto &name : samples.keys())
            QVERIFY(QDir().mkpath(parent + "/" + name));
        const auto entries = scan({parent}, false);
        QCOMPARE(entries.size(), samples.size());
        for (const auto &entry : entries) {
            QCOMPARE(entry.name, QFileInfo(entry.path()).fileName());
            QCOMPARE(entry.icon, samples.value(entry.name));
            QCOMPARE(locationIcon(entry.path()), entry.icon);
            QCOMPARE(locationName(entry.path()), entry.name);
            QVERIFY(!art(entry.icon).pixmap(32).isNull());
        }
    }

    void networkPlaces() {
        const auto bin = root.filePath("network");
        const auto cli = bin + "/tailscale";
        write(cli, R"sh(#!/bin/sh
cd "$(/usr/bin/dirname -- "$0")" || exit 1
case "$1" in
  status)
    if [ -f broken ]; then echo invalid; exit; fi
    if [ -f switched ]; then echo '{"BackendState":"Running","Self":{"ID":"other","HostName":"solo"},"TailscaleIPs":["100.99.78.2"]}'; exit; fi
    echo '{"BackendState":"Running","Self":{"ID":"local","UserID":5,"HostName":"studio",
      "TailscaleIPs":["100.99.78.1","fd7a::10"]},"User":{"5":{"LoginName":"me@example.org"}},
      "Peer":{"peer":{"ID":"remote","UserID":5,"HostName":"<b>desk</b>","DNSName":"home-router.example.ts.net.","Online":true,
      "ExitNodeOption":true,"TailscaleIPs":["100.120.1.2","fd7a::12"]}}}' ;;
  switch) echo '[]' ;;
  get)
    if [ -f unavailable ]; then exit 1; fi
    echo '{"accept-dns":true,"exit-node":"100.120.1.2","exit-node-allow-lan-access":true,"ssh":false,
    "netfilter-mode":"on","snat-subnet-routes":true,"stateful-filtering":true,"relay-server-port":"",
    "relay-server-static-endpoints":"","operator":"","advertise-connector":false,"report-posture":false,
    "auto-update":false,"update-check":true,"accept-routes":false,"advertise-routes":"","hostname":"",
    "nickname":"","shields-up":false,"webclient":false,"advertise-exit-node":false}' ;;
  set) printf '%s\n' "$@" >> applied ;;
  *) exit 1 ;;
esac
)sh");
        QVERIFY(QFile::setPermissions(cli, QFile::ReadOwner | QFile::ExeOwner));
        const auto path = qgetenv("PATH");
        const auto restore = qScopeGuard([path] { qputenv("PATH", path); });
        qputenv("PATH", bin.toUtf8());
        NetworkPlaces window;
        window.present(false);
        auto *refresh = button(&window, "&Refresh");
        QVERIFY(refresh);
        QTRY_VERIFY(refresh->isEnabled());
        auto *table = window.findChild<QTreeWidget *>();
        QCOMPARE(table->topLevelItemCount(), 2);
        auto *local = table->topLevelItem(1);
        QCOMPARE(local->text(0), "studio (This computer)");
        QCOMPARE(local->text(1), "Online");
        QCOMPARE(local->text(2), "100.99.78.1");
        QCOMPARE(local->text(4), "me@example.org");
        auto *device = table->topLevelItem(0);
        QCOMPARE(device->text(4), "me@example.org");
        QCOMPARE(device->text(0), "home-router");
        QVERIFY(!device->toolTip(0).contains("<b>"));
        auto *search = window.findChild<QLineEdit *>();
        search->setText("missing");
        QVERIFY(device->isHidden());
        search->setText("desk");
        QVERIFY(!device->isHidden());
        search->setText("fd7a::10");
        QVERIFY(!local->isHidden() && device->isHidden());
        search->setText("fd7a::12");
        QVERIFY(!device->isHidden());
        search->clear();
        auto *filter = window.findChild<QComboBox *>();
        QVERIFY(filter);
        filter->setCurrentText("Offline");
        QVERIFY(device->isHidden());
        QVERIFY(local->isHidden());
        filter->setCurrentText("Online");
        QVERIFY(!local->isHidden());
        filter->setCurrentText("Exit nodes");
        QVERIFY(!device->isHidden() && local->isHidden());
        QToolButton *localCopy = nullptr;
        QToolButton *peerCopy = nullptr;
        QToolButton *routing = nullptr;
        for (auto *action : window.findChildren<QToolButton *>()) {
            if (action->text() == "Copy IP") localCopy = action;
            if (action->text() == "Copy IP address") peerCopy = action;
            if (action->text() == "Choose…") routing = action;
        }
        QVERIFY(localCopy && peerCopy && routing);
        table->setCurrentItem(nullptr);
        device->setSelected(true);
        QVERIFY(peerCopy->isVisible() && peerCopy->isEnabled());
        table->clearSelection();
        QVERIFY(!peerCopy->isVisible());
        localCopy->click();
        QCOMPARE(QApplication::clipboard()->text(), "100.99.78.1");
        window.resize(488, 270);
        QTRY_VERIFY(table->viewport()->height() >= table->sizeHintForRow(0));
        QTest::keyClick(&window, Qt::Key_F9);
        QVERIFY(!table->isVisible());
        QTest::keyClick(&window, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(search->hasFocus());
        QVERIFY(table->isVisible());
        search->setText("router");
        QTest::keyClick(search, Qt::Key_Return);
        QTRY_VERIFY(table->hasFocus());
        QCOMPARE(table->currentItem(), device);
        QVERIFY(peerCopy->isEnabled());
        QTest::keyClick(table, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QApplication::clipboard()->text(), "100.120.1.2");
        search->setText("missing");
        QVERIFY(!peerCopy->isEnabled());
        auto *reset = button(&window, "Show all devices");
        QVERIFY(reset);
        reset->click();
        QVERIFY(search->text().isEmpty());
        QCOMPARE(filter->currentIndex(), 0);
        QVERIFY(!device->isHidden());
        window.resize(700, 436);
        QTRY_COMPARE(table->horizontalScrollBar()->maximum(), 0);
        const auto screenshots = qEnvironmentVariable("LUNA_SCREENSHOTS");
        if (!screenshots.isEmpty())
            QVERIFY(window.grab().save(screenshots + "/network.png"));

        QTimer editor;
        int edits = 0;
        connect(&editor, &QTimer::timeout, &window, [&] {
            auto *settings = dialog("Tailscale Properties");
            if (!settings) return;
            auto *node = settings->findChild<QComboBox *>("exit-node");
            auto *dns = settings->findChild<QCheckBox *>("accept-dns");
            if (!node || !dns || !dns->isChecked() || node->currentData() != "100.120.1.2"
                    || node->currentText() != "home-router  (100.120.1.2)") {
                settings->reject();
                return;
            }
            if (++edits == 1) {
                auto *tabs = settings->findChild<QTabWidget *>();
                if (tabs->currentIndex() != 1) {
                    settings->reject();
                    return;
                }
                node->setCurrentIndex(0);
                tabs->setCurrentIndex(3);
                settings->findChild<QComboBox *>("netfilter-mode")->setCurrentIndex(1);
                settings->findChild<QLineEdit *>("relay-server-port")->setText("0");
                settings->findChild<QLineEdit *>("relay-server-static-endpoints")->insert("192.0.2.1:4100， [2001:db8::1]:4100");
                settings->findChild<QCheckBox *>("report-posture")->setChecked(true);
                if (!screenshots.isEmpty())
                    QVERIFY(settings->grab().save(screenshots + "/network-settings.png"));
            } else {
                if (settings->findChild<QTabWidget *>()->currentIndex() != 0) {
                    settings->reject();
                    return;
                }
                dns->setChecked(false);
                write(bin + "/switched", {});
            }
            settings->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        editor.start(15);
        routing->click();
        QTRY_VERIFY(refresh->isEnabled());
        QCOMPARE(edits, 1);
        const auto expected = QByteArray("set\n--relay-server-port=0\n--relay-server-static-endpoints=192.0.2.1:4100,[2001:db8::1]:4100\n"
                                         "--report-posture=true\n--netfilter-mode=nodivert\n--exit-node=\n--exit-node-allow-lan-access=false\n");
        QCOMPARE(read(bin + "/applied"), expected);
        // A failed request for the routing tab must expire before the next open.
        write(bin + "/unavailable", {});
        routing->click();
        QTRY_VERIFY(refresh->isEnabled());
        QCOMPARE(edits, 1);
        QVERIFY(QFile::remove(bin + "/unavailable"));
        window.present(true);
        QTRY_VERIFY(refresh->isEnabled());
        QCOMPARE(edits, 2);
        QCOMPARE(read(bin + "/applied"), expected);
        QCOMPARE(table->topLevelItemCount(), 1);
        QCOMPARE(table->topLevelItem(0)->text(0), "solo (This computer)");
        local = table->topLevelItem(0);
        table->setCurrentItem(local);
        peerCopy->click();
        QCOMPARE(QApplication::clipboard()->text(), "100.99.78.2");
        bool foundLocalAddress = false;
        QTimer::singleShot(0, &window, [&] {
            auto *properties = QApplication::activeModalWidget();
            if (!properties) return;
            for (auto *action : properties->findChildren<QToolButton *>())
                if (action->toolTip() == "Copy 100.99.78.2") foundLocalAddress = true;
            properties->close();
        });
        table->itemActivated(local, 0);
        QVERIFY(foundLocalAddress);
        write(bin + "/broken", {});
        refresh->click();
        QTRY_VERIFY(refresh->isEnabled());
        const auto *connectButton = button(&window, "Connect");
        QVERIFY(connectButton && !connectButton->isEnabled());
    }

    void networkPlacesLoginCancel() {
        const auto bin = root.filePath("login-cancel");
        const auto cli = bin + "/tailscale";
        write(cli, R"sh(#!/bin/sh
cd "$(/usr/bin/dirname -- "$0")" || exit 1
case "$1" in
  status)
    if [ -f connected ]; then
        echo '{"BackendState":"Running"}'
    else
        echo '{"BackendState":"NeedsLogin"}'
    fi ;;
  up)
    if [ -f login ]; then
        echo done > connected
    else
        echo started > login
        exec /usr/bin/sleep 20
    fi ;;
  switch)
    if [ "$2" = --list ]; then
        echo '[{"id":"login","account":"work"}]'
    else
        echo "$2" > switched
    fi ;;
esac
)sh");
        QVERIFY(QFile::setPermissions(cli, QFile::ReadOwner | QFile::ExeOwner));
        const auto path = qgetenv("PATH");
        const auto restore = qScopeGuard([path] { qputenv("PATH", path); });
        qputenv("PATH", bin.toUtf8());
        NetworkPlaces window;
        window.present(false);
        QTRY_VERIFY(button(&window, "Sign in"));
        auto *toggle = button(&window, "Sign in");
        toggle->click();
        QTRY_VERIFY(QFile::exists(bin + "/login"));
        QCOMPARE(toggle->text(), "Cancel");
        toggle->click();
        QVERIFY(!toggle->isEnabled());
        QTRY_VERIFY(toggle->isEnabled());
        QCOMPARE(toggle->text(), "Sign in");
        toggle->click();
        QTRY_COMPARE(toggle->text(), "Disconnect");
        QVERIFY(toggle->isEnabled());

        // A profile identifier is a command argument, even if it looks like a verb.
        QToolButton *accounts = nullptr;
        for (auto *link : window.findChildren<QToolButton *>("link"))
            if (link->text() == "Switch account…")
                accounts = link;
        QVERIFY(accounts);
        QTRY_VERIFY(accounts->isEnabled());
        QTimer::singleShot(0, &window, [] {
            auto *chooser = dialog("Switch account…");
            QVERIFY(chooser);
            auto *profiles = chooser->findChild<QTreeWidget *>();
            profiles->setCurrentItem(profiles->topLevelItem(0));
            chooser->accept();
        });
        accounts->click();
        QVERIFY(!toggle->isEnabled());
        QCOMPARE(toggle->text(), "Disconnect");
        QTRY_VERIFY(toggle->isEnabled());
        QCOMPARE(read(bin + "/switched"), "login\n");
    }

    void networkPlacesTools() {
        const auto bin = root.filePath("tailscale-tools");
        const auto cli = bin + "/tailscale";
        write(cli, R"sh(#!/bin/sh
cd "$(/usr/bin/dirname -- "$0")" || exit 1
case "$1" in
  status) echo '{"BackendState":"Running","Self":{"ID":"local"}}' ;;
  switch) echo '[]' ;;
  --help) printf 'USAGE\n  tailscale [flags]\n\nSUBCOMMANDS\n  example    Example command\n\nFLAGS\n' ;;
  example) printf '%s\n' "$@" > tool ;;
esac
)sh");
        QVERIFY(QFile::setPermissions(cli, QFile::ReadOwner | QFile::ExeOwner));
        const auto path = qgetenv("PATH");
        const auto restore = qScopeGuard([path] { qputenv("PATH", path); });
        qputenv("PATH", bin.toUtf8());
        NetworkPlaces window;
        window.present(false);
        QToolButton *tools = nullptr;
        for (auto *link : window.findChildren<QToolButton *>("link"))
            if (link->text() == "Tailscale tools…")
                tools = link;
        QVERIFY(tools);
        QTRY_VERIFY(tools->isEnabled());
        QTimer::singleShot(0, &window, [&] {
            auto *panel = dialog("Tailscale tools");
            QVERIFY(panel);
            const auto close = qScopeGuard([panel] { panel->reject(); });
            auto *commands = panel->findChild<QComboBox *>();
            auto *run = button(panel, "Run");
            QVERIFY(commands && run);
            QTRY_VERIFY(commands->findText("example") >= 0 && run->isEnabled());
            QCOMPARE(commands->findText("tailscale"), -1);
            commands->setCurrentText("example");
            panel->findChild<QLineEdit *>()->setText(R"(--label "Home Office" --json)");
            run->click();
            QTRY_VERIFY(run->isEnabled());
            QCOMPARE(read(bin + "/tool"), "example\n--label\nHome Office\n--json\n");
        });
        tools->click();
    }

    void networkPlacesRefresh() {
        const auto bin = root.filePath("peers");
        const auto cli = bin + "/tailscale";
        write(cli, R"sh(#!/bin/sh
cd "$(/usr/bin/dirname -- "$0")" || exit 1
case "$1" in
  status)
    /usr/bin/cat status.json
    if [ -f delay ]; then
      /usr/bin/mv delay captured
      exec /usr/bin/sleep 0.3
    fi ;;
  switch) exec /usr/bin/sleep 2 ;;
  *) exit 1 ;;
esac
)sh");
        QVERIFY(QFile::setPermissions(cli, QFile::ReadOwner | QFile::ExeOwner));
        const auto path = qgetenv("PATH");
        const auto restore = qScopeGuard([path] { qputenv("PATH", path); });
        qputenv("PATH", bin.toUtf8());
        const QByteArray initial = R"({
          "BackendState":"Running","Self":{"HostName":"laptop","DNSName":"work.example.ts.net."},
          "Peer":{
            "a":{"HostName":"desktop","DNSName":"old.example.ts.net.","Online":false,"Active":true},
            "b":{"HostName":"desktop","DNSName":"studio.example.ts.net.","Online":true,"Active":false},
            "c":{"HostName":"tablet"}
          }
        })";
        write(bin + "/status.json", initial);
        NetworkPlaces window;
        window.present(false);
        auto *refresh = button(&window, "&Refresh");
        auto *table = window.findChild<QTreeWidget *>();
        QVERIFY(refresh && table);
        QTRY_VERIFY_WITH_TIMEOUT(refresh->isEnabled(), 1000);
        QCOMPARE(table->topLevelItemCount(), 4);
        const auto peer = [table](const QString &key) -> QTreeWidgetItem * {
            for (int i = 0; i < table->topLevelItemCount(); ++i) {
                auto *row = table->topLevelItem(i);
                if (row->data(0, Qt::UserRole) == key) return row;
            }
            return nullptr;
        };
        QVERIFY(peer("a") && peer("b") && peer("c"));
        QCOMPARE(peer("a")->text(1), "Offline");
        QCOMPARE(peer("b")->text(1), "Online");
        auto *filter = window.findChild<QComboBox *>();
        QVERIFY(filter);
        filter->setCurrentText("Offline");
        QVERIFY(!peer("a")->isHidden() && peer("b")->isHidden() && peer("c")->isHidden());
        filter->setCurrentText("Online");
        QVERIFY(peer("a")->isHidden() && !peer("b")->isHidden() && peer("c")->isHidden());
        filter->setCurrentIndex(0);
        table->setCurrentItem(peer("a"));
        auto updated = initial;
        updated.replace("old.example", "renamed.example").replace("\"Online\":false", "\"Online\":true");
        write(bin + "/status.json", updated);
        refresh->click();
        QTRY_COMPARE_WITH_TIMEOUT(peer("a")->text(1), "Online", 1000);
        QCOMPARE(peer("a")->text(0), "renamed");
        QCOMPARE(peer("b")->text(0), "studio");
        QCOMPARE(peer("c")->text(0), "tablet");
        QCOMPARE(peer("c")->text(1), "Unknown");
        QCOMPARE(table->currentItem(), peer("a"));
        // F5 during a read must pick up changes made after its snapshot.
        write(bin + "/delay", {});
        refresh->click();
        QTRY_VERIFY(QFile::exists(bin + "/captured"));
        write(bin + "/status.json", initial);
        QTest::keyClick(&window, Qt::Key_F5);
        QTRY_COMPARE_WITH_TIMEOUT(peer("a")->text(1), "Offline", 1500);
        QCOMPARE(peer("a")->text(0), "old");

        QWidget other;
        other.show();
        other.activateWindow();
        QTRY_VERIFY(other.isActiveWindow());
        QVERIFY(QFile::remove(bin + "/captured"));
        write(bin + "/delay", {});
        write(bin + "/status.json", updated);
        window.activateWindow();
        QTRY_VERIFY(QFile::exists(bin + "/captured"));
        QVERIFY(refresh->isEnabled());
        QTRY_COMPARE_WITH_TIMEOUT(peer("a")->text(0), "renamed", 1000);
        QCOMPARE(peer("a")->text(1), "Online");
        QCOMPARE(table->currentItem(), peer("a"));
    }

    void clamavHistory() {
        ClamAV::History history;
        history.readLine("Sun Dec  6 18:35:55 2026 -> /a: b/测试.zip: Test.Signature FOUND");
        history.readLine("/a: b/测试.zip: Test.Signature FOUND");
        history.readLine("Sun Dec  6 18:35:37 2026 -> /a: b/测试.zip: Test.Signature FOUND");
        history.readLine("Sun Dec  6 18:35:55 2026 -> /tmp/clean: OK");
        history.readLine("/file: Another.Signature FOUND");
        history.readJournal(R"json({"MESSAGE":"daily.cld updated (version: 123)","__REALTIME_TIMESTAMP":"1700000000000000"}
{"MESSAGE":"main.cvd database is up-to-date","__REALTIME_TIMESTAMP":"1700000001000000"}
{"MESSAGE":"/foo bar: Example FOUND","__REALTIME_TIMESTAMP":"1700000002000000"})json");
        history.sortAndMerge();
        QCOMPARE(history.updated.toSecsSinceEpoch(), 1700000000);
        QCOMPARE(history.detections.size(), 4);
        QCOMPARE(history.detections.at(0).time.time(), QTime(18, 35, 55));
        QCOMPARE(history.detections.at(0).path, "/a: b/测试.zip");
        QCOMPARE(history.detections.at(1).time.time(), QTime(18, 35, 37));
        QCOMPARE(history.detections.at(2).threat, "Example");
        QVERIFY(!history.detections.last().time.isValid());
        const auto latest = history.detections.first().time;
        QCOMPARE(history.recentDetections(latest), 3);
        QCOMPARE(history.recentDetections(latest.addSecs(86400)), 2);
        QCOMPARE(history.recentDetections(latest.addSecs(86401)), 1);
        history.readLine("Sat Dec 19 18:30:45 2026 -> daily.cld updated (version: 124)");
        history.readLine("Sat Dec 19 19:30:45 2026 -> daily.cld database is up-to-date");
        QCOMPARE(history.updated.time(), QTime(18, 30, 45));
    }

    void clamavServiceRefresh() {
        const auto bin = root.filePath("clamav-service");
        const auto path = qgetenv("PATH");
        const auto name = QApplication::applicationDisplayName();
        const auto desktop = QApplication::desktopFileName();
        const auto icon = QApplication::windowIcon();
        const auto restore = qScopeGuard([=] {
            qputenv("PATH", path);
            QApplication::setApplicationDisplayName(name);
            QApplication::setDesktopFileName(desktop);
            QApplication::setWindowIcon(icon);
        });
        write(bin + "/systemctl", R"sh(#!/bin/sh
echo read >> "$PATH/calls"
/usr/bin/sleep 0.1
echo 'Id=clamav-freshclam.service
LoadState=loaded
ActiveState=active
SubState=running'
)sh");
        write(bin + "/clamscan", "#!/bin/sh\necho 'ClamAV/1234'\n");
        write(bin + "/journalctl", "#!/bin/sh\nexit 0\n");
        write(bin + "/sudo", "#!/bin/sh\necho \"$@\" > \"$PATH/action\"\n");
        for (const auto *tool : {"/systemctl", "/clamscan", "/journalctl", "/sudo"})
            QVERIFY(QFile::setPermissions(bin + tool, QFile::ReadOwner | QFile::ExeOwner));
        qputenv("PATH", bin.toUtf8());
        QObject test;
        QTimer::singleShot(0, &test, [&] {
            const auto quit = qScopeGuard([] { QApplication::exit(); });
            auto *panel = dialog("ClamAV Control Panel");
            QVERIFY(panel);
            auto *refresh = button(panel, "&Refresh");
            QVERIFY(refresh && !refresh->isEnabled());
            for (int i = 0; i < 4; ++i)
                QVERIFY(QMetaObject::invokeMethod(panel, "present"));
            // The worker has returned, but the GUI still owns its queued completion.
            QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
            QVERIFY(QMetaObject::invokeMethod(panel, "present"));
            QTRY_VERIFY(refresh->isEnabled());
            QCOMPARE(read(bin + "/calls"), "read\nread\n");
            auto *update = button(panel, "Update now");
            QVERIFY(update && update->isEnabled());
            QTimer::singleShot(0, panel, [] {
                auto *command = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(command);
                const auto close = qScopeGuard([command] { command->accept(); });
                auto *done = button(command, "&Close");
                QVERIFY(done);
                QTRY_VERIFY(done->isEnabled());
            });
            update->click();
            QCOMPARE(read(bin + "/action"),
                     "/usr/bin/systemctl --no-pager kill --kill-whom=main --signal=SIGUSR1 clamav-freshclam.service\n");
            QTRY_VERIFY(refresh->isEnabled());
            QCOMPARE(read(bin + "/calls"), "read\nread\nread\n");
        });
        QCOMPARE(ClamAV::run(), 0);
        QVERIFY(QFile::exists(bin + "/action"));
    }

    void clamavScanAndQuarantine() {
        const auto bin = root.filePath("antivirus");
        const auto path = qgetenv("PATH");
        const auto reset = qScopeGuard([path] { qputenv("PATH", path); });
        write(bin + "/clamscan", R"sh(#!/bin/sh
for file in "$@"; do :; done
i=0
while [ "$i" -lt 1000 ]; do
    printf '%s: Example.Test FOUND\n' "$file"
    i=$((i+1))
done
printf 'Scan summary\n' >&2
exit 1
)sh");
        QVERIFY(QFile::setPermissions(bin + "/clamscan", QFile::ReadOwner | QFile::ExeOwner));
        qputenv("PATH", bin.toUtf8());
        const QString target = bin + "/example: 测试 (1).txt";
        write(target, "mock data");
        ClamAV::Scan scan;
        scan.show();
        scan.findChild<QComboBox *>()->setCurrentText("Single file");
        scan.findChild<QLineEdit *>()->setText(target);
        QSignalSpy fileSelected(&scan, &ClamAV::Scan::checkFile);
        button(&scan, "VirusTotal…")->click();
        QCOMPARE(fileSelected.takeFirst().first().toString(), target);
        QSignalSpy busy(&scan, &ClamAV::Scan::working);
        QSignalSpy detections(&scan, &ClamAV::Scan::changed);
        button(&scan, "Start scan")->click();
        QTRY_COMPARE(busy.count(), 2);
        QCOMPARE(detections.count(), 1);
        QVERIFY(scan.findChild<QPlainTextEdit *>()->toPlainText().contains("Scan summary"));
        ClamAV::Threats threats;
        threats.show();
        auto *table = threats.findChild<QTreeWidget *>();
        auto *filter = threats.findChild<QComboBox *>();
        auto refresh = [&] {
            ClamAV::History history;
            history.loadLocal();
            threats.display(history, true, false);
            return history.recentDetections(QDateTime::currentDateTime());
        };
        QCOMPARE(refresh(), 1);
        QCOMPARE(table->topLevelItem(0)->text(2), target);
        QSignalSpy selected(&threats, &ClamAV::Threats::checkFile);
        table->setCurrentItem(table->topLevelItem(0));
        button(&threats, "VirusTotal…")->click();
        QCOMPARE(selected.takeFirst().first().toString(), target);
        write(bin + "/omarchy-default-agent", "#!/bin/sh\necho test-agent\n");
        QVERIFY(QFile::setPermissions(bin + "/omarchy-default-agent", QFile::ReadOwner | QFile::ExeOwner));
        for (QWidget *page : QList<QWidget *>{&scan, &threats}) {
            QString preview;
            QTimer::singleShot(0, page, [&] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                preview = dialog->findChild<QPlainTextEdit *>()->toPlainText();
                dialog->reject();
            });
            button(page, "Ask Agent…")->click();
            QVERIFY(preview.contains("Example.Test"));
            QVERIFY(!preview.contains(target));
        }
        connect(&threats, &ClamAV::Threats::working, &threats, &ClamAV::Threats::setBusy);
        QSignalSpy working(&threats, &ClamAV::Threats::working);
        auto apply = [&](const QString &text, bool confirm) {
            table->setCurrentItem(table->topLevelItem(0));
            auto *action = button(&threats, text);
            QVERIFY(action && action->isEnabled());
            if (confirm)
                QTimer::singleShot(0, [] {
                    auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                    QVERIFY(box);
                    box->button(QMessageBox::Yes)->click();
                });
            working.clear();
            action->click();
            QTRY_COMPARE(working.count(), 2);
            QCOMPARE(working.first().first().toBool(), true);
            QCOMPARE(working.last().first().toBool(), false);
        };
        apply("Dismiss this alert", false);
        QCOMPARE(refresh(), 0);
        QCOMPARE(read(target), "mock data");
        filter->setCurrentText("Handled detections");
        table->setCurrentItem(table->topLevelItem(0));
        QVERIFY(enabledOnlyWithSelection(table, button(&threats, "Reopen alert")));
        apply("Reopen alert", false);
        QCOMPARE(refresh(), 1);
        threats.showPending();
        apply("Move to quarantine…", true);
        QCOMPARE(refresh(), 0);
        QVERIFY(!QFile::exists(target));
        filter->setCurrentText("Quarantine");
        QCOMPARE(table->topLevelItemCount(), 1);
        write(target, "replacement");
        table->setCurrentItem(table->topLevelItem(0));
        button(&threats, "VirusTotal…")->click();
        const auto isolated = selected.takeFirst().first().toString();
        QVERIFY(isolated.startsWith(ClamAV::dataDirectory() + "/"));
        QCOMPARE(read(isolated), "mock data");
        QTimer dismissError;
        connect(&dismissError, &QTimer::timeout, this, [] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (box && box->button(QMessageBox::Ok))
                box->accept();
        });
        dismissError.start(10);
        apply("Restore file", true);
        QCOMPARE(read(target), "replacement");
        QVERIFY(QFile::remove(target));
        apply("Restore file", true);
        QCOMPARE(read(target), "mock data");
        QCOMPARE(refresh(), 1);
        threats.showPending();
        QVERIFY(QFile::rename(target, target + ".original"));
        QVERIFY(QFile::link(target + ".original", target));
        apply("Delete permanently…", true);
        QVERIFY(QFileInfo(target).isSymLink());
        QCOMPARE(refresh(), 1);
        QVERIFY(QFile::remove(target));
        QVERIFY(QFile::rename(target + ".original", target));
        apply("Delete permanently…", true);
        QVERIFY(!QFile::exists(target));
        QCOMPARE(refresh(), 0);
    }

    void clamavStopAndRetry() {
        const auto bin = root.filePath("scan-retry");
        const auto path = qgetenv("PATH");
        const auto restore = qScopeGuard([path] { qputenv("PATH", path); });
        write(bin + "/clamscan", R"sh(#!/bin/sh
cd "$(/usr/bin/dirname -- "$0")" || exit 1
if [ -e first ]; then
    trap '' TERM
    echo ready > second
else
    echo ready > first
fi
exec /usr/bin/sleep 10
)sh");
        QVERIFY(QFile::setPermissions(bin + "/clamscan", QFile::ReadOwner | QFile::ExeOwner));
        qputenv("PATH", bin.toUtf8());
        ClamAV::Scan scan;
        connect(&scan, &ClamAV::Scan::working, &scan, &ClamAV::Scan::setBusy);
        scan.show();
        scan.findChild<QComboBox *>()->setCurrentText("Custom folder");
        scan.findChild<QLineEdit *>()->setText(bin);
        auto *start = button(&scan, "Start scan");
        auto *stop = button(&scan, "Stop scan");
        QVERIFY(start && stop);
        start->click();
        QTRY_VERIFY(QFile::exists(bin + "/first"));
        stop->click();
        QTRY_VERIFY(start->isEnabled());
        start->click();
        QTRY_VERIFY(QFile::exists(bin + "/second"));
        // The previous grace period must not shorten the second one.
        QTest::qWait(1000);
        QElapsedTimer grace;
        grace.start();
        stop->click();
        QVERIFY(!stop->isEnabled());
        QTRY_VERIFY(start->isEnabled());
        QVERIFY(grace.elapsed() >= 1700);
        QCOMPARE(scan.findChild<QProgressBar *>()->value(), 0);
    }

    void virusTotal() {
        QVERIFY(QDir().mkpath(root.filePath("data")));
        VirusTotalNetwork network;
        ClamAV::VirusTotal page(&network);
        page.resize(760, 345);
        page.show();
        const auto target = downloads + "/private file.txt";
        const QByteArray sample("original test content");
        const auto digest = QCryptographicHash::hash(sample, QCryptographicHash::Sha256).toHex();
        write(target, sample);
        auto *recent = button(&page, "New files")->menu();
        recent->aboutToShow();
        const auto sampleAction = [recent]() -> QAction * {
            for (auto *action : recent->actions())
                if (action->text() == "private file.txt")
                    return action;
            return nullptr;
        };
        QTRY_VERIFY(sampleAction());
        sampleAction()->trigger();
        auto *lookup = button(&page, "Look up SHA-256…");
        auto *upload = button(&page, "Upload and scan…");
        auto *cancel = button(&page, "Cancel");
        auto *agent = button(&page, "Ask Agent…");
        auto *report = page.findChild<QPlainTextEdit *>();
        auto hasMessage = [&](const QString &text) {
            for (auto *label : page.findChildren<QLabel *>())
                if (label->text().contains(text))
                    return true;
            return false;
        };
        QVERIFY(!upload->isEnabled());
        for (auto *edit : page.findChildren<QLineEdit *>())
            if (edit->echoMode() == QLineEdit::Password)
                edit->setText("fake-key");
        QVERIFY(upload->isEnabled());
        auto answer = QMessageBox::No;
        bool replace = false;
        bool cancelDuringPrompt = false;
        QTimer respond;
        connect(&respond, &QTimer::timeout, this, [&] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!box)
                return;
            if (replace)
                write(target, "replacement");
            if (cancelDuringPrompt)
                cancel->click();
            box->button(answer)->click();
        });
        respond.start(10);
        upload->click();
        QTRY_VERIFY(upload->isEnabled());
        QCOMPARE(network.requests.size(), 0);
        answer = QMessageBox::Yes;
        cancelDuringPrompt = true;
        lookup->click();
        QTRY_VERIFY(lookup->isEnabled() || !network.requests.isEmpty());
        QVERIFY(network.requests.isEmpty());
        QVERIFY(hasMessage("cancelled"));
        cancelDuringPrompt = false;
        lookup->click();
        QTRY_COMPARE(network.requests.size(), 1);
        QCOMPARE(network.requests.last().url(), QUrl("https://www.virustotal.com/api/v3/files/" + digest));
        QCOMPARE(network.requests.last().rawHeader("x-apikey"), "fake-key");
        QCOMPARE(network.requests.last().attribute(QNetworkRequest::RedirectPolicyAttribute).toInt(),
                 int(QNetworkRequest::ManualRedirectPolicy));
        QVERIFY(network.body.isEmpty());
        network.reply->respond(404);
        QVERIFY(hasMessage("No report"));
        QCOMPARE(network.requests.size(), 1);
        lookup->click();
        QTRY_COMPARE(network.requests.size(), 2);
        network.reply->respond(200, R"({"data":{"type":"file","id":")" + digest + R"(","attributes":{
            "last_analysis_stats":{"malicious":0,"suspicious":1,"undetected":75},
            "last_analysis_results":{"ExampleAV":{"category":"suspicious","result":"Test.Detection"}}}}})");
        QVERIFY(hasMessage("Suspicious 1"));
        QVERIFY(report->toPlainText().contains("Test.Detection"));
        QVERIFY(agent->isEnabled());

        replace = true;
        upload->click();
        QTRY_COMPARE(network.requests.size(), 3);
        replace = false;
        QCOMPARE(network.requests.last().url(), QUrl("https://www.virustotal.com/api/v3/files"));
        QVERIFY(network.body.contains("name=\"file\""));
        QVERIFY(network.body.contains(sample));
        QVERIFY(!network.body.contains("replacement"));
        QVERIFY(!network.body.contains("private file"));
        QVERIFY(!network.body.contains("fake-key"));
        QVERIFY(!agent->isEnabled());
        network.reply->respond(200, R"({"data":{"type":"analysis","id":"report-id=="}})");
        QVERIFY(hasMessage("20 seconds"));
        cancel->click();
        auto *resume = button(&page, "Check analysis");
        QVERIFY(resume && resume->isEnabled());
        resume->click();
        QCOMPARE(network.requests.last().url().path(), "/api/v3/analyses/report-id==");
        network.reply->respond(200, R"({"data":{"type":"analysis","id":"report-id==","attributes":{"status":"queued"}}})");
        QVERIFY(hasMessage("20 seconds"));
        cancel->click();
        resume->click();
        network.reply->respond(429);
        QVERIFY(hasMessage("limit reached"));
        resume->click();
        network.reply->respond(200, R"({"data":{"type":"analysis","id":"report-id==","attributes":{
            "status":"completed","stats":{"malicious":2,"suspicious":1,"undetected":72,"timeout":2},
            "results":{"Example":{"category":"malicious","result":"Example.Signature"},
                       "Other":{"category":"malicious","result":"<b>untrusted text</b>"}}}}})");
        QVERIFY(hasMessage("Malicious 2"));
        QVERIFY(agent->isEnabled());
        QVERIFY(report->toPlainText().contains("Example.Signature"));
        QVERIFY(report->toPlainText().contains("Timeouts 2"));
        QVERIFY(!report->toPlainText().contains("untrusted text"));
        QVERIFY(!resume->isVisible());

        const auto bin = root.filePath("agent-bin");
        const auto oldPath = qgetenv("PATH");
        const auto reset = qScopeGuard([oldPath] { qputenv("PATH", oldPath); });
        write(bin + "/omarchy-default-agent", "#!/bin/sh\necho test-agent\n");
        write(bin + "/omarchy-agent-prompt",
              "#!/bin/sh\n[ \"$#\" = 1 ] && printf '%s' \"$1\" > \"$XDG_DATA_HOME/agent-text\"\n");
        QVERIFY(QFile::setPermissions(bin + "/omarchy-default-agent", QFile::ReadOwner | QFile::ExeOwner));
        QVERIFY(QFile::setPermissions(bin + "/omarchy-agent-prompt", QFile::ReadOwner | QFile::ExeOwner));
        qputenv("PATH", bin.toUtf8());
        QByteArray preview;
        QTimer::singleShot(0, this, [&] {
            auto *dialog = QApplication::activeModalWidget();
            preview = dialog->findChild<QPlainTextEdit *>()->toPlainText().toUtf8();
            button(dialog, "Send")->click();
        });
        agent->click();
        QVERIFY(preview.contains("Example.Signature"));
        QVERIFY(preview.contains(digest));
        QVERIFY(!preview.contains("fake-key"));
        QVERIFY(!preview.contains("private file"));
        QVERIFY(!preview.contains(sample));
        QTRY_COMPARE(read(root.filePath("data/agent-text")), preview);

        page.setFile(target);
        QVERIFY(!agent->isEnabled());
        QVERIFY(report->toPlainText().isEmpty());
        lookup->click();
        QTRY_VERIFY(network.requests.last().url().path().contains("/files/"));
        cancel->click();
        QVERIFY(hasMessage("cancelled"));
        QVERIFY(lookup->isEnabled());
        QVERIFY(QFile::resize(target, 33 * 1024 * 1024));
        upload->click();
        QTRY_COMPARE(network.requests.last().url().path(), "/api/v3/files/upload_url");
        const auto count = network.requests.size();
        network.reply->respond(200, "{\"data\":\"https://example.org/upload\"}");
        QCOMPARE(network.requests.size(), count);
        QVERIFY(hasMessage("untrusted upload address"));
        upload->click();
        QTRY_COMPARE(network.requests.size(), count + 1);
        network.reply->respond(200, "{\"data\":\"https://www.virustotal.com/_ah/upload/example\"}");
        QCOMPARE(network.requests.last().url().path(), "/_ah/upload/example");
        QVERIFY(network.body.size() > 33 * 1024 * 1024);
        network.reply->respond(401);
        QVERIFY(hasMessage("API key"));
        QVERIFY(QFile::resize(target, 651LL * 1024 * 1024));
        upload->click();
        QTRY_VERIFY(hasMessage("650 MB"));
        QCOMPARE(network.requests.size(), count + 2);
        write(bin + "/clamscan", "#!/bin/sh\necho scanning > \"$XDG_DATA_HOME/scanning\"\nexec /usr/bin/sleep 10\n");
        QVERIFY(QFile::setPermissions(bin + "/clamscan", QFile::ReadOwner | QFile::ExeOwner));
        page.setFile(target, {QDateTime::currentDateTime(), target, "Test.Detection"});
        const auto watchers = page.findChildren<QFutureWatcherBase *>().size();
        lookup->click();
        QTRY_VERIFY(QFile::exists(root.filePath("data/scanning")));
        cancel->click();
        QTRY_COMPARE(page.findChildren<QFutureWatcherBase *>().size(), watchers);
        QCOMPARE(network.requests.size(), count + 2);
        QVERIFY(QFile::remove(target));
    }

    void clamavConfiguration() {
        const auto config = root.filePath("example.conf");
        write(config, "# Keep comment\nUser clamav\nLogTime no\nCustom value\n");
        QTimer::singleShot(0, [] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            for (auto *box : dialog->findChildren<QCheckBox *>())
                if (box->toolTip() == "LogTime")
                    box->setChecked(true);
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save)->click();
        });
        QCOMPARE(ClamAV::editConfiguration("clamd", config), 0);
        QCOMPARE(read(config), "# Keep comment\nUser clamav\nCustom value\nLogTime yes\n");
    }

    void interactiveTerminalInput() {
        QWidget window;
        UpdateTerminal terminal(&window);
        QPushButton other(&window);
        TerminalOutput history(&terminal);
        QSignalSpy done(&terminal, &UpdateTerminal::completed);
        window.show();
        terminal.run("/bin/bash", {"-c", R"sh(
set -e
test -t 0 && test -t 1 || exit 1
stty -echo
printf 'password'
IFS= read -r answer
[[ $answer == $'中文\tsecret' ]]
stty echo
printf 'continue?'
read -r answer
[[ $answer == y ]]
trap 'exit 0' INT
printf 'waiting'
read -r answer
exit 2
)sh"});
        QTRY_VERIFY(history.toPlainText().endsWith("password"));
        QTRY_VERIFY(terminal.hasFocus());
        QInputMethodEvent composition("zhong", {});
        QApplication::sendEvent(&terminal, &composition);
        QInputMethodEvent commit;
        commit.setCommitString("中文");
        QApplication::sendEvent(&terminal, &commit);
        QTest::keyClick(&terminal, Qt::Key_Tab);
        QVERIFY(terminal.hasFocus());
        QApplication::clipboard()->setText("secret\r\n");
        QTest::keyClick(&terminal, Qt::Key_V, Qt::ControlModifier | Qt::ShiftModifier);
        QTest::keyClick(&terminal, Qt::Key_Return);
        QTRY_COMPARE(history.toPlainText(), "passwordcontinue?");
        QTest::keyClicks(&terminal, "n");
        QTest::keyClick(&terminal, Qt::Key_Backspace);
        QTest::keyClicks(&terminal, "y");
        QTest::keyClick(&terminal, Qt::Key_Return);
        QTRY_VERIFY(history.toPlainText().endsWith("waiting"));
        QTest::keyClick(&terminal, Qt::Key_C, Qt::ControlModifier);
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(done.first().first().toInt(), 0);
        QVERIFY(!terminal.writeInput("late"));
    }

    void terminalRejectedInput() {
        UpdateTerminal terminal;
        QSignalSpy sent(&terminal, &UpdateTerminal::inputSent);
        terminal.run("/bin/cat", {});
        // Force a synchronous write failure while the child is still running.
        auto *notifier = terminal.findChild<QSocketNotifier *>();
        QVERIFY(notifier && notifier->socket() >= 0);
        QFile readOnly("/dev/null");
        QVERIFY(readOnly.open(QIODevice::ReadOnly));
        QVERIFY(dup2(readOnly.handle(), notifier->socket()) >= 0);
        QVERIFY(!terminal.writeInput("rejected"));
        QCOMPARE(sent.count(), 0);
    }

    void terminalCursorKeys() {
        UpdateTerminal terminal;
        TerminalOutput history(&terminal);
        QSignalSpy done(&terminal, &UpdateTerminal::completed);
        terminal.show();
        terminal.run("/bin/bash", {"-c", R"sh(
set -e
stty raw -echo
check_keys() {
    printf '%s' "$1"
    IFS= read -r -N 18 keys
    [[ $keys == "$2" ]]
}
normal=$'\e[A\e[B\e[C\e[D\e[H\e[F'
check_keys normal "$normal"
printf '\e[?1h'
check_keys application $'\eOA\eOB\eOC\eOD\eOH\eOF'
printf '\e[?1l'
check_keys restored "$normal"
)sh"});
        QSignalSpy sent(&terminal, &UpdateTerminal::inputSent);
        for (const auto *prompt : {"normal", "application", "restored"}) {
            QTRY_VERIFY(history.toPlainText().endsWith(prompt) || !done.isEmpty());
            QVERIFY(done.isEmpty());
            for (auto key : {Qt::Key_Up, Qt::Key_Down, Qt::Key_Right, Qt::Key_Left, Qt::Key_Home, Qt::Key_End})
                QTest::keyClick(&terminal, key);
        }
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(done.first().first().toInt(), 0);
        QCOMPARE(sent.count(), 18);
    }

    void terminalCancelledEscapes() {
        UpdateTerminal terminal;
        TerminalOutput history(&terminal);
        terminal.output("start\x1b]0;unfinished");
        terminal.output("\x18prompt\x1b[32");
        terminal.output("\x1a ready");
        QCOMPARE(history.toPlainText(), "startprompt ready");
    }

    void completeTerminalOutput() {
        UpdateTerminal terminal;
        TerminalOutput history(&terminal);
        QSignalSpy done(&terminal, &UpdateTerminal::completed);
        terminal.show();
        terminal.run("/bin/sh", {"-c", R"sh(
printf '\033[32mstart\033[0m\n'
seq 1 10100
printf '\033[2J10%%\r90%%\r完成\n'
stty -echo
printf 'prompt'
read -r input
stty echo
printf 'stderr-tail' >&2
)sh"});
        QTRY_VERIFY(history.toPlainText().endsWith("prompt"));
        QTest::keyClicks(&terminal, "private");
        QTest::keyClick(&terminal, Qt::Key_Return);
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(done.first().first().toInt(), 0);
        const QString text = history.toPlainText();
        QVERIFY(text.startsWith("start\n1\n"));
        QVERIFY(text.contains("10100\n"));
        QVERIFY(text.contains("10%\n90%\n完成"));
        QVERIFY(text.endsWith("promptstderr-tail"));
        QVERIFY(!text.contains("private"));
        QVERIFY(!text.contains('\x1b'));
    }

    void diskMapLimits() {
        struct Updates : QObject {
            int count = 0;
            bool eventFilter(QObject *, QEvent *event) override {
                if (event->type() == QEvent::UpdateRequest)
                    ++count;
                return false;
            }
        } updates;
        const auto dir = root.filePath("disk-zoom");
        write(dir + "/largest", QByteArray(4096, 'x'));
        for (int i = 0; i < 127; ++i)
            write(dir + "/" + QString::number(i), "item");
        const auto tree = DiskUsage::scan(dir, true);
        const auto items = rankedItems(*tree, 0, DiskUsage::Metric::Size, true);
        QCOMPARE(items.size(), 128);
        DiskUsage::Treemap map;
        map.display(tree, items, DiskUsage::Metric::Size, true, 4);
        map.show();
        QVERIFY(QTest::qWaitForWindowExposed(&map));
        QCoreApplication::processEvents();
        map.installEventFilter(&updates);
        auto zoom = [&](double factor) {
            updates.count = 0;
            for (int i = 0; i < 32; ++i) {
                map.zoomBy(factor, map.rect().center());
                QCoreApplication::sendPostedEvents(&map, QEvent::UpdateRequest);
            }
            return updates.count;
        };
        QCOMPARE(zoom(0.8), 0);
        QCOMPARE(zoom(12), 1);
        QCOMPARE(zoom(0), 1);
        updates.count = 0;
        QTest::mousePress(&map, Qt::MiddleButton);
        QTest::mouseMove(&map, {20, 20});
        QTest::mouseRelease(&map, Qt::MiddleButton);
        QCoreApplication::sendPostedEvents(&map, QEvent::UpdateRequest);
        QCOMPARE(updates.count, 0);
        QSignalSpy selected(&map, &DiskUsage::Treemap::selected);
        QTest::mouseClick(&map, Qt::LeftButton, {}, {4, 4});
        QCOMPARE(selected.size(), 1);
        QCOMPARE(selected.first().first().toInt(), tree->find(dir + "/largest"));
    }

    void diskTreeLatestNavigation() {
        const auto first = root.filePath("disk-first");
        const auto other = root.filePath("disk-other");
        write(first + "/sub/first.txt", "first");
        write(other + "/other.txt", "other");
        Explorer window(first);
        window.show();
        auto *tool = window.findChild<QToolButton *>("diskTree");
        QVERIFY(tool);
        tool->click();
        auto *panel = window.findChild<QDialog *>("diskTreeWindow");
        QVERIFY(panel);
        auto *address = panel->findChild<QLineEdit *>("diskTreeAddress");
        auto *items = panel->findChild<QTreeView *>("diskItems");
        auto *refresh = panel->findChild<QPushButton *>("rescan");
        QVERIFY(address && items && refresh);
        QTRY_COMPARE(refresh->text(), "Rescan");
        QCOMPARE(address->text(), first);
        QCOMPARE(items->model()->index(0, 0).data().toString(), "sub");

        // A refresh of this root follows navigation inside its current snapshot.
        refresh->click();
        address->setText(first + "/sub");
        address->returnPressed();
        QTRY_COMPARE(refresh->text(), "Rescan");
        QCOMPARE(address->text(), first + "/sub");
        QCOMPARE(items->model()->index(0, 0).data().toString(), "first.txt");

        // Navigate in the displayed snapshot before Qt delivers the other scan.
        address->setText(other);
        address->returnPressed();
        QCOMPARE(refresh->text(), "Stop");
        address->setText(first + "/sub");
        address->returnPressed();
        QCOMPARE(items->model()->index(0, 0).data().toString(), "first.txt");
        QTRY_COMPARE(refresh->text(), "Rescan");
        QCOMPARE(address->text(), first + "/sub");
        QCOMPARE(items->model()->index(0, 0).data().toString(), "first.txt");

        // The worker may finish before the user presses Stop and before delivery.
        address->setText(other);
        address->returnPressed();
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        refresh->click();
        QTRY_COMPARE(refresh->text(), "Rescan");
        QCOMPARE(address->text(), first + "/sub");
        QCOMPARE(items->model()->index(0, 0).data().toString(), "first.txt");

        address->setText(other);
        address->returnPressed();
        QTRY_COMPARE(refresh->text(), "Rescan");
        QCOMPARE(items->model()->index(0, 0).data().toString(), "other.txt");
    }

    void devices() {
        auto disks = diskEntries(R"({"blockdevices":[
          {"kname":"zram0","type":"disk","size":500},
          {"kname":"loop1","type":"loop","size":500},
          {"kname":"nvme0n1","type":"disk","model":"Example","size":2000,"children":[
            {"mountpoints":["/boot"]},{"children":[{"mountpoints":["/var/log","/home","/"]}]}]},
          {"kname":"sda","type":"disk","tran":"usb","size":500,"children":[
            {"name":"veracrypt12","kname":"dm-2","mountpoints":["/media/veracrypt12"]}]}]})");
        QCOMPARE(disks.size(), 2);
        QCOMPARE(disks[0].mounts, QStringList{"/"});
        QCOMPARE(disks[0].name, "Omarchy");
        QCOMPARE(disks[0].capacity, 2000);
        QCOMPARE(disks[1].path(), "/dev/sda");
        QCOMPARE(disks[1].name, "Removable Disk");
        QVERIFY(disks[1].mounts.isEmpty());

        const auto labeled = diskEntries(R"({"blockdevices":[
          {"kname":"sda","type":"disk","size":900,"children":[
            {"label":"EFI","mountpoints":["/boot"]},{"label":"Work","mountpoints":["/"]}]},
          {"kname":"sdb","type":"disk","size":900,"children":[{"label":"Work"}]},
          {"kname":"sdc","type":"disk","size":900,"children":[{"mountpoints":["/mnt/Photos"]}]}]})");
        QCOMPARE(labeled.size(), 3);
        QCOMPARE(labeled[0].name, "Work");
        QCOMPARE(labeled[1].name, "Work (2)");
        QCOMPARE(labeled[2].name, "Photos");
    }

    void archiveFormats() {
        using Files::Action;
        const auto dir = root.filePath("archives");
        const auto source = dir + "/中文 folder";
        write(source + "/notes.txt", "hello");
        write(source + "/sub/.hidden", "hidden");
        write(dir + "/-other", "other");
        for (const auto &extension : Archives::formats()) {
            const auto path = dir + "/bundle.v2" + extension;
            const auto output = path + ".out";
            const auto packed = Files::apply({{Action::Compress, source, path, {}, {}, {source, dir + "/-other"}}});
            QVERIFY2(packed.error.isEmpty(), qPrintable(packed.error));
            QCOMPARE(Archives::baseName(path.toUpper()), "BUNDLE.V2");
            QCOMPARE(Files::availableName(path), dir + "/bundle.v2 (2)" + extension);
            QCOMPARE(fileEntry(QFileInfo(path)).icon, "archive");
            const auto contents = Archives::list(path);
            QVERIFY2(contents.error.isEmpty(), qPrintable(contents.error));
            QVERIFY(contents.items.size() >= 3);
            const auto partial = Files::apply({{Action::Extract, path, output, {}, {}, {"中文 folder/sub"}}});
            QVERIFY2(partial.error.isEmpty(), qPrintable(partial.error));
            QCOMPARE(read(output + "/中文 folder/sub/.hidden"), "hidden");
            QVERIFY(!QFile::exists(output + "/中文 folder/notes.txt"));
            QVERIFY(!QFile::exists(output + "/-other"));
            const auto here = Files::apply({{Action::ExtractHere, path, dir}});
            QVERIFY2(here.error.isEmpty(), qPrintable(here.error));
            QCOMPARE(here.undo.size(), 2);
            QCOMPARE(read(dir + "/中文 folder (2)/notes.txt"), "hello");
            QCOMPARE(read(dir + "/-other (2)"), "other");
            QVERIFY(Files::apply(here.undo).error.isEmpty());
            QVERIFY(!QFile::exists(dir + "/中文 folder (2)"));
            QCOMPARE(read(source + "/notes.txt"), "hello");
        }
        const auto nested = source + "/inside.zip";
        const auto bad = Files::apply({{Action::Compress, dir + "/-other", nested, {}, {}, {dir + "/-other", source}}});
        QVERIFY(!bad.error.isEmpty());
        QVERIFY(!QFile::exists(nested));
        write(dir + "/bad.gz", "not compressed");
        QVERIFY(!Archives::list(dir + "/bad.gz").error.isEmpty());
        QCOMPARE(Archives::baseName("backup.TGZ"), "backup");
        QCOMPARE(fileEntry(QFileInfo("notes.RAR")).icon, "archive");
    }

    void encryptedArchive_data() {
        QTest::addColumn<QString>("extension");
        QTest::newRow("zip") << QString(".zip");
        QTest::newRow("7z") << QString(".7z");
    }

    void encryptedArchive() {
        QFETCH(QString, extension);
        using Files::Action;
        const auto dir = root.filePath("encrypted" + extension);
        const auto source = dir + "/中文 folder";
        const auto other = dir + "/elsewhere/-other";
        const auto payload = QByteArray("secret file contents\n").repeated(10000);
        write(source + "/@literal*.txt", payload);
        write(source + "/nested/.hidden", "hidden");
        write(source + "/empty", {});
        write(other, "other");
        qint64 storedSize = 0;
        for (const int level : {0, 1, 5, 9}) {
            const auto path = dir + "/bundle-" + QString::number(level) + extension;
            Files::Change pack{Action::Compress, source, path, {}, {}, {source, other}};
            pack.passphrase = QStringLiteral(" 密码 #$* ' 🗝 ").toUtf8();
            pack.compressionLevel = level;
            const auto packed = Files::apply({pack});
            QVERIFY2(packed.error.isEmpty(), qPrintable(packed.error));
            QCOMPARE(packed.undo.size(), 1);
            QVERIFY(packed.undo.first().passphrase.isEmpty());
            const auto listing = Archives::list(path);
            QVERIFY2(listing.error.isEmpty(), qPrintable(listing.error));
            QVERIFY(listing.encrypted);
            QVERIFY(!listing.encryptedNames);
            if (level == 0) {
                storedSize = QFileInfo(path).size();
                QVERIFY(storedSize > payload.size());
                QVERIFY(!read(path).contains("secret file contents"));
            } else {
                QVERIFY(QFileInfo(path).size() < storedSize / 2);
            }

            const auto output = path + ".out";
            Files::Change extract{Action::Extract, path, output};
            for (const auto &wrong : {QByteArray(), QByteArray("incorrect")}) {
                extract.passphrase = wrong;
                const auto failed = Files::apply({extract});
                QVERIFY(!failed.error.isEmpty());
                QVERIFY(failed.created.isEmpty() && failed.undo.isEmpty());
                QVERIFY(!QFile::exists(output));
            }
            extract.passphrase = pack.passphrase;
            const auto unpacked = Files::apply({extract});
            QVERIFY2(unpacked.error.isEmpty(), qPrintable(unpacked.error));
            QCOMPARE(read(output + "/中文 folder/@literal*.txt"), payload);
            QCOMPARE(read(output + "/中文 folder/nested/.hidden"), "hidden");
            QVERIFY(QFile::exists(output + "/中文 folder/empty"));
            QCOMPARE(read(output + "/-other"), "other");
            extract.to = path + ".partial";
            extract.members = {"中文 folder/nested", "-other"};
            const auto partial = Files::apply({extract});
            QVERIFY2(partial.error.isEmpty(), qPrintable(partial.error));
            QCOMPARE(read(extract.to + "/中文 folder/nested/.hidden"), "hidden");
            QCOMPARE(read(extract.to + "/-other"), "other");
            QVERIFY(!QFile::exists(extract.to + "/中文 folder/@literal*.txt"));
        }

        Files::Change invalid{Action::Compress, source, dir + "/invalid" + extension, {}, {}, {other}};
        invalid.passphrase = "first\nsecond";
        QVERIFY(!Files::apply({invalid}).error.isEmpty());
        invalid.passphrase = "password";
        invalid.members = {source + "/empty"};
        QVERIFY(!Files::apply({invalid}).error.isEmpty());
        QVERIFY(!QFile::exists(invalid.to));
        invalid.members = {other};
        invalid.to += ".tar.gz";
        QVERIFY(!Files::apply({invalid}).error.isEmpty());
        QVERIFY(!QFile::exists(invalid.to));
    }

    void archiveVolumes() {
        using Files::Action;
        const auto source = root.filePath("split/📁 folder/内容.txt");
        const auto data = QByteArray("stored data\n").repeated(8000);
        write(source, data);
        const auto path = root.filePath("split/backup.7z");
        Files::Change pack{Action::Compress, source, path, {}, {}, {QFileInfo(source).absolutePath()}};
        pack.passphrase = "中文 🔑";
        pack.compressionLevel = 0;
        pack.archive.encryptNames = true;
        pack.archive.volumeSize = 32768;
        pack.archive.verify = true;
        const auto result = Files::apply({pack});
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
        QCOMPARE(result.created.size(), 3);
        QCOMPARE(result.undo.size(), 3);
        QVERIFY(!QFile::exists(path));
        const auto first = path + ".001";
        QCOMPARE(result.created.first(), first);
        QCOMPARE(QFileInfo(first).size(), 32768);
        QCOMPARE(Archives::baseName(first), "backup");
        QCOMPARE(ArchiveDialog::quick({first}, ".7z").to, path);
        const auto locked = Archives::list(first);
        QVERIFY(locked.encryptedNames && locked.items.isEmpty() && !locked.error.isEmpty());
        const auto opened = Archives::list(first, nullptr, pack.passphrase);
        QVERIFY2(opened.error.isEmpty(), qPrintable(opened.error));
        QVERIFY(opened.encryptedNames && opened.encrypted);
        Files::Change extract{Action::Extract, first, path + ".out"};
        extract.passphrase = "incorrect";
        QVERIFY(Files::apply({extract}).passwordRequired);
        QVERIFY(!QFile::exists(extract.to));
        extract.passphrase = pack.passphrase;
        QCOMPARE(Files::apply({extract}).completed, 1);
        QCOMPARE(read(extract.to + "/📁 folder/内容.txt"), data);
        QVERIFY(!Files::apply({pack}).error.isEmpty());
        QVERIFY(QFile::remove(path + ".002"));
        extract.to += ".truncated";
        const auto missing = Files::apply({extract});
        QVERIFY2(missing.error.contains("backup.7z.002"), qPrintable(missing.error));
        QVERIFY(!QFile::exists(extract.to));
    }

    void archiveVolumeOutput() {
        using Files::Action;
        const auto dir = root.filePath("volume-output");
        const auto source = dir + "/data.bin";
        const auto payload = QByteArray("0123456789").repeated(3000);
        write(source, payload);
        Files::Change pack{Action::Compress, source, dir + "/backup.7z", {}, {}, {source}};
        pack.compressionLevel = 0;
        for (int size : {1024, 65536}) {
            pack.archive.volumeSize = size;
            const auto stage = dir + "/stage-" + QString::number(size) + ".7z";
            Archives::Task task;
            QCOMPARE(Archives::create(pack, stage, task), QString());
            QVERIFY(!QFile::exists(stage));
            QCOMPARE(task.volumes, size == 1024 ? 30 : 1);
            for (int part = 1; part < task.volumes; ++part)
                QCOMPARE(QFileInfo(Archives::volumeName(stage, part)).size(), size);
            Files::Change extract{Action::Extract, stage + ".001", stage + ".out"};
            QCOMPARE(Files::apply({extract}).completed, 1);
            QCOMPARE(read(extract.to + "/data.bin"), payload);
        }
        write(pack.to + ".002", "older volume");
        QVERIFY(!Files::apply({pack}).error.isEmpty());
        QCOMPARE(read(pack.to + ".002"), "older volume");
        QVERIFY(!QFile::exists(pack.to + ".001"));
    }

    void archiveReuse() {
        using Files::Action;
        const auto dir = root.filePath("reuse");
        const auto source = dir + "/photos";
        const auto more = dir + "/extra.txt";
        const auto payload = QByteArray("stored data").repeated(8192);
        write(source + "/data.bin", payload);
        write(dir + "/photos-old/other", "unchanged");
        write(more, "new");
        for (const auto &suffix : {".zip", ".7z"}) {
            for (const auto &key : {QByteArray(), QByteArray("中文 🔑")}) {
                const auto path = dir + (key.isEmpty() ? "/plain" : "/locked") + suffix;
                Files::Change pack{Action::Compress, source, path, {}, {}, {source, dir + "/photos-old"}};
                pack.passphrase = key;
                pack.compressionLevel = 0;
                pack.archive.solid = false;
                QCOMPARE(Files::apply({pack}).completed, 1);
                const auto original = read(path);
                const auto before = Archives::list(path, nullptr, key);
                QVERIFY(before.error.isEmpty());
                Files::Change update{Action::UpdateArchive, path, {}, Files::identity(path)};
                update.passphrase = key;
                update.archive.renameFrom = "photos";
                update.archive.renameTo = "photos-old";
                QVERIFY(!Files::apply({update}).error.isEmpty());
                update.archive.renameTo = "照片 📁";
                if (key.isEmpty())
                    update.members = {more};
                const auto result = Files::apply({update});
                QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
                // A freshly compressed or re-encrypted data stream cannot
                // retain this large slice from the original stored member.
                QVERIFY(read(path).contains(original.mid(4096, 65536)));
                const auto after = Archives::list(path, nullptr, key);
                auto method = [](const auto &listing) {
                    for (const auto &item : listing.items)
                        if (item.path.endsWith("/data.bin"))
                            return item.method;
                    return QString();
                };
                QVERIFY(!method(before).isEmpty());
                QCOMPARE(method(after), method(before));
                QCOMPARE(after.encrypted, !key.isEmpty());
                if (!key.isEmpty()) {
                    Files::Change add{Action::UpdateArchive, path, {}, Files::identity(path)};
                    add.passphrase = key;
                    add.members = {more};
                    const auto added = Files::apply({add});
                    QVERIFY2(added.error.isEmpty(), qPrintable(added.error));
                    Files::Change locked{Action::Extract, path, path + ".locked", {}, {}, {"extra.txt"}};
                    QVERIFY(Files::apply({locked}).passwordRequired);
                }
                Files::Change extract{Action::Extract, path, path + ".out"};
                extract.passphrase = key;
                QCOMPARE(Files::apply({extract}).completed, 1);
                QCOMPARE(read(extract.to + "/照片 📁/data.bin"), payload);
                QCOMPARE(read(extract.to + "/photos-old/other"), "unchanged");
                QCOMPARE(read(extract.to + "/extra.txt"), "new");
            }
        }
    }

    void archiveMerge() {
        using Files::Action;
        const auto dir = root.filePath("merge");
        const auto old = dir + "/before/album";
        const auto newer = dir + "/after/album";
        write(old + "/2026/cover", "old");
        write(old + "/2026/keep", "inside only");
        write(newer + "/2026/cover", "new");
        write(newer + "/extra", "new file");
        const auto clash = dir + "/clash/album";
        write(clash + "/2026", "not a folder");
        for (const auto &suffix : {".zip", ".7z", ".tar.zst"}) {
            const auto path = dir + "/album" + suffix;
            Files::Change pack{Action::Compress, old, path, {}, {}, {old}};
            if (Archives::supportsEncryption(suffix))
                pack.passphrase = "中文 🔑";
            pack.archive.encryptNames = path.endsWith(".7z");
            QCOMPARE(Files::apply({pack}).completed, 1);
            const auto before = read(path);
            Files::Change add{Action::UpdateArchive, path, {}, Files::identity(path), {}, {newer}};
            add.passphrase = pack.passphrase;
            QVERIFY(!Files::apply({add}).error.isEmpty());
            add.archive.conflict = Files::Conflict::ReplaceFiles;
            add.members = {clash};
            QVERIFY(!Files::apply({add}).error.isEmpty());
            QCOMPARE(read(path), before);
            add.members = {newer};
            const auto merged = Files::apply({add});
            QVERIFY2(merged.error.isEmpty(), qPrintable(merged.error));
            Files::Change extract{Action::Extract, path, path + ".out"};
            extract.passphrase = pack.passphrase;
            const auto result = Files::apply({extract});
            QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
            QCOMPARE(read(extract.to + "/album/2026/cover"), "new");
            QCOMPARE(read(extract.to + "/album/2026/keep"), "inside only");
            QCOMPARE(read(extract.to + "/album/extra"), "new file");
            QCOMPARE(Files::apply(merged.undo).completed, 2);
            QCOMPARE(read(path), before);
        }
    }

    void archiveSourceChanged() {
        using Files::Action;
        const auto dir = root.filePath("changed-source");
        const auto source = dir + "/file.bin";
        for (const auto &suffix : {".zip", ".7z", ".tar.gz"}) {
            write(source, QByteArray(1024 * 1024, 'a'));
            Files::Change pack{Action::Compress, source, dir + "/snapshot" + suffix, {}, {}, {source}};
            bool replaced = false;
            Archives::Task task;
            task.progress = [&](qint64 bytes, qint64, Archives::Phase, const QString &) {
                if (bytes > 0 && !replaced) {
                    replaced = true;
                    QVERIFY(QFile::rename(source, source + suffix));
                    write(source, QByteArray(1024 * 1024, 'b'));
                }
            };
            const auto error = Archives::create(pack, pack.to, task);
            QVERIFY(replaced);
            QVERIFY2(error.contains(source), qPrintable(error));
        }
    }

    void archiveEditAndUndo() {
        using Files::Action;
        const auto dir = root.filePath("editing");
        write(dir + "/items/a", "first");
        write(dir + "/items/b", "second");
        write(dir + "/more", "new");
        for (const auto &suffix : {".zip", ".7z", ".tar.gz"}) {
            const auto path = dir + "/edit" + suffix;
            Files::Change pack{Action::Compress, dir + "/items", path, {}, {}, {dir + "/items"}};
            if (Archives::supportsEncryption(suffix))
                pack.passphrase = "secret";
            pack.archive.encryptNames = path.endsWith(".7z");
            QCOMPARE(Files::apply({pack}).completed, 1);
            const auto original = read(path);
            Files::Change update{Action::UpdateArchive, path, {}, Files::identity(path)};
            update.members = {dir + "/more"};
            update.archive.remove = {"items/a"};
            update.archive.renameFrom = "items/b";
            update.archive.renameTo = "items/a";
            if (!pack.passphrase.isEmpty()) {
                update.passphrase = "wrong";
                QVERIFY(Files::apply({update}).passwordRequired);
                QCOMPARE(read(path), original);
                update.passphrase = pack.passphrase;
            }
            QVERIFY(!Files::apply({update}).error.isEmpty());
            update.archive.renameTo = "a";
            QVERIFY(!Files::apply({update}).error.isEmpty());
            QCOMPARE(read(path), original);
            update.archive.renameTo = "文件.txt";
            const auto changed = Files::apply({update});
            QVERIFY2(changed.error.isEmpty(), qPrintable(changed.error));
            QCOMPARE(changed.undo.size(), 2);
            QVERIFY(!Files::apply({update}).error.isEmpty());
            const auto listing = Archives::list(path, nullptr, pack.passphrase);
            QCOMPARE(listing.encrypted, !pack.passphrase.isEmpty());
            QCOMPARE(listing.encryptedNames, pack.archive.encryptNames);
            Files::Change unpack{Action::Extract, path, path + ".out"};
            unpack.passphrase = pack.passphrase;
            QCOMPARE(Files::apply({unpack}).completed, 1);
            QCOMPARE(read(unpack.to + "/more"), "new");
            QCOMPARE(read(unpack.to + "/items/文件.txt"), "second");
            QVERIFY(!QFile::exists(unpack.to + "/items/b"));
            QVERIFY(!QFile::exists(unpack.to + "/items/a"));
            QCOMPARE(Files::apply(changed.undo).completed, 2);
            QCOMPARE(read(path), original);
        }
    }

    void archiveDesktopAndConflicts() {
        using Files::Action;
        const auto path = qgetenv("PATH");
        const auto restore = qScopeGuard([path] { qputenv("PATH", path); });
        qputenv("PATH", root.filePath("empty-path").toUtf8());
        const auto dir = root.filePath("desktop-actions");
        const auto source = dir + "/data.txt";
        write(source, "original");
        QCOMPARE(ArchiveDialog::desktop("archiveZip", {source}), 0);
        QCOMPARE(ArchiveDialog::desktop("archive7z", {source}), 0);
        const auto zip = dir + "/data.zip", seven = dir + "/data.7z";
        QCOMPARE(ArchiveDialog::desktop("archiveExtract", {zip, seven}), 0);
        QCOMPARE(read(dir + "/data/data.txt"), "original");
        QCOMPARE(read(dir + "/data (2)/data.txt"), "original");
        write(source, "updated");
        Files::Change unpack{Action::ExtractHere, zip, dir};
        unpack.archive.conflict = Files::Conflict::Skip;
        const auto skipped = Files::apply({unpack});
        QVERIFY(skipped.created.isEmpty() && skipped.undo.isEmpty());
        QCOMPARE(read(source), "updated");
        unpack.archive.conflict = Files::Conflict::ReplaceFiles;
        const auto replaced = Files::apply({unpack});
        QCOMPARE(replaced.completed, 1);
        QCOMPARE(read(source), "original");
        QCOMPARE(Files::apply(replaced.undo).completed, 2);
        QCOMPARE(read(source), "updated");
        auto bytes = read(zip);
        bytes.truncate(bytes.size() / 2);
        write(zip, bytes);
        QVERIFY(!Files::apply({{Action::TestArchive, zip, {}}}).error.isEmpty());
    }

    void archiveExtractTransaction() {
        using Files::Action;
        const auto dir = root.filePath("extract-transaction");
        const auto out = dir + "/out";
        const auto first = dir + "/a.txt";
        const auto second = dir + "/a (2).txt";
        const auto file = dir + "/data.zip";
        write(first, "first");
        write(second, "second");
        write(out + "/a.txt", "original");
        QCOMPARE(Files::apply({{Action::Compress, first, file, {}, {}, {first, second}}}).completed, 1);
        Files::Change unpack{Action::ExtractHere, file, out};
        const auto saved = Files::apply({unpack});
        QCOMPARE(saved.completed, 1);
        QCOMPARE(read(out + "/a.txt"), "original");
        QCOMPARE(read(out + "/a (2).txt"), "second");
        QCOMPARE(read(out + "/a (3).txt"), "first");
        QCOMPARE(Files::apply(saved.undo).completed, 2);

        unpack.archive.conflict = Files::Conflict::ReplaceFiles;
        const auto replaced = Files::apply({unpack});
        QCOMPARE(replaced.completed, 1);
        QCOMPARE(replaced.undo.size(), 3);
        const auto restore = std::find_if(replaced.undo.cbegin(), replaced.undo.cend(), [](const auto &step) {
            return step.action == Action::Restore;
        });
        QVERIFY(restore != replaced.undo.cend());
        QCOMPARE(restore->to, out + "/a.txt");
        const auto info = read(trashInfo(restore->from));
        QVERIFY2(info.contains(QUrl::toPercentEncoding(restore->to, "/")), info.constData());
        QCOMPARE(Files::apply(replaced.undo).completed, 3);
        QCOMPARE(read(out + "/a.txt"), "original");

        // A late failure after both a replacement and a new file. The last
        // colliding directory name would exceed NAME_MAX if numbered.
        const QString longName(255, 'z');
        QVERIFY(QDir().mkpath(out + "/" + longName));
        write(dir + "/" + longName, "last");
        unpack.from = dir + "/rollback.7z";
        QCOMPARE(Files::apply({{Action::Compress, first, unpack.from, {}, {},
                                {first, second, dir + "/" + longName}}}).completed, 1);
        const auto failed = Files::apply({unpack});
        QVERIFY(!failed.error.isEmpty());
        QVERIFY(failed.created.isEmpty() && failed.undo.isEmpty());
        QCOMPARE(read(out + "/a.txt"), "original");
        QVERIFY(!QFile::exists(out + "/a (2).txt"));
        QVERIFY(QFileInfo(out + "/" + longName).isDir());
    }

    void archiveFailureLeavesDestinationAlone() {
        using Files::Action;
        const auto dir = root.filePath("archive-failure");
        const auto source = dir + "/source";
        const auto path = dir + "/links.tar";
        const auto destination = dir + "/destination";
        write(source + "/first.txt", "data");
        write(destination + "/keep.txt", "original");
        QVERIFY(QFile::link(destination + "/keep.txt", source + "/outside"));
        const auto pack = Files::apply({{Action::Compress, source, path, {}, {}, {source}}});
        QVERIFY2(pack.error.isEmpty(), qPrintable(pack.error));
        const auto unpack = Files::apply({{Action::ExtractHere, path, destination}});
        QVERIFY(!unpack.error.isEmpty());
        QVERIFY(unpack.created.isEmpty() && unpack.undo.isEmpty());
        QCOMPARE(read(destination + "/keep.txt"), "original");
        const QDir output(destination, {}, QDir::Name, QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
        QCOMPARE(output.entryList(), QStringList{"keep.txt"});
    }

    void archiveManager() {
        const auto dir = root.filePath("archive-ui");
        const auto folder = dir + "/Documents";
        write(folder + "/Letter.txt", "sample");
        write(folder + "/Images/Picture.png", "other");
        Explorer window(dir);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *icons = window.findChild<IconView *>("icons");
        auto *catalog = window.findChild<Catalog *>();
        QTRY_COMPARE(catalog->rowCount(), 1);
        icons->setCurrentIndex(catalog->find(folder));
        auto *archives = window.findChild<QToolButton *>("archives");
        QVERIFY(archives);
        QTest::mouseClick(archives, Qt::LeftButton);
        auto *create = dialog("Create Archive");
        QVERIFY(create);
        auto *formats = create->findChild<QComboBox *>();
        formats->setCurrentIndex(formats->findData(".tar.gz"));
        auto *name = create->findChild<QLineEdit *>("archiveName");
        QVERIFY(name);
        QCOMPARE(name->text(), "Documents.tar.gz");
        name->setText("Holiday.tar.gz");
        const auto screenshots = qEnvironmentVariable("LUNA_SCREENSHOTS");
        if (!screenshots.isEmpty())
            QVERIFY(create->grab().save(screenshots + "/archive-create.png"));
        button(create, "Create")->click();
        const auto path = dir + "/Holiday.tar.gz";
        QTRY_VERIFY(catalog->find(path).isValid());
        const auto icon = icons->visualRect(catalog->find(path)).center();
        QTest::mouseClick(icons->viewport(), Qt::LeftButton, {}, icon);
        QTest::mouseClick(archives, Qt::LeftButton);
        auto *repack = dialog("Create Archive");
        QVERIFY(repack);
        QCOMPARE(repack->findChild<QLineEdit *>("archiveName")->text(), "Holiday.tar.zip");
        repack->reject();
        QTest::mouseDClick(icons->viewport(), Qt::LeftButton, {}, icon);
        auto *viewer = window.findChild<QDialog *>("archiveManager");
        QVERIFY(viewer);
        auto *tree = viewer->findChild<QTreeWidget *>();
        QTRY_COMPARE(tree->topLevelItemCount(), 1);
        auto *extract = button(viewer, "Extract Selected");
        QVERIFY(extract && !extract->isEnabled());
        auto *item = tree->findItems("Letter.txt", Qt::MatchExactly | Qt::MatchRecursive).value(0);
        QVERIFY(item);
        auto *filter = viewer->findChild<QLineEdit *>("archiveSearch");
        QVERIFY(filter);
        viewer->resize(488, 270);
        QTRY_VERIFY(viewer->height() <= 270 && viewer->width() <= 488);
        QVERIFY(tree->columnWidth(0) >= 200);
        filter->setFocus();
        QTRY_VERIFY(filter->hasFocus());
        filter->setText("LETTER");
        QVERIFY(!item->isHidden());
        QVERIFY(tree->findItems("Picture.png", Qt::MatchExactly | Qt::MatchRecursive).first()->isHidden());
        QTest::keyClick(filter, Qt::Key_Enter, Qt::KeypadModifier);
        QTRY_VERIFY(tree->hasFocus());
        QCOMPARE(tree->currentItem(), item);
        QTest::keyClick(tree, Qt::Key_Escape);
        QVERIFY(filter->text().isEmpty());
        QVERIFY(viewer->isVisible() && tree->hasFocus());
        viewer->resize(800, 500);
        item->setSelected(true);
        QVERIFY(extract->isEnabled());
        QTest::keyClick(tree, Qt::Key_Return);
        QTRY_VERIFY(viewer->findChild<QDialog *>("quickView"));
        auto *preview = viewer->findChild<QDialog *>("quickView");
        QTRY_COMPARE(preview->findChild<QPlainTextEdit *>()->toPlainText(), "sample");
        preview->reject();
        if (!screenshots.isEmpty()) {
            QVERIFY(viewer->grab().save(screenshots + "/archive.png"));
            viewer->resize(viewer->minimumSizeHint());
            QVERIFY(viewer->grab().save(screenshots + "/archive-small.png"));
            QVERIFY(window.grab().save(screenshots + "/archive-window.png"));
        }
        extract->click();
        QTRY_COMPARE(read(dir + "/Holiday/Documents/Letter.txt"), "sample");
        QVERIFY(!QFile::exists(dir + "/Holiday/Documents/Images"));
        Explorer associated(path);
        associated.show();
        QTRY_VERIFY(associated.findChild<QDialog *>("archiveManager"));
        auto *manager = associated.findChild<QDialog *>("archiveManager");
        QTRY_VERIFY(button(manager, "Extract All") && button(manager, "Extract All")->isEnabled());
        button(manager, "Extract All")->click();
        QTRY_COMPARE(read(dir + "/Holiday (2)/Documents/Images/Picture.png"), "other");
        QTRY_VERIFY(associated.findChild<Catalog *>()->find(dir + "/Holiday (2)").isValid());
        auto *view = associated.findChild<IconView *>("icons");
        view->setCurrentIndex(associated.findChild<Catalog *>()->find(path));
        QTest::keyClick(view, Qt::Key_Space);
        QTRY_VERIFY(associated.findChild<QDialog *>("archiveManager"));
        QPointer<QDialog> quick = associated.findChild<QDialog *>("archiveManager");
        QTRY_VERIFY(quick->isActiveWindow());
        QTest::keyClick(quick->findChild<QTreeWidget *>(), Qt::Key_Space);
        QTRY_VERIFY(!quick);

        const auto download = root.filePath("download");
        QVERIFY(QFile::copy(path, download));
        Explorer byMime(download);
        byMime.show();
        QTRY_VERIFY(byMime.findChild<QDialog *>("archiveManager"));
        auto *contents = byMime.findChild<QDialog *>("archiveManager")->findChild<QTreeWidget *>();
        QTRY_COMPARE(contents->topLevelItemCount(), 1);
    }

    void archiveRenameFolder() {
        using Files::Action;
        const auto dir = root.filePath("rename-archive");
        const auto folder = dir + "/photos";
        const auto path = dir + "/album.zip";
        write(folder + "/2026/a.txt", "photo");
        QCOMPARE(Files::apply({{Action::Compress, folder, path, {}, {}, {folder}}}).completed, 1);
        const auto original = read(path);
        Explorer window(path);
        window.show();
        QTRY_VERIFY(window.findChild<QDialog *>("archiveManager"));
        auto *tree = window.findChild<QDialog *>("archiveManager")->findChild<QTreeWidget *>();
        QTRY_COMPARE(tree->topLevelItemCount(), 1);
        auto *item = tree->topLevelItem(0)->child(0);
        QVERIFY(item);
        tree->setCurrentItem(item);
        tree->setFocus();
        QTRY_VERIFY(tree->hasFocus());
        QTimer::singleShot(0, tree, [] {
            auto *input = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
            QVERIFY(input);
            const auto name = input->textValue();
            input->setTextValue("Holiday");
            input->accept();
            QCOMPARE(name, "2026");
        });
        QTest::keyClick(tree, Qt::Key_F2);
        QTRY_VERIFY(read(path) != original);
        QTRY_VERIFY(window.findChild<QDialog *>("archiveManager"));
        auto *updated = window.findChild<QDialog *>("archiveManager");
        auto *list = updated->findChild<QTreeWidget *>();
        QCOMPARE(list, tree);
        QTRY_COMPARE(list->findItems("Holiday", Qt::MatchExactly | Qt::MatchRecursive).size(), 1);
        updated->reject();
        auto *icons = window.findChild<IconView *>("icons");
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        icons->setFocus();
        QTRY_VERIFY(icons->hasFocus());
        QTest::keyClick(icons, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(read(path), original);
    }

    void archivePasswordDialog() {
        const auto dir = root.filePath("archive-password-ui");
        const auto source = dir + "/Report.txt";
        write(source, QByteArray(16384, 'x'));
        Explorer window(dir);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *catalog = window.findChild<Catalog *>();
        auto *icons = window.findChild<IconView *>("icons");
        QTRY_COMPARE(catalog->rowCount(), 1);
        icons->setCurrentIndex(catalog->find(source));
        window.findChild<QToolButton *>("archives")->click();
        auto *create = dialog("Create Archive");
        QVERIFY(create);
        const auto choices = create->findChildren<QComboBox *>();
        QCOMPARE(choices.size(), 2);
        auto *format = choices.first();
        auto *level = choices.last();
        QCOMPARE(level->currentData().toInt(), 5);
        QList<QLineEdit *> passwords;
        for (auto *edit : create->findChildren<QLineEdit *>())
            if (edit->echoMode() == QLineEdit::Password)
                passwords.append(edit);
        QCOMPARE(passwords.size(), 2);
        auto *save = button(create, "Create");
        QVERIFY(save && save->isEnabled());
        passwords[0]->setText("example");
        QVERIFY(!save->isEnabled());
        passwords[1]->setText("different");
        QVERIFY(!save->isEnabled());
        passwords[1]->setText("example");
        QVERIFY(save->isEnabled());
        format->setCurrentIndex(format->findData(".7z"));
        QCOMPARE(passwords[0]->text(), "example");
        auto *tabs = create->findChild<QTabWidget *>();
        QVERIFY(tabs && tabs->isTabEnabled(1));
        tabs->setCurrentIndex(1);
        create->resize(470, 270);
        QTRY_VERIFY(create->height() <= 270 && passwords[0]->isVisible());
        QVERIFY(create->findChild<QSpinBox *>("volumeSize")->isVisible());
        tabs->setCurrentIndex(0);
        auto *name = create->findChild<QLineEdit *>("archiveName");
        QVERIFY(name);
        name->selectAll();
        QTest::keyClicks(name, "Report.tar");
        QCOMPARE(format->currentData().toString(), ".tar");
        QVERIFY(!tabs->isTabEnabled(1));
        QVERIFY(!level->isEnabled());
        for (auto *edit : passwords)
            QVERIFY(!edit->isEnabled() && edit->text().isEmpty());
        QTest::keyClicks(name, ".gz");
        QVERIFY(level->isEnabled());
        QCOMPARE(level->findData(0), -1);
        format->setCurrentIndex(format->findData(".zip"));
        level->setCurrentIndex(level->findData(0));
        for (auto *edit : passwords) {
            QVERIFY(edit->isEnabled());
            edit->setText("example");
        }
        const auto screenshots = qEnvironmentVariable("LUNA_SCREENSHOTS");
        if (!screenshots.isEmpty()) {
            QVERIFY(create->grab().save(screenshots + "/archive-password.png"));
            create->resize(create->minimumSizeHint());
            QVERIFY(create->grab().save(screenshots + "/archive-password-small.png"));
        }
        save->click();
        const auto path = dir + "/Report.zip";
        QTRY_VERIFY(catalog->find(path).isValid());
        QVERIFY(QFileInfo(path).size() > QFileInfo(source).size());
        Explorer viewer(path);
        viewer.show();
        QTRY_VERIFY(viewer.findChild<QDialog *>("archiveManager"));
        auto *manager = viewer.findChild<QDialog *>("archiveManager");
        auto *extract = button(manager, "Extract All");
        QTRY_COMPARE(manager->findChild<QTreeWidget *>()->topLevelItemCount(), 1);
        QVERIFY(extract && !extract->isEnabled());
        for (auto *edit : manager->findChildren<QLineEdit *>())
            if (edit->echoMode() == QLineEdit::Password && edit->isVisible())
                edit->setText("example");
        QVERIFY(extract->isEnabled());
        extract->click();
        QTRY_COMPARE(read(dir + "/Report/Report.txt"), read(source));
    }

    void extractMultipleArchives() {
        const auto dir = root.filePath("batch");
        const auto source = root.filePath("batch-input/item.txt");
        write(source, "batch");
        QVERIFY(QDir().mkdir(dir));
        for (const auto &path : {dir + "/Reports.zip", dir + "/Reports.tar.xz"}) {
            const auto result = Files::apply({{Files::Action::Compress, source, path, {}, {}, {source}}});
            QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
        }
        Explorer window(dir);
        window.show();
        auto *catalog = window.findChild<Catalog *>();
        QTRY_COMPARE(catalog->rowCount(), 2);
        window.findChild<IconView *>("icons")->selectAll();
        for (auto *action : window.actions()) {
            if (action->text() == "Extract to Separate Folders") {
                QTRY_VERIFY(action->isEnabled());
                action->trigger();
                break;
            }
        }
        QTRY_COMPARE(catalog->rowCount(), 4);
        QCOMPARE(read(dir + "/Reports/item.txt"), "batch");
        QCOMPARE(read(dir + "/Reports (2)/item.txt"), "batch");
        QTest::keyClick(&window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(catalog->rowCount(), 2);
        QVERIFY(QFileInfo(dir + "/Reports.zip").isFile());
        QVERIFY(QFileInfo(dir + "/Reports.tar.xz").isFile());
    }

    void pictures() {
        const auto dir = root.filePath("pictures");
        QVERIFY(QDir().mkpath(dir));
        const auto first = dir + "/a.png";
        QImage picture(1800, 900, QImage::Format_ARGB32);
        picture.fill(Qt::blue);
        QVERIFY(picture.save(first));
        QVERIFY(picture.scaled(640, 320).save(dir + "/b.jpg"));
        write(dir + "/abc.txt", "test");
        auto original = read(first);
        Explorer window(dir);
        window.show();
        auto *model = window.findChild<Catalog *>();
        auto *icons = window.findChild<IconView *>();
        QTRY_COMPARE(model->rowCount(), 3);
        icons->setCurrentIndex(model->find(first));
        QTest::keyClick(icons, Qt::Key_Return);
        QTRY_VERIFY(dialog("a.png — Picture Viewer"));
        QPointer<QDialog> viewer = dialog("a.png — Picture Viewer");
        auto *image = viewer->findChild<QLabel *>("picture");
        auto *area = viewer->findChild<QScrollArea *>();
        auto *viewport = area->viewport();
        QTRY_COMPARE(image->pixmap().size(), picture.size());
        const auto initialSize = viewer->size();
        QVERIFY(initialSize.width() <= viewer->screen()->availableSize().width());
        QVERIFY(initialSize.height() <= viewer->screen()->availableSize().height());
        const auto fitted = image->size();
        QVERIFY(fitted.width() < picture.width());
        QTest::mouseDClick(viewport, Qt::LeftButton, {}, viewport->rect().center());
        QTRY_COMPARE(image->size(), picture.size());
        const auto anchor = viewport->rect().center() + QPoint(110, 43);
        const auto pixel = image->mapFrom(viewport, anchor);
        QWheelEvent wheel(anchor, viewport->mapToGlobal(anchor), {}, QPoint(0, 120), Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(viewport, &wheel);
        QCOMPARE(image->size(), picture.size() * 1.25);
        QVERIFY((image->mapFrom(viewport, anchor) - pixel * 1.25).manhattanLength() <= 2);
        const int before = area->horizontalScrollBar()->value();
        QTest::mousePress(viewport, Qt::LeftButton, {}, anchor);
        QTest::mouseMove(viewport, anchor - QPoint(45, 0));
        QTest::mouseRelease(viewport, Qt::LeftButton, {}, anchor - QPoint(45, 0));
        QCOMPARE(area->horizontalScrollBar()->value(), before + 45);
        QTest::keyClick(viewer, Qt::Key_R, Qt::ControlModifier);
        QCOMPARE(image->size(), picture.size().transposed() * 1.25);
        QTest::keyClick(viewer, Qt::Key_R, Qt::ControlModifier | Qt::ShiftModifier);
        QTest::keyClick(viewer, Qt::Key_0, Qt::ControlModifier);
        QTRY_COMPARE(image->size(), fitted);
        viewer->resize(480, 330);
        QTRY_VERIFY(image->width() <= viewport->width());
        QTRY_VERIFY(image->height() <= viewport->height());
        viewer->resize(320, 240);
        QCOMPARE(viewer->width(), 320);
        for (auto *tool : viewer->findChildren<QToolButton *>()) {
            if (!tool->isVisible())
                continue;
            QVERIFY2(viewer->rect().contains(tool->geometry()), qPrintable(tool->accessibleName()));
            QVERIFY(!tool->accessibleName().isEmpty());
        }
        viewer->resize(initialSize);
        QTRY_COMPARE(image->size(), fitted);
        QTest::keyClick(viewer, Qt::Key_1, Qt::ControlModifier);
        QTRY_COMPARE(image->size(), picture.size());
        QTest::keyClick(viewer, Qt::Key_Right);
        QTRY_VERIFY(dialog("b.jpg — Picture Viewer") == viewer);
        QTest::keyClick(viewer, Qt::Key_Left);
        QTRY_VERIFY(dialog("a.png — Picture Viewer") == viewer);
        QTRY_COMPARE(image->pixmap().size(), picture.size());
        QCOMPARE(image->size(), fitted);
        QTest::keyClick(viewer, Qt::Key_Space);
        QTRY_VERIFY(!viewer);
        icons->setCurrentIndex(model->find(dir + "/abc.txt"));
        QTest::keyClick(icons, Qt::Key_Space);
        QTRY_VERIFY(dialog("abc.txt — Quick View"));
        viewer = dialog("abc.txt — Quick View");
        QTRY_COMPARE(viewer->findChild<QPlainTextEdit *>()->toPlainText(), "test");
        QTest::keyClick(viewer->findChild<QPlainTextEdit *>(), Qt::Key_Space);
        QTRY_VERIFY(!viewer);
        QString output;
        for (const auto &format : {"jpg", "png"}) {
            QVERIFY(Preview::writePicture(first, format, 75, 640, output).isEmpty());
            QCOMPARE(QImage(output).size(), QSize(640, 320));
        }
        auto previous = output;
        QVERIFY(Preview::writePicture(first, "png", 75, 640, output).isEmpty());
        QVERIFY(previous != output);
        QCOMPARE(read(first), original);
        QVERIFY(!Preview::writePicture(dir + "/abc.txt", "jpg", 75, 640, output).isEmpty());
        QVERIFY(output.isEmpty());
        const auto second = read(dir + "/b.jpg");
        Preview::compress(&window, {first, dir + "/b.jpg"});
        auto *compressor = dialog("Reduce File Size");
        QVERIFY(compressor);
        auto *compress = button(compressor, "Compress");
        QVERIFY(compress);
        compress->click();
        QTRY_VERIFY(compress->isEnabled());
        auto *rows = compressor->findChild<QTreeWidget *>();
        QVERIFY(rows);
        QCOMPARE(rows->topLevelItemCount(), 2);
        const auto firstCopy = rows->topLevelItem(0)->toolTip(2);
        const auto secondCopy = rows->topLevelItem(1)->toolTip(2);
        QCOMPARE(QImage(firstCopy).size(), picture.size());
        QCOMPARE(secondCopy, dir + "/b-compressed.jpg");
        QCOMPARE(QImage(secondCopy).size(), QSize(640, 320));
        const auto totalSize = QFileInfo(firstCopy).size() + QFileInfo(secondCopy).size();
        const auto summary = QString("Saved 2 of 2. %1 → %2")
            .arg(prettySize(original.size() + second.size()), prettySize(totalSize));
        QVERIFY(std::ranges::any_of(compressor->findChildren<QLabel *>(), [&](QLabel *label) {
            return label->isVisible() && label->text() == summary;
        }));
        QCOMPARE(read(first), original);
        QCOMPARE(read(dir + "/b.jpg"), second);
    }

    void readingPreview() {
        const auto dir = root.filePath("reader");
        const auto file = dir + "/notes.txt";
        const QByteArray paragraph = QByteArray("文字閱讀与换行 A long mixed paragraph. ").repeated(10)
                                     + QByteArray(160, 'w') + "\n";
        const auto body = paragraph.repeated(20);
        write(file, body);
        Explorer window(dir);
        window.show();
        auto *model = window.findChild<Catalog *>();
        auto *icons = window.findChild<IconView *>("icons");
        QTRY_VERIFY(model->find(file).isValid());
        icons->setCurrentIndex(model->find(file));
        QTest::keyClick(icons, Qt::Key_Space);
        QTRY_VERIFY(window.findChild<QDialog *>("quickView"));
        QPointer<QDialog> viewer = window.findChild<QDialog *>("quickView");
        viewer->resize(320, 260);
        auto *text = viewer->findChild<QPlainTextEdit *>();
        auto *wrap = viewer->findChild<QCheckBox *>();
        QVERIFY(text && wrap && wrap->isChecked());
        QTRY_COMPARE(text->toPlainText().toUtf8(), body);
        QVERIFY(text->isReadOnly());
        const auto base = text->fontInfo().pixelSize();
        QVERIFY(base >= 16);
        QVERIFY(text->fontMetrics().height() > base);
        QCOMPARE(text->lineWrapMode(), QPlainTextEdit::WidgetWidth);
        QTRY_VERIFY(text->document()->firstBlock().lineCount() > 1);
        QCOMPARE(text->horizontalScrollBar()->maximum(), 0);
        QTest::keyClick(text, Qt::Key_Z, Qt::AltModifier);
        QTRY_COMPARE(text->lineWrapMode(), QPlainTextEdit::NoWrap);
        QTRY_VERIFY(text->horizontalScrollBar()->maximum() > 0);
        wrap->click();
        QTRY_COMPARE(text->horizontalScrollBar()->maximum(), 0);
        text->verticalScrollBar()->setValue(14);
        const auto position = text->cursorForPosition(QPoint()).position();
        QTest::keyClick(text, Qt::Key_Equal, Qt::ControlModifier);
        QTRY_VERIFY(text->fontInfo().pixelSize() > base);
        QVERIFY(qAbs(text->cursorForPosition(QPoint()).position() - position) < 45);
        QTest::keyClick(text, Qt::Key_Minus, Qt::ControlModifier);
        QTRY_COMPARE(text->fontInfo().pixelSize(), base);
        const auto anchor = text->viewport()->rect().center();
        QWheelEvent wheel(anchor, text->viewport()->mapToGlobal(anchor), {}, QPoint(0, 120), Qt::NoButton,
                          Qt::ControlModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(text->viewport(), &wheel);
        QVERIFY(text->fontInfo().pixelSize() > base);
        QTest::keyClick(text, Qt::Key_0, Qt::ControlModifier);
        QTRY_COMPARE(text->fontInfo().pixelSize(), base);
        text->selectAll();
        QTest::keyClick(text, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QApplication::clipboard()->text().toUtf8(), body);
        wrap->setFocus();
        QTest::keyClick(wrap, Qt::Key_Space);
        QTRY_VERIFY(!viewer);
    }

    void previewReplacement() {
        QWidget parent;
        const auto dir = root.filePath("replacing");
        write(dir + "/empty.txt", {});
        write(dir + "/code.cpp", "\tint main() {}\n");
        write(dir + "/binary.bin", QByteArray("test\0file", 9));
        write(dir + "/long.txt", QByteArray("A long file.\n").repeated(90000));
        const auto large = Preview::readDocument(dir + "/long.txt");
        QVERIFY(large.truncated);
        QCOMPARE(large.text.size(), 1024 * 1024);
        QPointer<QDialog> first = Preview::show(&parent, dir + "/long.txt");
        QPointer<QDialog> second = Preview::show(&parent, dir + "/empty.txt");
        QPointer<QDialog> viewer = Preview::show(&parent, dir + "/code.cpp");
        QTRY_VERIFY(!first && !second && viewer->isVisible());
        auto *text = viewer->findChild<QPlainTextEdit *>();
        QTRY_COMPARE(text->toPlainText(), "\tint main() {}\n");
        QCOMPARE(text->fontMetrics().horizontalAdvance('w'), text->fontMetrics().horizontalAdvance('i'));
        QVERIFY(qAbs(text->tabStopDistance() - 4 * QFontMetricsF(text->font()).horizontalAdvance(' ')) < 1);
        write(dir + "/token.txt", QByteArray(12000, 'x'));
        viewer = Preview::show(&parent, dir + "/token.txt");
        text = viewer->findChild<QPlainTextEdit *>();
        QTRY_COMPARE(text->wordWrapMode(), QTextOption::WrapAnywhere);
        QTRY_COMPARE(text->horizontalScrollBar()->maximum(), 0);
        viewer = Preview::show(&parent, dir + "/empty.txt");
        text = viewer->findChild<QPlainTextEdit *>();
        QTRY_COMPARE(text->placeholderText(), "This file is empty.");
        viewer = Preview::show(&parent, dir + "/binary.bin");
        text = viewer->findChild<QPlainTextEdit *>();
        QTRY_COMPARE(text->placeholderText(), "A preview is unavailable for this file.");
        QVERIFY(text->toPlainText().isEmpty());
        QTest::keyClick(text, Qt::Key_Escape);
        QTRY_VERIFY(!viewer);
    }

    void spreadsheetPreview() {
        const auto dir = root.filePath("sheets");
        write(dir + "/xl/sharedStrings.xml", "<sst><si><t>駅名</t></si></sst>");
        write(dir + "/xl/worksheets/sheet1.xml",
              "<worksheet><row r='3'><c r='A3' t='s'><v>0</v></c><c r='C3'><v>91</v></c></row>"
              "<row r='8'><c r='B8' t='inlineStr'><is><t>second</t></is></c></row></worksheet>");
        write(dir + "/xl/worksheets/sheet2.xml", "<worksheet><row><c><v>17</v></c></row></worksheet>");
        const auto path = root.filePath("rail.xlsx");
        Files::Change zip{Files::Action::Compress, dir, path + ".zip", {}, {}, {dir + "/xl"}};
        QVERIFY(Files::apply({zip}).error.isEmpty());
        QVERIFY(QFile::rename(zip.to, path));
        QWidget parent;
        parent.show();
        QPointer<QDialog> viewer = Preview::show(&parent, path);
        viewer->resize(320, 240);
        QTRY_VERIFY(viewer->findChild<QTableView *>());
        auto *table = viewer->findChild<QTableView *>();
        QTRY_VERIFY(viewer->isActiveWindow() && table->hasFocus());
        auto *model = table->model();
        QCOMPARE(model->rowCount(), 2);
        QCOMPARE(model->columnCount(), 3);
        QCOMPARE(model->headerData(1, Qt::Vertical), 8);
        QCOMPARE(model->headerData(2, Qt::Horizontal), "C");
        QCOMPARE(model->index(0, 0).data().toString(), "駅名");
        QVERIFY(model->index(0, 1).data().toString().isEmpty());
        QCOMPARE(model->index(0, 2).data().toString(), "91");
        QCOMPARE(model->index(1, 1).data().toString(), "second");
        table->selectAll();
        QTest::keyClick(table, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QApplication::clipboard()->text(), "駅名\t\t91\n\tsecond\t");
        const int base = table->font().pixelSize();
        QTest::keyClick(table, Qt::Key_Plus, Qt::ControlModifier);
        QVERIFY(table->font().pixelSize() > base);
        auto *selector = viewer->findChild<QComboBox *>();
        QVERIFY(selector && selector->isVisible());
        selector->setCurrentIndex(1);
        QCOMPARE(model->columnCount(), 1);
        QCOMPARE(model->index(0, 0).data().toString(), "17");
        QTest::keyClick(table, Qt::Key_Space);
        QTRY_VERIFY(!viewer);

        write(dir + "/content.xml",
              "<document xmlns:table='urn:test'><table:table table:name='Routes'>"
              "<table:table-row table:number-rows-repeated='3'/>"
              "<table:table-row><table:table-cell table:number-columns-repeated='2'/>"
              "<table:table-cell><p>Line one</p><p>Line two</p></table:table-cell>"
              "<table:table-cell table:number-columns-repeated='16381'/></table:table-row>"
              "<table:table-row table:number-rows-repeated='1000000'>"
              "<table:table-cell><p>X</p></table:table-cell></table:table-row></table:table></document>");
        zip.members = {dir + "/content.xml"};
        QVERIFY(Files::apply({zip}).error.isEmpty());
        const auto ods = root.filePath("rail.ods");
        QVERIFY(QFile::rename(zip.to, ods));
        auto result = Preview::readDocument(ods);
        QVERIFY(result.truncated);
        QCOMPARE(result.sheets.size(), 1);
        const auto sheet = result.sheets.first();
        QCOMPARE(sheet.name, "Routes");
        QCOMPARE(sheet.rows.size(), 1);
        QCOMPARE(sheet.rows.first().number, 4);
        QCOMPARE(sheet.rows.first().cells, QStringList({"", "", "Line one\nLine two"}));
        viewer = Preview::show(&parent, ods);
        QTRY_VERIFY(viewer->findChild<QTableView *>());
        table = viewer->findChild<QTableView *>();
        table->setCurrentIndex(table->model()->index(0, 2));
        auto *cell = viewer->findChild<QPlainTextEdit *>();
        QTRY_VERIFY(cell && cell->isVisible());
        QCOMPARE(cell->toPlainText(), "Line one\nLine two");
        table->setCurrentIndex(table->model()->index(0, 0));
        QTRY_VERIFY(!cell->isVisible());
    }

    void documents() {
        const auto dir = root.filePath("office");
        write(dir + "/word/document.xml", "<doc><p><t>Word &amp; text</t></p></doc>");
        write(dir + "/xl/sharedStrings.xml", "<sst><si><t>Price</t></si></sst>");
        write(dir + "/xl/worksheets/sheet1.xml", "<row><c t=\"s\"><v>0</v></c><c><v>123</v></c></row>");
        write(dir + "/ppt/slides/slide11.xml", "<slide><p><t>last</t></p></slide>");
        write(dir + "/ppt/slides/slide2.xml", "<slide><p><t>first</t></p></slide>");
        write(dir + "/content.xml", "<document><p>Hello <span>OpenDocument</span></p></document>");
        for (const auto &suffix : {"docx", "xlsx", "pptx", "odt"}) {
            const auto path = root.filePath(QString("preview.") + suffix);
            Files::Change zip{Files::Action::Compress, dir, path + ".zip", {}, {},
                              {dir + "/word", dir + "/xl", dir + "/ppt", dir + "/content.xml"}};
            QVERIFY(Files::apply({zip}).error.isEmpty());
            QVERIFY(QFile::rename(zip.to, path));
            const auto text = Preview::documentText(path);
            if (path.endsWith("docx"))
                QCOMPARE(text, "Word & text");
            else if (path.endsWith("xlsx"))
                QVERIFY(text.contains("Price\t123"));
            else if (path.endsWith("pptx"))
                QVERIFY(text.contains("first") && text.indexOf("first") < text.indexOf("last"));
            else
                QCOMPARE(text, "Hello OpenDocument");
        }
        const auto pdf = root.filePath("test.pdf");
        {
            QPdfWriter document(pdf);
            QPainter painter(&document);
            painter.drawText(20, 120, "PDF");
            QVERIFY(document.newPage());
            painter.drawText(20, 120, "PDF page two");
        }
        QWidget parent;
        parent.show();
        QPointer<QDialog> viewer = Preview::show(&parent, pdf);
        QTRY_VERIFY(viewer->isActiveWindow());
        QTRY_VERIFY(parent.findChild<QPdfView *>());
        viewer->resize(320, 260);
        auto *pages = parent.findChild<QPdfView *>();
        QCOMPARE(pages->pageMode(), QPdfView::PageMode::MultiPage);
        QCOMPARE(pages->zoomMode(), QPdfView::ZoomMode::FitToWidth);
        pages->pageNavigator()->jump(1, {});
        QTRY_COMPARE(pages->pageNavigator()->currentPage(), 1);
        QTest::keyClick(pages, Qt::Key_1, Qt::ControlModifier);
        QTRY_COMPARE(pages->zoomMode(), QPdfView::ZoomMode::Custom);
        QCOMPARE(pages->zoomFactor(), 1.0);
        QCOMPARE(pages->pageNavigator()->currentPage(), 1);
        QTest::keyClick(pages, Qt::Key_Plus, Qt::ControlModifier);
        QVERIFY(pages->zoomFactor() > 1);
        QTest::keyClick(pages, Qt::Key_0, Qt::ControlModifier);
        QCOMPARE(pages->zoomMode(), QPdfView::ZoomMode::FitToWidth);
        QTest::keyClick(pages, Qt::Key_Space);
        QTRY_VERIFY(!viewer);
    }

    void video() {
        if (QStandardPaths::findExecutable("ffmpeg").isEmpty())
            QSKIP("No ffmpeg fixture generator");
        auto video = root.filePath("video.mp4");
        QCOMPARE(QProcess::execute("ffmpeg", {"-v", "error", "-f", "lavfi", "-i", "color=c=red:s=160x90:d=2",
                                             "-c:v", "mpeg4", video}), 0);
        QWidget parent;
        QPointer<QDialog> viewer = Preview::show(&parent, video);
        auto *player = parent.findChild<QMediaPlayer *>();
        QVERIFY(player);
        QTRY_VERIFY(player->hasVideo() && player->position() > 0);
        auto *pause = button(viewer, "Pause");
        QVERIFY(pause);
        pause->click();
        QTRY_VERIFY(!player->isPlaying());
        auto *slider = viewer->findChild<QSlider *>();
        QTRY_VERIFY(slider && slider->isEnabled() && slider->maximum() > 1000);
        QTest::keyClick(slider, Qt::Key_Home);
        QTest::keyClick(slider, Qt::Key_Right);
        QTRY_COMPARE(player->position(), 1000);
        QTest::keyClick(slider, Qt::Key_Space);
        QTRY_VERIFY(!viewer);
    }

    void broadbandConnection() {
        // Use an ephemeral loopback controller. A real core may already own 9090.
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        auto reply = [&](const QByteArray &method, const QByteArray &data, const QJsonObject &body = {},
                         const QByteArray &status = "200 OK") {
            QTRY_VERIFY(server.hasPendingConnections());
            auto *socket = server.nextPendingConnection();
            QTRY_VERIFY(socket->peek(socket->bytesAvailable()).contains("\r\n\r\n"));
            const auto header = socket->readLine();
            QVERIFY2(header.startsWith(method + " HTTP/"), header.constData());
            QByteArray headers;
            while (socket->canReadLine()) {
                const auto line = socket->readLine();
                if (line == "\r\n")
                    break;
                headers += line;
            }
            QCOMPARE(headers.contains("Authorization: Bearer test-key\r\n"), status != "401 Unauthorized");
            if (!method.startsWith("GET ")) {
                const auto size = QJsonDocument(body).toJson(QJsonDocument::Compact).size();
                QTRY_VERIFY(socket->bytesAvailable() >= size);
                QCOMPARE(QJsonDocument::fromJson(socket->readAll()).object(), body);
            }
            socket->write("HTTP/1.1 " + status + "\r\nConnection: close\r\nContent-Type: application/json\r\n"
                          "Content-Length: " + QByteArray::number(data.size()) + "\r\n\r\n" + data);
            socket->disconnectFromHost();
        };
        MihomoWindow window;
        auto *controller = window.findChild<QSpinBox *>("controller-port");
        auto *secret = window.findChild<QLineEdit *>("secret");
        auto *tabs = window.findChild<QTabWidget *>();
        QVERIFY(controller && secret && tabs);
        controller->setValue(server.serverPort());
        window.present();
        reply("GET /configs", "{}", {}, "401 Unauthorized");
        QTRY_VERIFY(tabs->isEnabled());
        QCOMPARE(secret->echoMode(), QLineEdit::Password);
        QVERIFY(secret->isVisible() && !tabs->isTabEnabled(0));
        secret->setText("test-key");
        auto *connectButton = button(&window, "Connect");
        QVERIFY(connectButton);
        connectButton->click();
        reply("GET /configs", R"({"mode":"rule","port":0,"tun":{"enable":false,"stack":"System"}})");
        QByteArray groups = R"({"proxies":[{"name":"组 / A","type":"Selector","all":["one","two"],"now":"one"}]})";
        reply("GET /group", groups);
        QTRY_VERIFY(tabs->isEnabled() && tabs->currentIndex() == 0);
        QCOMPARE(tabs->tabText(0), "Proxy groups");
        auto *test = button(&window, "Test latency");
        QVERIFY(test && test->isEnabled());
        auto *options = window.findChild<QToolButton *>("probeSettings");
        auto *url = window.findChild<QLineEdit *>("probeUrl");
        QVERIFY(options && url && !url->isVisible());
        options->click();
        QTRY_VERIFY(url->isVisible());
        const auto defaultUrl = url->text();
        url->setText("invalid");
        options->click();
        test->click();
        QVERIFY(url->isVisible());
        QVERIFY(test->isEnabled());
        url->setText(defaultUrl);
        QTest::keyClick(url, Qt::Key_Escape);
        QTRY_VERIFY(!url->isVisible() && window.isVisible());
        auto *nodes = tabs->currentWidget()->findChild<QTreeWidget *>();
        QVERIFY(nodes && nodes->topLevelItemCount() == 2);
        auto *search = tabs->currentWidget()->findChild<QLineEdit *>();
        QVERIFY(search);
        search->setText("TWO");
        QVERIFY(nodes->topLevelItem(0)->isHidden());
        QVERIFY(!nodes->topLevelItem(1)->isHidden());
        search->clear();
        const auto latency = "GET /group/" + QUrl::toPercentEncoding("组 / A") + "/delay?url="
                             + QUrl::toPercentEncoding("https://www.gstatic.com/generate_204") + "&timeout=5000";
        test->click();
        QVERIFY(!test->isEnabled());
        reply(latency, "{}", {}, "504 Gateway Timeout");
        QTRY_VERIFY(test->isEnabled());
        test->click();
        reply(latency, R"({"two":0,"one":73})");
        QTRY_COMPARE(nodes->topLevelItem(0)->text(1), "73 ms");
        QCOMPARE(nodes->topLevelItem(1)->text(1), "Timeout");
        const auto screenshots = qEnvironmentVariable("LUNA_SCREENSHOTS");
        if (!screenshots.isEmpty())
            QVERIFY(window.grab().save(screenshots + "/latency.png"));
        tabs->setCurrentIndex(1);
        auto *apply = button(&window, "&Apply");
        auto *mode = window.findChild<QComboBox *>("mode");
        auto *http = window.findChild<QSpinBox *>("port");
        auto *route = window.findChild<QCheckBox *>("tun.strict-route");
        auto *message = window.findChild<QLabel *>("message");
        QVERIFY(apply && mode && http && route && message);
        QVERIFY(!apply->isEnabled());
        http->setValue(server.serverPort());
        apply->click();
        QVERIFY(tabs->isEnabled() && http->isVisible());
        http->setValue(0);
        mode->setCurrentIndex(mode->findData("global"));
        route->setChecked(true);
        apply->click();
        // Another client enabled TUN after the panel was opened.
        reply("GET /configs", R"({"mode":"rule","tun":{"enable":true}})");
        const QJsonObject tun{{"enable", true}, {"strict-route", true}};
        reply("PATCH /configs", {}, {{"mode", "global"}, {"tun", tun}}, "204 No Content");
        // A 204 may still leave individual fields unchanged.
        reply("GET /configs", R"({"mode":"global","tun":{"enable":true}})");
        QTRY_VERIFY(tabs->isEnabled());
        QCOMPARE(mode->currentData().toString(), "global");
        QVERIFY(!route->isChecked() && !apply->isEnabled());
        QVERIFY(message->text().contains("tun.strict-route"));

        tabs->setCurrentIndex(0);
        reply("GET /group", groups);
        QTRY_VERIFY(tabs->isEnabled() && nodes->topLevelItemCount() == 2);
        nodes->setCurrentItem(nodes->topLevelItem(1));
        auto *switchButton = button(&window, "Switch node");
        QVERIFY(enabledOnlyWithSelection(nodes, switchButton));
        search->setText("one");
        QVERIFY(!switchButton->isEnabled());
        search->clear();
        QVERIFY(switchButton->isEnabled());
        switchButton->click();
        reply("PUT /proxies/" + QUrl::toPercentEncoding("组 / A"), {}, {{"name", "two"}}, "204 No Content");
        reply("GET /group", groups.replace("\"now\":\"one\"", "\"now\":\"two\""));
        QTRY_VERIFY(tabs->isEnabled() && nodes->currentItem() == nodes->topLevelItem(1));
        QCOMPARE(nodes->topLevelItem(0)->text(1), "73 ms");
        QVERIFY(!switchButton->isEnabled());

        tabs->setCurrentIndex(5);
        auto *uids = window.findChild<QLineEdit *>("tun.include-uid");
        QVERIFY(uids && uids->isEnabled());
        uids->setText("bad");
        apply->click();
        QVERIFY(message->text().contains("tun.include-uid") && uids->isVisible());
        uids->setText("1000, 1001");
        apply->click();
        reply("GET /configs", R"({"mode":"global","tun":{"enable":false}})");
        const QJsonObject filter{{"enable", false}, {"include-uid", QJsonArray{1000, 1001}}};
        reply("PATCH /configs", {}, {{"tun", filter}}, "204 No Content");
        reply("GET /configs", R"({"mode":"global","tun":{"enable":false,"include-uid":[1000,1001]}})");
        QTRY_VERIFY(tabs->isEnabled() && !apply->isEnabled());
        if (!screenshots.isEmpty())
            QVERIFY(window.grab().save(screenshots + "/advanced.png"));

        tabs->setCurrentIndex(6);
        reply("GET /connections", R"({"connections":null,"uploadTotal":0,"downloadTotal":512})");
        QTRY_VERIFY(tabs->isEnabled());
        auto *report = tabs->currentWidget()->findChild<QComboBox *>();
        QVERIFY(report);
        report->setCurrentText("Rules");
        QByteArray rules = R"({"rules":[{"index":0,"type":"Match","payload":"","proxy":"DIRECT","extra":{"disabled":false,"hitCount":2}}]})";
        reply("GET /rules", rules);
        QTRY_VERIFY(tabs->isEnabled());
        auto *records = tabs->currentWidget()->findChild<QTreeWidget *>();
        QVERIFY(records && records->topLevelItemCount() == 1);
        records->setCurrentItem(records->topLevelItem(0));
        auto *disable = button(&window, "Disable rule");
        QVERIFY(enabledOnlyWithSelection(records, disable));
        disable->click();
        reply("GET /rules", rules);
        reply("PATCH /rules/disable", {}, {{"0", true}}, "204 No Content");
        reply("GET /rules", rules.replace("false", "true"));
        QTRY_VERIFY(tabs->isEnabled());
        QCOMPARE(records->topLevelItem(0)->text(4), "Disabled");

        tabs->setCurrentIndex(0);
        QByteArray automatic = R"({"proxies":[{"name":"Auto","all":["one","two"],"now":"one","type":"URLTest","fixed":""}]})";
        reply("GET /group", automatic);
        QTRY_VERIFY(tabs->isEnabled() && nodes->topLevelItemCount() == 2);
        nodes->setCurrentItem(nodes->topLevelItem(1));
        switchButton->click();
        reply("PUT /proxies/Auto", {}, {{"name", "two"}}, "204 No Content");
        reply("GET /group", QByteArray(automatic).replace("\"fixed\":\"\"", "\"fixed\":\"two\""));
        QTRY_VERIFY(tabs->isEnabled());
        QVERIFY(!message->text().contains("did not switch"));
        auto *automaticButton = button(&window, "Resume automatic selection");
        QVERIFY(automaticButton && automaticButton->isEnabled());
        automaticButton->click();
        reply("DELETE /proxies/Auto", {}, {}, "204 No Content");
        reply("GET /group", automatic);
        QTRY_VERIFY(tabs->isEnabled() && !automaticButton->isEnabled());

        tabs->setCurrentIndex(4);
        auto *yaml = button(&window, "Load YAML…");
        QVERIFY(yaml);
        QTimer::singleShot(0, &window, [] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            dialog->findChild<QPlainTextEdit *>()->setPlainText("mode: [");
            dialog->accept();
        });
        yaml->click();
        reply("PUT /configs?force=true", "{}", {{"payload", "mode: ["}}, "400 Bad Request");
        QTRY_VERIFY(tabs->isEnabled() && message->text().contains("draft"));
        QTimer::singleShot(0, &window, [] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto draft = dialog->findChild<QPlainTextEdit *>()->toPlainText();
            dialog->reject();
            QCOMPARE(draft, "mode: [");
        });
        yaml->click();
        auto *reload = button(&window, "Reload configuration file…");
        QVERIFY(reload);
        QTimer::singleShot(0, &window, [] {
            auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(prompt);
            prompt->button(QMessageBox::Yes)->click();
        });
        reload->click();
        reply("PUT /configs?force=true", {}, {}, "204 No Content");
        reply("GET /configs", R"({"mode":"rule","port":17080})");
        QTRY_VERIFY(tabs->isEnabled());
        QCOMPARE(mode->currentData().toString(), "rule");
        QCOMPARE(http->value(), 17080);
        button(&window, "&Refresh")->click();
        QTRY_VERIFY(server.hasPendingConnections());
        auto *previous = server.nextPendingConnection();
        QTRY_VERIFY(previous->canReadLine());
        controller->setValue(server.serverPort() == 9090 ? 9091 : 9090);
        QVERIFY(secret->text().isEmpty());
        QVERIFY(!tabs->isTabEnabled(0));
        QTRY_COMPARE(previous->state(), QAbstractSocket::UnconnectedState);
        QVERIFY(tabs->isEnabled() && connectButton->isEnabled());
        QCOMPARE(connectButton->text(), "Connect");
    }

    void synchronizationUnavailable() {
        const auto home = root.filePath("local-gui");
        const auto config = home + "/config.xml";
        const auto env = QProcessEnvironment::systemEnvironment();
        const auto restore = qScopeGuard([&] {
            for (const auto *key : {"PATH", "STCONFDIR", "STGUIADDRESS", "QTWEBENGINEPROCESS_PATH"}) {
                if (env.contains(key))
                    qputenv(key, env.value(key).toUtf8());
                else
                    qunsetenv(key);
            }
            QDesktopServices::unsetUrlHandler("http");
        });
        write(home + "/syncthing", "#!/bin/sh\nexit 1\n");
        write(home + "/systemctl", "#!/bin/sh\necho \"$@\" > \"$STCONFDIR/call\"\nexit 1\n");
        for (const auto *name : {"/syncthing", "/systemctl"})
            QVERIFY(QFile::setPermissions(home + name, QFile::ReadOwner | QFile::ExeOwner));
        qputenv("PATH", home.toUtf8());
        qputenv("STCONFDIR", home.toUtf8());
        qputenv("QTWEBENGINEPROCESS_PATH", (home + "/missing").toUtf8());
        qunsetenv("STGUIADDRESS");
        QWidget parent;
        showSyncthing(&parent, root.path());
        auto *manager = dialog("Syncthing Manager");
        QVERIFY(manager);
        auto *start = button(manager, "Start Syncthing");
        QVERIFY(start && start->isEnabled());
        start->click();
        QVERIFY(!start->isEnabled());
        QTRY_VERIFY(start->isVisible() && start->isEnabled());
        QCOMPARE(read(home + "/call").trimmed(), "--user start syncthing.service");

        auto *refresh = button(manager, "&Refresh");
        auto *browser = button(manager, "Open in browser");
        QVERIFY(refresh && browser);
        for (const auto *address : {"192.0.2.1:8384", "user:pass@127.0.0.1:8384", "/tmp/syncthing.sock"}) {
            write(config, QByteArray("<configuration><gui><address>") + address +
                          "</address></gui></configuration>");
            refresh->click();
            QVERIFY(refresh->isEnabled() && !browser->isEnabled() && !start->isVisible());
        }
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const auto port = QByteArray::number(server.serverPort());
        write(config, "<configuration><gui><address>0.0.0.0:" + port +
                      "</address><apikey>private-key</apikey></gui></configuration>");
        refresh->click();
        QTRY_VERIFY(server.hasPendingConnections());
        auto *interrupted = server.nextPendingConnection();
        QTRY_VERIFY(interrupted->canReadLine());
        manager->hide();
        QTRY_COMPARE_WITH_TIMEOUT(interrupted->state(), QAbstractSocket::UnconnectedState, 1000);
        manager->show();
        QTRY_VERIFY(server.hasPendingConnections());
        auto *retry = server.nextPendingConnection();
        QTRY_VERIFY(retry->canReadLine());
        retry->write("HTTP/1.1 503 Unavailable\r\nContent-Length: 0\r\n\r\n");
        retry->disconnectFromHost();
        QTRY_VERIFY(refresh->isEnabled());
        QVERIFY(!browser->isEnabled());
        auto respond = [&](const QByteArray &response, bool disableGui = false) {
            refresh->click();
            QTRY_VERIFY(server.hasPendingConnections());
            auto *socket = server.nextPendingConnection();
            QTRY_VERIFY(socket->canReadLine());
            const auto request = socket->readAll();
            QVERIFY(request.startsWith("GET /rest/noauth/health "));
            QVERIFY(!request.contains("private-key"));
            if (disableGui)
                write(config, R"(<configuration><gui enabled="false"/></configuration>)");
            socket->write("HTTP/1.1 " + response);
            socket->disconnectFromHost();
            QTRY_VERIFY(refresh->isEnabled());
        };
        respond("302 Found\r\nLocation: http://127.0.0.1:" + port + "/next\r\nContent-Length: 0\r\n\r\n");
        QVERIFY(!browser->isEnabled() && !server.hasPendingConnections());
        respond("200 OK\r\nX-Syncthing-Version: v2\r\nContent-Length: 15\r\n\r\n{\"status\":\"OK\"}");
        QVERIFY(browser->isEnabled());
        BrowserReceiver receiver;
        QSignalSpy urls(&receiver, &BrowserReceiver::opened);
        QDesktopServices::setUrlHandler("http", &receiver, "opened");
        browser->click();
        QCOMPARE(urls.size(), 1);
        QCOMPARE(urls.first().first().toUrl(), QUrl("http://127.0.0.1:" + port + "/"));
        // The old endpoint can still respond while Syncthing reloads config.xml.
        respond("200 OK\r\nX-Syncthing-Version: v2\r\nContent-Length: 15\r\n\r\n{\"status\":\"OK\"}", true);
        QVERIFY(!browser->isEnabled());
        browser->click();
        QCOMPARE(urls.size(), 1);
        manager->close();
    }

    void synchronization() {
        if (!qEnvironmentVariableIsSet("LUNA_TEST_SYNCTHING"))
            QSKIP("Run with a private network namespace and LUNA_TEST_SYNCTHING=1");
        const auto home = root.filePath("syncthing");
        const auto shared = root.filePath("Shared 中文 \"'%1");
        const auto remote = root.filePath("remote");
        QProcess generator;
        generator.start("syncthing", {"generate", "--home", remote});
        QVERIFY(generator.waitForFinished());
        QCOMPARE(generator.exitCode(), 0);
        generator.start("syncthing", {"device-id", "--home", remote});
        QVERIFY(generator.waitForFinished());
        const auto id = QString::fromUtf8(generator.readAllStandardOutput()).trimmed();
        QCOMPARE(id.size(), 63);
        QVERIFY(QDir().mkpath(shared));
        generator.start("syncthing", {"generate", "--home", home, "--gui-user=test", "--gui-password=example"});
        QVERIFY(generator.waitForFinished());
        QCOMPARE(generator.exitCode(), 0);
        const auto config = home + "/config.xml";
        write(config, read(config).replace("tls=\"false\"", "tls=\"true\"")
                      .replace("<urAccepted>0", "<urAccepted>-1"));
        const auto oldHome = qgetenv("STHOMEDIR");
        const auto locale = QLocale();
        const auto restore = qScopeGuard([&] {
            QLocale::setDefault(locale);
            if (oldHome.isNull())
                qunsetenv("STHOMEDIR");
            else
                qputenv("STHOMEDIR", oldHome);
        });
        QLocale::setDefault(QLocale("zh-TW"));
        qputenv("STHOMEDIR", home.toUtf8());
        QProcess engine;
        engine.start("syncthing", {"serve", "--no-browser", "--no-restart", "--no-upgrade"});
        QVERIFY(engine.waitForStarted());
        const auto stop = qScopeGuard([&] {
            if (engine.state() != QProcess::NotRunning) {
                engine.terminate();
                engine.waitForFinished(5000);
            }
        });

        Explorer window(root.path());
        window.show();
        auto *icons = window.findChild<IconView *>("icons");
        auto *catalog = window.findChild<Catalog *>();
        QTRY_VERIFY(catalog->find(shared).isValid());
        icons->setCurrentIndex(catalog->find(shared));
        icons->selectionModel()->select(catalog->find(shared), QItemSelectionModel::ClearAndSelect);
        QTest::mouseClick(window.findChild<QToolButton *>("syncthing"), Qt::LeftButton);
        auto *manager = dialog("Syncthing Manager");
        QVERIFY(manager);
        auto *copy = button(manager, "Copy path");
        auto *browser = button(manager, "Open in browser");
        QVERIFY(copy && browser);
        copy->click();
        QCOMPARE(QApplication::clipboard()->text(), shared);
        QTRY_VERIFY_WITH_TIMEOUT(browser->isEnabled(), 15000);
#ifdef QT_WEBENGINEWIDGETS_LIB
        auto *view = manager->findChild<QWebEngineView *>();
        QVERIFY(view);
        auto *page = view->page();
        QVERIFY(page->profile()->isOffTheRecord());
        auto run = [page](const QString &script) {
            auto result = std::make_shared<std::optional<QVariant>>();
            page->runJavaScript(script, [result](const QVariant &value) { *result = value; });
            if (!QTest::qWaitFor([result] { return result->has_value(); }))
                return QVariant{};
            return result->value();
        };
        auto click = [&run](const QString &selector) {
            return QTest::qWaitFor([&] {
                return run(QStringLiteral(R"JS((() => {
                    const target = document.querySelector('%1');
                    if (!target || target.disabled) return false;
                    target.click();
                    return true;
                })())JS").arg(selector)).toBool();
            });
        };
        QTRY_VERIFY_WITH_TIMEOUT(run("document.querySelector('#submit') != null").toBool(), 15000);
        QCOMPARE(page->url().scheme(), "https");
        QVERIFY(page->url().userInfo().isEmpty() && !page->url().hasQuery());
        QTRY_COMPARE(run("document.documentElement.lang").toString(), "zh-TW");
        run(R"JS(
            const fill = (selector, value) => {
                const input = document.querySelector(selector);
                input.value = value;
                input.dispatchEvent(new Event('input', {bubbles: true}));
            };
            fill('#user', 'test');
            fill('#password', 'example');
        )JS");
        QVERIFY(click("#submit"));
        QTRY_VERIFY_WITH_TIMEOUT(run(R"JS(
            !!document.querySelector('#device-this') && !!document.querySelector('#settings.modal')
                && !!document.querySelector('.action-menu [ng-click="logout()"]')
        )JS").toBool(), 15000);
        QVERIFY(click(".action-menu [ng-click=\"showSettings()\"]"));
        QTRY_VERIFY(run("!!document.querySelector('#settings.in #settings-gui #StartBrowser')").toBool());
        QTRY_VERIFY(run("document.activeElement.id == 'settings'").toBool());
        QTest::keyClick(view->focusProxy(), Qt::Key_Escape);
        QTRY_VERIFY(run("!document.querySelector('#settings.in')").toBool());
        QVERIFY(manager->isVisible());
        QVERIFY(click(".action-menu [ng-click=\"advanced()\"]"));
        QTRY_VERIFY(run("!!document.querySelector('#advanced.in #advancedDefaults')").toBool());
        QVERIFY(click("#advanced .modal-footer [data-dismiss]"));

        QVERIFY(click("button[ng-click=\"addDevice()\"]"));
        QTRY_VERIFY(run("!!document.querySelector('#editDevice.in input#deviceID')").toBool());
        run(QStringLiteral(R"JS(
            const device = document.querySelector('input#deviceID');
            device.value = '%1';
            device.dispatchEvent(new Event('input', {bubbles: true}));
        )JS").arg(id));
        QVERIFY(click("#editDevice.in [ng-click=\"saveDevice()\"]"));
        QTRY_VERIFY(read(config).contains(id.toUtf8()));

        QTRY_VERIFY(run("!document.querySelector('.modal-backdrop')").toBool());
        const auto point = run(R"JS((() => {
            const add = document.querySelector('button[ng-click="addFolder()"]');
            add.scrollIntoView({block: 'center'});
            const rect = add.getBoundingClientRect();
            return [rect.x + rect.width / 2, rect.y + rect.height / 2];
        })())JS").toList();
        QCOMPARE(point.size(), 2);
        QTest::mouseClick(view->focusProxy(), Qt::LeftButton, {}, {point[0].toInt(), point[1].toInt()});
        QTRY_COMPARE(run("document.querySelector('#folderPath')?.value").toString(), shared);
        QCOMPARE(run("document.querySelector('#folderLabel').value").toString(), QFileInfo(shared).fileName());
        QVERIFY(click("#folder-sharing [ng-click=\"selectAllUnrelatedDevices(true)\"]"));
        QVERIFY(click("#editFolder.in [ng-click=\"saveFolder()\"]"));
        QTRY_VERIFY(read(config).count(id.toUtf8()) >= 2);
        QVERIFY(click("[data-target^=\"#folder-\"]"));
        QVERIFY(click("[ng-click=\"setFolderPause(folder.id, true)\"]"));
        QTRY_VERIFY(read(config).contains("<paused>true</paused>"));
        QVERIFY(click("[ng-click=\"setFolderPause(folder.id, false)\"]"));
        QTRY_VERIFY(!read(config).contains("<paused>true</paused>"));
        QVERIFY(click("[ng-click=\"rescanFolder(folder.id)\"]"));

        QTcpServer other;
        QVERIFY(other.listen(QHostAddress::LocalHost));
        run(QString("fetch('https://127.0.0.1:%1/').catch(() => window.blocked = true)").arg(other.serverPort()));
        QTRY_VERIFY(run("!!window.blocked").toBool());
        QVERIFY(!other.hasPendingConnections());
        QVERIFY(click(".action-menu [ng-click=\"logout()\"]"));
        QTRY_VERIFY(run("!!document.querySelector('#submit')").toBool());
#endif
        engine.terminate();
        QVERIFY(engine.waitForFinished(5000));
        button(manager, "&Refresh")->click();
        QTRY_VERIFY(button(manager, "Start Syncthing"));
        manager->close();
    }

    void localSendBackground() {
        QTemporaryDir desktop;
        QVERIFY(desktop.isValid());
        const auto entry = desktop.filePath(".local/share/applications/luna-files.desktop");
        write(entry, "[Desktop Entry]\nX-Luna-Managed=true\n");
        write(desktop.filePath(".config/alextjy.luna/localsend/settings.json"), R"({"settings":{"paused":true}})");
        QProcess daemon, owner, watcher;
        const auto cleanup = qScopeGuard([&] {
            QFile::remove(entry);
            for (auto *process : {&watcher, &owner, &daemon}) {
                if (process->state() != QProcess::NotRunning) {
                    process->terminate();
                    process->waitForFinished(2000);
                }
            }
            QDBusConnection::disconnectFromBus("testLocalSend");
        });
        daemon.start("dbus-daemon", {"--session", "--nofork", "--print-address=1",
                     "--address=unix:abstract=luna-files-" + QUuid::createUuid().toString(QUuid::WithoutBraces)});
        QVERIFY(daemon.waitForReadyRead());
        const QString address = QString::fromUtf8(daemon.readLine().trimmed());
        const auto bus = QDBusConnection::connectToBus(address, "testLocalSend");
        QVERIFY(bus.isConnected());
        const QString name = "org.alextjy.LunaFiles.LocalSend";
        const auto program = QCoreApplication::applicationDirPath() + "/luna-files";
        QProcessEnvironment env;
        env.insert("HOME", desktop.path());
        env.insert("PATH", qEnvironmentVariable("PATH"));
        env.insert("XDG_RUNTIME_DIR", desktop.path());
        env.insert("QT_QPA_PLATFORM", "offscreen");
        env.insert("DBUS_SESSION_BUS_ADDRESS", address);
        owner.setProcessEnvironment(env);
        watcher.setProcessEnvironment(env);
        owner.start(program, {"--background"});
        QVERIFY(owner.waitForStarted());
        const auto original = uint(owner.processId());
        auto ownerPid = [&] { return bus.interface()->servicePid(name).value(); };
        QTRY_COMPARE(ownerPid(), original);
        watcher.start(program, {"-platform", "offscreen", "--watch-desktop"});
        QVERIFY(watcher.waitForReadyRead());
        QCOMPARE(ownerPid(), original);
        owner.terminate();
        QVERIFY(owner.waitForFinished());
        QTRY_VERIFY(ownerPid() != original);
        QTRY_VERIFY_WITH_TIMEOUT(ownerPid() > 0, 8000);
        QVERIFY(QFile::remove(entry));
        QTRY_VERIFY(!bus.interface()->isServiceRegistered(name).value());
    }

    void localSendIdentity() {
        const auto directory = root.filePath("device");
        QString saved;
        LocalSend phone(nullptr, root.filePath("phone"));
        QVERIFY(phone.start(QHostAddress::LocalHost, 0));
        for (int launch = 0; launch < 2; ++launch) {
            LocalSend desktop(nullptr, directory);
            QVERIFY2(desktop.start(QHostAddress::LocalHost, 0), qPrintable(desktop.status()));
            const auto id = desktop.info()["fingerprint"].toString();
            QCOMPARE(id.size(), 64);
            QCOMPARE(id, id.toUpper());
            QCOMPARE(id, LocalSend::certificateId(desktop.credentials().localCertificate()));
            QVERIFY(id != phone.info()["fingerprint"].toString());
            if (launch) {
                QCOMPARE(id, saved);
                QCOMPARE(desktop.info()["alias"].toString(), "Luna");
                QVERIFY(desktop.isFavorite(phone.info()["fingerprint"].toString()));
                QVERIFY(!desktop.neighbors().first().seen.isValid());
            }
            const auto permissions = QFileInfo(directory + "/identity.pem").permissions();
            QVERIFY(!(permissions & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther)));
            const auto endpoint = Peer::fromAddress("127.0.0.1", desktop.info()["port"].toInt(), "https");
            QNetworkAccessManager client;
            for (const auto &version : {"v1", "v2"}) {
                auto url = endpoint.url("info");
                url.setPath(QString("/api/localsend/%1/info").arg(version));
                url.setQuery(QUrlQuery{{"fingerprint", phone.info()["fingerprint"].toString()}});
                auto *reply = client.get(phone.request(url));
                LocalSend::verifyPeer(reply, saved);
                QTRY_VERIFY(reply->isFinished());
                QCOMPARE(reply->error(), QNetworkReply::NoError);
                QCOMPARE(QJsonDocument::fromJson(reply->readAll()).object()["fingerprint"].toString(), id);
            }
            auto target = endpoint;
            target.fingerprint = saved;
            bool registered = false;
            phone.probe(target, &desktop, [&](const Peer &peer, const QString &error) {
                registered = true;
                QVERIFY2(error.isEmpty(), qPrintable(error));
                QCOMPARE(peer.fingerprint, id);
            });
            QTRY_VERIFY(registered);
            QTRY_COMPARE(desktop.neighbors().size(), 1);
            QCOMPARE(desktop.neighbors().first().fingerprint, phone.info()["fingerprint"].toString());
            QVERIFY(desktop.neighbors().first().seen.isValid());
            QVERIFY(desktop.setFavorite(desktop.neighbors().first(), true));
            QVERIFY(desktop.configure({{"alias", "Luna"}}));
            saved = id;
            target.fingerprint = QString(64, '0');
            bool rejected = false;
            phone.probe(target, &desktop, [&](const Peer &peer, const QString &error) {
                rejected = peer.fingerprint.isEmpty() && !error.isEmpty();
            });
            QTRY_VERIFY(rejected);
        }
        write(directory + "/identity.pem", "broken");
        LocalSend damaged(nullptr, directory);
        QVERIFY(!damaged.start(QHostAddress::LocalHost, 0));
        QCOMPARE(read(directory + "/identity.pem"), "broken");
    }

    void localSendPreferences() {
        const auto directory = root.filePath("prefs");
        QTcpServer occupied;
        QVERIFY(occupied.listen(QHostAddress::LocalHost, 0));
        {
            LocalSend service(nullptr, directory);
            QVERIFY(service.start(QHostAddress::LocalHost, 0));
            service.Send({});
            auto *panel = dialog("LocalSend");
            QVERIFY(panel);
            auto *tabs = panel->findChild<QTabWidget *>();
            QCOMPARE(tabs->count(), 4);
            QCOMPARE(tabs->currentIndex(), 0);
            const auto id = service.info()["fingerprint"].toString();
            button(panel, "Stop")->click();
            QVERIFY(!service.online());
            button(panel, "Start")->click();
            QVERIFY(service.online());
            button(panel, "Restart")->click();
            QCOMPARE(service.info()["fingerprint"].toString(), id);
            tabs->setCurrentIndex(3);
            auto *settings = tabs->currentWidget();
            for (auto *field : settings->findChildren<QLineEdit *>())
                if (field->accessibleName() == "Device name")
                    field->setText("Luna 传输");
            for (auto *combo : settings->findChildren<QComboBox *>())
                if (combo->accessibleName() == "Quick save")
                    combo->setCurrentText("Verified favorites only");
            button(panel, "Apply")->click();
            QCOMPARE(service.info()["alias"].toString(), "Luna 传输");
            QCOMPARE(service.settings()["quick"].toString(), "favorites");
            const auto old = service.settings();
            auto invalid = old;
            invalid["group"] = "127.0.0.1";
            QVERIFY(!service.configure(invalid));
            QCOMPARE(service.settings(), old);
            QVERIFY(service.online());
            service.record("Phone", "/folder/one", 12);
            QTRY_COMPARE_WITH_TIMEOUT(tabs->widget(2)->findChild<QTreeWidget *>()->topLevelItemCount(), 1, 2000);
            tabs->setCurrentIndex(0);
            button(panel, "Stop")->click();
            panel->close();
        }
        LocalSend next(nullptr, directory);
        QVERIFY(next.start(QHostAddress::LocalHost));
        QVERIFY(!next.online());
        QCOMPARE(next.info()["alias"].toString(), "Luna 传输");
        QCOMPARE(next.settings()["quick"].toString(), "favorites");
        QCOMPARE(next.history().size(), 1);
        auto settings = next.settings();
        settings["paused"] = false;
        settings["port"] = occupied.serverPort();
        QVERIFY(!next.configure(settings));
        QVERIFY(!next.online());
        QVERIFY(next.settings()["paused"].toBool());
        occupied.close();
        QVERIFY(next.configure(settings));
        QVERIFY(next.online());
        QVERIFY(next.saveHistory({}));
        QVERIFY(next.history().isEmpty());
    }

    void localSendSelection() {
        LocalSend sender(nullptr, root.filePath("desktop")), receiver(nullptr, root.filePath("tablet"));
        QVERIFY(sender.start(QHostAddress::LocalHost, 0));
        QVERIFY(receiver.start(QHostAddress::LocalHost, 0));
        const auto folder = root.filePath("Projects");
        write(folder + "/archive/a.txt", "hello");
        write(folder + "/ignore.bin", "ignore");
        QVERIFY(QFile::link(folder + "/ignore.bin", folder + "/shortcut"));
        const auto cancelled = std::make_shared<std::atomic_bool>(false);
        auto files = collectFiles({folder}, cancelled);
        QCOMPARE(files.items.size(), 2);
        files = checksums(files.items, cancelled);
        for (const auto &entry : files.items)
            QCOMPARE(entry.checksum.size(), 64);
        auto peer = Peer::fromAddress("127.0.0.1", receiver.info()["port"].toInt(), "https");
        peer.fingerprint = receiver.info()["fingerprint"].toString();
        peer.name = "Tablet";
        QWidget parent;
        Outgoing outgoing(&sender, &parent);
        QSignalSpy done(&outgoing, &Outgoing::finished);
        outgoing.start(files.items, {peer});
        const auto title = QString("Receive with LocalSend");
        QTRY_VERIFY(dialog(title));
        auto *list = dialog(title)->findChild<QListWidget *>();
        QCOMPARE(list->count(), 2);
        for (int i = 0; i < list->count(); ++i)
            if (list->item(i)->text().contains("ignore.bin"))
                list->item(i)->setCheckState(Qt::Unchecked);
        button(dialog(title), "Receive")->click();
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(read(downloads + "/Projects/archive/a.txt"), "hello");
        QVERIFY(!QFileInfo::exists(downloads + "/Projects/ignore.bin"));
        QCOMPARE(receiver.history().size(), 1);
        dialog(title)->close();

        SendItem text;
        text.name = "message.txt";
        text.id = "text";
        text.bytes = QString("Hello 你好").toUtf8();
        text.size = text.bytes.size();
        outgoing.start({text}, {peer});
        QTRY_VERIFY(button(dialog(title), "Copy text"));
        button(dialog(title), "Copy text")->click();
        QTRY_COMPARE(done.count(), 2);
        QCOMPARE(QApplication::clipboard()->text(), QString::fromUtf8(text.bytes));
        QCOMPARE(receiver.history().first().toObject()["message"].toString(), QString::fromUtf8(text.bytes));
        QVERIFY(!QFileInfo::exists(downloads + "/message.txt"));
    }

    void localSendTrust() {
        LocalSend sender(nullptr, root.filePath("trusted")), receiver(nullptr, root.filePath("inbox-device"));
        QVERIFY(sender.start(QHostAddress::LocalHost, 0));
        QVERIFY(receiver.start(QHostAddress::LocalHost, 0));
        QVERIFY(receiver.configure({{"quick", "favorites"}, {"pin", "7132"}, {"autoFinish", true}}));
        const auto address = QHostAddress(QHostAddress::LocalHost);
        receiver.remember(address, sender.info());
        QVERIFY(receiver.setFavorite(receiver.neighbors().first(), true));
        const auto peer = Peer::fromAddress("127.0.0.1", receiver.info()["port"].toInt(), "https");
        const QJsonObject file{{"id", "a"}, {"fileName", "test.txt"}, {"size", 3}};
        const auto body = QJsonDocument(QJsonObject{{"info", sender.info()}, {"files", QJsonObject{{"a", file}}}}).toJson();
        QNetworkAccessManager client;
        auto offer = [&](const QString &pin, bool authenticated) {
            auto url = peer.url("prepare-upload");
            if (!pin.isEmpty())
                url.setQuery(QUrlQuery{{"pin", pin}});
            auto request = authenticated ? sender.request(url) : QNetworkRequest(url);
            request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
            auto *reply = client.post(request, body);
            LocalSend::verifyPeer(reply, receiver.info()["fingerprint"].toString());
            return reply;
        };
        auto status = [](QNetworkReply *reply) {
            return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        };
        for (auto pin : {"", "1234"}) {
            auto *reply = offer(pin, true);
            QTRY_VERIFY(reply->isFinished());
            QCOMPARE(status(reply), 401);
        }
        auto *anonymous = offer("7132", false);
        const auto title = QString("Receive with LocalSend");
        QTRY_VERIFY(button(dialog(title), "Decline"));
        QVERIFY(button(dialog(title), "Receive"));
        QVERIFY(!dialog(title)->testAttribute(Qt::WA_ShowWithoutActivating));
        QVERIFY(!anonymous->isFinished());
        button(dialog(title), "Decline")->click();
        QTRY_VERIFY(anonymous->isFinished());
        QCOMPARE(status(anonymous), 403);
        auto *accepted = offer("7132", true);
        QTRY_VERIFY(accepted->isFinished());
        QCOMPARE(status(accepted), 200);
        auto *receiving = dialog(title);
        QVERIFY(receiving && !receiving->parentWidget());
        QVERIFY(receiving->testAttribute(Qt::WA_ShowWithoutActivating));
        QVERIFY(receiving->findChild<QProgressBar *>()->isVisible());
        QCOMPARE(receiving->findChild<QDialogButtonBox *>()->standardButtons(), QDialogButtonBox::Cancel);
        QVERIFY(!button(receiving, "Receive"));
        QVERIFY(!button(receiving, "Browse…"));
        auto *busy = offer("7132", true);
        QTRY_VERIFY(busy->isFinished());
        QCOMPARE(status(busy), 409);
        QCOMPARE(dialog(title), receiving);
        const auto response = QJsonDocument::fromJson(accepted->readAll()).object();
        auto url = peer.url("upload");
        url.setQuery(QUrlQuery{{"sessionId", response["sessionId"].toString()}, {"fileId", "a"},
                               {"token", response["files"].toObject()["a"].toString()}});
        auto request = sender.request(url);
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
        auto *upload = client.post(request, "abc");
        LocalSend::verifyPeer(upload, receiver.info()["fingerprint"].toString());
        QTRY_VERIFY(upload->isFinished());
        QCOMPARE(status(upload), 200);
        QCOMPARE(read(downloads + "/test.txt"), "abc");
        QCOMPARE(dialog(title), receiving);
        QCOMPARE(receiving->findChild<QProgressBar *>()->value(), 1000);
        QVERIFY(button(receiving, "Open folder"));
        QTRY_VERIFY(!dialog(title));

        // The saved location can become unusable while the listener is running.
        auto settings = receiver.settings();
        settings["destination"] = downloads + "/test.txt";
        QVERIFY(receiver.configure(settings));
        auto *blocked = offer("7132", true);
        QTRY_VERIFY(button(dialog(title), "Browse…"));
        QVERIFY(button(dialog(title), "Receive"));
        QVERIFY(!blocked->isFinished());
        dialog(title)->close();
        QTRY_VERIFY(blocked->isFinished());
        QCOMPARE(status(blocked), 403);
        QCOMPARE(read(downloads + "/test.txt"), "abc");
    }

    void localSendLink() {
        LocalSend desktop(nullptr, root.filePath("web"));
        QVERIFY(desktop.start(QHostAddress::LocalHost, 0));
        QVERIFY(desktop.configure({{"autoDownload", true}}));
        SendItem item;
        item.name = "测试.txt";
        item.id = "message";
        item.bytes = "Hello";
        item.size = item.bytes.size();
        desktop.showLink(nullptr, {item});
        QVERIFY(desktop.info()["download"].toBool());
        const auto target = Peer::fromAddress("127.0.0.1", desktop.info()["port"].toInt(), "https");
        QNetworkAccessManager client;
        auto fetch = [&](const QUrl &url, bool post = false) {
            QNetworkRequest request(url);
            request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
            auto *reply = post ? client.post(request, QByteArray{}) : client.get(request);
            LocalSend::verifyPeer(reply, desktop.info()["fingerprint"].toString());
            return reply;
        };
        auto *prepare = fetch(target.url("prepare-download"), true);
        QTRY_VERIFY(prepare->isFinished());
        auto transfer = QJsonDocument::fromJson(prepare->readAll()).object();
        QCOMPARE(transfer["files"].toObject()[item.id].toObject()["fileName"].toString(), item.name);
        auto url = target.url("download");
        url.setQuery(QUrlQuery{{"sessionId", transfer["sessionId"].toString()}, {"fileId", item.id}});
        auto *download = fetch(url);
        QTRY_VERIFY(download->isFinished());
        QCOMPARE(download->readAll(), item.bytes);
        desktop.share()->reject();
        QVERIFY(!desktop.info()["download"].toBool());
        auto *expired = fetch(url);
        QTRY_VERIFY(expired->isFinished());
        QCOMPARE(expired->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), 404);
    }

    void transfer() {
        LocalSend sender(qApp, root.filePath("sender")), receiver;
        QVERIFY2(receiver.start(QHostAddress::LocalHost, 0), qPrintable(receiver.status()));
        QVERIFY2(sender.start(QHostAddress::LocalHost, 0), qPrintable(sender.status()));
        QByteArray data(2 * 1024 * 1024, 'X');
        auto name = QString("/test 中文.bin");
        write(downloads + name, "previous");
        write(root.path() + name, data);
        write(root.filePath("empty"), {});
        Explorer window(root.path());
        window.show();
        auto *icons = window.findChild<IconView *>("icons");
        auto *catalog = window.findChild<Catalog *>();
        QTRY_VERIFY(catalog->find(root.filePath("empty")).isValid());
        icons->setCurrentIndex(catalog->find(root.path() + name));
        icons->selectionModel()->select(catalog->find(root.filePath("empty")), QItemSelectionModel::Select);
        auto *localSend = window.findChild<QToolButton *>("localSend");
        QVERIFY(localSend);
        QTest::mouseClick(localSend, Qt::LeftButton);
        auto *outgoing = dialog("LocalSend");
        auto *send = button(outgoing, "Send");
        QVERIFY(send && !send->isEnabled());
        QTRY_VERIFY(button(outgoing, "Enter IP…")->isEnabled());
        QTimer::singleShot(80, outgoing, [port = receiver.info()["port"].toInt()] {
            if (auto *input = qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) {
                input->setTextValue("127.0.0.1:" + QString::number(port));
                input->accept();
            }
        });
        button(outgoing, "Enter IP…")->click();
        QTRY_VERIFY(send->isEnabled());
        QSignalSpy changes(&sender, &LocalSend::peersChanged);
        auto info = receiver.info();
        for (int i = 0; i < 1000; ++i)
            sender.remember(QHostAddress::LocalHost, info);
        QCOMPARE(changes.size(), 0);
        info["alias"] = "Renamed receiver";
        sender.remember(QHostAddress::LocalHost, info);
        sender.remember(QHostAddress::LocalHost, {{"alias", "Other"}, {"fingerprint", "0000"}});
        QCOMPARE(changes.size(), 2);
        QTreeWidget *devices = nullptr;
        for (auto *tree : outgoing->findChildren<QTreeWidget *>())
            if (!tree->selectedItems().isEmpty() && tree->selectedItems().first()->text(0) == "Renamed receiver")
                devices = tree;
        QVERIFY(devices && devices->topLevelItemCount() == 2);
        devices->setCurrentItem(devices->selectedItems().first());
        QVERIFY(enabledOnlyWithSelection(devices, send));
        auto *save = button(outgoing, "Add favorite");
        QVERIFY(save && save->isEnabled());
        save->click();
        const auto fingerprint = receiver.info()["fingerprint"].toString();
        QTRY_VERIFY(sender.isFavorite(fingerprint));
        QTRY_VERIFY(send->isEnabled());
        auto *forget = button(outgoing, "Remove favorite");
        QVERIFY(forget);
        forget->click();
        QVERIFY(!sender.isFavorite(fingerprint));
        send->click();
        const auto title = QString("Receive with LocalSend");
        QTRY_VERIFY_WITH_TIMEOUT(dialog(title) || send->isEnabled(), 7000);
        for (auto *label : outgoing->findChildren<QLabel *>())
            if (!dialog(title))
                qWarning() << label->text();
        QVERIFY(button(dialog(title), "Decline"));
        button(dialog(title), "Decline")->click();
        QTRY_VERIFY(send->isEnabled());
        QVERIFY(!QFileInfo::exists(downloads + "/empty"));
        send->click();
        QTRY_VERIFY(button(dialog(title), "Receive"));
        button(outgoing, "Cancel")->click();
        QVERIFY(send->isEnabled());
        QTRY_VERIFY(!dialog(title));
        send->click();
        QTRY_VERIFY(button(dialog(title), "Receive"));
        button(dialog(title), "Receive")->click();
        QTRY_VERIFY_WITH_TIMEOUT(send->isEnabled(), 8000);
        QCOMPARE(read(downloads + name), "previous");
        QCOMPARE(read(downloads + "/test 中文 (2).bin"), data);
        QVERIFY(QFileInfo::exists(downloads + "/empty"));
        QCOMPARE(QFileInfo(downloads + "/empty").size(), 0);
        QVERIFY(dialog(title));
        QCOMPARE(outgoing->findChild<QProgressBar *>()->value(), 1000);
        QCOMPARE(dialog(title)->findChild<QProgressBar *>()->value(), 1000);
        outgoing->close();
        dialog(title)->close();
    }

    void transferPin() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        LocalSend sender;
        QVERIFY(sender.start(QHostAddress::LocalHost, 0));
        sender.remember(QHostAddress::LocalHost, {{"alias", "PIN receiver"}, {"fingerprint", "pin-test"},
                                                 {"port", server.serverPort()}, {"protocol", "http"}});
        const auto path = root.filePath("pin-test");
        write(path, "sample");
        sender.Send({path});
        auto *outgoing = dialog("LocalSend");
        QVERIFY(outgoing);
        auto *send = button(outgoing, "Send");
        QTRY_VERIFY(send && send->isEnabled());
        send->click();
        auto challenge = [&](const QByteArray &query) {
            QTRY_VERIFY(server.hasPendingConnections());
            auto *socket = server.nextPendingConnection();
            QTRY_VERIFY(socket->peek(socket->bytesAvailable()).contains("pin-test"));
            QVERIFY(socket->readLine().startsWith("POST /api/localsend/v2/prepare-upload" + query + " HTTP/"));
            socket->write("HTTP/1.1 401 Unauthorized\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
            socket->disconnectFromHost();
        };
        int prompts = 0;
        QTimer answer;
        connect(&answer, &QTimer::timeout, outgoing, [&] {
            auto *pin = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
            if (!pin)
                return;
            pin->setTextValue("1234");
            if (++prompts == 2)
                button(outgoing, "Cancel")->click();
            pin->accept();
        });
        answer.start(10);
        challenge({});
        challenge("?pin=1234");
        QTRY_COMPARE(prompts, 2);
        QVERIFY(send->isEnabled());
        QVERIFY(!server.hasPendingConnections());
        outgoing->close();
    }

    void protocol() {
        LocalSend receiver;
        QVERIFY(receiver.start(QHostAddress::LocalHost, 0));
        QNetworkAccessManager client;
        auto post = [&](const QString &route, const QByteArray &data, const QUrlQuery &query = {}) {
            QUrl url("https://127.0.0.1/api/localsend/v2/" + route);
            url.setPort(receiver.info()["port"].toInt());
            url.setQuery(query);
            QNetworkRequest request(url);
            request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
            auto *reply = client.post(request, data);
            connect(reply, &QNetworkReply::sslErrors, reply, [reply] { reply->ignoreSslErrors(); });
            return reply;
        };
        auto status = [](QNetworkReply *reply) {
            return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        };
        const QByteArray offer = R"({"info":{"alias":"Test"},"files":{"abc":{"id":"abc","fileName":"item.txt","size":5}}})";
        auto *bad = post("prepare-upload", QByteArray(offer).replace("item.txt", "../outside"));
        QTRY_VERIFY(bad->isFinished());
        QCOMPARE(status(bad), 400);
        auto *prepare = post("prepare-upload", offer);
        QTRY_VERIFY(button(dialog("Receive with LocalSend"), "Receive"));
        auto *competing = post("prepare-upload", offer);
        QTRY_VERIFY(competing->isFinished());
        QCOMPARE(status(competing), 409);
        button(dialog("Receive with LocalSend"), "Receive")->click();
        QTRY_VERIFY(prepare->isFinished());
        QCOMPARE(status(prepare), 200);
        auto result = QJsonDocument::fromJson(prepare->readAll()).object();
        QUrlQuery query{{"sessionId", result["sessionId"].toString()}, {"fileId", "abc"}};
        auto *missing = post("upload", "12345", query);
        QTRY_VERIFY(missing->isFinished());
        QCOMPARE(status(missing), 403);
        query.addQueryItem("token", result["files"].toObject()["abc"].toString());
        auto *shortFile = post("upload", "123", query);
        QTRY_VERIFY(shortFile->isFinished());
        QCOMPARE(status(shortFile), 400);
        auto *progress = dialog("Receive with LocalSend")->findChild<QProgressBar *>();
        QVERIFY(progress);
        QSslSocket partial;
        partial.setPeerVerifyMode(QSslSocket::VerifyNone);
        partial.connectToHostEncrypted("127.0.0.1", receiver.info()["port"].toInt());
        QTRY_VERIFY(partial.isEncrypted());
        partial.write("POST /api/localsend/v2/upload?" + query.toString().toUtf8()
                      + " HTTP/1.1\r\nHost: localhost\r\nContent-Length: 5\r\n\r\n12");
        QTRY_COMPARE(progress->value(), 400);
        auto *duplicate = post("upload", "12345", query);
        QTRY_VERIFY(duplicate->isFinished());
        QCOMPARE(status(duplicate), 403);
        partial.abort();
        QTRY_COMPARE(progress->value(), 0);
        auto *cancel = post("cancel", {}, query);
        QTRY_VERIFY(cancel->isFinished());
        QCOMPARE(status(cancel), 200);
        auto *late = post("upload", "12345", query);
        QTRY_VERIFY(late->isFinished());
        QCOMPARE(status(late), 403);
        QVERIFY(!QFile::exists(downloads + "/item.txt"));

        auto *retry = post("prepare-upload", offer);
        QTRY_VERIFY(button(dialog("Receive with LocalSend"), "Receive"));
        button(dialog("Receive with LocalSend"), "Receive")->click();
        QTRY_VERIFY(retry->isFinished());
        auto *stale = post("cancel", {}, query);
        QTRY_VERIFY(stale->isFinished());
        QCOMPARE(status(stale), 403);
        const auto next = QJsonDocument::fromJson(retry->readAll()).object();
        auto *upload = post("upload", "12345", {{"sessionId", next["sessionId"].toString()}, {"fileId", "abc"},
                                                {"token", next["files"].toObject()["abc"].toString()}});
        QTRY_VERIFY(upload->isFinished());
        QCOMPARE(status(upload), 200);
        QCOMPARE(read(downloads + "/item.txt"), "12345");
    }
};

QTEST_MAIN(ToolsTests)
#include "tools_tests.moc"
