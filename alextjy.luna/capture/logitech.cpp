// OpenLogi's desktop client owns the device editor, model artwork and dialogs.
// Run just that client on a private display. The agent, overlay, desktop focus
// and physical input devices stay in the user's original session.
#include "k1.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QPainter>
#include <QPointer>
#include <QProcess>
#include <QQuickPaintedItem>
#include <QRandomGenerator>
#include <QSocketNotifier>
#include <QTimer>
#include <QtQml/qqml.h>

#include <algorithm>
#include <csignal>
#include <linux/input-event-codes.h>
#include <memory>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <unistd.h>
#include <xcb/damage.h>
#include <xcb/xcbext.h>
#include <xcb/xfixes.h>
#include <xcb/xtest.h>

namespace {

template<class T>
auto owned(T *reply) {
    return std::unique_ptr<T, decltype(&free)>(reply, &free);
}

// The controller lives until the desktop client has handled WM_DELETE_WINDOW.
// Neither switching pages nor closing settings should block the shell.
class LogiDisplay : public QObject {
public:
    inline static QPointer<LogiDisplay> closing;
    QProcess server, desktop;
    int authority = -1;
    QByteArray cookie;
    xcb_connection_t *connection = nullptr;
    xcb_window_t root = XCB_NONE;
    xcb_atom_t protocols = XCB_NONE;
    xcb_atom_t deleteWindow = XCB_NONE;
    xcb_damage_damage_t damage = XCB_NONE;
    int damageEvent = 0;
    QList<xcb_window_t> windows;

    LogiDisplay() : QObject(qApp) {
        for (auto *process : {&server, &desktop}) {
            process->setChildProcessModifier([parent = getpid()] {
                // The shell can also disappear without running destructors.
                if (prctl(PR_SET_PDEATHSIG, SIGTERM) != 0 || getppid() != parent) _exit(1);
            });
            process->setStandardErrorFile(QProcess::nullDevice());
        }
        desktop.setStandardOutputFile(QProcess::nullDevice());
    }

    ~LogiDisplay() override {
        if (connection) xcb_disconnect(connection);
        if (authority >= 0) close(authority);
    }

    QString authorityPath() const {
        return QString("/proc/%1/fd/%2").arg(getpid()).arg(authority);
    }

    bool start(QSize size) {
        // FamilyWild, empty address and display number. Xvfb chooses the
        // display atomically via -displayfd. Even a crash leaves no cookie file.
        cookie.resize(16);
        for (auto &byte : cookie) byte = char(QRandomGenerator::system()->generate());
        QByteArray record = QByteArray::fromHex("ffff000000000012");
        record += "MIT-MAGIC-COOKIE-1";
        record += QByteArray::fromHex("0010");
        record += cookie;
        authority = memfd_create("luna-logi", MFD_CLOEXEC);
        if (authority < 0 || write(authority, record.data(), record.size()) != record.size()) return false;
        server.start("Xvfb", {"-displayfd", "1", "-nolisten", "tcp", "-noreset",
                              "-auth", authorityPath(), "-screen", "0",
                              QString("%1x%2x24").arg(size.width()).arg(size.height())});
        return true;
    }

    xcb_atom_t atom(const QByteArray &name) {
        auto request = xcb_intern_atom(connection, false, name.size(), name.constData());
        auto reply = owned(xcb_intern_atom_reply(connection, request, nullptr));
        return reply ? reply->atom : xcb_atom_t(XCB_NONE);
    }

