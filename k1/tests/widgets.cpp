#include "../qt/k1_widgets.h"
#include <QApplication>
#include <QDialog>
#include <QFile>
#include <QFormLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QStyle>
#include <QStyleOptionToolButton>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTest>
#include <QTimer>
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

    void railLabels() {
        QWidget panel;
        auto *layout = new QVBoxLayout(&panel);
        layout->setContentsMargins(0, 0, 0, 0);
        const auto title = QStringLiteral("Remove from Favorites");
        auto *action = K1::railButton(title, {}, K1::RailRole::Option);
        auto *place = K1::railButton("Folder with a very long name", {}, K1::RailRole::Destination);
        layout->addWidget(action);
        layout->addWidget(place);
        layout->addStretch();
        panel.resize(132, 300);
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        QCOMPARE(action->accessibleName(), title);
        QVERIFY(action->heightForWidth(132) > K1::buttonHeight);
        QTRY_VERIFY(action->height() >= action->heightForWidth(action->width()));
        QCOMPARE(place->height(), K1::navHeight);
        place->click();
        QVERIFY(!place->isChecked());
        place->setChecked(true);
        place->click();
        QVERIFY(place->isChecked());
        panel.resize(360, 300);
        QTRY_COMPARE(action->height(), K1::buttonHeight);
    }

    void compactForm() {
        QDialog dialog;
        auto *layout = K1::dialogLayout(&dialog);
        auto *form = K1::form(layout);
        form->addRow("Count", new QSpinBox);
        form->addRow("Per row", new QSpinBox);
        layout->addWidget(new QPushButton("Apply"));
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        QVERIFY(dialog.width() >= K1::dialogWidth);
        QCOMPARE(form->verticalSpacing(), K1::gap);
        QVERIFY(layout->spacing() > form->verticalSpacing());
        QCOMPARE(form->rowWrapPolicy(), QFormLayout::WrapLongRows);
    }

    void splitMenu() {
        QToolButton button;
        button.setIcon(QIcon(":/k1/icons/standard/info.png"));
        button.setIconSize({K1::group, K1::group});
        button.setText(QStringLiteral("Copy name"));
        button.setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        QMenu menu;
        menu.addAction("Copy path");
        button.setMenu(&menu);
        button.setPopupMode(QToolButton::MenuButtonPopup);
        button.show();
        QVERIFY(QTest::qWaitForWindowExposed(&button));
        QStyleOptionToolButton option;
        option.initFrom(&button);
        option.features = QStyleOptionToolButton::MenuButtonPopup | QStyleOptionToolButton::HasMenu;
        const auto arrow = button.style()->subControlRect(QStyle::CC_ToolButton, &option,
                                                          QStyle::SC_ToolButtonMenu, &button);
        const int content = button.fontMetrics().horizontalAdvance(button.text()) + button.iconSize().width();
        QVERIFY(arrow.width() >= K1::pad);
        QVERIFY(arrow.left() >= content + 2 * K1::gap);
        QSignalSpy clicked(&button, &QToolButton::clicked);
        QSignalSpy opened(&menu, &QMenu::aboutToShow);
        QTest::mouseClick(&button, Qt::LeftButton);
        QCOMPARE(clicked.size(), 1);
        QCOMPARE(opened.size(), 0);
        QTimer::singleShot(0, &menu, &QMenu::close);
        QTest::mouseClick(&button, Qt::LeftButton, {}, arrow.center());
        QCOMPARE(opened.size(), 1);
        QCOMPARE(clicked.size(), 1);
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
