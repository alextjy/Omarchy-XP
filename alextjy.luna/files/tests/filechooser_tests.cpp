#include "filechooser.h"
#include "addressedit.h"
#include "skin.h"

#include <QComboBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingReply>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTest>
#include <QTreeView>

namespace {
const QString name = "org.freedesktop.impl.portal.desktop.luna";
const QString desktop = "/org/freedesktop/portal/desktop";
const QString request = desktop + "/request/1_0/";
using Reply = QDBusPendingReply<uint, QVariantMap>;
using Rule = QPair<uint, QString>;
using Filter = QPair<QString, QList<Rule>>;

FileChooser *dialog(const QString &title) {
    for (auto *widget : QApplication::topLevelWidgets()) {
        if (widget->isVisible() && widget->windowTitle() == title)
            if (auto *chooser = qobject_cast<FileChooser *>(widget))
                return chooser;
    }
    return nullptr;
}

QString uri(const QString &path) {
    return QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);
}
}

class FileChooserTests final : public QObject {
    Q_OBJECT
    QTemporaryDir home;
    QDBusConnection frontend = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "frontend");
    QString root = home.filePath("test folder");

    Reply open(const QString &method, const QString &token, QVariantMap options = {}) {
        auto call = QDBusMessage::createMethodCall(name, desktop, "org.freedesktop.impl.portal.FileChooser", method);
        options.insert("current_folder", QFile::encodeName(root) + '\0');
        call << QVariant::fromValue(QDBusObjectPath(request + token)) << QString("test.app") << QString()
             << token << options;
        return frontend.asyncCall(call, 5000);
    }

    void closeRequest(const QString &token) {
        auto call = QDBusMessage::createMethodCall(name, request + token, "org.freedesktop.impl.portal.Request", "Close");
        QDBusPendingReply<> closed = frontend.asyncCall(call);
        QTRY_VERIFY(closed.isFinished());
        QVERIFY2(!closed.isError(), qPrintable(closed.error().message()));
    }

