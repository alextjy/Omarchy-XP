#include "conversion.h"
#include "conversion_dialog.h"
#include "explorer.h"
#include "image_host.h"
#include "language.h"

#include <QClipboard>
#include <QDialog>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <QPdfDocument>
#include <QPdfWriter>
#include <QProgressBar>
#include <QSpinBox>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeWidget>
#include <QtTest>

class ConversionTests : public QObject {
    Q_OBJECT
    QTemporaryDir root;
    QString first, second;
    std::unique_ptr<Language> language;

    static QPushButton *button(QWidget *parent, const QString &label) {
        for (auto *button : parent->findChildren<QPushButton *>())
            if (button->text() == label)
                return button;
        return nullptr;
    }

    static QComboBox *targetFormat(QWidget *dialog) {
        for (auto *combo : dialog->findChildren<QComboBox *>())
            if (combo->isVisible() && combo->accessibleName() == tr("Output format"))
                return combo;
        return nullptr;
    }

    static void contextAction(IconView *view, const QModelIndex &index, const QString &label) {
        QTimer::singleShot(0, view, [label] {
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
        auto *target = view->viewport();
        const auto point = view->visualRect(index).center();
        QContextMenuEvent event(QContextMenuEvent::Mouse, point, target->mapToGlobal(point));
        QApplication::sendEvent(target, &event);
    }

    static void snapshot(QWidget *widget, const QString &name) {
        const auto dir = qEnvironmentVariable("LUNA_SCREENSHOTS");
        if (dir.isEmpty())
            return;
        auto size = widget->size();
        for (const auto &dimensions : {size, QSize(480, size.height()), QSize(size.width(), 290), QSize(480, 290)}) {
            widget->resize(dimensions);
            QTest::qWait(30);
            QVERIFY(widget->grab().save(dir + "/" + name + "-" + QString::number(dimensions.width())
                                        + "x" + QString::number(dimensions.height()) + ".png"));
        }
        widget->resize(size);
    }

private slots:
    void initTestCase() {
        QVERIFY(root.isValid());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, root.path());
        qputenv("XDG_CONFIG_HOME", root.filePath("config").toUtf8());
        qputenv("XDG_DATA_HOME", root.filePath("data").toUtf8());
        language = std::make_unique<Language>();
        applySkin();
        QVERIFY(QDir().mkdir(root.filePath("photos")));
        first = root.filePath("photos/01 旅行.png");
        second = root.filePath("photos/02.png");
        QImage picture(300, 150, QImage::Format_RGB32);
        picture.fill(Qt::blue);
        QVERIFY(picture.save(first));
        picture.fill(Qt::green);
        QVERIFY(picture.save(second));
    }

    void compressor() {
        Explorer window(QFileInfo(first).absolutePath());
        window.show();
        auto *tool = window.findChild<QToolButton *>("compressor");
        QVERIFY(tool && tool->isEnabled());
        QCOMPARE(tool->text(), tr("Reduce File Size"));
        QCOMPARE(window.findChild<QToolButton *>("archives")->text(), tr("Compress and Extract"));
        tool->click();
        auto *empty = window.findChild<QDialog *>("compressor");
        QVERIFY(empty);
        QVERIFY(!button(empty, tr("Compress"))->isEnabled());
        QPointer<QDialog> closed = empty;
        empty->close();
        QTRY_VERIFY(closed.isNull());
        auto *view = window.findChild<IconView *>();
        auto *catalog = window.findChild<Catalog *>();
        QTRY_COMPARE(catalog->rowCount(), 2);
        view->selectAll();
        contextAction(view, catalog->find(first), tr("Reduce File Size"));
        auto *dialog = window.findChild<QDialog *>("compressor");
        QTRY_VERIFY(dialog && dialog->isVisible());
        QCOMPARE(dialog->windowTitle(), tool->text());
        snapshot(dialog, "compressor");
        auto *rows = dialog->findChild<QTreeWidget *>();
        QCOMPARE(rows->topLevelItemCount(), 2);
        button(dialog, tr("Compress"))->click();
        QTRY_VERIFY(button(dialog, tr("Compress"))->isEnabled());
        for (const auto &path : {first, second}) {
            const auto result = QFileInfo(path).dir().filePath(QFileInfo(path).completeBaseName() + "-compressed.jpg");
            QCOMPARE(QImage(result).size(), QSize(300, 150));
            QVERIFY(QFile::remove(result));
        }
    }

    void formatConverter() {
        const QDir dir(root.filePath("album"));
        QVERIFY(dir.mkpath("."));
        const auto photo = dir.filePath("01 旅行.png");
        const auto other = dir.filePath("02.png");
        const auto existing = dir.filePath("02.jpg");
        QVERIFY(QFile::copy(first, photo));
        QVERIFY(QFile::copy(second, other));
        QVERIFY(QImage(first).save(existing));
        Explorer window(dir.path());
        window.resize(1060, 530);
        window.show();
        auto *view = window.findChild<IconView *>();
        auto *catalog = window.findChild<Catalog *>();
        QTRY_COMPARE(catalog->rowCount(), 3);
        auto *tool = window.findChild<QToolButton *>("formatConverter");
        QVERIFY(tool && tool->isEnabled() && !tool->icon().isNull());
        QCOMPARE(tool->text(), tr("Format Converter"));
        auto *menus = window.findChild<QMenuBar *>();
        QVERIFY(std::ranges::any_of(menus->actions(), [tool](QAction *action) {
            return action->text() == tr("&Tools") && action->menu()->actions().contains(tool->defaultAction());
        }));
        auto *toggle = window.findChild<QToolButton *>("toggleToolbar");
        QVERIFY(toggle && toggle->isVisible());
        if (!toggle->isChecked())
            QTest::mouseClick(toggle, Qt::LeftButton);
        QTRY_VERIFY(tool->isVisible());
        snapshot(&window, "toolbar");
        window.resize(480, 300);
        auto *toolbar = window.findChild<QWidget *>("commands");
        for (auto *button : toolbar->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly))
            QTRY_VERIFY(toolbar->rect().contains(button->geometry()));
        window.resize(1060, 530);
        tool->click();
        QPointer<QDialog> empty = window.findChild<QDialog *>("formatConverter");
        QVERIFY(empty);
        QVERIFY(!button(empty, tr("Convert"))->isEnabled());
        QTest::keyClick(empty, Qt::Key_Escape);
        QTRY_VERIFY(empty.isNull());
        view->selectAll();
        contextAction(view, catalog->find(photo), tr("Format Converter"));
        auto *dialog = window.findChild<QDialog *>("formatConverter");
        QVERIFY(dialog && dialog->isVisible());
        QCOMPARE(dialog->windowTitle(), tr("Format Converter"));
        auto *rows = dialog->findChild<QTreeWidget *>();
        QCOMPARE(rows->topLevelItemCount(), 3);
        auto *target = targetFormat(dialog);
        QVERIFY(target);
        QCOMPARE(target->findData("zip"), -1);
        QCOMPARE(target->currentData().toString(), "webp");
        target->setCurrentIndex(target->findData("jpg"));
        const auto unchanged = rows->findItems("02.jpg", Qt::MatchExactly);
        QCOMPARE(unchanged.size(), 1);
        QCOMPARE(unchanged.first()->text(2), tr("Already in this format"));
        snapshot(dialog, "converter");
        auto *start = button(dialog, tr("Convert"));
        start->click();
        QTRY_VERIFY(start->isEnabled());
        snapshot(dialog, "converted");
        const auto summary = tr("Converted %1 of %2.").arg(2).arg(2) + " " + tr("Skipped %1.").arg(1);
        QVERIFY(std::ranges::any_of(dialog->findChildren<QLabel *>(), [&](QLabel *label) {
            return label->isVisible() && label->text() == summary;
        }));
        for (const auto &name : {"01 旅行.jpg", "02 (2).jpg"}) {
            const auto output = dir.filePath(name);
            QCOMPARE(QImageReader::imageFormat(output), "jpeg");
            QCOMPARE(QImage(output).size(), QSize(300, 150));
        }
        QCOMPARE(dir.entryList(QDir::Files).size(), 5);
        QCOMPARE(QImage(photo), QImage(first));
        QCOMPARE(QImage(other), QImage(second));
        QVERIFY(QImage(existing).pixelColor(0, 0).blue() > 240);
        QVERIFY(QImage(dir.filePath("02 (2).jpg")).pixelColor(0, 0).green() > 240);
    }

