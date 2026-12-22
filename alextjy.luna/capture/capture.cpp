// A private Wayland connection keeps the lifetime of capture requests separate
// from the shell's surfaces, including when a client exits mid-frame.
#include "scroll.hpp"
#include "remote.hpp"
#include <QPainter>
#include <QPointer>
#include <QQmlExtensionPlugin>
#include <QQuickPaintedItem>
#include <QSocketNotifier>
#include <QTimer>

#include <climits>
#include <chrono>
#include <cstring>
#include <linux/input-event-codes.h>
#include <memory>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include "ext-foreign-toplevel-list.h"
#include "ext-image-capture-source.h"
#include "ext-image-copy-capture.h"
#include "wlr-virtual-pointer.h"

using Toplevel = ext_foreign_toplevel_handle_v1;
using Session = ext_image_copy_capture_session_v1;
using Frame = ext_image_copy_capture_frame_v1;

class Connection : public QObject {
    Q_OBJECT
public:
    wl_display *display = wl_display_connect(nullptr);
    wl_registry *registry = nullptr;
    wl_shm *shm = nullptr;
    ext_foreign_toplevel_list_v1 *list = nullptr;
    ext_foreign_toplevel_image_capture_source_manager_v1 *sources = nullptr;
    ext_image_copy_capture_manager_v1 *manager = nullptr;
    ext_output_image_capture_source_manager_v1 *outputs = nullptr;
    zwlr_virtual_pointer_manager_v1 *pointers = nullptr;
    QHash<wl_output *, uint32_t> displays;
    QString outputName;
    QHash<Toplevel *, QString> windows;

    explicit Connection(const QString &output = {}) : outputName(output) {
        if (!display) return;
        static const wl_registry_listener listener = {
            [](void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t version) {
                auto *self = static_cast<Connection *>(data);
                auto bind = [=]<typename T>(T *&object, const wl_interface &protocol) {
                    if (strcmp(interface, protocol.name) != 0) return;
                    object = static_cast<T *>(wl_registry_bind(registry, name, &protocol, 1));
                };
                bind(self->shm, wl_shm_interface);
                bind(self->manager, ext_image_copy_capture_manager_v1_interface);
                if (!self->outputName.isEmpty()) {
                    bind(self->outputs, ext_output_image_capture_source_manager_v1_interface);
                    if (version >= 2 && !strcmp(interface, zwlr_virtual_pointer_manager_v1_interface.name))
                        self->pointers = static_cast<zwlr_virtual_pointer_manager_v1 *>(
                            wl_registry_bind(registry, name, &zwlr_virtual_pointer_manager_v1_interface, 2));
                    if (version >= 4 && !strcmp(interface, wl_output_interface.name))
                        self->watchOutput(name);
                    return;
                }
                bind(self->sources, ext_foreign_toplevel_image_capture_source_manager_v1_interface);
                if (!self->list) {
                    bind(self->list, ext_foreign_toplevel_list_v1_interface);
                    if (self->list) self->watchWindows();
                }
            },
            [](void *data, wl_registry *, uint32_t name) {
                auto *self = static_cast<Connection *>(data);
                if (auto *output = self->displays.key(name)) emit self->removed(output);
            }
        };
        registry = wl_display_get_registry(display);
        wl_registry_add_listener(registry, &listener, this);
        auto *events = new QSocketNotifier(wl_display_get_fd(display), QSocketNotifier::Read, this);
        connect(events, &QSocketNotifier::activated, this, [this, events] {
            if (wl_display_dispatch(display) < 0) events->setEnabled(false);
            else wl_display_flush(display);
        });
        wl_display_flush(display);
    }

