#include "skin.h"
#include "k1.h"

#include <QAccessibleWidget>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QLineEdit>
#include <QPainter>
#include <QPixmapCache>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QTextLayout>
#include <QTimer>
#include <QtConcurrentRun>

void applySkin() {
    // Plain QWidget windows default to AT-SPI "filler". Let clients such as
    // Cua match each window to its controls by role and current title.
    QAccessible::installFactory([](const QString &className, QObject *object) -> QAccessibleInterface * {
        if (className != QStringLiteral("QWidget"))
            return nullptr;
        auto *widget = qobject_cast<QWidget *>(object);
        if (!widget || widget->parentWidget() || widget->windowType() != Qt::Window)
            return nullptr;
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
        return new QAccessibleWidgetV2(widget, QAccessible::Window);
#else
        return new QAccessibleWidget(widget, QAccessible::Window);
#endif
    });
    K1::install();
}

void resizeForScreen(QWidget *window, QSize preferred) {
    // Wayland can report the full output. Hyprland centers the client below
    // its external caption, with the taskbar reserving up to 45 logical pixels.
    const auto *screen = window->parentWidget() ? window->parentWidget()->screen() : window->screen();
    const auto space = screen->availableSize() - QSize(24, 114);
    window->resize(preferred.boundedTo(space));
}

QWidget *scrollPage(QWidget *content) {
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setBackgroundRole(QPalette::Base);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    return scroll;
}

QIcon art(const QString &name) {
    if (name == "age")
        return art("lock");
    static QHash<QString, QIcon> icons;
    if (!icons.contains(name)) {
        QIcon icon(":/art/" + name + ".png");
        const auto small = ":/art/" + name + "-sm.png";
        if (QFile::exists(small))
            icon.addFile(small, {16, 16});
        icons.insert(name, icon);
    }
    const auto icon = icons.value(name);
    if (name == "cryptomator")
        return QIcon::fromTheme("org.cryptomator.Cryptomator", icon);
    if (name == "veracrypt")
        return QIcon::fromTheme("veracrypt", icon);
    return icon;
}

QIcon fileIcon(const Entry &entry) {
    auto icon = art(entry.icon);
    if (!entry.file.isSymLink())
        return icon;

    QIcon link;
    for (int size : {16, 32, 48, 96}) {
        auto pixmap = icon.pixmap(size);
        QPainter painter(&pixmap);
        const int side = qBound(7, size / 3, 24);
        QRect rect(0, pixmap.height() - side, side, side);
        painter.drawPixmap(rect, art("shortcut").pixmap(side));
        painter.end();
        link.addPixmap(pixmap);
    }
    return link;
}

QImage readImage(const QString &file, QSize size) {
    if (size.isEmpty() || !QFileInfo(file).isFile())
        return {};
    QImageReader reader(file);
    reader.setAutoTransform(true);
    if (!reader.canRead() || !reader.size().isValid())
        return {};
    reader.setScaledSize(reader.size().scaled(size, Qt::KeepAspectRatio));
    return reader.read();
}

IconView::IconView(Catalog *catalog) : catalog(catalog) {
    setObjectName("icons");
    setModel(catalog);
    setViewMode(QListView::IconMode);
    setResizeMode(QListView::Adjust);
    setMovement(QListView::Static);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setEditTriggers(QAbstractItemView::EditKeyPressed | QAbstractItemView::SelectedClicked);
    setVerticalScrollMode(ScrollPerPixel);
    setHorizontalScrollMode(ScrollPerPixel);
    setItemDelegate(new FileDelegate(this));
    setFrameShape(QFrame::NoFrame);
    setUniformItemSizes(true);
    setMouseTracking(true);
}

void IconView::configure(View value, bool groups) {
    mode = value;
    grouped = groups && mode == View::Tiles;
    setMovement(grouped ? QListView::Free : QListView::Static);
    setDragEnabled(!grouped);
    viewport()->setAcceptDrops(true);
    setWrapping(mode != View::Filmstrip);
    setFlow(mode == View::List ? TopToBottom : LeftToRight);
    doItemsLayout();
}

void IconView::selectAll() {
    // QListView's default also selects the four hidden detail columns.
    // Use the same column as mouse and keyboard selection.
    if (catalog->rowCount()) {
        const QItemSelection all(catalog->index(0, Catalog::Name), catalog->index(catalog->rowCount() - 1, Catalog::Name));
        selectionModel()->select(all, QItemSelectionModel::ClearAndSelect);
    }
}

void IconView::resizeEvent(QResizeEvent *event) {
    QListView::resizeEvent(event);
    fitGrid();
}

int IconView::tileImageHeight() const {
    // The viewport can change when the scrollbar appears. Keep the
    // artwork size stable at that boundary, especially in split panes.
    return maximumViewportSize().width() < 496 ? K1::touch + K1::gap : K1::thumb;
}

