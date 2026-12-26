#include "../qt/k1_widgets.h"
#include <QApplication>
#include <QDialog>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <QTest>
#include <QToolButton>
#include <QVBoxLayout>

class KitTests final : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        K1::install();
        for (const auto *name : {"inter", "jetbrains_mono", "noto_serif"})
            QVERIFY(QFile::exists(QStringLiteral(":/k1/fonts/%1.ttf").arg(name)));
        QVERIFY(QFile::exists(":/k1/controls/button-normal.png"));
        QCOMPARE(K1::font().family(), QString(K1::sans));
        QCOMPARE(K1::monoFont().family(), QString(K1::mono));
        QCOMPARE(K1::readingFont().family(), QString(K1::serif));
        QCOMPARE(K1::buttonLabel("保存(&S)"), QString("保存"));
        QCOMPARE(K1::buttonLabel("&Files && folders"), QString("Files & folders"));
    }

    void secondaryNavigation() {
        QDialog dialog;
        auto *layout = K1::dialogLayout(&dialog);
        auto *details = K1::railGroup(layout, "Details", false);
        auto *heading = dialog.findChild<QToolButton *>();
        QVERIFY(heading && !heading->isChecked());
        QVERIFY(details->parentWidget()->isHidden());
        QCOMPARE(layout->spacing(), K1::group);
        QVERIFY(layout->spacing() > details->spacing());
        heading->click();
        QVERIFY(!details->parentWidget()->isHidden());
        QCOMPARE(heading->arrowType(), Qt::DownArrow);
        heading->click();
        QVERIFY(details->parentWidget()->isHidden());
    }

    void nativeMessages() {
        QStyle *style = QApplication::style();
        const int size = style->pixelMetric(QStyle::PM_MessageBoxIconSize);
        for (const auto &[kind, name] : {
                 std::pair{QStyle::SP_MessageBoxInformation, "info"},
                 std::pair{QStyle::SP_MessageBoxWarning, "warning"},
                 std::pair{QStyle::SP_MessageBoxCritical, "remove"},
                 std::pair{QStyle::SP_MessageBoxQuestion, "help"}}) {
            const QIcon source(QStringLiteral(":/k1/icons/standard/%1.png").arg(name));
            QVERIFY(!source.isNull());
            QCOMPARE(style->standardIcon(kind).pixmap(24).toImage(), source.pixmap(24).toImage());
            QCOMPARE(style->standardPixmap(kind).toImage(), source.pixmap(size).toImage());
        }
    }

    void navigateAndResize() {
        QDialog window;
        auto *layout = K1::toolLayout(&window);
        auto *tabs = K1::pages();
        auto *heading = new QWidget;
        auto *title = new QLabel("Library");
        K1::headingLabel(title);
        K1::header(heading)->addWidget(title);
        K1::band(layout, heading, tabs, "K1");
        tabs->addTab(new QLabel("One"), "Files");
        tabs->addTab(new QLabel("Two"), "Documents and recently viewed items");
        layout->addWidget(tabs, 1);
        auto *actions = K1::footer(layout, tabs);
        auto *ok = new QPushButton("OK");
        actions->addStretch();
        actions->addWidget(ok);
        connect(ok, &QPushButton::clicked, &window, &QDialog::accept);
        window.resize(840, 480);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        for (int width : {840, 480, 900}) {
            window.resize(width, 480);
            const bool narrow = width == 480;
            QTRY_COMPARE(tabs->tabPosition(), narrow ? QTabWidget::North : QTabWidget::West);
            const int expected = narrow ? 0 : K1::rail;
            QTRY_COMPARE(heading->x(), expected);
            QTRY_COMPARE(actions->parentWidget()->x(), expected);
            QCOMPARE(heading->width(), window.width() - expected);
            QCOMPARE(actions->parentWidget()->width(), heading->width());
        }
        QTest::mouseClick(tabs->tabBar(), Qt::LeftButton, {}, tabs->tabBar()->tabRect(1).center());
        QCOMPARE(tabs->currentIndex(), 1);
        ok->setFocus();
        QTest::keyClick(ok, Qt::Key_Return);
        QCOMPARE(window.result(), int(QDialog::Accepted));
    }
};

QTEST_MAIN(KitTests)
#include "widgets.moc"