    bool open(const QByteArray &number, const QString &language) {
        bool valid = false;
        int displayNumber = number.toInt(&valid);
        if (!valid || displayNumber < 0) return false;
        QByteArray displayName = ":" + QByteArray::number(displayNumber);
        QByteArray method = "MIT-MAGIC-COOKIE-1";
        xcb_auth_info_t auth{int(method.size()), method.data(), int(cookie.size()), cookie.data()};
        connection = xcb_connect_to_display_with_auth_info(displayName.data(), &auth, nullptr);
        if (xcb_connection_has_error(connection)) return false;

        auto *screen = xcb_setup_roots_iterator(xcb_get_setup(connection)).data;
        auto *extension = xcb_get_extension_data(connection, &xcb_damage_id);
        auto *test = xcb_get_extension_data(connection, &xcb_test_id);
        if (!screen || screen->root_depth != 24 || !extension || !extension->present
            || !test || !test->present) return false;
        root = screen->root;
        protocols = atom("WM_PROTOCOLS");
        deleteWindow = atom("WM_DELETE_WINDOW");
        const uint32_t mask = XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY;
        xcb_change_window_attributes(connection, root, XCB_CW_EVENT_MASK, &mask);
        auto version = owned(xcb_damage_query_version_reply(connection,
                         xcb_damage_query_version(connection, 1, 1), nullptr));
        if (!version || !protocols || !deleteWindow) return false;
        damage = xcb_generate_id(connection);
        damageEvent = extension->first_event + XCB_DAMAGE_NOTIFY;
        xcb_damage_create(connection, damage, root, XCB_DAMAGE_REPORT_LEVEL_NON_EMPTY);
        xcb_warp_pointer(connection, XCB_NONE, root, 0, 0, 0, 0, 0, 0);
        listenForCopies();
        xcb_flush(connection);

        auto environment = QProcessEnvironment::systemEnvironment();
        // GPUI selects X11 for an empty display. Keep the variable present
        // on Wayland so OpenLogi's app picker still prefers Wayland app IDs.
        if (environment.contains("WAYLAND_DISPLAY")) environment.insert("WAYLAND_DISPLAY", "");
        environment.remove("WAYLAND_SOCKET");
        environment.insert("DISPLAY", displayName);
        environment.insert("XAUTHORITY", authorityPath());
        const QString locale = language == "en" ? "en_US.UTF-8" : QString(language).replace('-', '_') + ".UTF-8";
        environment.insert("LANG", locale);
        environment.insert("LC_ALL", locale);
        environment.insert("LANGUAGE", language);
        desktop.setProcessEnvironment(environment);
        desktop.start("openlogi-desktop", {});
        return true;
    }

    // Send host text only on an explicit paste or an input-method commit.
    // Observe copies in the other direction for the diagnostics Copy button.
    void paste(const QString &text) {
        pasteText = text.toUtf8();
        xcb_set_selection_owner(connection, clipboardWindow, clipboard, XCB_CURRENT_TIME);
    }

    void clipboardEvent(int type, const xcb_generic_event_t *event) {
        if (type == selectionEvent) {
            auto *change = reinterpret_cast<const xcb_xfixes_selection_notify_event_t *>(event);
            if (!change->owner || change->owner == clipboardWindow) return;
            xcb_convert_selection(connection, clipboardWindow, clipboard, utf8, clipboard, change->timestamp);
        } else if (type == XCB_SELECTION_NOTIFY) {
            auto *notification = reinterpret_cast<const xcb_selection_notify_event_t *>(event);
            if (notification->requestor != clipboardWindow || notification->property != clipboard) return;
            if (pendingCopy) xcb_discard_reply(connection, pendingCopy);
            pendingCopy = xcb_get_property(connection, true, clipboardWindow, clipboard, utf8, 0, 256 * 1024).sequence;
        } else if (type == XCB_SELECTION_REQUEST) {
            answerPaste(*reinterpret_cast<const xcb_selection_request_event_t *>(event));
        } else {
            return;
        }
        xcb_flush(connection);
    }

    void receiveCopy() {
        void *data = nullptr;
        if (!pendingCopy || !xcb_poll_for_reply(connection, pendingCopy, &data, nullptr)) return;
        pendingCopy = 0;
        auto reply = owned(static_cast<xcb_get_property_reply_t *>(data));
        if (!reply || reply->bytes_after || reply->type != utf8) return;
        auto *text = static_cast<const char *>(xcb_get_property_value(reply.get()));
        QGuiApplication::clipboard()->setText(QString::fromUtf8(text, xcb_get_property_value_length(reply.get())));
    }

    void closeWindow(xcb_window_t window) {
        xcb_client_message_event_t event{};
        event.response_type = XCB_CLIENT_MESSAGE;
        event.format = 32;
        event.type = protocols;
        event.window = window;
        event.data.data32[0] = deleteWindow;
        event.data.data32[1] = XCB_CURRENT_TIME;
        xcb_send_event(connection, false, window, XCB_EVENT_MASK_NO_EVENT,
                       reinterpret_cast<const char *>(&event));
        xcb_flush(connection);
    }

