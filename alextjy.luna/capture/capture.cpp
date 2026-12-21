// A private Wayland connection keeps the lifetime of capture requests separate
// from the shell's surfaces, including when a client exits mid-frame.
#include "scroll.hpp"
#include <QPainter>
#include <QPointer>
#include <QQmlExtensionPlugin>
#include <QQuickPaintedItem>
#include <QSocketNotifier>
#include <QTimer>

#include <climits>
#include <cstring>
#include <memory>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include "ext-foreign-toplevel-list.h"
#include "ext-image-capture-source.h"
#include "ext-image-copy-capture.h"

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
    QHash<Toplevel *, QString> windows;

    Connection() {
        if (!display) return;
        static const wl_registry_listener listener = {
            [](void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t) {
                auto *self = static_cast<Connection *>(data);
                auto bind = [=]<typename T>(T *&object, const wl_interface &protocol) {
                    if (strcmp(interface, protocol.name) != 0) return;
                    object = static_cast<T *>(wl_registry_bind(registry, name, &protocol, 1));
                };
                bind(self->shm, wl_shm_interface);
                bind(self->manager, ext_image_copy_capture_manager_v1_interface);
                bind(self->sources, ext_foreign_toplevel_image_capture_source_manager_v1_interface);
                if (!self->list) {
                    bind(self->list, ext_foreign_toplevel_list_v1_interface);
                    if (self->list) self->watchWindows();
                }
            },
            [](void *, wl_registry *, uint32_t) {}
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

private:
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
class Stream : public QObject {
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

    ~Stream() override {
        streams.remove(id);
        stop();
    }

signals:
    void changed();

private:
    inline static QHash<QString, std::weak_ptr<Stream>> streams;
    std::shared_ptr<Connection> server;
    QString id;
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
        auto *source = ext_foreign_toplevel_image_capture_source_manager_v1_create_source(server->sources, handle);
        session = ext_image_copy_capture_manager_v1_create_session(server->manager, source, 0);
        ext_image_capture_source_v1_destroy(source);
        ext_image_copy_capture_session_v1_add_listener(session, &listener, this);
        wl_display_flush(server->display);
    }

    void releaseBuffer() {
        refresh.stop();
        if (frame) ext_image_copy_capture_frame_v1_destroy(frame);
        if (buffer) wl_buffer_destroy(buffer);
        if (!pixels.isNull()) munmap(pixels.bits(), pixels.sizeInBytes());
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
            pixels = QImage(static_cast<uchar *>(map), width, height, format);
        }
        close(fd);
    }

    void clearImage() {
        if (image.isNull()) return;
        image = {};
        emit changed();
    }

    void request() {
        static const ext_image_copy_capture_frame_v1_listener listener = {
            [](void *, Frame *, uint32_t) {},
            [](void *, Frame *, int32_t, int32_t, int32_t, int32_t) {},
            [](void *, Frame *, uint32_t, uint32_t, uint32_t) {},
            [](void *data, Frame *) {
                auto *self = static_cast<Stream *>(data);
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
        refresh.start(delay);
    }
};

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
    }
};

#include "capture.moc"