    void mixedFormats() {
        const auto pdf = root.filePath("slides.pdf");
        {
            QPdfWriter writer(pdf);
            QPainter painter(&writer);
            painter.drawText(500, 500, "Page");
        }
        const auto unknown = root.filePath("data.bin");
        QVERIFY(QFile::copy(second, unknown));
        QWidget parent;
        showConversionDialog(&parent, {first, pdf, unknown}, Conversion::Mode::Convert, root.path());
        auto *dialog = parent.findChild<QDialog *>("formatConverter");
        QVERIFY(dialog);
        auto *rows = dialog->findChild<QTreeWidget *>();
        auto *images = targetFormat(dialog);
        QVERIFY(images);
        images->setCurrentIndex(images->findData("jpg"));
        QCOMPARE(rows->topLevelItem(0)->text(2), "PNG → JPG");
        QCOMPARE(rows->topLevelItem(2)->text(2), tr("Unsupported format."));
        snapshot(dialog, "converter-mixed");
        rows->setCurrentItem(rows->topLevelItem(1));
        auto *documents = targetFormat(dialog);
        QVERIFY(documents && documents != images);
        QCOMPARE(documents->findData("pdf"), -1);
        documents->setCurrentIndex(documents->findData("png"));
        QCOMPARE(rows->topLevelItem(1)->text(2), "PDF → PNG");
        auto *start = button(dialog, tr("Convert"));
        if (!componentExecutable(Component::Ghostscript).isEmpty()) {
            start->click();
            QTRY_VERIFY(start->isEnabled());
            QCOMPARE(rows->topLevelItem(0)->text(2), "01 旅行.jpg");
            QVERIFY(QFile::remove(rows->topLevelItem(0)->toolTip(2)));
            QCOMPARE(rows->topLevelItem(1)->text(2), "slides-pages");
            QVERIFY(!QImage(root.filePath("slides-pages/0001.png")).isNull());
            QCOMPARE(rows->topLevelItem(2)->text(2), tr("Unsupported format."));
        }
        rows->setCurrentItem(rows->topLevelItem(1));
        button(dialog, tr("Remove"))->click();
        images->setCurrentIndex(images->findData("png"));
        QVERIFY(!start->isEnabled());
        QCOMPARE(rows->topLevelItem(0)->text(2), tr("Already in this format"));
    }

