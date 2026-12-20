#include "cryptomator.h"
#include "skin.h"

#include <QDialog>
#include <QLineEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QtTest>
#include <thread>

using namespace Cryptomator;

class CryptomatorTests final : public QObject {
    Q_OBJECT
    QTemporaryDir sandbox;
    const std::atomic_bool running{false};

    static void save(const QString &name, const QByteArray &data = {}) {
        QFile file(name);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(data), data.size());
    }

    Request createRequest(const QByteArray &script) {
        Request request;
        request.path = sandbox.filePath("new vault");
        request.program = sandbox.filePath("cryptomator-cli");
        request.create = true;
        request.mount = false;
        save(request.program, "#!/bin/sh\nset -eu\n" + script);
        QFile::setPermissions(request.program, QFile::ReadOwner | QFile::ExeOwner | QFile::WriteOwner);
        return request;
    }

private slots:
    void initTestCase() {
        QVERIFY(sandbox.isValid());
        qputenv("XDG_RUNTIME_DIR", sandbox.path().toUtf8());
        applySkin();
    }

    void markers() {
        const auto vault = sandbox.filePath("中文 vault");
        QVERIFY(QDir().mkdir(vault));
        const auto config = vault + "/vault.cryptomator";
        const auto key = vault + "/masterkey.cryptomator";
        QVERIFY(vaultFile(vault).isEmpty());
        save(key);
        QCOMPARE(vaultFile(vault), key);
        QCOMPARE(vaultFile(key), key);
        save(config);
        QCOMPARE(vaultFile(key), config);
        QCOMPARE(vaultFile(config), config);
        QCOMPARE(vaultFile(vault), config);
        save(vault + "/other.cryptomator");
        QVERIFY(vaultFile(vault + "/other.cryptomator").isEmpty());
        QVERIFY(vaultFile({}).isEmpty());
    }

    void incompleteCreationAndCancellation() {
        const auto request = createRequest(R"(
            mkdir "$3"
            touch "$3/masterkey.cryptomator"
        )");
        QVERIFY(!run(request, "dummy", running).error.isEmpty());
        QVERIFY(!Files::exists(request.path));
        const std::atomic_bool cancelled{true};
        QVERIFY(!run(request, "dummy", cancelled).error.isEmpty());
        QVERIFY(!Files::exists(request.path));
        QVERIFY(QDir(sandbox.path()).entryList({".luna-cryptomator-*"}, QDir::Dirs | QDir::Hidden).isEmpty());
    }

    void creationUsesStdinAndNeverReplaces() {
        auto request = createRequest(R"(
            test -z "${4-}"
            test "$1" = create
            test "$2" = --password:stdin
            IFS= read -r secret
            test -n "$secret"
            mkdir -p "$3/d"
            touch "$3/vault.cryptomator" "$3/masterkey.cryptomator"
        )");
        request.path = sandbox.filePath("created");
        QVERIFY(!run(request, "invalid\nline", running).error.isEmpty());
        const auto created = run(request, QUuid::createUuid().toByteArray(), running);
        QVERIFY2(created.error.isEmpty(), qPrintable(created.error));
        QCOMPARE(created.created, request.path);
        QVERIFY(!vaultFile(request.path).isEmpty());
        const auto before = Files::identity(request.path);
        QVERIFY(!run(request, "dummy", running).error.isEmpty());
        QCOMPARE(Files::identity(request.path), before);
    }

    void cancelRunningCommand() {
        auto request = createRequest(R"(
            IFS= read -r secret
            touch "$0.started"
            exec sleep 15
        )");
        const auto started = request.program + ".started";
        std::atomic_bool cancel = false;
        std::jthread interrupt([&] {
            QDeadlineTimer timeout(5000);
            while (!QFileInfo::exists(started) && !timeout.hasExpired())
                QThread::msleep(10);
            cancel.store(true);
        });
        const auto result = run(request, "dummy", cancel);
        QVERIFY(QFileInfo::exists(started));
        QCOMPARE(result.error, QStringLiteral("Operation cancelled."));
        QVERIFY(!Files::exists(request.path));
        QVERIFY(sessions().isEmpty());
    }

    void desktopReceivesOneMarker() {
        const auto vault = sandbox.filePath("Desktop 測試 *");
        QVERIFY(QDir().mkdir(vault));
        save(vault + '/' + configName);
        save(vault + '/' + masterkeyName);
        const auto program = sandbox.filePath("cryptomator");
        save(program, "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$0.args\"\n");
        QVERIFY(QFile::setPermissions(program, QFile::ReadOwner | QFile::ExeOwner));
        const auto path = qgetenv("PATH");
        const auto restore = qScopeGuard([&] { qputenv("PATH", path); });
        qputenv("PATH", sandbox.path().toUtf8());
        const auto result = Cryptomator::show(nullptr, Action::Desktop, sandbox.path(), {vault + '/' + masterkeyName});
        QVERIFY(result.folder.isEmpty());
        QFile captured(program + ".args");
        QTRY_VERIFY(captured.size() > 0);
        QVERIFY(captured.open(QIODevice::ReadOnly));
        QCOMPARE(captured.readAll(), (vault + '/' + configName + '\n').toUtf8());
    }

    void refuseUnsafeCopiesAndStaleSessions() {
        auto request = createRequest("exit 1\n");
        request.mount = true;
        request.target.sources = {sandbox.path()};
        request.target.identities = {Files::identity(sandbox.path())};
        const auto overlap = run(request, "dummy", running);
        QVERIFY(!overlap.error.isEmpty());
        QVERIFY(!Files::exists(request.path));
        auto changed = request.target;
        changed.identities.clear();
        request.target = changed;
        QVERIFY(!run(request, "dummy", running).error.isEmpty());
        request.options.readOnly = true;
        QVERIFY(!run(request, "dummy", running).error.isEmpty());
        const Session foreign{QUuid::createUuid().toString(), request.path, sandbox.path()};
        const auto result = Cryptomator::open(foreign, changed);
        QVERIFY(!result.error.isEmpty());
        QVERIFY(result.target.folder.isEmpty());
        QVERIFY(!result.target.directory);
        QVERIFY(!Cryptomator::lock(foreign).isEmpty());
        QVERIFY(QFileInfo(sandbox.path()).isDir());
    }

    void createPanelChecksConfirmation() {
        QTimer::singleShot(0, this, [&] {
            auto *panel = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(panel);
            const auto close = qScopeGuard([panel] { panel->reject(); });
            auto *password = panel->findChild<QLineEdit *>("vaultPassword");
            auto *confirm = panel->findChild<QLineEdit *>("confirmVaultPassword");
            auto *submit = panel->findChild<QPushButton *>("submitVault");
            QVERIFY(password && confirm && submit);
            panel->resize(405, 242);
            QVERIFY(panel->width() <= 405 && panel->height() <= 242);
            QCOMPARE(password->echoMode(), QLineEdit::Password);
            QCOMPARE(confirm->echoMode(), QLineEdit::Password);
            QVERIFY(confirm->isVisible());
            password->setText("first");
            confirm->setText("second");
            submit->click();
            QVERIFY(confirm->text().isEmpty());
            QVERIFY(panel->isVisible());
        });
        const auto target = Cryptomator::show(nullptr, Action::Create, sandbox.path());
        QVERIFY(target.folder.isEmpty());
    }
};

QTEST_MAIN(CryptomatorTests)
#include "cryptomator_tests.moc"