    void shutdown() {
        // OpenLogi holds a single-instance lock until process exit. A reload
        // during shutdown must let this client release it before starting.
        if (desktop.state() == QProcess::NotRunning) {
            stopServer();
            return;
        }
        closing = this;
        connect(&desktop, &QProcess::finished, this, &LogiDisplay::stopServer);
        connect(&desktop, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) stopServer();
        });
        for (auto it = windows.crbegin(); it != windows.crend(); ++it) closeWindow(*it);
        QTimer::singleShot(1200, &desktop, &QProcess::kill);
    }

    void stopServer() {
        if (server.state() == QProcess::NotRunning) {
            deleteLater();
            return;
        }
        connect(&server, &QProcess::finished, this, &QObject::deleteLater);
        connect(&server, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) deleteLater();
        });
        server.terminate();
        QTimer::singleShot(1000, &server, &QProcess::kill);
    }

private:
    xcb_window_t clipboardWindow = XCB_NONE;
    xcb_atom_t clipboard = XCB_NONE;
    xcb_atom_t utf8 = XCB_NONE;
    xcb_atom_t targets = XCB_NONE;
    int selectionEvent = -1;
    uint pendingCopy = 0;
    QByteArray pasteText;

    void listenForCopies() {
        // SelectionNotify goes to the client that created the requestor.
        // Use our own unmapped window to receive the client's response.
        clipboardWindow = xcb_generate_id(connection);
        xcb_create_window(connection, XCB_COPY_FROM_PARENT, clipboardWindow, root, 0, 0, 1, 1, 0,
                          XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT, 0, nullptr);
        clipboard = atom("CLIPBOARD");
        utf8 = atom("UTF8_STRING");
        targets = atom("TARGETS");
        auto *extension = xcb_get_extension_data(connection, &xcb_xfixes_id);
        if (!extension || !extension->present) return;
        auto request = xcb_xfixes_query_version(connection, 5, 0);
        if (auto version = owned(xcb_xfixes_query_version_reply(connection, request, nullptr))) {
            selectionEvent = extension->first_event + XCB_XFIXES_SELECTION_NOTIFY;
            xcb_xfixes_select_selection_input(connection, clipboardWindow, clipboard,
                XCB_XFIXES_SELECTION_EVENT_MASK_SET_SELECTION_OWNER);
        }
    }

    void answerPaste(const xcb_selection_request_event_t &request) {
        // SendEvent reads a full 32-byte wire event even for short replies.
        union {
            xcb_selection_notify_event_t answer;
            char wire[32];
        } message{};
        auto &answer = message.answer;
        answer.response_type = XCB_SELECTION_NOTIFY;
        answer.time = request.time;
        answer.requestor = request.requestor;
        answer.selection = request.selection;
        answer.target = request.target;
        const auto property = request.property ? request.property : request.target;
        if (request.target == targets) {
            const xcb_atom_t types[] = {targets, utf8};
            xcb_change_property(connection, XCB_PROP_MODE_REPLACE, request.requestor,
                                property, XCB_ATOM_ATOM, 32, 2, types);
            answer.property = property;
        } else if (request.target == utf8 && pasteText.size() <= 1024 * 1024) {
            xcb_change_property(connection, XCB_PROP_MODE_REPLACE, request.requestor,
                                property, utf8, 8, pasteText.size(), pasteText.constData());
            answer.property = property;
        }
        xcb_send_event(connection, false, request.requestor, XCB_EVENT_MASK_NO_EVENT, message.wire);
    }
};

class LogitechView : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
    Q_PROPERTY(bool hasDialog READ hasDialog NOTIFY dialogChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)
    Q_PROPERTY(bool sendShortcuts MEMBER sendShortcuts NOTIFY sendShortcutsChanged)

