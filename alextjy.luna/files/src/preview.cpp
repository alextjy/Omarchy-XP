#include "preview.h"
#include "skin.h"

#include <QAudioOutput>
#include <QCollator>
#include <QDialog>
#include <QDir>
#include <QImageReader>
#include <QLabel>
#include <QMediaPlayer>
#include <QMimeDatabase>
#include <QMouseEvent>
#include <QPainter>
#include <QPdfDocument>
#include <QPdfView>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVideoWidget>
#include <QtConcurrentRun>
#include <algorithm>
#include <optional>

namespace {
QPushButton *button(QHBoxLayout *row, const QString &title, const QString &icon = {}) {
    auto *control = new QPushButton(title);
    if (!icon.isEmpty())
        control->setIcon(art(icon));
    control->setAutoDefault(false);
    control->setFocusPolicy(Qt::NoFocus);
    row->addWidget(control);
    return control;
}

class Picture final : public QLabel {
public:
    int turns = 0;

    QSize imageSize() const {
        const auto size = pixmap().size();
        return turns % 2 ? size.transposed() : size;
    }

    void display(QSize target) {
        // A single bilinear sample loses fine detail at large reductions.
        // Filter down to the physical pixel size for the fitted view.
        const QSize pixels = (turns % 2 ? target.transposed() : target) * devicePixelRatioF();
        reduced = {};
        if (pixels.width() <= pixmap().width() / 2)
            reduced = pixmap().scaled(pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        resize(target);
        update();
    }

protected:
    void paintEvent(QPaintEvent *event) override {
        if (pixmap().isNull())
            return QLabel::paintEvent(event);
        const auto source = reduced.isNull() ? pixmap() : reduced;
        // Paint from the original into the exposed viewport. A large zoom
        // must not allocate a second bitmap the size of the enlarged image.
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, width() < imageSize().width());
        painter.translate(width() / 2.0, height() / 2.0);
        painter.rotate(90 * turns);
        const QSizeF target = turns % 2 ? size().transposed() : size();
        painter.drawPixmap(QRectF(-target.width() / 2, -target.height() / 2,
                                  target.width(), target.height()), source, source.rect());
    }

private:
    QPixmap reduced;
};

class PictureViewer final : public QDialog {
public:
    PictureViewer(QWidget *parent, const QString &path) : QDialog(parent) {
        setWindowIcon(art("pictures"));
        resizeForScreen(this, {820, 590});
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(4, 4, 4, 6);
        canvas->setAlignment(Qt::AlignCenter);
        canvas->setBackgroundRole(QPalette::Base);
        canvas->setFocusPolicy(Qt::NoFocus);
        picture->setObjectName("picture");
        picture->setAttribute(Qt::WA_TransparentForMouseEvents);
        canvas->setWidget(picture);
        picture->setAutoFillBackground(false);
        canvas->viewport()->installEventFilter(this);
        layout->addWidget(canvas, 1);
        layout->addLayout(controls);
        controls->addLayout(row, 1);
        controls->addLayout(tools);
        auto *previous = button(row, tr("Previous picture"), "back");
        auto *next = button(row, tr("Next picture"), "forward");
        connect(previous, &QPushButton::clicked, this, [this] { step(-1); });
        connect(next, &QPushButton::clicked, this, [this] { step(1); });
        new QShortcut(Qt::Key_Left, this, [this] { step(-1); });
        new QShortcut(Qt::Key_Right, this, [this] { step(1); });
        row->addStretch();
        row->addWidget(counter);
        row->addStretch();
        tools->setSpacing(3);
        auto addTool = [this](const QString &icon, const QString &label, QKeySequence key, auto action) {
            auto *tool = new QToolButton;
            tool->setIcon(art(icon));
            tool->setIconSize(QSize(20, 20));
            tool->setFixedSize(28, 26);
            tool->setAccessibleName(label);
            tool->setToolTip(label + " (" + key.toString(QKeySequence::NativeText) + ")");
            tool->setFocusPolicy(Qt::NoFocus);
            connect(tool, &QToolButton::clicked, this, action);
            new QShortcut(key, this, action);
            tools->addWidget(tool);
        };
        addTool("rotate-left", tr("Rotate left"), Qt::CTRL | Qt::SHIFT | Qt::Key_R, [this] { rotate(-1); });
        addTool("rotate-right", tr("Rotate right"), Qt::CTRL | Qt::Key_R, [this] { rotate(1); });
        tools->addSpacing(3);
        addTool("zoom-out", tr("Zoom out"), Qt::CTRL | Qt::Key_Minus, [this] { zoom(-1, center()); });
        addTool("zoom-in", tr("Zoom in"), Qt::CTRL | Qt::Key_Plus, [this] { zoom(1, center()); });
        new QShortcut(Qt::CTRL | Qt::Key_Equal, this, [this] { zoom(1, center()); });
        tools->addSpacing(3);
        auto *fitButton = button(tools, tr("Fit to window"));
        auto *actual = button(tools, "100%");
        fitButton->setShortcut(Qt::CTRL | Qt::Key_0);
        actual->setShortcut(Qt::CTRL | Qt::Key_1);
        fitButton->setToolTip(tr("Fit to window") + " (Ctrl+0)");
        actual->setToolTip("100% (Ctrl+1)");
        connect(fitButton, &QPushButton::clicked, this, [this] { fit = true; render(); });
        connect(actual, &QPushButton::clicked, this, [this] { setZoom(1.0, center()); });
        connect(button(tools, tr("Compress pictures"), "image"), &QPushButton::clicked, this, [this] {
            Preview::compress(this, {files.at(index)});
        });
        setMinimumSize(tools->minimumSize().width() + 8, 180);
        files = {path};
        auto *list = new QFutureWatcher<QStringList>(this);
        connect(list, &QFutureWatcherBase::finished, this, [this, list, path] {
            files = list->result();
            index = files.indexOf(path);
            listed = true;
            if (queuedSteps)
                step(queuedSteps % files.size());
            else
                updateCounter();
            list->deleteLater();
        });
        list->setFuture(QtConcurrent::run([path] {
            const auto dir = QFileInfo(path).absoluteDir();
            const auto formats = QImageReader::supportedImageFormats();
            QStringList result{path};
            for (const auto &file : dir.entryInfoList(QDir::Files | QDir::Readable | QDir::Hidden, QDir::Unsorted)) {
                const auto suffix = file.suffix().toLower().toLatin1();
                if (file.filePath() != path && suffix != "pdf" && formats.contains(suffix))
                    result.append(file.filePath());
            }
            QCollator order;
            order.setNumericMode(true);
            order.setCaseSensitivity(Qt::CaseInsensitive);
            std::sort(result.begin(), result.end(), order);
            return result;
        }));
        step(0);
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QDialog::resizeEvent(event);
        const auto needed = row->sizeHint().width() + tools->sizeHint().width() + 26;
        controls->setDirection(width() < needed ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
        layout()->activate();
        render();
    }

    bool eventFilter(QObject *object, QEvent *event) override {
        if (object != canvas->viewport() || picture->pixmap().isNull())
            return QDialog::eventFilter(object, event);
        if (event->type() == QEvent::Wheel) {
            const auto *wheel = static_cast<QWheelEvent *>(event);
            if (!wheel->angleDelta().y())
                return false;
            wheelDelta += wheel->angleDelta().y();
            const int steps = wheelDelta / 120;
            wheelDelta %= 120;
            if (steps)
                zoom(steps, wheel->position().toPoint());
            return true;
        }
        if (event->type() == QEvent::MouseButtonDblClick) {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton) {
                if (fit || scale != 1.0)
                    setZoom(1.0, mouse->position().toPoint());
                else {
                    fit = true;
                    render();
                }
                return true;
            }
        }
        if (event->type() == QEvent::MouseButtonPress && canPan()) {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton) {
                drag = mouse->position().toPoint();
                canvas->viewport()->setCursor(Qt::ClosedHandCursor);
                return true;
            }
        }
        if (event->type() == QEvent::MouseMove && drag) {
            const auto pos = static_cast<QMouseEvent *>(event)->position().toPoint();
            const auto offset = *drag - pos;
            drag = pos;
            pan(offset);
            return true;
        }
        if (event->type() == QEvent::MouseButtonRelease && drag) {
            stopDrag();
            return true;
        }
        return QDialog::eventFilter(object, event);
    }

private:
    QPoint center() const { return canvas->viewport()->rect().center(); }

