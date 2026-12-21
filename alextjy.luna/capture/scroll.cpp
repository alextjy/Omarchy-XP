#include "scroll.hpp"

#include <QDir>
#include <QFileInfo>
#include <QGenericPlugin>

// QML can add generated metaobjects above the built-in view. A native
// subclass can override wheelEvent and use a different distance model.
static bool standardView(QObject *receiver) {
    for (auto meta = receiver->metaObject(); meta; meta = meta->superClass()) {
        const QByteArrayView name(meta->className());
        if (name.contains("_QML_") || name.contains("_QMLTYPE_"))
            continue;
        return name == "QQuickFlickable" || name == "QQuickListView" ||
               name == "QQuickGridView" || name == "QQuickTableView" ||
               name == "QQuickTreeView";
    }
    return false;
}

class QuickScrollFilter final : public QObject {
    ScrollDistance distance;
    const QString toggle = QDir::homePath() + "/.local/state/omarchy/toggles/hypr/zz-alextjy-luna.lua";
    bool active = false;

public:
    bool eventFilter(QObject *receiver, QEvent *event) override {
        if (event->type() != QEvent::Wheel || !standardView(receiver))
            return false;
        auto *wheel = static_cast<QWheelEvent *>(event);
        // Applications can outlive a theme switch. Check once per gesture.
        if (wheel->phase() == Qt::ScrollBegin)
            active = QFileInfo::exists(toggle);
        if (wheel->phase() == Qt::ScrollEnd)
            active = false;
        if (!active || receiver->property("_lunaScrollInput").toBool())
            return false;
        return distance.filter(receiver, event);
    }
};

class ScrollPlugin final : public QGenericPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "scroll.json")
public:
    QObject *create(const QString &, const QString &) override {
        const auto platform = QGuiApplication::platformName();
        bool enabled = platform.startsWith("wayland");
#ifdef LUNA_SCROLL_TEST
        enabled |= platform == "offscreen";
#endif
        if (!enabled)
            return new QObject;
        auto *filter = new QuickScrollFilter;
        qApp->installEventFilter(filter);
        return filter;
    }
};

#include "scroll.moc"