public:
    LogitechView() {
        setAcceptedMouseButtons(Qt::AllButtons);
        setAcceptHoverEvents(true);
        setActiveFocusOnTab(true);
        setFlag(ItemAcceptsInputMethod);
        frameTimer.setSingleShot(true);
        connect(&frameTimer, &QTimer::timeout, this, &LogitechView::requestFrame);
        connect(&session->server, &QProcess::readyReadStandardOutput, this, [this] {
            if (!session || session->connection || !session->server.canReadLine()) return;
            if (!session->open(session->server.readLine().trimmed(), language)) {
                fail("displayFailed");
                return;
            }
            socket = new QSocketNotifier(xcb_get_file_descriptor(session->connection),
                                         QSocketNotifier::Read, this);
            connect(socket, &QSocketNotifier::activated, this, &LogitechView::dispatch);
            dispatch();
        });
        connect(&session->server, &QProcess::errorOccurred, this, [this] { fail("displayFailed"); });
        connect(&session->server, &QProcess::finished, this, [this] { fail("displayFailed"); });
        connect(&session->desktop, &QProcess::errorOccurred, this, [this] { fail("desktopFailed"); });
        connect(&session->desktop, &QProcess::finished, this, [this](int code) {
            if (code != 0) fail("desktopFailed");
            else fail(ready() ? "closed" : "inUse");
        });
    }

    ~LogitechView() override {
        if (session) session->shutdown();
    }

    Q_INVOKABLE void start(const QString &locale, QSize canvas) {
        if (LogiDisplay::closing) {
            connect(LogiDisplay::closing, &QObject::destroyed, this,
                    [this, locale, canvas] { start(locale, canvas); });
            return;
        }
        language = locale;
        size = canvas;
        if (!session->start(size)) {
            fail("displayFailed");
            return;
        }
        QTimer::singleShot(15000, this, [this] { if (!ready()) fail("desktopFailed"); });
    }

    Q_INVOKABLE void closeDialog() {
        if (hasDialog()) session->closeWindow(session->windows.last());
    }

    bool ready() const { return session && !frame.isNull(); }
    bool hasDialog() const { return session && session->windows.size() > 1; }
    QString problem() const { return error; }

    void paint(QPainter *painter) override {
        if (frame.isNull()) return;
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        painter->drawImage(boundingRect(), frame);
        if (dialog.isEmpty()) return;
        painter->scale(width() / size.width(), height() / size.height());
        painter->setClipRegion(QRegion(frame.rect()).subtracted(dialog));
        QColor shade(K1::deepBlue);
        shade.setAlpha(92);
        painter->fillRect(frame.rect(), shade);
        painter->setPen(QPen(QColor(K1::blue), K1::stripe));
        painter->drawRect(dialog);
    }

signals:
    void readyChanged();
    void dialogChanged();
    void problemChanged();
    void sendShortcutsChanged();