    void batchUpload_data() {
        QTest::addColumn<bool>("reduce");
        QTest::addColumn<QString>("format");
        QTest::newRow("direct") << false << QString();
        QTest::newRow("compress") << true << QString();
        QTest::newRow("convert") << false << QString("jpg");
        QTest::newRow("both") << true << QString("jpg");
        QTest::newRow("already-matches") << false << QString("png");
        QTest::newRow("compress-matching") << true << QString("png");
    }

    void batchUpload() {
        QFETCH(bool, reduce);
        QFETCH(QString, format);
        const auto expected = format.isEmpty() ? QString("png") : format;
        const bool original = !reduce && expected == "png";
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QSettings preferences(QSettings::IniFormat, QSettings::UserScope, "alextjy.luna", "files");
        preferences.setValue("imageHost/port", server.serverPort());
        preferences.setValue("imageHost/standalone", false);
        preferences.setValue("imageHost/provider", "local");
        preferences.setValue("imageHost/profile", "a + b");
        preferences.sync();
        QStringList paths;
        const auto success = [](const QString &name) {
            return QJsonDocument(QJsonObject{{"success", true}, {"result", QJsonArray{"https://example.org/" + name}}})
                .toJson(QJsonDocument::Compact);
        };
        const QList<QByteArray> replies{success("a"), "{\"success\":true,\"result\":[\"file:///other\"]}", success("b")};
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                const auto packet = socket->peek(socket->bytesAvailable());
                const auto split = packet.indexOf("\r\n\r\n");
                if (split < 0)
                    return;
                auto json = QJsonDocument::fromJson(packet.mid(split + 4));
                if (json.isNull())
                    return;
                socket->readAll();
                QVERIFY(packet.startsWith("POST /upload?picbed=local&configName=a%20%2B%20b HTTP/"));
                const auto list = json.object()["list"].toArray();
                QCOMPARE(list.size(), 1);
                const auto path = list.first().toString();
                QCOMPARE(path == first || path == second, original);
                QCOMPARE(path.endsWith("-compressed." + expected), reduce);
                QCOMPARE(QImageReader::imageFormat(path), expected == "jpg" ? "jpeg" : "png");
                QCOMPARE(QImage(path).size(), reduce ? QSize(120, 60) : QSize(300, 150));
                const auto body = replies.value(paths.size());
                paths << path;
                socket->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(body.size()) +
                              "\r\nConnection: close\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        Explorer window(QFileInfo(first).absolutePath());
        window.show();
        auto *view = window.findChild<IconView *>();
        auto *catalog = window.findChild<Catalog *>();
        QTRY_COMPARE(catalog->rowCount(), 2);
        view->selectAll();
        contextAction(view, catalog->find(first), tr("Image Hosting"));
        auto *dialog = window.findChild<QDialog *>("imageUpload");
        QVERIFY(dialog);
        auto *rows = dialog->findChild<QTreeWidget *>();
        QCOMPARE(rows->topLevelItemCount(), 2);
        auto *compress = dialog->findChild<QCheckBox *>("compressBeforeUpload");
        auto *convert = dialog->findChild<QCheckBox *>("convertBeforeUpload");
        QVERIFY(compress && convert);
        QVERIFY(!compress->isChecked() && !convert->isChecked());
        QCOMPARE(compress->text(), tr("Reduce File Size"));
        QCOMPARE(convert->text(), tr("Format Converter"));
        if (!format.isEmpty()) {
            convert->click();
            auto *target = targetFormat(dialog);
            QVERIFY(target);
            QCOMPARE(target->currentData().toString(), "webp");
            QCOMPARE(target->findData("zip"), -1);
            target->setCurrentIndex(target->findData(format));
        }
        if (reduce)
            compress->click();
        if (reduce || !format.isEmpty()) {
            for (auto *spin : dialog->findChildren<QSpinBox *>()) {
                if (spin->accessibleName() == tr("Quality"))
                    QCOMPARE(spin->value(), reduce ? 82 : 95);
                if (reduce && spin->accessibleName() == tr("Longest side"))
                    spin->setValue(120);
            }
        }
        if (reduce && !format.isEmpty()) {
            compress->click();
            compress->click();
            QCOMPARE(targetFormat(dialog)->currentData().toString(), format);
        }
        if (original)
            QCOMPARE(rows->topLevelItem(0)->text(2), tr("Upload original"));
        snapshot(dialog, "upload-" + QString(QTest::currentDataTag()));
        auto *clipboard = QApplication::clipboard();
        clipboard->setText("before");
        button(dialog, tr("Upload"))->click();
        QVERIFY(!compress->isEnabled() && !convert->isEnabled());
        QTRY_COMPARE(clipboard->text(), "https://example.org/a");
        QCOMPARE(paths.size(), 2);
        for (const auto &path : paths)
            QCOMPARE(QFile::exists(path), original);
        QVERIFY(compress->isEnabled() && convert->isEnabled());
        auto *retry = button(dialog, tr("Upload remaining"));
        QVERIFY(retry);
        snapshot(dialog, "retry");
        retry->click();
        QTRY_COMPARE(clipboard->text(), "https://example.org/a\nhttps://example.org/b");
        QCOMPARE(paths.size(), 3);
        QVERIFY(!retry->isEnabled());
        QCOMPARE(QFileInfo(paths[1]).fileName(), QFileInfo(paths[2]).fileName());
        QCOMPARE(QFile::exists(paths.last()), original);
        QCOMPARE(QImage(first).size(), QSize(300, 150));
        QCOMPARE(QImage(second).size(), QSize(300, 150));
        QCOMPARE(QDir(QFileInfo(first).absolutePath()).entryList(QDir::Files).size(), 2);
    }