bool IconView::horizontalTiles() const {
    // Four stacked panes can be shorter than a single portrait tile.
    // Keep the name and metadata beside the artwork in this case.
    return mode == View::Tiles && (grouped || maximumViewportSize().height() < K1::thumb + K1::item + K1::group);
}

void IconView::fitGrid() {
    const int line = qMax(16, fontMetrics().height());
    // In left-to-right flow QListView reserves room for a vertical scrollbar
    // before deciding how many cells fit, even if the final row fits onscreen.
    const int gutter = style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, this);
    const int available = grouped ? viewport()->width() - K1::group
                        : mode == View::List ? viewport()->width() : maximumViewportSize().width() - gutter;
    const int width = qMax(1, available - 1);
    const auto column = [width](int ideal) {
        return width / qMax(1, width / ideal);
    };
    QSize grid;
    switch (mode) {
    case View::Tiles: {
        if (horizontalTiles()) {
            int height = qMax(K1::item, line * (grouped ? 3 : 2) + K1::inset);
            grid = {column(220), (height + 3) / 4 * 4};
            break;
        }
        auto caption = font();
        caption.setPixelSize(K1::caption);
        const int image = tileImageHeight();
        const int cell = image < K1::thumb ? 128 : 156;
        // Allow two lines for a name and a third for file metadata.
        const int height = image + 3 * QFontMetrics(caption).height() + K1::pad;
        grid = {column(cell), (height + 3) / 4 * 4};
        break;
    }
    case View::Icons: grid = {column(100), 52 + line * 2}; break;
    case View::Thumbnails: grid = {column(185), K1::thumb + 42 + line * 2}; break;
    case View::Filmstrip: {
        const int row = qBound(36, height() - gutter, 116 + line * 2);
        grid = {qMin(132, row + 20), row};
        break;
    }
    case View::List: grid = {width, qMax(K1::item, line * 2 + K1::inset)}; break;
    case View::Details: return;
    }
    if (grid != gridSize()) {
        setGridSize(grid);
        setIconSize(grid);
    }
}

void IconView::doItemsLayout() {
    fitGrid();
    QListView::doItemsLayout();
    headings.clear();
    contentHeight = 0;
    if (!grouped || !gridSize().isValid())
        return;
    int top = 0;
    int left = 8;
    QString previous;
    for (int row = 0; row < catalog->rowCount(); ++row) {
        const auto &entry = catalog->at(row);
        if (entry.group != previous || left + gridSize().width() > viewport()->width()) {
            if (left > 8)
                top += gridSize().height();
            left = 8;
            if (entry.group != previous) {
                headings.append({top, entry.group});
                top += K1::navHeight;
                previous = entry.group;
            }
        }
        setPositionForIndex({left, top}, catalog->index(row, 0));
        left += gridSize().width();
    }
    if (catalog->rowCount())
        contentHeight = top + gridSize().height();
    updateGeometries();
}

void IconView::updateGeometries() {
    QListView::updateGeometries();
    if (grouped)
        verticalScrollBar()->setRange(0, qMax(0, contentHeight - viewport()->height()));
}

void IconView::paintEvent(QPaintEvent *event) {
    QListView::paintEvent(event);
    if (!grouped)
        return;
    QPainter p(viewport());
    auto heading = font();
    heading.setWeight(QFont::DemiBold);
    heading.setPixelSize(K1::body);
    p.setFont(heading);
    for (const auto &[y, label] : std::as_const(headings)) {
        const int top = y - verticalOffset();
        p.setPen(QColor(K1::link));
        const QRect area(K1::pad, top, viewport()->width() - 2 * K1::pad, K1::navHeight);
        p.drawText(area, Qt::AlignVCenter, p.fontMetrics().elidedText(label, Qt::ElideRight, area.width()));
        p.fillRect(area.left(), area.bottom(), area.width(), 1, QColor(K1::line));
    }
}

QPixmap FileDelegate::thumbnail(const Entry &entry) const {
    const auto path = entry.path();
    const auto scale = view->devicePixelRatioF();
    const QString key = path + ":" + QString::number(scale) + ":" + QString::number(entry.size) + ":"
                      + QString::number(entry.file.lastModified().toMSecsSinceEpoch());
    QPixmap pix;
    // Only launch work from a visible paint. Completion requests another paint,
    // so fast scrolling never builds a queue of off-screen images.
    if (QPixmapCache::find(key, &pix) || loading.contains(key) || loading.size() >= 3)
        return pix;
    loading.insert(key);
    auto *job = new QFutureWatcher<QImage>(view);
    connect(job, &QFutureWatcher<QImage>::finished, this, [this, job, key, scale] {
        loading.remove(key);
        auto image = job->future().takeResult();
        image.setDevicePixelRatio(scale);
        QPixmapCache::insert(key, image.isNull() ? art("image").pixmap(48) : QPixmap::fromImage(image));
        view->viewport()->update();
        job->deleteLater();
    });
    job->setFuture(QtConcurrent::run(readImage, path, QSize(205, 116) * scale));
    return {};
}