    bool canPan() const {
        return canvas->horizontalScrollBar()->maximum() > 0 || canvas->verticalScrollBar()->maximum() > 0;
    }

    void stopDrag() {
        drag.reset();
        canvas->viewport()->setCursor(canPan() ? Qt::OpenHandCursor : Qt::ArrowCursor);
    }

    void pan(QPoint delta) {
        auto *x = canvas->horizontalScrollBar();
        auto *y = canvas->verticalScrollBar();
        x->setValue(x->value() + delta.x());
        y->setValue(y->value() + delta.y());
    }

    void setZoom(double value, QPoint anchor) {
        if (picture->pixmap().isNull())
            return;
        const auto old = picture->mapFrom(canvas->viewport(), anchor);
        const auto size = picture->size();
        fit = false;
        scale = value;
        render();
        const auto point = QPoint(qRound(double(old.x()) / size.width() * picture->width()),
                                  qRound(double(old.y()) / size.height() * picture->height()));
        pan(picture->mapTo(canvas->viewport(), point) - anchor);
    }

    void zoom(int steps, QPoint anchor) {
        static constexpr double levels[] = {0.01, 0.02, 0.05, 0.1, 0.125, 0.2, 0.25, 1.0 / 3, 0.5,
                                            2.0 / 3, 0.75, 1.0, 1.25, 1.5, 2, 3, 4, 6, 8, 12, 16};
        const auto start = std::begin(levels);
        const auto end = std::end(levels);
        const auto next = steps > 0 ? std::upper_bound(start, end, scale) - start + steps - 1
                                    : std::lower_bound(start, end, scale) - start + steps;
        setZoom(levels[std::clamp<std::ptrdiff_t>(next, 0, end - start - 1)], anchor);
    }