    void failedPreparation() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QSettings preferences(QSettings::IniFormat, QSettings::UserScope, "alextjy.luna", "files");
        preferences.setValue("imageHost/port", server.serverPort());
        preferences.setValue("imageHost/standalone", false);
        preferences.sync();
        const auto unknown = root.filePath("unhandled.bin");
        const auto broken = root.filePath("broken.png");
        QVERIFY(QFile::copy(first, unknown));
        QFile invalid(broken);
        QVERIFY(invalid.open(QIODevice::WriteOnly));
        invalid.write("invalid png");
        invalid.close();

        QWidget parent;
        showConversionDialog(&parent, {unknown, broken}, Conversion::Mode::Upload, root.path());
        auto *dialog = parent.findChild<QDialog *>("imageUpload");
        auto *rows = dialog->findChild<QTreeWidget *>();
        auto *start = button(dialog, tr("Upload"));
        auto *compress = dialog->findChild<QCheckBox *>("compressBeforeUpload");
        auto *convert = dialog->findChild<QCheckBox *>("convertBeforeUpload");
        compress->click();
        QCOMPARE(rows->topLevelItem(0)->text(2), "BIN → ZIP");
        convert->click();
        QCOMPARE(rows->topLevelItem(0)->text(2), tr("Unsupported format."));
        auto *format = targetFormat(dialog);
        QVERIFY(format);
        format->setCurrentIndex(format->findData("jpg"));
        auto *clipboard = QApplication::clipboard();
        clipboard->setText("before");
        start->click();
        QTRY_VERIFY(start->isEnabled() || server.hasPendingConnections());
        QVERIFY(!server.hasPendingConnections());
        QCOMPARE(clipboard->text(), "before");
        QCOMPARE(rows->topLevelItem(0)->text(2), tr("Unsupported format."));
        QVERIFY(!rows->topLevelItem(1)->toolTip(2).isEmpty());
        rows->setCurrentItem(rows->topLevelItem(1));
        button(dialog, tr("Remove"))->click();
        QVERIFY(!start->isEnabled());
        compress->click();
        QVERIFY(!start->isEnabled());
        convert->click();
        QVERIFY(start->isEnabled());
        QCOMPARE(rows->topLevelItem(0)->text(2), tr("Upload original"));
    }

    void cancelUpload_data() {
        QTest::addColumn<bool>("prepare");
        QTest::newRow("original") << false;
        QTest::newRow("converted") << true;
    }

    void cancelUpload() {
        QFETCH(bool, prepare);
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QSettings preferences(QSettings::IniFormat, QSettings::UserScope, "alextjy.luna", "files");
        preferences.setValue("imageHost/port", server.serverPort());
        preferences.setValue("imageHost/standalone", false);
        preferences.sync();
        Explorer window(QFileInfo(first).absolutePath());
        window.show();
        auto *view = window.findChild<IconView *>();
        QTRY_COMPARE(view->model()->rowCount(), 2);
        view->selectAll();
        window.findChild<QToolButton *>("imageUpload")->click();
        auto *dialog = window.findChild<QDialog *>("imageUpload");
        QVERIFY(dialog);
        if (prepare) {
            dialog->findChild<QCheckBox *>("convertBeforeUpload")->click();
            dialog->findChild<QCheckBox *>("compressBeforeUpload")->click();
            auto *format = targetFormat(dialog);
            format->setCurrentIndex(format->findData("jpg"));
        }
        auto *clipboard = QApplication::clipboard();
        clipboard->setText("before");
        button(dialog, tr("Upload"))->click();
        QTRY_VERIFY(server.hasPendingConnections());
        auto *socket = server.nextPendingConnection();
        QTRY_VERIFY(socket->bytesAvailable());
        const auto packet = socket->readAll();
        const auto list = QJsonDocument::fromJson(packet.mid(packet.indexOf("\r\n\r\n") + 4)).object()["list"].toArray();
        const auto path = list.first().toString();
        QVERIFY(QFile::exists(path));
        QCOMPARE(path == first || path == second, !prepare);
        QTest::keyClick(dialog, Qt::Key_Escape);
        QTRY_COMPARE(socket->state(), QAbstractSocket::UnconnectedState);
        QCOMPARE(QFile::exists(path), !prepare);
        QCOMPARE(clipboard->text(), "before");
        QVERIFY(!server.hasPendingConnections());
        QVERIFY(button(dialog, tr("Upload"))->isEnabled());
    }

    void engine() {
        if (!qEnvironmentVariableIsSet("LUNA_TEST_LOCAL_UPLOAD"))
            QSKIP("Requires an isolated local storage profile.");
        const auto cli = componentExecutable(Component::ImageHost);
        QVERIFY(!cli.isEmpty());
        const auto home = qgetenv("HOME");
        const auto restore = qScopeGuard([home] { qputenv("HOME", home); });
        if (!cli.startsWith(QString::fromLocal8Bit(home) + "/.local/state/omarchy/"))
            qputenv("HOME", root.path().toUtf8());
        else
            QSKIP("Run this test with a PATH installation in the sandbox.");
        const auto target = root.filePath("uploaded");
        QVERIFY(QDir().mkpath(target));
        QVERIFY(QDir().mkpath(root.filePath(".piclist")));
        QFile config(root.filePath(".piclist/data.json"));
        QVERIFY(config.open(QIODevice::WriteOnly));
        QJsonObject local{{"path", target}, {"customUrl", "https://images.example.test"}};
        QJsonObject service{{"uploader", "local"}, {"current", "local"}, {"local", local}};
        config.write(QJsonDocument(QJsonObject{{"picBed", service}}).toJson());
        config.close();
        HostSettings options;
        options.standalone = true;
        ImageHost engine(nullptr, options);
        QSignalSpy results(&engine, &ImageHost::completed);
        for (const auto &path : {second, first}) {
            engine.upload(path);
            QVERIFY(results.wait(20000));
            const auto result = results.takeFirst();
            QVERIFY2(result[0].toString().startsWith("https://images.example.test/"), qPrintable(result[1].toString()));
        }
        QVERIFY(QFileInfo::exists(target + "/02.png"));
        engine.cancel();

        QSettings preferences(QSettings::IniFormat, QSettings::UserScope, "alextjy.luna", "files");
        preferences.remove("imageHost");
        preferences.setValue("imageHost/standalone", true);
        preferences.sync();
        QWidget parent;
        showConversionDialog(&parent, {second}, Conversion::Mode::Upload, root.path());
        auto *dialog = parent.findChild<QDialog *>("imageUpload");
        dialog->findChild<QCheckBox *>("compressBeforeUpload")->click();
        dialog->findChild<QCheckBox *>("convertBeforeUpload")->click();
        auto *format = targetFormat(dialog);
        format->setCurrentIndex(format->findData("jpg"));
        for (auto *spin : dialog->findChildren<QSpinBox *>())
            if (spin->accessibleName() == tr("Longest side"))
                spin->setValue(96);
        button(dialog, tr("Upload"))->click();
        QTRY_COMPARE_WITH_TIMEOUT(QApplication::clipboard()->text(), "https://images.example.test/02-compressed.jpg", 20000);
        QCOMPARE(QImage(target + "/02-compressed.jpg").size(), QSize(96, 48));

        QTcpServer available;
        QVERIFY(available.listen(QHostAddress::LocalHost));
        options.port = available.serverPort();
        available.close();
        QByteArray log;
        QProcess server;
        connect(&server, &QProcess::readyReadStandardOutput, this, [&] { log += server.readAllStandardOutput(); });
        server.start(QFileInfo(cli).dir().filePath("picgo-server"),
                     {"--host", "127.0.0.1", "--port", QString::number(options.port)});
        const auto shutdown = qScopeGuard([&server] {
            server.kill();
            server.waitForFinished();
        });
        QVERIFY(server.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT(log.contains("listening"), 20000);
        options.standalone = false;
        options.provider = "local";
        ImageHost http(nullptr, options);
        QSignalSpy response(&http, &ImageHost::completed);
        http.upload(second);
        QVERIFY(response.wait(20000));
        QCOMPARE(response.first()[0].toString(), "https://images.example.test/02.png");
    }

    void conversion() {
        using namespace Conversion;
        const std::atomic_bool stop{false};
        const auto source = root.filePath("source %.png");
        QVERIFY(QFile::copy(first, source));
        const auto result = convert(source, {"jpg", 80, 180}, stop);
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
        QCOMPARE(QImage(result.path).size(), QSize(180, 90));
        QVERIFY(convert(source, {"jpg"}, stop).path != result.path);
        QVERIFY(convert(source, {"jpg"}, true).path.isEmpty());
        QVERIFY(!convert(source, {"mp4"}, stop).error.isEmpty());
        for (const auto &format : {"zip", "7z"}) {
            const auto archive = convert(source, {format}, stop);
            QVERIFY2(archive.bytes > 0, qPrintable(archive.error));
        }
        if (!componentExecutable(Component::ImageMagick).isEmpty()) {
            QStringList choices{"pdf", "gif"};
            if (!componentExecutable(Component::LibHeif).isEmpty())
                choices << "heic" << "avif";
            for (const auto &format : choices) {
                const auto output = convert(source, {format}, stop);
                QVERIFY2(output.bytes > 0, qPrintable(output.error));
                if (format == "avif" || format == "heic") {
                    const auto check = convert(output.path, {"png"}, stop);
                    QVERIFY2(check.bytes > 0, qPrintable(check.error));
                    QCOMPARE(QImage(check.path).size(), QSize(300, 150));
                }
            }
        }
        const auto pdf = root.filePath("two % pages.pdf");
        {
            QPdfWriter writer(pdf);
            QPainter painter(&writer);
            painter.drawText(500, 500, "First");
            QVERIFY(writer.newPage());
            painter.drawText(500, 500, "Second");
        }
        if (!componentExecutable(Component::Ghostscript).isEmpty()) {
            for (const auto &format : {"pdf", "png", "docx", "txt"}) {
                const auto output = convert(pdf, {format}, stop);
                QVERIFY2(output.bytes > 0, qPrintable(output.error));
                if (output.path.endsWith("-pages"))
                    QCOMPARE(QDir(output.path).entryList({"*.png"}, QDir::Files).size(), 2);
                if (output.path.endsWith(".pdf")) {
                    QPdfDocument check;
                    QCOMPARE(check.load(output.path), QPdfDocument::Error::None);
                    QCOMPARE(check.pageCount(), 2);
                }
            }
        }
        if (!componentExecutable(Component::LibreOffice).isEmpty()) {
            QFile file(root.filePath("Résumé 01.txt"));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("Office document");
            file.close();
            for (const auto &format : {"pdf", "docx", "odt"}) {
                const auto output = convert(file.fileName(), {format}, stop);
                QVERIFY2(output.bytes > 0, qPrintable(output.error));
            }
            QFile data(root.filePath("table.csv"));
            QVERIFY(data.open(QIODevice::WriteOnly));
            data.write("a,b\n1,2\n");
            data.close();
            const auto sheet = convert(data.fileName(), {"xlsx"}, stop);
            QVERIFY2(sheet.bytes > 0, qPrintable(sheet.error));
            const auto exportPdf = convert(sheet.path, {"pdf"}, stop);
            QVERIFY2(exportPdf.bytes > 0, qPrintable(exportPdf.error));
        }
        Explorer window(root.path());
        showConversionDialog(&window, {source, pdf, first}, Mode::Compress, root.path());
        auto *dialog = window.findChild<QDialog *>("compressor");
        snapshot(dialog, "mixed");
    }

    void media() {
        using namespace Conversion;
        if (componentExecutable(Component::FFmpeg).isEmpty())
            QSKIP("FFmpeg is optional.");
        const auto mono = root.filePath("mono.mp3");
        QCOMPARE(QProcess::execute("ffmpeg", {"-nostdin", "-loglevel", "error", "-f", "lavfi", "-i",
                                              "sine=duration=1", "-b:a", "64k", mono}), 0);
        const auto reduced = convert(mono, {"mp3"}, false);
        QVERIFY2(reduced.bytes > 0 && reduced.bytes < QFileInfo(mono).size(), qPrintable(reduced.error));

        const auto video = root.filePath("原始 100%.mp4");
        QCOMPARE(QProcess::execute("ffmpeg", {"-nostdin", "-loglevel", "error", "-f", "lavfi", "-i",
                                              "color=s=320x180:d=0.3", "-f", "lavfi", "-i", "sine=d=0.3", video}), 0);
        QWidget parent;
        showConversionDialog(&parent, {video}, Mode::Convert, root.path());
        auto *dialog = parent.findChild<QDialog *>("formatConverter");
        QVERIFY(dialog);
        auto *target = targetFormat(dialog);
        QVERIFY(target);
        QCOMPARE(target->currentData().toString(), "mkv");
        snapshot(dialog, "converter-video");
        auto *start = button(dialog, tr("Convert"));
        start->click();
        QTRY_VERIFY(start->isEnabled());
        const auto mkv = root.filePath("原始 100%.mkv");
        const auto streams = [](const QString &path) {
            QProcess probe;
            probe.start("ffmpeg", {"-nostdin", "-loglevel", "error", "-i", path, "-c", "copy", "-f", "streamhash", "-"});
            if (!probe.waitForFinished() || probe.exitCode())
                return QList<QByteArray>{};
            QList<QByteArray> tracks;
            for (const auto &line : probe.readAllStandardOutput().split('\n'))
                if (!line.isEmpty() && !line.startsWith('#'))
                    tracks.append(line);
            return tracks;
        };
        const auto original = streams(video);
        QCOMPARE(original.size(), 2);
        QCOMPARE(streams(mkv), original);

        // Raw RGB video needs encoding before it can go into an MP4.
        const auto raw = root.filePath("rgb.avi");
        QCOMPARE(QProcess::execute("ffmpeg", {"-nostdin", "-loglevel", "error", "-i", video, "-c:v", "rawvideo",
                                              "-pix_fmt", "bgr24", "-an", raw}), 0);
        const auto mp4 = convert(raw, {"mp4", 95, 0, 2, Mode::Convert}, false);
        QVERIFY2(mp4.bytes > 0, qPrintable(mp4.error));
        QCOMPARE(mp4.path, root.filePath("rgb.mp4"));
        QCOMPARE(QProcess::execute("ffmpeg", {"-nostdin", "-loglevel", "error", "-i", mp4.path, "-f", "null", "-"}), 0);

        for (const auto &format : {"mp4", "webm", "mp3", "m4a", "wav"}) {
            const auto output = convert(video, {format, 82, 160}, false);
            QVERIFY2(output.bytes > 0, qPrintable(output.error));
            QCOMPARE(QProcess::execute("ffmpeg", {"-nostdin", "-loglevel", "error", "-i", output.path,
                                                  "-f", "null", "-"}), 0);
            if (output.path.endsWith(".wav")) {
                for (const auto &audio : {"flac", "ogg", "opus"}) {
                    const auto track = convert(output.path, {audio}, false);
                    QVERIFY2(track.bytes > 0, qPrintable(track.error));
                }
            }
        }
    }

    void cancelEncoder() {
        const auto bin = root.filePath("cancel");
        QVERIFY(QDir().mkpath(bin));
        QFile source(bin + "/video.mp4");
        QVERIFY(source.open(QIODevice::WriteOnly));
        source.write("source");
        source.close();
        QFile encoder(bin + "/ffmpeg");
        QVERIFY(encoder.open(QIODevice::WriteOnly));
        encoder.write("#!/bin/sh\necho partial > output.mp4\necho ready > ../started\nexec /usr/bin/sleep 30\n");
        encoder.close();
        QVERIFY(encoder.setPermissions(QFile::ReadOwner | QFile::ExeOwner));
        const auto original = qgetenv("PATH");
        const auto restore = qScopeGuard([original] { qputenv("PATH", original); });
        qputenv("PATH", bin.toUtf8());
        QWidget window;
        showConversionDialog(&window, {source.fileName()}, Conversion::Mode::Compress, bin);
        auto *dialog = window.findChild<QDialog *>("compressor");
        QVERIFY(dialog);
        auto *start = button(dialog, tr("Compress"));
        start->click();
        QTRY_VERIFY(QFile::exists(bin + "/started"));
        QTest::keyClick(dialog, Qt::Key_Escape);
        QTRY_VERIFY(start->isEnabled());
        QVERIFY(!QFile::exists(bin + "/video-compressed.mp4"));
        QVERIFY(QDir(bin).entryList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
        QCOMPARE(QFileInfo(source).size(), 6);
    }
};

QTEST_MAIN(ConversionTests)
#include "conversion_tests.moc"
