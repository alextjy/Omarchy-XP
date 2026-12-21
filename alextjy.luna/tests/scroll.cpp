#include <QGuiApplication>
#include <QFile>
#include <QDir>
#include <QTemporaryDir>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickView>
#include <QStyleHints>
#include <QWheelEvent>
#include <QtCore/qtestsupport_core.h>
#include <cstdio>

// Exercise the same Qt Quick event delivery and row height as the avatar browser.
int main(int argc, char **argv) {
    if (argc < 2)
        return 1;
    QTemporaryDir home(QString::fromLocal8Bit(argv[1]) + "/scroll-home-XXXXXX");
    if (!home.isValid() || !qputenv("HOME", home.path().toUtf8()))
        return 1;
    QDir toggles(home.filePath(".local/state/omarchy/toggles/hypr"));
    QFile toggle(toggles.filePath("zz-alextjy-luna.lua"));
    if (!toggles.mkpath(".") || !toggle.open(QIODevice::WriteOnly))
        return 1;
    toggle.close();
    QGuiApplication app(argc, argv);
    QQuickView view;
    const auto url = QUrl::fromLocalFile(QString::fromLocal8Bit(argv[1]) + "/ScrollTest.qml");
    QQmlComponent component(view.engine());
    const bool local = argc > 2;
    QByteArray source = R"(
        import QtQuick
        ListView {
            id: list
            width: 240
            height: 180
            model: 100
            boundsBehavior: Flickable.StopAtBounds
            delegate: Item { width: 220; height: 28 }
            property bool custom: false
            property real handled: 0
            WheelHandler {
                enabled: list.custom
                target: null
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: event => {
                    list.handled += event.pixelDelta.y
                    event.accepted = true
                }
            }
            // LOCAL
        }
    )";
    if (local)
        source.replace("// LOCAL", "LunaScrollInput { viewport: list }");
    component.setData(source, url);
    if (!component.isReady()) {
        std::fprintf(stderr, "%s\n", qPrintable(component.errorString()));
        return 1;
    }
    view.setContent(url, &component, component.create());
    view.show();
    app.processEvents();
    auto *list = view.rootObject();
    if (!list)
        return 1;

    ulong timestamp = 100;
    auto send = [&](Qt::ScrollPhase phase, int angle, int pixels) {
        auto source = phase == Qt::NoScrollPhase ? Qt::MouseEventNotSynthesized : Qt::MouseEventSynthesizedBySystem;
        QWheelEvent event({80, 80}, {80, 80}, {0, pixels}, {0, angle}, Qt::NoButton, Qt::NoModifier,
                          phase, false, source);
        event.setTimestamp(timestamp += 16);
        QCoreApplication::sendEvent(&view, &event);
    };
    auto position = [&] { return list->property("contentY").toDouble(); };
    auto swipe = [&](int frames, int angle, int pixels) {
        send(Qt::ScrollBegin, 0, 0);
        for (int i = 0; i < frames; ++i)
            send(Qt::ScrollUpdate, angle, pixels);
        send(Qt::ScrollEnd, 0, 0);
    };
    list->setProperty("custom", true);
    swipe(10, -12, -1);
    if (list->property("handled").toDouble() != -10 || position() != 0) {
        std::fprintf(stderr, "Custom handler received %g, list moved %g\n", list->property("handled").toDouble(), position());
        return 1;
    }
    list->setProperty("custom", false);

    const int step = app.styleHints()->wheelScrollLines() * 24;
    swipe(10, -12, -1);
    const double down = position();
    swipe(10, 12, 1);
    const double up = position();
    // Even when each pixel delta rounds to zero, the angle deltas add up to one step.
    swipe(120, -1, 0);
    const double fine = position() - up;
    if (!local) {
        // A scaled pixel stream is already in the application's own units.
        swipe(10, -12, -3);
        const double scaled = position() - up - fine;
        if (scaled < 20 || scaled > 30) {
            std::fprintf(stderr, "Adjusted a pre-scaled stream: %g\n", scaled);
            return 1;
        }
        if (!toggle.rename(toggle.fileName() + ".away"))
            return 1;
        const double before = position();
        swipe(10, -12, -1);
        const double original = position() - before;
        if (!toggle.rename(toggle.fileName().chopped(5)) || original > 10 || original <= 0) {
            std::fprintf(stderr, "After theme switch: %g\n", original);
            return 1;
        }
        const double resumed = position();
        swipe(10, -12, -1);
        if (position() - resumed < step * 0.65)
            return 1;
    }
    const double beforeMouse = position();
    send(Qt::NoScrollPhase, -120, 0);
    const bool mouseScrolled = QTest::qWaitFor([&] { return qAbs(position() - beforeMouse - step) <= 1; }, 1000);
    // Qt may use the first frames to establish the gesture direction.
    if (down < step * 0.65 || down > step || up > step * 0.2 || qAbs(fine - step) > 4 || !mouseScrolled) {
        std::fprintf(stderr, "Scroll step %d, down %g, back %g, fine %g, mouse %g\n",
                     step, down, up, fine, position() - beforeMouse);
        return 1;
    }
}
