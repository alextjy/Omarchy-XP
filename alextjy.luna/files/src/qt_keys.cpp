#include <QApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMainWindow>
#include <QTimer>
#include <array>

// The only recipient of the background keyboard check. Never send test
// events to a user's application, even if it uses the same Qt libraries.
class KeyReceiver final : public QLineEdit {
    void keyPressEvent(QKeyEvent *event) override {
        if (event->key() == Qt::Key_Control)
            return;
        if (step == expected.size() || event->isAutoRepeat() || event->keyCombination() != expected[step]) {
            QApplication::exit(1);
            return;
        }
        ++step;
    }

    void keyReleaseEvent(QKeyEvent *event) override {
        if (step == expected.size() && event->key() == Qt::Key_Left)
            QApplication::exit(0);
    }

    static constexpr std::array<QKeyCombination, 3> expected = {
        Qt::Key_F6, Qt::CTRL | Qt::Key_K, Qt::Key_Left,
    };
    size_t step = 0;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    app.setDesktopFileName(QStringLiteral("org.omarchy.XP.KeyCheck"));
    QMainWindow window;
    window.setAttribute(Qt::WA_ShowWithoutActivating);
    auto *receiver = new KeyReceiver;
    window.setCentralWidget(receiver);
    window.show();
    receiver->setFocus();
    QTimer::singleShot(8000, &app, [] { QApplication::exit(1); });
    return app.exec();
}