    void rotate(int direction) {
        if (picture->pixmap().isNull())
            return;
        const auto old = picture->mapFrom(canvas->viewport(), center());
        const auto point = direction > 0 ? QPoint(picture->height() - 1 - old.y(), old.x())
                                         : QPoint(old.y(), picture->width() - 1 - old.x());
        picture->turns = (picture->turns + direction + 4) % 4;
        render();
        if (!fit)
            pan(picture->mapTo(canvas->viewport(), point) - center());
    }

    void updateCounter() {
        QString text = QString("%1 / %2").arg(index + 1).arg(files.size());
        if (!picture->pixmap().isNull())
            text += "    " + QString::number(qMax(1, qRound(scale * 100))) + "%";
        counter->setText(text);
    }

    void step(int delta) {
        if (delta && !listed) {
            queuedSteps += delta;
            return;
        }
        index = (index + delta + files.size()) % files.size();
        const QString path = files.at(index);
        picture->turns = 0;
        wheelDelta = 0;
        picture->setText(tr("Loading…"));
        picture->adjustSize();
        stopDrag();
        updateCounter();
        setWindowTitle(QFileInfo(path).fileName() + " — " + tr("Picture Viewer"));
        // Keep at most one decoder alive. Rapid navigation skips intermediate
        // files and only displays the image matching the current title.
        if (!pending)
            loadPicture(path);
    }

    void loadPicture(const QString &path) {
        auto *load = new QFutureWatcher<QImage>(this);
        pending = load;
        connect(load, &QFutureWatcherBase::finished, this, [this, load, path] {
            load->deleteLater();
            pending = nullptr;
            if (files.at(index) != path)
                return loadPicture(files.at(index));
            auto image = load->future().takeResult();
            if (image.isNull()) {
                picture->setText(tr("A preview is unavailable for this file."));
                picture->adjustSize();
                return;
            }
            picture->setPixmap(QPixmap::fromImage(std::move(image)));
            render();
        });
        load->setFuture(QtConcurrent::run([path] {
            QImageReader reader(path);
            reader.setAutoTransform(true);
            if (!QFileInfo(path).isFile())
                return QImage{};
            if (auto size = reader.size(); size.isValid() && qint64(size.width()) * size.height() > 40000000)
                reader.setScaledSize(size.scaled(6000, 6000, Qt::KeepAspectRatio));
            return reader.read();
        }));
    }

    void render() {
        const auto image = picture->imageSize();
        if (image.isEmpty())
            return;
        if (fit) {
            const auto bounds = canvas->maximumViewportSize();
            scale = std::min({1.0, double(bounds.width()) / image.width(), double(bounds.height()) / image.height()});
        }
        picture->display((image * scale).expandedTo({1, 1}));
        stopDrag();
        updateCounter();
    }

    QStringList files;
    int index = 0;
    bool fit = true;
    bool listed = false;
    int queuedSteps = 0;
    double scale = 1.0;
    int wheelDelta = 0;
    std::optional<QPoint> drag;
    QFutureWatcher<QImage> *pending = nullptr;
    QScrollArea *canvas = new QScrollArea;
    Picture *picture = new Picture;
    QLabel *counter = new QLabel;
    QBoxLayout *controls = new QBoxLayout(QBoxLayout::LeftToRight);
    QHBoxLayout *row = new QHBoxLayout;
    QHBoxLayout *tools = new QHBoxLayout;
};

