#include "preview.h"
#include "skin.h"

#include <QApplication>
#include <QAudioOutput>
#include <QCheckBox>
#include <QClipboard>
#include <QBuffer>
#include <QCollator>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFontDatabase>
#include <QHeaderView>
#include <QImageReader>
#include <QJsonObject>
#include <QLabel>
#include <QMediaPlayer>
#include <QMimeDatabase>
#include <QMouseEvent>
#include <QPainter>
#include <QPdfDocument>
#include <QPdfPageNavigator>
#include <QPdfSelection>
#include <QPdfView>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QTableView>
#include <QTextBlock>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>
#include <QVideoWidget>
#include <QtConcurrentRun>
#include <algorithm>
#include <optional>

namespace {
QStringList pictureSequence(const QString &path) {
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
}

QFont readingFont(int pixels) {
    auto face = QApplication::font();
    auto families = face.families();
    families.prepend("Noto Sans");
    families.removeDuplicates();
    face.setFamilies(families);
    face.setPixelSize(pixels);
    return face;
}

void setPreviewText(QPlainTextEdit *view, const QString &text) {
    // Word wrapping repeatedly scans to the end of an unbroken token (for
    // example a data URL). Break such content at the viewport edge instead.
    static const QRegularExpression longToken(R"(\S{4096})");
    view->setWordWrapMode(text.contains(longToken) ? QTextOption::WrapAnywhere
                                                   : QTextOption::WrapAtWordBoundaryOrAnywhere);
    view->setPlainText(text);
}

QToolButton *tool(QHBoxLayout *row, const QString &icon, const QString &label, QKeySequence key,
                  std::function<void()> action) {
    auto *control = new QToolButton;
    control->setText(label);
    if (!icon.isEmpty())
        control->setIcon(art(icon));
    control->setIconSize(QSize(20, 20));
    control->setMinimumSize(40, 40);
    control->setAccessibleName(label);
    control->setToolTip(label + " (" + key.toString(QKeySequence::NativeText) + ")");
    control->setFocusPolicy(Qt::TabFocus);
    control->setStyleSheet("QToolButton:checked { border-image: none; border: 1px solid #7f9db9;"
                           " background: #dceaff; color: #003399; }"
                           "QToolButton:focus { border: 1px dotted #003399; }");
    row->addWidget(control);
    QObject::connect(control, &QToolButton::clicked, control, action);
    new QShortcut(key, control, action);
    new QShortcut(Qt::Key_Return, control, control, &QToolButton::click, Qt::WidgetShortcut);
    return control;
}

QToolButton *zoomControls(QHBoxLayout *row, std::function<void(int)> zoom, std::function<void()> actual) {
    tool(row, "zoom-out", QObject::tr("Zoom out"), Qt::CTRL | Qt::Key_Minus, [zoom] { zoom(-1); });
    auto *amount = tool(row, {}, QObject::tr("Actual size"), Qt::CTRL | Qt::Key_1, actual);
    amount->setMinimumWidth(amount->fontMetrics().horizontalAdvance("1600%") + 16);
    amount->setText("100%");
    tool(row, "zoom-in", QObject::tr("Zoom in"), Qt::CTRL | Qt::Key_Plus, [zoom] { zoom(1); });
    new QShortcut(Qt::CTRL | Qt::Key_Equal, amount, [zoom] { zoom(1); });
    return amount;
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
        layout->setContentsMargins(5, 5, 5, 3);
        layout->setSpacing(2);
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
        controls->setSpacing(2);
        row->setSpacing(2);
        tools->setSpacing(2);
        previous = tool(row, "back", tr("Previous picture"), Qt::Key_Left, [this] { step(-1); });
        counter->setAlignment(Qt::AlignCenter);
        counter->setMinimumWidth(counter->fontMetrics().horizontalAdvance("9999 / 9999"));
        row->addWidget(counter);
        next = tool(row, "forward", tr("Next picture"), Qt::Key_Right, [this] { step(1); });
        row->addStretch();
        tool(row, "rotate-left", tr("Rotate left"), Qt::CTRL | Qt::SHIFT | Qt::Key_R, [this] { rotate(-1); });
        tool(row, "rotate-right", tr("Rotate right"), Qt::CTRL | Qt::Key_R, [this] { rotate(1); });
        compress = tool(row, "image", tr("Reduce File Size"), Qt::CTRL | Qt::SHIFT | Qt::Key_S, [this] {
            Preview::compress(this, {files.at(index)});
        });
        tools->addSpacing(8);
        fitButton = tool(tools, {}, tr("Fit to window"), Qt::CTRL | Qt::Key_0, [this] {
            fit = true;
            render();
        });
        fitButton->setCheckable(true);
        amount = zoomControls(tools, [this](int steps) { zoom(steps, center()); }, [this] { setZoom(1.0, center()); });
        setMinimumSize(qMax(row->minimumSize().width(), tools->minimumSize().width()) + 10, 190);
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
        list->setFuture(QtConcurrent::run(pictureSequence, path));
        step(0);
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QDialog::resizeEvent(event);
        compress->setToolButtonStyle(width() >= 720 ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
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
        counter->setText(QString("%1 / %2").arg(index + 1).arg(files.size()));
        const bool ready = !picture->pixmap().isNull();
        amount->setText(ready ? QString::number(qMax(1, qRound(scale * 100))) + "%" : QString());
        fitButton->setChecked(ready && fit);
        for (auto *control : findChildren<QToolButton *>(Qt::FindDirectChildrenOnly))
            control->setEnabled(control == previous || control == next ? !listed || files.size() > 1 : ready);
    }

    void step(int delta) {
        if (delta && !listed) {
            queuedSteps += delta;
            return;
        }
        index = (index + delta + files.size()) % files.size();
        const QString path = files.at(index);
        fit = true;
        scale = 1;
        picture->turns = 0;
        wheelDelta = 0;
        picture->setText(tr("Loading…"));
        picture->setAccessibleName(QFileInfo(path).fileName());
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
    QToolButton *amount;
    QToolButton *fitButton;
    QToolButton *previous;
    QToolButton *next;
    QToolButton *compress;
    QBoxLayout *controls = new QBoxLayout(QBoxLayout::LeftToRight);
    QHBoxLayout *row = new QHBoxLayout;
    QHBoxLayout *tools = new QHBoxLayout;
};

class ReadingPane final : public QPlainTextEdit {
public:
    explicit ReadingPane(const QString &mime) {
        setReadOnly(true);
        setUndoRedoEnabled(false);
        setPlaceholderText(tr("Loading…"));
        document()->setDocumentMargin(18);
        auto colors = palette();
        colors.setColor(QPalette::Window, colors.color(QPalette::Base));
        colors.setColor(QPalette::PlaceholderText, QColor("#40556e"));
        setPalette(colors);
        setFont(readingFont(16));
        if (mime.startsWith("text/x-") || mime.endsWith("json") || mime.endsWith("xml") ||
            mime == "text/html" || mime == "text/css" || mime == "text/javascript")
            setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    }

    void display(const Preview::Document &content) {
        setPreviewText(this, content.text);
        if (content.headings.isEmpty())
            return;
        QTextCharFormat heading;
        heading.setFontWeight(QFont::Bold);
        heading.setForeground(QColor("#003399"));
        heading.setProperty(QTextFormat::FontSizeAdjustment, 1);
        QTextCursor cursor(document());
        cursor.beginEditBlock();
        for (int offset : content.headings) {
            if (offset >= document()->characterCount())
                break;
            cursor.setPosition(offset);
            cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            cursor.mergeCharFormat(heading);
        }
        cursor.endEditBlock();
        verticalScrollBar()->setValue(0);
    }

    void reflow(int pixels, bool wrap) {
        const auto first = cursorForPosition(QPoint(0, 0));
        auto face = font();
        face.setPixelSize(pixels);
        setFont(face);
        setTabStopDistance(QFontMetricsF(face).horizontalAdvance(' ') * 4);
        setLineWrapMode(wrap ? WidgetWidth : NoWrap);
        updateMargins();
        // A paragraph can occupy many visual lines after zooming.
        const auto block = first.block();
        blockBoundingRect(block);
        const auto line = block.layout()->lineForTextPosition(first.positionInBlock());
        if (line.isValid())
            verticalScrollBar()->setValue(block.firstLineNumber() + line.lineNumber());
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QPlainTextEdit::resizeEvent(event);
        updateMargins();
    }

private:
    void updateMargins() {
        const int side = lineWrapMode() == NoWrap ? 0 : qMax(0, (width() - font().pixelSize() * 44) / 2);
        if (viewportMargins().left() != side)
            setViewportMargins(side, 0, side, 0);
    }
};

class SheetModel final : public QAbstractTableModel {
public:
    using QAbstractTableModel::QAbstractTableModel;

    void showSheet(const Preview::Sheet &value) {
        beginResetModel();
        sheet = value;
        endResetModel();
    }

    int rowCount(const QModelIndex &parent) const override { return parent.isValid() ? 0 : sheet.rows.size(); }
    int columnCount(const QModelIndex &parent) const override { return parent.isValid() ? 0 : sheet.columns; }

    QVariant data(const QModelIndex &index, int role) const override {
        if (!index.isValid() || (role != Qt::DisplayRole && role != Qt::ToolTipRole))
            return {};
        const auto value = sheet.rows.at(index.row()).cells.value(index.column());
        if (role == Qt::DisplayRole)
            return value;
        return QString("<span>%1</span>").arg(value.left(256).toHtmlEscaped());
    }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override {
        if (role != Qt::DisplayRole)
            return {};
        if (orientation == Qt::Vertical)
            return sheet.rows.at(section).number;
        QString label;
        do {
            label.prepend(QChar('A' + section % 26));
            section = section / 26 - 1;
        } while (section >= 0);
        return label;
    }

    QString copyRange(const QItemSelectionRange &range) const {
        // Limit empty padding for a sparse multi-column selection.
        if (qint64(range.height()) * range.width() > 1024 * 1024)
            return {};
        QString text = QStringLiteral("");
        for (int r = range.top(); r <= range.bottom(); ++r) {
            const auto &cells = sheet.rows.at(r).cells;
            if (r != range.top())
                text += '\n';
            for (int c = range.left(); c <= range.right(); ++c) {
                if (c != range.left())
                    text += '\t';
                text += cells.value(c);
            }
        }
        return text;
    }

private:
    Preview::Sheet sheet;
};

class DocumentViewer final : public QDialog {
public:
    DocumentViewer(QWidget *parent, const QString &path, const QString &mime) : QDialog(parent) {
        resizeForScreen(this, {860, 680});
        setMinimumSize(300, 180);
        layout->setContentsMargins(5, 5, 5, 3);
        layout->setSpacing(2);
        bar->setSpacing(2);
        layout->addLayout(bar);
        if (mime == "application/pdf") {
            auto *document = new QPdfDocument(this);
            if (document->load(path) != QPdfDocument::Error::None || !document->pageCount()) {
                message(tr("A preview is unavailable for this file."));
                return;
            }
            showPdf(document);
        } else {
            text = new ReadingPane(mime);
            wrap = new QCheckBox(tr("Wrap lines"));
            wrap->setChecked(true);
            wrap->setMinimumHeight(40);
            wrap->setShortcut(Qt::ALT | Qt::Key_Z);
            wrap->setToolTip(wrap->text() + " (Alt+Z)");
            new QShortcut(Qt::Key_Return, wrap, wrap, &QCheckBox::click, Qt::WidgetShortcut);
            bar->addSpacing(8);
            bar->addWidget(wrap);
            bar->addStretch();
            connect(wrap, &QCheckBox::toggled, this, [this] { applyFont(); });
            content = text;
            auto *job = new QFutureWatcher<Preview::Document>(this);
            connect(job, &QFutureWatcherBase::finished, this, [this, job] {
                job->deleteLater();
                if (!isVisible())
                    return;
                const auto result = job->future().takeResult();
                if (!result.error.isEmpty())
                    return message(result.error);
                if (!result.sheets.isEmpty())
                    showSheets(result.sheets);
                else if (result.text.isEmpty())
                    return message(tr("This file is empty."));
                else
                    text->display(result);
                if (result.truncated) {
                    auto *notice = new QLabel(tr("Preview truncated."));
                    notice->setAlignment(Qt::AlignCenter);
                    layout->insertWidget(1, notice);
                }
            });
            job->setFuture(QtConcurrent::run(Preview::readDocument, path));
        }
        layout->insertWidget(0, content, 1);
        content->setAccessibleName(QFileInfo(path).fileName());
        content->setFocus();
        content->viewport()->installEventFilter(this);
        amount = zoomControls(bar, [this](int steps) { zoom(steps); }, [this] { setZoom(100); });
        if (!pages) {
            new QShortcut(Qt::CTRL | Qt::Key_0, this, [this] { setZoom(100); });
            applyFont();
        }
    }

protected:
    bool eventFilter(QObject *object, QEvent *event) override {
        if (content && object == content->viewport()) {
            if (pages && event->type() == QEvent::Resize)
                updateScale();
            if (event->type() == QEvent::Wheel) {
                const auto *wheel = static_cast<QWheelEvent *>(event);
                if (wheel->modifiers() & Qt::ControlModifier) {
                    wheelDelta += wheel->angleDelta().y();
                    if (const int steps = wheelDelta / 120)
                        zoom(steps);
                    wheelDelta %= 120;
                    return true;
                }
            }
        }
        return QDialog::eventFilter(object, event);
    }

private:
    void message(const QString &value) {
        if (text) {
            text->setPlaceholderText(value);
            text->setAccessibleDescription(value);
            for (int i = 0; i < bar->count(); ++i)
                if (auto *widget = bar->itemAt(i)->widget())
                    widget->hide();
            return;
        }
        auto *label = new QLabel;
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        label->setAlignment(Qt::AlignCenter);
        label->setText(value);
        layout->insertWidget(0, label, 1);
    }

    void showSheets(const QList<Preview::Sheet> &sheets) {
        const bool focusSheet = !focusWidget() || focusWidget() == text || focusWidget() == wrap;
        auto *selector = new QComboBox(this);
        selector->setAccessibleName(tr("Worksheet"));
        selector->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        selector->setMinimumContentsLength(5);
        selector->setMinimumHeight(28);
        for (const auto &sheet : sheets)
            selector->addItem(sheet.name);
        selector->setMaximumWidth(240);
        bar->insertWidget(1, selector, 1);
        selector->setVisible(sheets.size() > 1);
        delete wrap;
        wrap = nullptr;
        table = new QTableView;
        table->setAccessibleName(text->accessibleName());
        table->setAlternatingRowColors(true);
        table->setStyleSheet("QTableView { gridline-color: #c8d6e6; alternate-background-color: #f2f7ff; }"
                             "QTableView::item { padding: 0 6px; }");
        table->setSelectionMode(QAbstractItemView::ContiguousSelection);
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
        table->setWordWrap(false);
        table->horizontalHeader()->setResizeContentsPrecision(60);
        auto *model = new SheetModel(table);
        table->setModel(model);
        auto select = [this, model, sheets](int index) {
            model->showSheet(sheets.at(index));
            table->scrollToTop();
            applyFont();
        };
        connect(selector, &QComboBox::currentIndexChanged, this, select);
        new QShortcut(QKeySequence::Copy, table, [this, model] {
            const auto ranges = table->selectionModel()->selection();
            if (ranges.isEmpty())
                return;
            const auto text = model->copyRange(ranges.first());
            if (text.isNull())
                QToolTip::showText(table->mapToGlobal(table->rect().center()), tr("Select fewer cells to copy."), table);
            else
                QApplication::clipboard()->setText(text);
        }, Qt::WidgetShortcut);
        cell = new QPlainTextEdit(this);
        cell->setReadOnly(true);
        cell->setAccessibleName(tr("Cell contents"));
        cell->hide();
        connect(table->selectionModel(), &QItemSelectionModel::currentChanged, this, &DocumentViewer::updateCell);
        connect(table->horizontalHeader(), &QHeaderView::sectionResized, this, [this](int column) {
            if (column == table->currentIndex().column())
                updateCell();
        });
        text->viewport()->removeEventFilter(this);
        content = table;
        delete text;
        text = nullptr;
        content->viewport()->installEventFilter(this);
        layout->insertWidget(0, table, 1);
        layout->insertWidget(1, cell);
        select(0);
        table->show();
        if (focusSheet)
            table->setFocus();
    }

    void updateCell() {
        const auto current = table->currentIndex();
        const auto value = current.data().toString();
        if (!current.isValid() || (!value.contains('\n') &&
            table->fontMetrics().horizontalAdvance(value) + 20 <= table->columnWidth(current.column()))) {
            cell->hide();
            return;
        }
        setPreviewText(cell, value);
        cell->show();
    }

    void showPdf(QPdfDocument *document) {
        pages = new QPdfView;
        pages->setPageMode(QPdfView::PageMode::MultiPage);
        pages->setZoomMode(QPdfView::ZoomMode::FitToWidth);
        pages->setPageSpacing(12);
        pages->setDocument(document);
        content = pages;
        auto *counter = new QLabel;
        auto update = [this, counter, document](int page) {
            counter->setText(QString("%1 / %2").arg(page + 1).arg(document->pageCount()));
            updateScale();
        };
        connect(pages->pageNavigator(), &QPdfPageNavigator::currentPageChanged, this, update);
        bar->addSpacing(8);
        bar->addWidget(counter);
        bar->addStretch();
        fitWidth = tool(bar, {}, tr("Fit width"), Qt::CTRL | Qt::Key_0, [this] { setZoom(0); });
        fitWidth->setCheckable(true);
        update(0);
    }

    void updateScale() {
        if (!amount)
            return;
        if (pages) {
            const bool fit = pages->zoomMode() == QPdfView::ZoomMode::FitToWidth;
            fitWidth->setChecked(fit);
            if (fit) {
                const int page = pages->pageNavigator()->currentPage();
                const auto width = pages->document()->pagePointSize(page).width() * logicalDpiX() / 72.0;
                const int fitted = pages->viewport()->rect().marginsRemoved(pages->documentMargins()).width();
                if (width > 0)
                    percent = qMax(1, qRound(100 * fitted / width));
            }
        }
        amount->setText(QString::number(percent) + "%");
    }

    void applyFont() {
        const int pixels = qRound(qMax(16, fontInfo().pixelSize()) * percent / 100.0);
        if (text) {
            text->reflow(pixels, wrap->isChecked());
            return;
        }
        const auto face = readingFont(pixels);
        table->setFont(face);
        cell->setFont(face);
        cell->setFixedHeight(qMin(height() / 3, table->fontMetrics().height() * 3 + 12));
        table->verticalHeader()->setDefaultSectionSize(table->fontMetrics().height() + 12);
        table->horizontalHeader()->setDefaultSectionSize(8 * pixels);
        for (int i = 0; i < qMin(32, table->model()->columnCount()); ++i) {
            table->resizeColumnToContents(i);
            table->setColumnWidth(i, qBound(6 * pixels, table->columnWidth(i) + 12, 24 * pixels));
        }
        updateCell();
    }

    void zoom(int steps) {
        static constexpr int levels[] = {10, 15, 20, 25, 33, 50, 67, 75, 90, 100, 110, 125, 150, 175, 200, 250, 300};
        const auto first = std::begin(levels);
        const auto last = std::end(levels);
        const auto next = steps > 0 ? std::upper_bound(first, last, percent) - first + steps - 1
                                    : std::lower_bound(first, last, percent) - first + steps;
        const int value = levels[std::clamp<std::ptrdiff_t>(next, 0, last - first - 1)];
        if ((steps > 0 && value > percent) || (steps < 0 && value < percent))
            setZoom(pages ? value : qMax(value, 75));
    }

    void setZoom(int value) {
        percent = value;
        if (pages) {
            auto *vertical = pages->verticalScrollBar();
            const double fraction = double(vertical->value()) / qMax(1, vertical->maximum());
            if (value) {
                pages->setZoomFactor(value / 100.0);
                pages->setZoomMode(QPdfView::ZoomMode::Custom);
            } else {
                pages->setZoomMode(QPdfView::ZoomMode::FitToWidth);
            }
            vertical->setValue(qRound(vertical->maximum() * fraction));
        } else {
            applyFont();
        }
        updateScale();
    }

    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *bar = new QHBoxLayout;
    QAbstractScrollArea *content = nullptr;
    ReadingPane *text = nullptr;
    QCheckBox *wrap = nullptr;
    QTableView *table = nullptr;
    QPlainTextEdit *cell = nullptr;
    QPdfView *pages = nullptr;
    QToolButton *amount = nullptr;
    QToolButton *fitWidth = nullptr;
    int percent = 100;
    int wheelDelta = 0;
};

QString mediaTime(qint64 milliseconds) {
    const auto seconds = milliseconds / 1000;
    return QString("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QChar('0'));
}

void playMedia(QDialog *window, const QString &path, bool video) {
    resizeForScreen(window, video ? QSize(820, 520) : QSize(520, 64));
    auto *layout = new QVBoxLayout(window);
    layout->setContentsMargins(8, 6, 8, 6);
    auto *player = new QMediaPlayer(window);
    auto *audio = new QAudioOutput(player);
    player->setAudioOutput(audio);
    QObject::connect(window, &QDialog::finished, player, &QMediaPlayer::stop);
    if (video) {
        auto *screen = new QVideoWidget;
        screen->setAccessibleName(QFileInfo(path).fileName());
        layout->addWidget(screen, 1);
        player->setVideoOutput(screen);
    }
    auto *status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    status->hide();
    layout->addWidget(status);
    auto *row = new QHBoxLayout;
    layout->addLayout(row);
    auto *toggle = new QPushButton(QObject::tr("Play"));
    toggle->setAutoDefault(false);
    toggle->setMinimumHeight(32);
    toggle->setIcon(art("play"));
    row->addWidget(toggle);
    auto *slider = new QSlider(Qt::Horizontal);
    slider->setAccessibleName(QObject::tr("Playback position"));
    slider->setSingleStep(1000);
    slider->setPageStep(10000);
    slider->setMinimumHeight(32);
    slider->setEnabled(false);
    row->addWidget(slider, 1);
    auto *time = new QLabel("0:00 / 0:00");
    time->setFont(readingFont(qMax(14, window->fontInfo().pixelSize())));
    time->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    row->addWidget(time);
    QObject::connect(toggle, &QPushButton::clicked, player, [player] {
        if (player->isPlaying())
            player->pause();
        else
            player->play();
    });
    QObject::connect(player, &QMediaPlayer::playingChanged, toggle, [toggle](bool playing) {
        toggle->setText(playing ? QObject::tr("Pause") : QObject::tr("Play"));
        toggle->setIcon(playing ? QIcon() : art("play"));
    });
    QObject::connect(player, &QMediaPlayer::seekableChanged, slider, &QWidget::setEnabled);
    QObject::connect(player, &QMediaPlayer::durationChanged, slider, [slider, time](qint64 ms) {
        const QSignalBlocker block(slider);
        slider->setRange(0, ms);
        const auto duration = mediaTime(ms);
        time->setMinimumWidth(time->fontMetrics().horizontalAdvance(duration + " / " + duration));
        time->setText(mediaTime(slider->value()) + " / " + duration);
    });
    QObject::connect(player, &QMediaPlayer::positionChanged, slider, [slider, time, player](qint64 ms) {
        if (slider->isSliderDown())
            return;
        const QSignalBlocker block(slider);
        slider->setValue(ms);
        time->setText(mediaTime(ms) + " / " + mediaTime(player->duration()));
    });
    QObject::connect(slider, &QSlider::valueChanged, player, [player, time](int ms) {
        time->setText(mediaTime(ms) + " / " + mediaTime(player->duration()));
        player->setPosition(ms);
    });
    QObject::connect(player, &QMediaPlayer::errorOccurred, status, [status, toggle, slider](QMediaPlayer::Error, const QString &error) {
        status->setText(error);
        status->show();
        toggle->setEnabled(false);
        slider->setEnabled(false);
    });
    player->setSource(QUrl::fromLocalFile(path));
    player->play();
}
}

QJsonObject Preview::read(const QString &path, const QJsonObject &args) {
    const QFileInfo file(path);
    if (!file.isFile() || !file.isReadable()) return {{"error", "invalid"}};
    const auto mime = QMimeDatabase().mimeTypeForFile(file, QMimeDatabase::MatchExtension).name();
    if (args.contains("step")) {
        if (!mime.startsWith("image/")) return {{"error", "invalid"}};
        const auto files = pictureSequence(file.absoluteFilePath());
        auto options = args;
        const auto step = options.take("step").toInteger() % files.size();
        const auto index = (files.indexOf(file.absoluteFilePath()) + files.size() + step) % files.size();
        auto target = Preview::read(files.at(index), options);
        target.insert("path", files.at(index));
        target.insert("index", index);
        target.insert("count", files.size());
        return target;
    }
    const int limit = args.value("maxEdge").toInt(768);
    const int rotation = args.value("rotation").toInt();
    if (limit < 1 || limit > 2048 || rotation % 90 != 0) return {{"error", "invalid"}};
    QJsonObject result{{"mime", mime}, {"size", file.size()}};
    QImage image;
    if (mime == "application/pdf") {
        QPdfDocument document(nullptr);
        if (document.load(path) != QPdfDocument::Error::None) return {{"error", "unavailable"}};
        const int page = args.value("page").toInt(1);
        if (page < 1 || page > document.pageCount()) return {{"error", "invalid"}};
        result.insert("pages", document.pageCount());
        result.insert("page", page);
        result.insert("text", document.getAllText(page - 1).text());
        const auto size = document.pagePointSize(page - 1).scaled(limit, limit, Qt::KeepAspectRatio);
        image = document.render(page - 1, size.toSize());
    } else if (mime.startsWith("image/")) {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        const auto size = reader.size();
        if (size.isValid() && qMax(size.width(), size.height()) > limit)
            reader.setScaledSize(size.scaled(limit, limit, Qt::KeepAspectRatio));
        image = reader.read();
    } else if (mime.startsWith("video/") || mime.startsWith("audio/")) {
        // A caller can seek or continue reading without a display or audio device.
        QFile input(path);
        const auto offset = args.value("offset").toInteger();
        if (offset < 0 || offset > file.size() || !input.open(QIODevice::ReadOnly) || !input.seek(offset))
            return {{"error", "invalid"}};
        const auto chunk = input.read(256 * 1024);
        if (input.error() != QFile::NoError) return {{"error", "failed"}};
        result.insert("base64", QString::fromLatin1(chunk.toBase64()));
        result.insert("nextOffset", input.pos());
        result.insert("eof", input.atEnd());
        return result;
    } else {
        result.insert("text", documentText(path));
        return result;
    }
    if (image.isNull()) return {{"error", "unavailable"}};
    if (rotation) image = image.transformed(QTransform().rotate(rotation % 360));
    QBuffer buffer;
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) return {{"error", "failed"}};
    result.insert("pngBase64", QString::fromLatin1(buffer.data().toBase64()));
    result.insert("width", image.width());
    result.insert("height", image.height());
    return result;
}

QDialog *Preview::show(QWidget *parent, const QString &path) {
    const QFileInfo file(path);
    if (!file.isFile())
        return nullptr;
    const auto mime = QMimeDatabase().mimeTypeForFile(file, QMimeDatabase::MatchExtension).name();
    if (parent) {
        for (auto *old : parent->findChildren<QDialog *>("quickView", Qt::FindDirectChildrenOnly))
            old->close();
    }
    QDialog *window;
    if (mime.startsWith("image/")) {
        window = new PictureViewer(parent, path);
    } else {
        if (mime.startsWith("video/") || mime.startsWith("audio/")) {
            window = new QDialog(parent);
            playMedia(window, path, mime.startsWith("video/"));
        } else {
            window = new DocumentViewer(parent, path, mime);
        }
        window->setWindowTitle(file.fileName() + " — " + QObject::tr("Quick View"));
        window->setWindowIcon(art("computer"));
    }
    window->setObjectName("quickView");
    window->setAttribute(Qt::WA_DeleteOnClose);
    auto *shortcut = new QShortcut(Qt::Key_Space, window, [window] { window->reject(); });
    shortcut->setAutoRepeat(false);
    window->show();
    return window;
}
