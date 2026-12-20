#include "age.h"
#include "archives.h"
#include "components.h"
#include "skin.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QtTest>
#include <sys/stat.h>

using Age::Action;

class AgeTests final : public QObject {
    Q_OBJECT
    QTemporaryDir sandbox;
    const QByteArray originalPath = qgetenv("PATH");

    static QByteArray read(const QString &name) {
        QFile file(name);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    static void save(const QString &name, const QByteArray &data) {
        QVERIFY(QDir().mkpath(QFileInfo(name).dir().path()));
        QFile file(name);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(data), data.size());
    }

    static bool installed() {
        const auto program = componentExecutable(Component::Age);
        if (program.isEmpty())
            return false;
        QProcess age;
        age.start(program, {"--version"});
        return age.waitForFinished(3000) && age.readAllStandardOutput().startsWith("v1.4.")
            && !componentExecutable(Component::AgeKeygen).isEmpty();
    }

    void panel(Action action, const QStringList &paths, const std::function<void(QDialog *)> &exercise) {
        QWidget parent;
        bool opened = false;
        QTimer::singleShot(0, &parent, [&] {
            auto *window = parent.findChild<QDialog *>("agePanel");
            QVERIFY(window);
            opened = true;
            exercise(window);
            window->reject();
        });
        Age::show(&parent, action, sandbox.path(), paths);
        QVERIFY(opened);
    }

    static QString run(QDialog *window, const QString &destination = {}) {
        if (!destination.isEmpty())
            window->findChild<QLineEdit *>("ageOutput")->setText(destination);
        QTimer guard;
        guard.setSingleShot(true);
        connect(&guard, &QTimer::timeout, window, [window] {
            if (auto *operation = window->findChild<QDialog *>("ageOperation"))
                operation->reject();
        });
        guard.start(15000);
        window->findChild<QPushButton *>("ageRun")->click();
        return window->findChild<QLabel *>("ageStatus")->text();
    }

    static void selectKey(QDialog *window, const QString &name, const QString &file) {
        QTimer::singleShot(0, window, [file] {
            auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            dialog->selectFile(file);
            QMetaObject::invokeMethod(dialog, "accept");
        });
        for (auto *button : window->findChildren<QPushButton *>())
            if (button->isVisible() && button->text() == name) {
                button->click();
                return;
            }
        QFAIL("Missing key file chooser");
    }

private slots:
    void initTestCase() {
        QVERIFY(sandbox.isValid());
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        applySkin();
    }

    void cleanup() {
        qputenv("PATH", originalPath);
        QVERIFY(QDir(sandbox.path()).entryList({".luna-age-*"}, QDir::Hidden | QDir::AllEntries).isEmpty());
    }