    ~Connection() override {
        for (auto *output : displays.keys()) wl_output_release(output);
        if (pointers) zwlr_virtual_pointer_manager_v1_destroy(pointers);
        if (outputs) ext_output_image_capture_source_manager_v1_destroy(outputs);
        for (auto *handle : windows.keys()) ext_foreign_toplevel_handle_v1_destroy(handle);
        if (list) ext_foreign_toplevel_list_v1_destroy(list);
        if (manager) ext_image_copy_capture_manager_v1_destroy(manager);
        if (sources) ext_foreign_toplevel_image_capture_source_manager_v1_destroy(sources);
        if (shm) wl_shm_destroy(shm);
        if (registry) wl_registry_destroy(registry);
        if (display) wl_display_disconnect(display);
    }

signals:
    void discovered(const QString &id, Toplevel *handle);
    void found(wl_output *output);
    void removed(wl_output *output);

private:
    void watchOutput(uint32_t name) {
        static const wl_output_listener listener = {
            [](void *, wl_output *, int, int, int, int, int, const char *, const char *, int) {},
            [](void *, wl_output *, uint32_t, int, int, int) {},
            [](void *, wl_output *) {},
            [](void *, wl_output *, int) {},
            [](void *data, wl_output *output, const char *name) {
                auto *self = static_cast<Connection *>(data);
                if (self->outputName == QString::fromUtf8(name)) emit self->found(output);
            },
            [](void *, wl_output *, const char *) {}
        };
        auto *output = static_cast<wl_output *>(wl_registry_bind(registry, name, &wl_output_interface, 4));
        displays.insert(output, name);
        wl_output_add_listener(output, &listener, this);
    }

    void watchWindows() {
        static const ext_foreign_toplevel_handle_v1_listener windowListener = {
            [](void *data, Toplevel *handle) {
                static_cast<Connection *>(data)->windows.remove(handle);
                ext_foreign_toplevel_handle_v1_destroy(handle);
            },
            [](void *, Toplevel *) {},
            [](void *, Toplevel *, const char *) {},
            [](void *, Toplevel *, const char *) {},
            [](void *data, Toplevel *handle, const char *identifier) {
                auto *self = static_cast<Connection *>(data);
                const auto id = QString::fromUtf8(identifier);
                self->windows.insert(handle, id);
                emit self->discovered(id, handle);
            }
        };
        static const ext_foreign_toplevel_list_v1_listener listListener = {
            [](void *data, ext_foreign_toplevel_list_v1 *, Toplevel *handle) {
                static_cast<Connection *>(data)->windows.insert(handle, {});
                ext_foreign_toplevel_handle_v1_add_listener(handle, &windowListener, data);
            },
            [](void *data, ext_foreign_toplevel_list_v1 *list) {
                static_cast<Connection *>(data)->list = nullptr;
                ext_foreign_toplevel_list_v1_destroy(list);
            }
        };
        ext_foreign_toplevel_list_v1_add_listener(list, &listListener, this);
    }
};

// A workspace miniature and its full-size card share one capture session.
// The last visible consumer releases both the stream and its shared memory.
class Stream : public QObject, public RemoteDisplay {
    Q_OBJECT
public:
    QImage image;
    static std::shared_ptr<Stream> acquire(const QString &id) {
        if (auto current = streams.value(id).lock()) return current;
        static std::weak_ptr<Connection> connection;
        auto server = connection.lock();
        if (!server) connection = server = std::make_shared<Connection>();
        auto stream = std::make_shared<Stream>(server, id);
        streams.insert(id, stream);
        return stream;
    }

    Stream(std::shared_ptr<Connection> server, const QString &id) : server(server), id(id) {
        refresh.setSingleShot(true);
        connect(&refresh, &QTimer::timeout, this, &Stream::request);
        connect(server.get(), &Connection::discovered, this, [this](const QString &name, Toplevel *handle) {
            if (name == this->id) start(handle);
        });
        if (auto *handle = server->windows.key(id)) start(handle);
    }