// Wrap at word boundaries when possible, and preserve the extension when the
// second line also needs elision. QTextLayout keeps grapheme clusters intact.
static QStringList nameLines(const QString &name, const QFont &font, int width) {
    const QFontMetrics metrics(font);
    if (metrics.horizontalAdvance(name) <= width)
        return {name};
    QTextLayout layout(name, font);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    layout.beginLayout();
    auto first = layout.createLine();
    first.setLineWidth(width);
    layout.endLayout();
    int split = first.textLength();
    const int dot = name.lastIndexOf('.');
    if (dot > 0 && split >= dot && name.size() - dot < 10) {
        const int lastWord = qMax(name.lastIndexOf('-', dot), name.lastIndexOf(' ', dot));
        split = lastWord > 0 ? lastWord + 1 : dot;
    }
    return {name.left(split), metrics.elidedText(name.mid(split), Qt::ElideMiddle, width)};
}

void FileDelegate::paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const {
    const auto &entry = static_cast<const Catalog *>(index.model())->at(index.row());
    const bool selected = option.state.testFlag(QStyle::State_Selected);
    const bool focused = option.state.testFlag(QStyle::State_HasFocus);
    const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
    const bool tile = view->mode == View::Tiles;
    const bool list = view->mode == View::List || view->horizontalTiles();
    const bool preview = view->mode == View::Thumbnails || view->mode == View::Filmstrip;
    const bool picture = (tile || list || preview) && entry.icon == "image";
    auto font = option.font;
    if (tile && !list)
        font.setPixelSize(K1::caption);
    const QFontMetrics metrics(font);
    const int line = metrics.height();
    const auto rect = option.rect;
    const auto surface = list ? rect.adjusted(0, 0, 0, -1) : rect.adjusted(4, 4, -4, -4);

    p->save();
    p->setClipRect(rect, Qt::IntersectClip);
    p->setFont(font);
    if (list)
        p->fillRect(rect.left(), rect.bottom(), rect.width(), 1, QColor(K1::rule));
    if (selected || hovered) {
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(Qt::NoPen);
        p->setBrush(QColor(selected ? K1::mark : K1::hover));
        const int radius = list ? 0 : K1::radius;
        p->drawRoundedRect(surface, radius, radius);
        p->setRenderHint(QPainter::Antialiasing, false);
        if (selected)
            p->fillRect(surface.left(), surface.top(), K1::stripe, surface.height(), QColor(K1::accent));
    }
    if (focused) {
        p->setPen(QPen(QColor(K1::focus), 1, Qt::DotLine));
        p->setBrush(Qt::NoBrush);
        p->drawRect(surface.adjusted(4, 1, -2, -2));
    }

    const bool compact = preview && rect.height() < 100;
    const int iconSize = list ? K1::navHeight : tile ? view->tileImageHeight() - K1::gap
                         : preview ? K1::thumb - K1::gap : K1::buttonHeight;
    const int imageHeight = compact ? rect.height() - 10 : preview ? rect.height() - 2 * line - 18
                          : tile ? view->tileImageHeight() : K1::buttonHeight;
    const int iconWidth = list && picture ? qMin(K1::thumb, rect.width() / 3) : iconSize;
    const QPoint center = list ? QPoint(rect.left() + iconWidth / 2 + K1::gap, rect.center().y())
                               : QPoint(rect.center().x(), rect.top() + (compact ? K1::tight : K1::gap) + imageHeight / 2);
    QPixmap icon;
    if (picture)
        icon = thumbnail(entry);
    if (icon.isNull())
        icon = fileIcon(entry).pixmap({iconSize, iconSize}, view->devicePixelRatioF());
    QSize size = icon.deviceIndependentSize().toSize();
    const auto available = list ? QSize(iconWidth, rect.height() - 12) : QSize(rect.width() - K1::pad, imageHeight);
    if (picture && available.width() > 8 && available.height() > 8) {
        QRect frame(QPoint(), available.boundedTo({205, 116}));
        frame.moveCenter(center);
        p->fillRect(frame, QColor(selected ? K1::blue : K1::railBorder));
        p->fillRect(frame.adjusted(1, 1, -1, -1), QColor(K1::paper));
        size.scale(frame.width() - 6, frame.height() - 6, Qt::KeepAspectRatio);
    } else if (size.height() > available.height() || size.width() > available.width()) {
        size.scale(available.expandedTo({1, 1}), Qt::KeepAspectRatio);
    }
    QRect image(QPoint(), size);
    image.moveCenter(center);
    p->setRenderHint(QPainter::SmoothPixmapTransform, true);
    p->drawPixmap(image, icon);
    if (compact) {
        p->restore();
        return;
    }

    const int left = list ? iconWidth + K1::gap + K1::inset : K1::inset;
    const int width = qMax(1, rect.width() - left - (list ? K1::gap : K1::inset));
    auto lines = list ? QStringList{metrics.elidedText(entry.name, Qt::ElideMiddle, width)}
                      : nameLines(entry.name, font, width);
    auto caption = font;
    caption.setPixelSize(K1::caption);
    const QFontMetrics small(caption);
    QString info;
    const bool meter = (list || tile) && entry.disk() && entry.free >= 0 && entry.size > 0;
    if ((list || tile) && entry.disk()) {
        lines = {metrics.elidedText(entry.name, Qt::ElideMiddle, width)};
        info = meter ? tr("%1 free of %2").arg(prettySize(entry.free), prettySize(entry.size))
                     : entry.type + " · " + prettySize(entry.capacity);
        if (meter && small.horizontalAdvance(info) > width)
            info = tr("Free Space: %1").arg(prettySize(entry.free));
    } else if (list && !entry.group.isEmpty()) {
        const auto home = QDir::homePath();
        const auto path = entry.path();
        info = path == home || path.startsWith(home + "/") ? "~" + path.mid(home.size()) : path;
    } else if ((tile || list) && !entry.file.isDir()) {
        const auto size = prettySize(entry.size);
        auto type = entry.type;
        const int space = width - small.horizontalAdvance(" · " + size);
        if (small.horizontalAdvance(type) > space)
            type = entry.file.suffix().toUpper();
        info = !type.isEmpty() && small.horizontalAdvance(type) <= space ? type + " · " + size : size;
    }
    const int height = line * lines.size() + (info.isEmpty() ? 0 : small.height() + K1::tight) + (meter ? 13 : 0);
    int y = rect.top() + (list ? (rect.height() - height) / 2 : imageHeight + K1::inset);
    const int x = rect.left() + left;
    const int flags = int(Qt::AlignVCenter | (list ? Qt::AlignLeft : Qt::AlignHCenter)) | Qt::TextSingleLine;
    p->setPen(QColor(selected ? K1::selectedText : K1::text));
    for (const auto &label : std::as_const(lines)) {
        p->drawText(QRect(x, y, width, line), flags, label);
        y += line;
    }
    if (meter) {
        const double used = qBound(0.0, 1.0 - double(entry.free) / entry.size, 1.0);
        p->fillRect(x, y + 4, width, 6, QColor(K1::tools));
        p->fillRect(x, y + 4, qRound(used * width), 6, QColor(used > 0.9 ? K1::danger : K1::accent));
        y += 13;
    }
    if (!info.isEmpty()) {
        p->setFont(caption);
        p->setPen(QColor(K1::muted));
        p->drawText(QRect(x, y + K1::tight, width, small.height()), flags, small.elidedText(info, Qt::ElideMiddle, width));
    }
    p->restore();
}