    void failureCollisionAndCancel() {
        const auto fake = sandbox.filePath("bin/age");
        const auto input = sandbox.filePath("partial.age");
        const auto output = sandbox.filePath("partial");
        save(input, "encrypted");
        save(fake, "#!/bin/sh\nprintf partial\nexit 1\n");
        QVERIFY(QFile::setPermissions(fake, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("PATH", QFileInfo(fake).dir().path().toUtf8() + ":" + originalPath);
        panel(Action::Panel, {input}, [&](QDialog *window) {
            QCOMPARE(window->findChild<QTabBar *>("ageActions")->currentIndex(), 1);
            QVERIFY(!run(window, output).isEmpty());
            QVERIFY(!QFile::exists(output));
            save(fake, "#!/bin/sh\nprintf partial\nexec sleep 30\n");
            QTimer::singleShot(100, window, [window] {
                auto *operation = window->findChild<QDialog *>("ageOperation");
                QVERIFY(operation);
                operation->reject();
            });
            QCOMPARE(run(window, output), "Canceled.");
            QVERIFY(!QFile::exists(output));
            save(fake, "#!/bin/sh\nprintf result\nsleep 0.3\n");
            QTimer::singleShot(60, window, [output] { save(output, "kept"); });
            QVERIFY(!run(window, output).isEmpty());
            QCOMPARE(read(output), "kept");
            QVERIFY(!run(window, input).isEmpty());
            QCOMPARE(read(input), "encrypted");
        });
    }

    void resumeAfterPartialBatch() {
        const auto fake = sandbox.filePath("batch-bin/age");
        save(fake, "#!/bin/sh\nprintf result\ncase \"$*\" in *second.age) exit 1;; esac\n");
        QVERIFY(QFile::setPermissions(fake, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("PATH", QFileInfo(fake).dir().path().toUtf8() + ":" + originalPath);
        const auto first = sandbox.filePath("first.age");
        const auto second = sandbox.filePath("second.age");
        const auto destination = sandbox.filePath("export");
        QVERIFY(QDir().mkdir(destination));
        save(first, "cipher");
        save(second, "cipher");
        panel(Action::Decrypt, {first, second}, [&](QDialog *window) {
            QVERIFY(run(window, destination).contains("Already saved: 1"));
            QCOMPARE(read(destination + "/first"), "result");
            QVERIFY(!QFile::exists(destination + "/second"));
            QCOMPARE(window->findChild<QTreeWidget *>("ageFiles")->topLevelItemCount(), 1);
            save(fake, "#!/bin/sh\nprintf retried\n");
            run(window);
            QCOMPARE(read(destination + "/second"), "retried");
            QCOMPARE(QDir(destination).entryList(QDir::Files).size(), 2);
        });
    }

    void keyAndArchiveRoundTrip() {
        if (!installed())
            QSKIP("Requires age and age-keygen v1.4");
        const auto key = sandbox.filePath("key.txt");
        const auto recipients = sandbox.filePath("recipients.txt");
        const auto folder = sandbox.filePath("文档");
        const auto file = sandbox.filePath("-report '1'");
        const auto encrypted = sandbox.filePath("bundle.tar.age.txt");
        const auto plain = sandbox.filePath("bundle.tar");
        save(folder + "/.hidden", "data");
        save(file, QByteArray(512 * 1024, 'a'));
        panel(Action::Keygen, {}, [&](QDialog *window) {
            const auto status = run(window, key);
            QVERIFY2(QFile::exists(key), qPrintable(status));
            struct stat st{};
            QCOMPARE(::stat(QFile::encodeName(key), &st), 0);
            QCOMPARE(st.st_mode & 0777, 0600);
            auto *result = window->findChild<QPlainTextEdit *>("ageResult");
            const auto publicKey = result->toPlainText();
            QVERIFY(publicKey.startsWith("age1pq1"));
            QVERIFY(!publicKey.contains("SECRET"));
            window->findChild<QComboBox *>("ageKeyType")->setCurrentIndex(2);
            window->findChild<QLineEdit *>("ageIdentity")->setText(key);
            run(window, recipients);
            QCOMPARE(read(recipients).trimmed(), publicKey.toUtf8());
            QCOMPARE(result->toPlainText(), publicKey);
        });
        panel(Action::Encrypt, {folder, file}, [&](QDialog *window) {
            window->findChild<QComboBox *>("ageMethod")->setCurrentIndex(1);
            window->findChild<QCheckBox *>("ageArmor")->setChecked(true);
            QVERIFY(window->findChild<QCheckBox *>("ageArchive")->isChecked());
            selectKey(window, "Recipient files…", recipients);
            const auto status = run(window, encrypted);
            QVERIFY2(read(encrypted).startsWith("-----BEGIN AGE ENCRYPTED FILE-----"), qPrintable(status));
        });
        if (!QStandardPaths::findExecutable("age-inspect").isEmpty()) {
            panel(Action::Inspect, {encrypted}, [&](QDialog *window) {
                run(window);
                const auto text = window->findChild<QPlainTextEdit *>("ageResult")->toPlainText();
                QVERIFY(text.contains("mlkem768x25519"));
                QVERIFY(text.contains("ASCII armor: Yes"));
            });
        }
        panel(Action::Panel, {encrypted}, [&](QDialog *window) {
            QCOMPARE(window->findChild<QTabBar *>("ageActions")->currentIndex(), 1);
            selectKey(window, "Identity files…", key);
            const auto status = run(window, plain);
            QVERIFY2(QFile::exists(plain), qPrintable(status));
            const auto contents = Archives::list(plain);
            QVERIFY2(contents.error.isEmpty(), qPrintable(contents.error));
            QCOMPARE(contents.items.size(), 3);
            QFile corrupt(encrypted);
            QVERIFY(corrupt.open(QIODevice::ReadWrite));
            QVERIFY(corrupt.resize(corrupt.size() - 64));
            corrupt.close();
            run(window, plain + ".partial");
            QVERIFY(!QFile::exists(plain + ".partial"));
        });
    }

    void generatedPassphrase() {
        if (!installed())
            QSKIP("Requires age and age-keygen v1.4");
        const auto file = sandbox.filePath("empty");
        const auto cipher = file + ".age";
        const auto plain = file + ".decrypted";
        save(file, {});
        QString secret;
        QTimer prompts;
        connect(&prompts, &QTimer::timeout, this, [&] {
            auto *operation = QApplication::activeModalWidget();
            auto *reply = operation ? operation->findChild<QLineEdit *>("ageReply") : nullptr;
            if (!reply || !reply->isVisible())
                return;
            QCOMPARE(reply->echoMode(), QLineEdit::Password);
            if (reply->isReadOnly()) {
                QVERIFY(!QFile::exists(cipher));
                secret = reply->text();
            } else {
                reply->setText(secret);
            }
            QTest::keyClick(reply, Qt::Key_Return);
        });
        prompts.start(25);
        panel(Action::Encrypt, {file}, [&](QDialog *window) {
            const auto status = run(window, cipher);
            QVERIFY(!secret.isEmpty());
            QVERIFY(!status.contains(secret));
            QVERIFY(QFile::exists(cipher));
        });
        panel(Action::Decrypt, {cipher}, [&](QDialog *window) {
            const auto status = run(window, plain);
            QVERIFY(!status.contains(secret));
            QVERIFY(QFile::exists(plain));
            QCOMPARE(QFileInfo(plain).size(), 0);
        });
    }

    void protectedIdentity() {
        if (!installed())
            QSKIP("Requires age and age-keygen v1.4");
        const auto key = sandbox.filePath("protected.age");
        const auto pub = sandbox.filePath("classic.txt");
        const QString secret = QUuid::createUuid().toString();
        panel(Action::Keygen, {}, [&](QDialog *window) {
            QTimer prompts;
            int answers = 0;
            connect(&prompts, &QTimer::timeout, window, [&] {
                auto *reply = window->findChild<QLineEdit *>("ageReply");
                if (!reply || !reply->isVisible())
                    return;
                QCOMPARE(reply->echoMode(), QLineEdit::Password);
                reply->setText(secret);
                ++answers;
                QTest::keyClick(reply, Qt::Key_Return);
            });
            prompts.start(25);
            auto *type = window->findChild<QComboBox *>("ageKeyType");
            type->setCurrentIndex(1);
            window->findChild<QCheckBox *>("ageProtectKey")->setChecked(true);
            const auto status = run(window, key);
            QCOMPARE(answers, 2);
            QVERIFY2(read(key).startsWith("age-encryption.org/"), qPrintable(status));
            QVERIFY(!read(key).contains("AGE-SECRET-"));
            type->setCurrentIndex(2);
            window->findChild<QLineEdit *>("ageIdentity")->setText(key);
            const auto exported = run(window, pub);
            QCOMPARE(answers, 3);
            QVERIFY2(read(pub).startsWith("age1"), qPrintable(exported));
            QVERIFY(!read(pub).contains(secret.toUtf8()));
        });
    }
};

QTEST_MAIN(AgeTests)
#include "age_tests.moc"