    Stream(const QString &name, Receive receive)
        : server(std::make_shared<Connection>(name)), receive(std::move(receive)) {
        refresh.setSingleShot(true);
        connect(&refresh, &QTimer::timeout, this, &Stream::request);
        connect(server.get(), &Connection::found, this, [this](wl_output *target) {
            if (!server->outputs || !server->shm || !server->manager || output) return;
            output = target;
            if (server->pointers)
                pointer = zwlr_virtual_pointer_manager_v1_create_virtual_pointer_with_output(
                    server->pointers, nullptr, output);
            capture(ext_output_image_capture_source_manager_v1_create_source(server->outputs, output),
                    EXT_IMAGE_COPY_CAPTURE_MANAGER_V1_OPTIONS_PAINT_CURSORS);
        });
        connect(server.get(), &Connection::removed, this, [this](wl_output *target) {
            if (output == target) {
                stop();
                clearImage();
            }
        });
    }

    void next(int delay) override {
        if (session && buffer && !frame && !refresh.isActive()) refresh.start(delay);
    }

    bool point(const QString &kind, int x, int y) override {
        if (!pointer || !session || x < 0 || x > 10000 || y < 0 || y > 10000) return false;
        const auto time = uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
        auto button = [&](uint32_t code, bool pressed) {
            zwlr_virtual_pointer_v1_button(pointer, time, code, pressed);
        };
        zwlr_virtual_pointer_v1_motion_absolute(pointer, time, x, y, 10000, 10000);
        if (kind == "tap" || kind == "right") {
            auto code = kind == "tap" ? BTN_LEFT : BTN_RIGHT;
            button(code, true);
            button(code, false);
        } else if (kind == "up" || kind == "down") {
            int steps = kind == "down" ? 1 : -1;
            zwlr_virtual_pointer_v1_axis_source(pointer, WL_POINTER_AXIS_SOURCE_WHEEL);
            zwlr_virtual_pointer_v1_axis_discrete(pointer, time, WL_POINTER_AXIS_VERTICAL_SCROLL,
                                                 wl_fixed_from_int(steps * 15), steps);
        } else if (kind == "press" || kind == "release") {
            held = kind == "press";
            button(BTN_LEFT, held);
        }
        zwlr_virtual_pointer_v1_frame(pointer);
        return wl_display_flush(server->display) >= 0 || errno == EAGAIN;
    }