private slots:
    void initTestCase() {
        QVERIFY(home.isValid());
        qputenv("XDG_DATA_HOME", QFile::encodeName(home.path()));
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(home.path()));
        QDir dir(home.path());
        QVERIFY(dir.mkpath("dbus-1/services"));
        QVERIFY(dir.mkpath("test folder/sub"));
        QFile service(home.filePath("dbus-1/services/" + name + ".service"));
        QVERIFY(service.open(QIODevice::WriteOnly));
        service.write("X-Luna-Managed=true\n");
        service.close();
        for (const auto &file : {"one #1.txt", "two.txt", "upper.TXT", "photo.png", ".hidden.txt"})
            QVERIFY(QFile(root + "/" + file).open(QIODevice::WriteOnly));
        qDBusRegisterMetaType<Rule>();
        qDBusRegisterMetaType<Filter>();
        qDBusRegisterMetaType<QList<Filter>>();
        qDBusRegisterMetaType<QByteArrayList>();
        qApp->setQuitOnLastWindowClosed(false);
        applySkin();
        QVERIFY(frontend.registerService("org.freedesktop.portal.Desktop"));
        QVERIFY(startFileChooserPortal());
    }

    void multipleWithFilters() {
        const Filter images{"Images", {{1, "image/*"}}};
        const Filter text{"Text", {{0, "*.txt"}}};
        const QList<Filter> filters{images, text};
        auto reply = open("OpenFile", "multi", {{"multiple", true}, {"accept_label", "_Import"},
                            {"filters", QVariant::fromValue(filters)}, {"current_filter", QVariant::fromValue(text)}});
        QTRY_VERIFY(dialog("multi"));
        auto *window = dialog("multi");
        auto *view = window->findChild<QTreeView *>();
        auto *types = window->findChild<QComboBox *>("fileTypes");
        QCOMPARE(types->currentIndex(), 1);
        QTRY_COMPARE(view->model()->rowCount(), 3);
        types->setCurrentIndex(0);
        QTRY_COMPARE(view->model()->rowCount(), 2);
        QCOMPARE(view->model()->index(1, 0).data().toString(), "photo.png");
        types->setCurrentIndex(1);
        QTRY_COMPARE(view->model()->rowCount(), 3);
        for (int row : {1, 2})
            view->selectionModel()->select(view->model()->index(row, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        auto *button = window->findChild<QPushButton *>("confirm");
        QCOMPARE(button->text(), "&Import");
        button->click();
        QTRY_VERIFY(reply.isFinished());
        QVERIFY2(!reply.isError(), qPrintable(reply.error().message()));
        QCOMPARE(reply.argumentAt<0>(), 0u);
        const auto result = reply.argumentAt<1>();
        QCOMPARE(qdbus_cast<Filter>(result["current_filter"]), text);
        QCOMPARE(result["uris"].toStringList(), QStringList({uri(root + "/one #1.txt"), uri(root + "/two.txt")}));
    }

    void chooseFolder() {
        auto reply = open("OpenFile", "folder", {{"directory", true}, {"modal", false}});
        QTRY_VERIFY(dialog("folder"));
        auto *window = dialog("folder");
        QCOMPARE(window->windowModality(), Qt::NonModal);
        auto *view = window->findChild<QTreeView *>();
        QTRY_COMPARE(view->model()->rowCount(), 1);
        view->setCurrentIndex(view->model()->index(0, 0));
        window->findChild<QPushButton *>("confirm")->click();
        QTRY_VERIFY(reply.isFinished());
        QCOMPARE(reply.argumentAt<1>()["uris"].toStringList(), QStringList{uri(root + "/sub")});
    }

    void navigateAndShowHidden() {
        auto reply = open("OpenFile", "navigate");
        QTRY_VERIFY(dialog("navigate"));
        auto *window = dialog("navigate");
        auto *view = window->findChild<QTreeView *>();
        auto *address = window->findChild<AddressEdit *>();
        QTRY_COMPARE(view->model()->rowCount(), 5);
        view->setCurrentIndex(view->model()->index(0, 0));
        QTest::keyClick(view, Qt::Key_Return);
        QTRY_COMPARE(address->text(), root + "/sub");
        QTest::keyClick(view, Qt::Key_L, Qt::ControlModifier);
        QTRY_VERIFY(address->hasFocus());
        address->setText(root);
        QTest::keyClick(address, Qt::Key_Return);
        QTRY_COMPARE(view->model()->rowCount(), 5);
        QTest::keyClick(view, Qt::Key_H, Qt::ControlModifier);
        QTRY_COMPARE(view->model()->rowCount(), 6);
        auto *line = window->findChild<QLineEdit *>("fileName");
        line->setText(root + "/.hidden.txt");
        QTest::keyClick(line, Qt::Key_Return);
        QTRY_VERIFY(reply.isFinished());
        QCOMPARE(reply.argumentAt<1>()["uris"].toStringList(), QStringList{uri(root + "/.hidden.txt")});
    }

    void saveWithoutWriting() {
        auto reply = open("SaveFile", "newfile", {{"current_name", "新文档 %.txt"}});
        QTRY_VERIFY(dialog("newfile"));
        auto *window = dialog("newfile");
        QTest::keyClick(window->findChild<QLineEdit *>("fileName"), Qt::Key_Return);
        QTRY_VERIFY(reply.isFinished());
        const auto path = root + "/新文档 %.txt";
        QCOMPARE(reply.argumentAt<1>()["uris"].toStringList(), QStringList{uri(path)});
        QVERIFY(!QFileInfo::exists(path));
    }

    void confirmReplace() {
        const auto path = root + "/two.txt";
        auto reply = open("SaveFile", "existing", {{"current_file", QFile::encodeName(path) + '\0'}});
        QTRY_VERIFY(dialog("existing"));
        auto *window = dialog("existing");
        auto *button = window->findChild<QPushButton *>("confirm");
        button->click();
        auto *prompt = window->findChild<QMessageBox *>();
        QVERIFY(prompt);
        prompt->button(QMessageBox::Cancel)->click();
        QVERIFY(!reply.isFinished());
        QTRY_VERIFY(!window->findChild<QMessageBox *>());
        button->click();
        prompt = window->findChild<QMessageBox *>();
        QVERIFY(prompt);
        for (auto *choice : prompt->buttons())
            if (prompt->buttonRole(choice) == QMessageBox::AcceptRole)
                choice->click();
        QTRY_VERIFY(reply.isFinished());
        QCOMPARE(reply.argumentAt<1>()["uris"].toStringList(), QStringList{uri(path)});
    }

    void batchSaveAndTraversal() {
        const QByteArrayList names{QByteArray("two.txt") + '\0', QByteArray("two.txt") + '\0', "three.txt"};
        auto reply = open("SaveFiles", "batch", {{"files", QVariant::fromValue(names)}});
        QTRY_VERIFY(dialog("batch"));
        dialog("batch")->findChild<QPushButton *>("confirm")->click();
        QTRY_VERIFY(reply.isFinished());
        QCOMPARE(reply.argumentAt<1>()["uris"].toStringList(),
                 QStringList({uri(root + "/two (2).txt"), uri(root + "/two (3).txt"), uri(root + "/three.txt")}));
        auto invalid = open("SaveFiles", "unsafe", {{"files", QVariant::fromValue(QByteArrayList{"../outside"})}});
        QTRY_VERIFY(invalid.isFinished());
        QCOMPARE(invalid.argumentAt<0>(), 2u);
        QVERIFY(!dialog("unsafe"));
    }

    void simultaneousCancellation() {
        auto one = open("OpenFile", "first");
        auto two = open("OpenFile", "second");
        QTRY_VERIFY(dialog("first") && dialog("second"));
        auto duplicate = open("SaveFile", "first");
        QTRY_VERIFY(duplicate.isFinished());
        QCOMPARE(duplicate.argumentAt<0>(), 2u);
        closeRequest("first");
        QTRY_VERIFY(one.isFinished());
        QCOMPARE(one.argumentAt<0>(), 1u);
        QVERIFY(one.argumentAt<1>().isEmpty());
        QVERIFY(!two.isFinished());
        QTest::keyClick(dialog("second"), Qt::Key_Escape);
        QTRY_VERIFY(two.isFinished());
        QCOMPARE(two.argumentAt<0>(), 1u);
        auto retry = open("OpenFile", "first");
        QTRY_VERIFY(dialog("first"));
        closeRequest("first");
        QTRY_VERIFY(retry.isFinished());
        QCOMPARE(retry.argumentAt<0>(), 1u);
    }

    void registrationRemoved() {
        auto reply = open("OpenFile", "retire");
        QTRY_VERIFY(dialog("retire"));
        QVERIFY(QFile::remove(home.filePath("dbus-1/services/" + name + ".service")));
        QTRY_VERIFY(reply.isFinished());
        QCOMPARE(reply.argumentAt<0>(), 1u);
        QVERIFY(!dialog("retire"));
    }
};

QTEST_MAIN(FileChooserTests)
#include "filechooser_tests.moc"