void FileDelegate::updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option,
                                        const QModelIndex &index) const {
    const auto rect = option.rect;
    const auto &entry = static_cast<const Catalog *>(index.model())->at(index.row());
    const bool list = view->mode == View::List || view->horizontalTiles();
    const int icon = entry.icon == "image" ? qMin(K1::thumb, rect.width() / 3) : K1::navHeight;
    const int left = list && rect.width() >= 150 ? icon + K1::group : 0;
    const int height = qMax(K1::buttonHeight, editor->sizeHint().height());
    const int y = list ? rect.center().y() - height / 2 : rect.bottom() - height - 4;
    editor->setGeometry(rect.left() + left, y, rect.width() - left, height);
}

void NameDelegate::setEditorData(QWidget *editor, const QModelIndex &index) const {
    QStyledItemDelegate::setEditorData(editor, index);
    if (auto *line = qobject_cast<QLineEdit *>(editor)) {
        line->setAccessibleName(tr("Rename"));
        line->setAccessibleDescription(index.data(Qt::AccessibleDescriptionRole).toString());
        const auto &entry = static_cast<const Catalog *>(index.model())->at(index.row());
        const int dot = entry.name.lastIndexOf('.');
        if (!entry.file.isDir() && dot > 0 && dot + 1 < entry.name.size()) {
            // QAbstractItemView selects all text after initializing the editor.
            // Adjust that initial selection only if the user hasn't edited it.
            QTimer::singleShot(0, line, [line, dot] {
                if (!line->isModified() && line->selectedText() == line->text())
                    line->setSelection(0, dot);
            });
        }
    }
}