    ~Stream() override {
        if (pointer) {
            if (held) {
                zwlr_virtual_pointer_v1_button(pointer, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
                zwlr_virtual_pointer_v1_frame(pointer);
            }
            zwlr_virtual_pointer_v1_destroy(pointer);
            wl_display_flush(server->display);
        }
        if (!id.isEmpty()) streams.remove(id);
        stop();
    }

signals:
    void changed();

private:
    inline static QHash<QString, std::weak_ptr<Stream>> streams;
    std::shared_ptr<Connection> server;
    QString id;
    Receive receive;
    wl_output *output = nullptr;
    zwlr_virtual_pointer_v1 *pointer = nullptr;
    bool held = false;
    int transform = 0;
    QTimer refresh;
    Session *session = nullptr;
    Frame *frame = nullptr;
    wl_buffer *buffer = nullptr;
    QImage pixels;
    QSize size;
    QImage::Format format = QImage::Format_Invalid;
    uint32_t shmFormat = 0;

    void start(Toplevel *handle) {
        if (!server->manager || !server->sources || !server->shm || session) return;
        capture(ext_foreign_toplevel_image_capture_source_manager_v1_create_source(server->sources, handle), 0);
    }

    void capture(ext_image_capture_source_v1 *source, uint32_t options) {
        static const ext_image_copy_capture_session_v1_listener listener = {
            [](void *data, Session *, uint32_t width, uint32_t height) {
                static_cast<Stream *>(data)->size = QSize(width, height);
            },
            [](void *data, Session *, uint32_t code) {
                auto *self = static_cast<Stream *>(data);
                switch (code) {
                case WL_SHM_FORMAT_ARGB8888: self->format = QImage::Format_ARGB32_Premultiplied; break;
                case WL_SHM_FORMAT_XRGB8888: self->format = QImage::Format_RGB32; break;
                case WL_SHM_FORMAT_ABGR8888: self->format = QImage::Format_RGBA8888_Premultiplied; break;
                case WL_SHM_FORMAT_XBGR8888: self->format = QImage::Format_RGBX8888; break;
                case WL_SHM_FORMAT_ARGB2101010: self->format = QImage::Format_A2RGB30_Premultiplied; break;
                case WL_SHM_FORMAT_XRGB2101010: self->format = QImage::Format_RGB30; break;
                case WL_SHM_FORMAT_ABGR2101010: self->format = QImage::Format_A2BGR30_Premultiplied; break;
                case WL_SHM_FORMAT_XBGR2101010: self->format = QImage::Format_BGR30; break;
                default: return;
                }
                self->shmFormat = code;
            },
            [](void *, Session *, wl_array *) {},
            [](void *, Session *, uint32_t, wl_array *) {},
            [](void *data, Session *) { static_cast<Stream *>(data)->resizeBuffer(); },
            [](void *data, Session *) {
                auto *self = static_cast<Stream *>(data);
                self->stop();
                self->clearImage();
            }
        };
        session = ext_image_copy_capture_manager_v1_create_session(server->manager, source, options);
        ext_image_capture_source_v1_destroy(source);
        ext_image_copy_capture_session_v1_add_listener(session, &listener, this);
        wl_display_flush(server->display);
    }

    void releaseBuffer() {
        refresh.stop();
        if (frame) ext_image_copy_capture_frame_v1_destroy(frame);
        if (buffer) wl_buffer_destroy(buffer);
        frame = nullptr;
        buffer = nullptr;
        pixels = {};
    }

    void stop() {
        releaseBuffer();
        if (!session) return;
        ext_image_copy_capture_session_v1_destroy(session);
        session = nullptr;
        wl_display_flush(server->display);
    }

    void resizeBuffer() {
        releaseBuffer();
        createBuffer();
        format = QImage::Format_Invalid;
        if (buffer) request();
        else clearImage();
    }

    void createBuffer() {
        if (format == QImage::Format_Invalid || size.isEmpty()) return;
        const int width = size.width(), height = size.height();
        if (width > INT_MAX / 4 / height) return;
        const int bytes = width * height * 4;
        const int fd = memfd_create("luna-preview", MFD_CLOEXEC);
        if (fd < 0) return;
        if (ftruncate(fd, bytes) < 0) {
            close(fd);
            return;
        }
        auto *map = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (map != MAP_FAILED) {
            auto *pool = wl_shm_create_pool(server->shm, fd, bytes);
            buffer = wl_shm_pool_create_buffer(pool, 0, width, height, width * 4, shmFormat);
            wl_shm_pool_destroy(pool);
            // The phone encoder can still be reading a retired buffer when
            // a monitor resizes or the user closes the desktop tab.
            struct Mapping { void *data; int bytes; };
            pixels = QImage(static_cast<const uchar *>(map), width, height, format, [](void *info) {
                auto *mapping = static_cast<Mapping *>(info);
                munmap(mapping->data, mapping->bytes);
                delete mapping;
            }, new Mapping{map, bytes});
        }
        close(fd);
    }

    void clearImage() {
        if (receive) receive({}, 0);
        if (image.isNull()) return;
        image = {};
        emit changed();
    }

    void request() {
        static const ext_image_copy_capture_frame_v1_listener listener = {
            [](void *data, Frame *, uint32_t transform) { static_cast<Stream *>(data)->transform = transform; },
            [](void *, Frame *, int32_t, int32_t, int32_t, int32_t) {},
            [](void *, Frame *, uint32_t, uint32_t, uint32_t) {},
            [](void *data, Frame *) {
                auto *self = static_cast<Stream *>(data);
                if (self->receive) {
                    self->receive(self->pixels, self->transform);
                    self->finishFrame(0);
                    return;
                }
                // The compositor can reuse the buffer while Qt paints the previous frame.
                self->image = self->pixels.copy();
                self->finishFrame(66);
                emit self->changed();
            },
            [](void *data, Frame *, uint32_t reason) {
                auto *self = static_cast<Stream *>(data);
                if (reason == EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_STOPPED)
                    self->stop();
                else if (reason == EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_BUFFER_CONSTRAINTS)
                    self->releaseBuffer(); // The next session.done supplies the new constraints.
                else
                    self->finishFrame(500);
                self->clearImage();
            }
        };
        frame = ext_image_copy_capture_session_v1_create_frame(session);
        ext_image_copy_capture_frame_v1_add_listener(frame, &listener, this);
        ext_image_copy_capture_frame_v1_attach_buffer(frame, buffer);
        ext_image_copy_capture_frame_v1_damage_buffer(frame, 0, 0, pixels.width(), pixels.height());
        ext_image_copy_capture_frame_v1_capture(frame);
        wl_display_flush(server->display);
    }

    void finishFrame(int delay) {
        ext_image_copy_capture_frame_v1_destroy(frame);
        frame = nullptr;
        if (delay) refresh.start(delay);
    }
};

std::unique_ptr<RemoteDisplay> RemoteDisplay::open(const QString &output, Receive receive) {
    return std::make_unique<Stream>(output, std::move(receive));
}

class WindowCapture : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QString identifier READ identifier WRITE setIdentifier NOTIFY identifierChanged)
    Q_PROPERTY(QSize sourceSize READ sourceSize NOTIFY sourceSizeChanged)