private:
    QPointer<LogiDisplay> session = new LogiDisplay;
    QSocketNotifier *socket = nullptr;
    QString language, error;
    QSize size;
    QTimer frameTimer;
    QImage frame;
    QRect dialog;
    QHash<xcb_window_t, QSize> windowSizes;
    uint pending = 0;
    bool dirty = false;
    bool sendShortcuts = false;
    QSet<uint8_t> pressed;
    QSet<uint8_t> buttons;
    QPoint wheelRemainder;

    void fail(const QString &reason) {
        if (!session) return;
        frameTimer.stop();
        if (socket) socket->setEnabled(false);
        session->shutdown();
        session = nullptr;
        frame = {};
        error = reason;
        update();
        emit readyChanged();
        emit dialogChanged();
        emit problemChanged();
    }

    // Xvfb has no window manager. Fill the client area with the first
    // window and center the settings, pairing and Flow windows above it.
    void activateWindow() {
        auto *connection = session->connection;
        dialog = {};
        if (!session->windows.isEmpty()) {
            auto window = session->windows.last();
            QRect area(QPoint(), size);
            if (hasDialog()) {
                area.setSize(windowSizes.value(window, size).boundedTo(size));
                area.moveCenter(QRect(QPoint(), size).center());
                dialog = area;
            }
            const uint32_t values[] = {uint(area.x()), uint(area.y()), uint(area.width()),
                                       uint(area.height()), XCB_STACK_MODE_ABOVE};
            xcb_configure_window(connection, window,
                                 XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH
                                 | XCB_CONFIG_WINDOW_HEIGHT | XCB_CONFIG_WINDOW_STACK_MODE, values);
            xcb_set_input_focus(connection, XCB_INPUT_FOCUS_PARENT, window, XCB_CURRENT_TIME);
            xcb_flush(connection);
        }
        emit dialogChanged();
        update();
    }

    void dispatch() {
        if (!session) return;
        auto *connection = session->connection;
        while (auto event = owned(xcb_poll_for_event(connection))) {
            const int type = event->response_type & 0x7f;
            if (type == session->damageEvent) {
                dirty = true;
            } else if (type == XCB_CREATE_NOTIFY) {
                // The server reports the client's geometry before mapping it.
                // Use these events to avoid blocking the shell on a round trip.
                auto *create = reinterpret_cast<xcb_create_notify_event_t *>(event.get());
                windowSizes.insert(create->window, QSize(create->width, create->height));
            } else if (type == XCB_CONFIGURE_NOTIFY) {
                auto *configure = reinterpret_cast<xcb_configure_notify_event_t *>(event.get());
                windowSizes.insert(configure->window, QSize(configure->width, configure->height));
            } else if (type == XCB_DESTROY_NOTIFY) {
                windowSizes.remove(reinterpret_cast<xcb_destroy_notify_event_t *>(event.get())->window);
            } else if (type == XCB_MAP_NOTIFY) {
                const auto *map = reinterpret_cast<xcb_map_notify_event_t *>(event.get());
                if (map->override_redirect) continue;
                session->windows.append(map->window);
                activateWindow();
            } else if (type == XCB_UNMAP_NOTIFY) {
                auto window = reinterpret_cast<xcb_unmap_notify_event_t *>(event.get())->window;
                if (session->windows.removeOne(window)) activateWindow();
            } else {
                session->clipboardEvent(type, event.get());
            }
        }
        session->receiveCopy();
        if (pending) {
            void *reply = nullptr;
            if (xcb_poll_for_reply(connection, pending, &reply, nullptr)) {
                pending = 0;
                if (!receiveFrame(static_cast<xcb_get_image_reply_t *>(reply))) {
                    fail("displayFailed");
                    return;
                }
            }
        }
        if (xcb_connection_has_error(connection)) {
            fail("displayFailed");
            return;
        }
        if (dirty && !pending && !session->windows.isEmpty() && !frameTimer.isActive())
            frameTimer.start(16);
    }

    void requestFrame() {
        auto *connection = session->connection;
        dirty = false;
        xcb_damage_subtract(connection, session->damage, XCB_NONE, XCB_NONE);
        pending = xcb_get_image(connection, XCB_IMAGE_FORMAT_Z_PIXMAP, session->root,
                                0, 0, size.width(), size.height(), ~0u).sequence;
        xcb_flush(connection);
    }

    bool receiveFrame(xcb_get_image_reply_t *reply) {
        if (!reply || xcb_get_image_data_length(reply) != size.width() * size.height() * 4) {
            free(reply);
            return false;
        }
        bool first = frame.isNull();
        // Xvfb reports damage for the black background on map, before
        // the client finishes bringing up its renderer.
        if (first) {
            auto *pixels = reinterpret_cast<const QRgb *>(xcb_get_image_data(reply));
            const auto painted = [](QRgb pixel) { return (pixel & 0xffffff) != 0; };
            if (std::none_of(pixels, pixels + size.width() * size.height(), painted)) {
                free(reply);
                return true;
            }
        }
        frame = QImage(xcb_get_image_data(reply), size.width(), size.height(),
                       QImage::Format_RGB32, free, reply);
        update();
        if (first) emit readyChanged();
        return true;
    }

    QPoint pixel(QPointF position) const {
        return QPoint(qBound(0, int(position.x() * size.width() / width()), size.width() - 1),
                      qBound(0, int(position.y() * size.height() / height()), size.height() - 1));
    }

    void input(uint8_t type, uint8_t detail, QPoint point = {}) {
        xcb_test_fake_input(session->connection, type, detail, XCB_CURRENT_TIME,
                            session->root, point.x(), point.y(), 0);
    }

    void move(QPointF position) {
        if (!ready()) return;
        input(XCB_MOTION_NOTIFY, 0, pixel(position));
        xcb_flush(session->connection);
    }

    void hoverMoveEvent(QHoverEvent *event) override { move(event->position()); }
    void hoverLeaveEvent(QHoverEvent *) override { move({}); }
    void mouseMoveEvent(QMouseEvent *event) override { move(event->position()); }

    static uint8_t button(Qt::MouseButton value) {
        switch (value) {
        case Qt::LeftButton: return 1;
        case Qt::MiddleButton: return 2;
        case Qt::RightButton: return 3;
        case Qt::BackButton: return 8;
        case Qt::ForwardButton: return 9;
        default: return 0;
        }
    }

    void mousePressEvent(QMouseEvent *event) override {
        const auto code = button(event->button());
        if (!ready() || !code) return;
        if (hasDialog() && !dialog.contains(pixel(event->position()))) return;
        forceActiveFocus(Qt::MouseFocusReason);
        move(event->position());
        buttons.insert(code);
        input(XCB_BUTTON_PRESS, code);
        xcb_flush(session->connection);
    }

    void mouseReleaseEvent(QMouseEvent *event) override {
        const auto code = button(event->button());
        if (!ready() || !buttons.remove(code)) return;
        move(event->position());
        input(XCB_BUTTON_RELEASE, code);
        xcb_flush(session->connection);
    }

    void mouseUngrabEvent() override {
        // A cancelled touch or a lost grab may never send a mouse release.
        if (!ready() || buttons.isEmpty()) return;
        for (auto code : std::as_const(buttons)) input(XCB_BUTTON_RELEASE, code);
        buttons.clear();
        xcb_flush(session->connection);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override { mousePressEvent(event); }

    void wheelEvent(QWheelEvent *event) override {
        if (!ready() || (hasDialog() && !dialog.contains(pixel(event->position())))) return;
        move(event->position());
        wheelRemainder += event->angleDelta();
        auto scroll = [this](int &delta, int negative, int positive) {
            while (qAbs(delta) >= 120) {
                const int code = delta < 0 ? negative : positive;
                input(XCB_BUTTON_PRESS, code);
                input(XCB_BUTTON_RELEASE, code);
                delta += delta < 0 ? 120 : -120;
            }
        };
        scroll(wheelRemainder.ry(), 5, 4);
        scroll(wheelRemainder.rx(), 7, 6);
        xcb_flush(session->connection);
    }

    void keyPressEvent(QKeyEvent *event) override {
        const auto code = event->nativeScanCode();
        if (!ready() || code < 8 || code > 255) return event->ignore();
        // The shortcut recorder needs to see even the settings shortcuts.
        if (!sendShortcuts) {
            if (event->key() == Qt::Key_F5) return event->ignore();
            if (event->modifiers() & Qt::ControlModifier) {
                if (event->key() == Qt::Key_F || event->key() == Qt::Key_Tab ||
                    event->key() == Qt::Key_Backtab || event->key() == Qt::Key_PageUp ||
                    event->key() == Qt::Key_PageDown) return event->ignore();
            }
            if (event->key() == Qt::Key_F4 && event->modifiers() & Qt::AltModifier) {
                if (hasDialog()) return closeDialog();
                return event->ignore();
            }
        }
        if (event->isAutoRepeat()) return;
        if (event->matches(QKeySequence::Paste)) session->paste(QGuiApplication::clipboard()->text());
        pressed.insert(code);
        input(XCB_KEY_PRESS, code);
        xcb_flush(session->connection);
    }

    void keyReleaseEvent(QKeyEvent *event) override {
        if (!ready() || event->isAutoRepeat() || !pressed.remove(event->nativeScanCode())) return;
        input(XCB_KEY_RELEASE, event->nativeScanCode());
        xcb_flush(session->connection);
    }

    void inputMethodEvent(QInputMethodEvent *event) override {
        if (!ready() || event->commitString().isEmpty()) return;
        session->paste(event->commitString());
        // XKB numbers physical keys from 8, Linux evdev from 0.
        input(XCB_KEY_PRESS, KEY_LEFTCTRL + 8);
        input(XCB_KEY_PRESS, KEY_V + 8);
        input(XCB_KEY_RELEASE, KEY_V + 8);
        input(XCB_KEY_RELEASE, KEY_LEFTCTRL + 8);
        xcb_flush(session->connection);
        event->accept();
    }

    void focusOutEvent(QFocusEvent *event) override {
        if (session) {
            for (auto code : std::as_const(pressed)) input(XCB_KEY_RELEASE, code);
            pressed.clear();
            if (session->connection) xcb_flush(session->connection);
        }
        QQuickPaintedItem::focusOutEvent(event);
    }
};

} // namespace

void registerLogitechView(const char *uri) {
    qmlRegisterType<LogitechView>(uri, 1, 0, "LogitechView");
}

#include "logitech.moc"