void playMedia(QVBoxLayout *layout, const QString &path, bool video) {
    auto *player = new QMediaPlayer(layout);
    auto *audio = new QAudioOutput(player);
    player->setAudioOutput(audio);
    if (video) {
        auto *screen = new QVideoWidget;
        layout->addWidget(screen, 1);
        player->setVideoOutput(screen);
    }
    auto *status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    layout->addWidget(status);
    auto *row = new QHBoxLayout;
    layout->addLayout(row);
    auto *toggle = button(row, QObject::tr("Play"), "play");
    auto *slider = new QSlider(Qt::Horizontal);
    row->addWidget(slider, 1);
    auto *time = new QLabel;
    row->addWidget(time);
    QObject::connect(toggle, &QPushButton::clicked, player, [player] {
        if (player->isPlaying())
            player->pause();
        else
            player->play();
    });
    QObject::connect(player, &QMediaPlayer::playingChanged, toggle, [toggle](bool playing) {
        toggle->setText(playing ? QObject::tr("Pause") : QObject::tr("Play"));
    });
    QObject::connect(player, &QMediaPlayer::durationChanged, slider, [slider](qint64 ms) { slider->setRange(0, ms); });
    QObject::connect(player, &QMediaPlayer::positionChanged, slider, [=](qint64 ms) {
        if (!slider->isSliderDown())
            slider->setValue(ms);
        auto clock = [](qint64 value) {
            return QString("%1:%2").arg(value / 60000).arg(value / 1000 % 60, 2, 10, QChar('0'));
        };
        time->setText(clock(ms) + " / " + clock(player->duration()));
    });
    QObject::connect(slider, &QSlider::sliderMoved, player, &QMediaPlayer::setPosition);
    QObject::connect(player, &QMediaPlayer::errorOccurred, status,
                     [status](QMediaPlayer::Error, const QString &error) { status->setText(error); });
    player->setSource(QUrl::fromLocalFile(path));
    player->play();
}
}

QDialog *Preview::show(QWidget *parent, const QString &path) {
    const QFileInfo file(path);
    if (!file.isFile())
        return nullptr;
    const auto mime = QMimeDatabase().mimeTypeForFile(file, QMimeDatabase::MatchExtension).name();
    if (auto *old = parent->findChild<QDialog *>("quickView"))
        old->close();
    QDialog *window;
    if (mime.startsWith("image/")) {
        window = new PictureViewer(parent, path);
    } else {
        window = new QDialog(parent);
        resizeForScreen(window, {760, mime.startsWith("audio/") ? 125 : 540});
        window->setWindowTitle(file.fileName() + " — " + QObject::tr("Quick View"));
        window->setWindowIcon(art("computer"));
        auto *layout = new QVBoxLayout(window);
        layout->setContentsMargins(6, 6, 6, 6);
        if (mime == "application/pdf") {
            auto *document = new QPdfDocument(window);
            if (document->load(path) == QPdfDocument::Error::None) {
                auto *pages = new QPdfView;
                pages->setPageMode(QPdfView::PageMode::MultiPage);
                pages->setZoomMode(QPdfView::ZoomMode::FitToWidth);
                pages->setDocument(document);
                layout->addWidget(pages);
            } else {
                layout->addWidget(new QLabel(QObject::tr("A preview is unavailable for this file.")));
            }
        } else if (mime.startsWith("video/") || mime.startsWith("audio/")) {
            playMedia(layout, path, mime.startsWith("video/"));
        } else {
            auto *text = new QPlainTextEdit;
            text->setReadOnly(true);
            text->setTabStopDistance(110);
            text->setLineWrapMode(QPlainTextEdit::NoWrap);
            layout->addWidget(text);
            auto *job = new QFutureWatcher<QString>(text);
            QObject::connect(job, &QFutureWatcherBase::finished, text, [job, text] {
                text->setPlainText(job->result());
                job->deleteLater();
            });
            job->setFuture(QtConcurrent::run(documentText, path));
        }
    }
    window->setObjectName("quickView");
    window->setAttribute(Qt::WA_DeleteOnClose);
    auto *shortcut = new QShortcut(Qt::Key_Space, window, [window] { window->reject(); });
    shortcut->setAutoRepeat(false);
    window->show();
    return window;
}