public:
    QString identifier() const { return id; }
    QSize sourceSize() const { return stream ? stream->image.size() : QSize(); }
    void setIdentifier(const QString &value) {
        if (value == id) return;
        if (stream) disconnect(stream.get(), nullptr, this, nullptr);
        id = value;
        stream = id.isEmpty() ? nullptr : Stream::acquire(id);
        if (stream) connect(stream.get(), &Stream::changed, this, &WindowCapture::redraw);
        emit identifierChanged();
        redraw();
    }
    void paint(QPainter *painter) override {
        if (!stream || stream->image.isNull()) return;
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        painter->drawImage(boundingRect(), stream->image);
    }
signals:
    void identifierChanged();
    void sourceSizeChanged();
private:
    QString id;
    QSize lastSize;
    std::shared_ptr<Stream> stream;
    void redraw() {
        if (lastSize != sourceSize()) {
            lastSize = sourceSize();
            emit sourceSizeChanged();
        }
        update();
    }
};

// Quickshell can already be running when Luna is enabled. Attach locally
// in that case and mark the view so the generic plugin never converts twice.
class TouchpadScroll : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *viewport READ viewport WRITE setViewport FINAL)
public:
    ~TouchpadScroll() override { setViewport(nullptr); }
    QQuickItem *viewport() const { return view; }
    void setViewport(QQuickItem *item) {
        if (view) {
            view->removeEventFilter(this);
            view->setProperty("_lunaScrollInput", QVariant());
        }
        view = item;
        if (view) {
            view->setProperty("_lunaScrollInput", true);
            view->installEventFilter(this);
        }
    }
private:
    QPointer<QQuickItem> view;
    ScrollDistance distance;
    bool eventFilter(QObject *receiver, QEvent *event) override {
        return distance.filter(receiver, event);
    }
};
void registerLogitechView(const char *uri);

class CapturePlugin : public QQmlExtensionPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QQmlExtensionInterface_iid)
public:
    void registerTypes(const char *uri) override {
        qmlRegisterType<WindowCapture>(uri, 1, 0, "WindowCapture");
        qmlRegisterType<TouchpadScroll>(uri, 1, 0, "TouchpadScroll");
        registerLogitechView(uri);
        registerRemote(uri);
    }
};

#include "capture.moc"
