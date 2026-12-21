#include "skin.h"

#include <QAccessibleWidget>
#include <QApplication>
#include <QAbstractSpinBox>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QPainter>
#include <QPixmapCache>
#include <QProgressBar>
#include <QProxyStyle>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QStyleOptionSlider>
#include <QTabBar>
#include <QTextLayout>
#include <QTimer>
#include <QtConcurrentRun>
#include <qdrawutil.h>

// Luna stores each control's normal, hot, pressed and disabled states vertically.
class LunaStyle final : public QProxyStyle {
    static int frame(State state) {
        if (!(state & State_Enabled))
            return 3;
        if (state & State_Sunken)
            return 2;
        return state & State_MouseOver ? 1 : 0;
    }

    static void progressChunks(const QStyleOptionProgressBar &bar, QPainter *painter) {
        // The Windows base style already insets the contents by three pixels.
        const auto area = bar.rect.adjusted(1, 0, -1, 0);
        if (area.isEmpty())
            return;
        const bool busy = bar.minimum == 0 && bar.maximum == 0;
        const int chunks = (area.width() + 7) / 8;
        int first = 0;
        int last = chunks;
        if (busy) {
            // Three green blocks travel across the trough during unmetered work.
            first = qMax(0, bar.progress) % (chunks + 2) - 2;
            last = qMin(chunks, first + 3);
        } else if (bar.maximum > bar.minimum) {
            const auto fraction = (double(bar.progress) - bar.minimum) / (double(bar.maximum) - bar.minimum);
            last = qCeil(chunks * qBound(0.0, fraction, 1.0));
        } else if (bar.progress < bar.minimum) {
            last = 0;
        }
        painter->save();
        painter->setClipRect(area, Qt::IntersectClip);
        const QPixmap chunk(":/art/progresschunk.png");
        const bool reverse = bar.invertedAppearance != (bar.direction == Qt::RightToLeft);
        for (int n = qMax(first, 0); n < last; ++n) {
            const int left = reverse ? area.right() - 5 - 8 * n : area.left() + 8 * n;
            painter->drawPixmap(QRect(left, area.y(), 6, area.height()), chunk, QRect(0, 0, 8, 12));
        }
        painter->restore();
    }

    void spinBox(const QStyleOptionSpinBox &spin, QPainter *painter, const QWidget *widget) const {
        if (spin.subControls & SC_SpinBoxFrame) {
            painter->fillRect(spin.rect, QColor("#7f9db9"));
            painter->fillRect(spin.rect.adjusted(1, 1, -1, -1), spin.palette.base());
        }
        for (auto sub : {SC_SpinBoxUp, SC_SpinBoxDown}) {
            if (!(spin.subControls & sub))
                continue;
            const bool up = sub == SC_SpinBoxUp;
            const auto step = up ? QAbstractSpinBox::StepUpEnabled : QAbstractSpinBox::StepDownEnabled;
            int index = spin.activeSubControls & sub ? frame(spin.state) : 0;
            if (!(spin.state & State_Enabled) || !(spin.stepEnabled & step))
                index = 3;
            const QString direction = up ? "up" : "down";
            const auto button = subControlRect(CC_SpinBox, &spin, sub, widget);
            const QPixmap background(":/art/spinbuttonbackground" + direction + ".png");
            painter->drawPixmap(button, background, QRect(0, index * 16, 15, 16));
            painter->drawPixmap(button.center() - QPoint(3, 2), QPixmap(":/art/spin" + direction + "glyph.png"),
                                QRect(0, index * 6, 7, 6));
        }
    }

    void slider(const QStyleOptionSlider &bar, QPainter *painter, const QWidget *widget) const {
        const auto handle = subControlRect(CC_Slider, &bar, SC_SliderHandle, widget);
        if (bar.subControls & SC_SliderGroove) {
            const auto groove = subControlRect(CC_Slider, &bar, SC_SliderGroove, widget);
            const QPixmap track(":/art/slidertrack.png");
            const QMargins margins(2, 2, 2, 2);
            const QRect rail(groove.x(), handle.center().y() - 2, groove.width(), 5);
            qDrawBorderPixmap(painter, rail, margins, track, track.rect(), margins);
        }
        if (bar.subControls & SC_SliderHandle) {
            int index = bar.activeSubControls & SC_SliderHandle ? frame(bar.state) : 0;
            if (!(bar.state & State_Enabled))
                index = 4;
            else if (index == 0 && bar.state & State_HasFocus)
                index = 3;
            painter->drawPixmap(handle.center() - QPoint(5, 10), QPixmap(":/art/trackbarhorizontal.png"),
                                QRect(0, index * 21, 11, 21));
        }
    }

public:
    LunaStyle() : QProxyStyle("Windows") {}

    void polish(QWidget *widget) override {
        QProxyStyle::polish(widget);
        if (qobject_cast<QPushButton *>(widget) || qobject_cast<QAbstractSpinBox *>(widget)
            || qobject_cast<QTabBar *>(widget) || qobject_cast<QSlider *>(widget))
            widget->setAttribute(Qt::WA_Hover);
    }

    QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size,
                           const QWidget *widget) const override {
        if (type == CT_PushButton)
            return (size + QSize(20, 3)).expandedTo(QSize(75, 23));
        if (type == CT_TabBarTab)
            return QProxyStyle::sizeFromContents(type, option, size, widget).expandedTo(QSize(0, 23));
        return QProxyStyle::sizeFromContents(type, option, size, widget);
    }

    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                     const QWidget *widget) const override {
        if (element == CE_ProgressBarGroove || element == CE_ProgressBarContents) {
            const auto *bar = qstyleoption_cast<const QStyleOptionProgressBar *>(option);
            const auto *meter = qobject_cast<const QProgressBar *>(widget);
            if (bar && meter && meter->orientation() == Qt::Horizontal) {
                if (element == CE_ProgressBarContents)
                    return progressChunks(*bar, painter);
                const QPixmap border(":/art/progresstrack.png");
                const QMargins edges(4, 3, 4, 3);
                qDrawBorderPixmap(painter, bar->rect, edges, border, border.rect(), edges);
                return;
            }
        }
        if (element == CE_TabBarTabShape) {
            const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option);
            if (tab && tab->shape == QTabBar::RoundedNorth) {
                const bool selected = tab->state & State_Selected;
                const int index = selected ? 2 : frame(tab->state & ~State_Sunken);
                const auto rect = selected ? tab->rect : tab->rect.adjusted(0, 2, 0, -2);
                const QMargins edges(6, 6, 6, 6);
                qDrawBorderPixmap(painter, rect, edges, QPixmap(":/art/tabitem.png"),
                                  QRect(0, 18 * index, 18, 18), edges);
                return;
            }
        }
        const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
        if (element != CE_PushButton || !button)
            return QProxyStyle::drawControl(element, option, painter, widget);

        static const QStringList faces{"normal", "hot", "down", "disabled", "default"};
        int index = frame(button->state);
        if (index == 0 && button->features.testFlag(QStyleOptionButton::DefaultButton))
            index = 4;

        // Keep the two-pixel highlight inside the fixed slices, including its corners.
        const QPixmap face(":/art/button-" + faces.at(index) + ".png");
        const QMargins slices(8, 9, 8, 9);
        painter->save();
        painter->setRenderHint(QPainter::SmoothPixmapTransform, false);
        qDrawBorderPixmap(painter, button->rect, slices, face, face.rect(), slices);
        QStyleOptionButton label(*button);
        label.rect.adjust(4, 1, -4, -1);
        label.palette.setColor(QPalette::ButtonText, index == 3 ? QColor("#a1a192") : QColor(Qt::black));
        QProxyStyle::drawControl(CE_PushButtonLabel, &label, painter, widget);
        if (button->state & State_HasFocus) {
            painter->setRenderHint(QPainter::Antialiasing, false);
            QPen focus(Qt::black, 1, Qt::SolidLine, Qt::FlatCap);
            focus.setDashPattern({1, 1});
            painter->setPen(focus);
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(button->rect.adjusted(4, 4, -5, -5));
        }
        painter->restore();
    }

    int pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const override {
        if (metric == PM_ScrollBarExtent)
            return 17;
        if (metric == PM_TabBarTabHSpace)
            return 20;
        if (metric == PM_SliderLength)
            return 11;
        if (metric == PM_SliderThickness || metric == PM_SliderControlThickness)
            return 21;
        return QProxyStyle::pixelMetric(metric, option, widget);
    }

    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                       const QWidget *widget) const override {
        if (element == PE_FrameTabWidget || element == PE_FrameGroupBox) {
            const bool tabs = element == PE_FrameTabWidget;
            const QPixmap border(tabs ? ":/art/tabpaneedge.png" : ":/art/groupbox.png");
            const auto edges = tabs ? QMargins(2, 2, 4, 4) : QMargins(6, 6, 6, 6);
            qDrawBorderPixmap(painter, option->rect, edges, border, border.rect(), edges);
            return;
        }
        if (element != PE_IndicatorCheckBox)
            return QProxyStyle::drawPrimitive(element, option, painter, widget);
        const auto state = option->state;
        const int base = state & State_NoChange ? 8 : state & State_On ? 4 : 0;
        const QPoint top = option->rect.center() - QPoint(6, 6);
        painter->drawPixmap(top, QPixmap(":/art/checkbox.png"), QRect(0, 13 * (base + frame(state)), 13, 13));
    }

    void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option,
                            QPainter *painter, const QWidget *widget) const override {
        if (control == CC_SpinBox) {
            const auto *spin = qstyleoption_cast<const QStyleOptionSpinBox *>(option);
            if (spin && spin->buttonSymbols == QAbstractSpinBox::UpDownArrows)
                return spinBox(*spin, painter, widget);
        }
        const auto *bar = qstyleoption_cast<const QStyleOptionSlider *>(option);
        if (control == CC_Slider && bar && bar->orientation == Qt::Horizontal
            && bar->tickPosition == QSlider::NoTicks)
            return slider(*bar, painter, widget);
        if (control != CC_ScrollBar || !bar)
            return QProxyStyle::drawComplexControl(control, option, painter, widget);
        const bool vertical = bar->orientation == Qt::Vertical;
        const QString axis = vertical ? "vertical" : "horizontal";
        const auto part = [&](SubControl sub) { return subControlRect(control, option, sub, widget); };
        const auto state = [&](SubControl sub) {
            if (!(bar->state & State_Enabled) || bar->minimum == bar->maximum
                || (sub == SC_ScrollBarSubLine && bar->sliderPosition == bar->minimum)
                || (sub == SC_ScrollBarAddLine && bar->sliderPosition == bar->maximum))
                return 3;
            return bar->activeSubControls & sub ? frame(bar->state) : 0;
        };
        painter->drawPixmap(bar->rect, QPixmap(":/art/scrollshaft" + axis + ".png"), QRect(0, 0, 17, 17));
        for (const auto sub : {SC_ScrollBarSubLine, SC_ScrollBarAddLine}) {
            const int direction = (vertical ? 0 : 2) + (sub == SC_ScrollBarAddLine);
            const int index = direction * 4 + state(sub);
            const QRect button = part(sub);
            painter->drawPixmap(button, QPixmap(":/art/scrollarrows.png"), QRect(0, 17 * index, 17, 17));
            painter->drawPixmap(button.center() - QPoint(4, 4), QPixmap(":/art/scrollarrowglyphs.png"),
                                QRect(0, 9 * index, 9, 9));
        }
        if (bar->minimum == bar->maximum)
            return;
        const int index = state(SC_ScrollBarSlider);
        const QRect slider = vertical ? part(SC_ScrollBarSlider).adjusted(1, 0, -1, 0)
                                      : part(SC_ScrollBarSlider).adjusted(0, 1, 0, -1);
        const QPixmap thumb(":/art/scrollthumb" + axis + ".png");
        const QMargins border(3, 3, 3, 3);
        const int h = thumb.height() / 4;
        qDrawBorderPixmap(painter, slider, border, thumb, QRect(0, index * h, thumb.width(), h), border);
        if ((vertical ? slider.height() : slider.width()) >= 20)
            painter->drawPixmap(slider.center() - QPoint(3, 3), QPixmap(":/art/scrollthumbgripper" + axis + ".png"),
                                QRect(0, 8 * index, 8, 8));
    }
};

QFont lunaFont(int pixelSize) {
    static const auto families = [] {
        QFile preferences(":/fonts/families.json");
        if (!preferences.open(QIODevice::ReadOnly))
            return QJsonObject{};
        return QJsonDocument::fromJson(preferences.readAll()).object();
    }();
    // Re-evaluate the region when a resident file manager changes language.
    const auto code = QLocale().name().replace('_', '-');
    auto names = families.value(families.contains(code) ? code : code.section('-', 0, 0)).toVariant().toStringList();
    names += families.value("default").toVariant().toStringList();
    names.removeIf([](const QString &name) { return !QFontDatabase::hasFamily(name); });
    names.append("sans-serif");

    QFont font;
    font.setFamilies(names);
    font.setPixelSize(pixelSize);
    return font;
}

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
    QApplication::setStyle(new LunaStyle);
    QPalette colors(QColor("#ece9d8"));
    colors.setColor(QPalette::Window, QColor("#ece9d8"));
    colors.setColor(QPalette::Base, Qt::white);
    colors.setColor(QPalette::Highlight, QColor("#316ac5"));
    colors.setColor(QPalette::HighlightedText, Qt::white);
    colors.setColor(QPalette::ToolTipBase, QColor("#ffffe1"));
    QApplication::setPalette(colors);
    applySkinFont();
}

void applySkinFont() {
    const auto font = lunaFont(13);
    QApplication::setFont(font);
    // Qt may reapply the platform font after a Wayland dialog is measured.
    // Keep its text metrics stable when the surface gets keyboard focus.
    qApp->setStyleSheet(QStringLiteral(R"(
QPushButton, QMessageBox QLabel, QInputDialog QLabel, QInputDialog QLineEdit {
    font-family: "%1"; font-size: %2px;
}
QMenuBar { background: #ece9d8; padding-left: 4px; }
QMenuBar::item { background: transparent; padding: 2px 6px; }
QMenuBar::item:selected, QMenu::item:selected { color: white; background: #316ac5; }
QMenu { background: #fff; border: 1px solid #aca899; padding: 2px; }
QMenu::item { padding: 3px 22px 3px 24px; }
QMenu::item:disabled { color: #aca899; }
QMenu::separator { height: 1px; background: #aca899; margin: 3px; }
QDialog#archiveManager QToolButton { font-size: 12px; }
QToolButton { border: 1px solid transparent; padding: 2px 4px; }
QToolButton:hover { border-image: url(:/art/tool-hot.png) 3; border: 3px solid transparent; padding: 0 2px; }
QToolButton:checked { border-image: url(:/art/tool-checked.png) 3; }
QToolButton:pressed { border-image: url(:/art/tool-down.png) 3; }
QToolButton::menu-indicator { image: none; }
QToolButton#closePane { border: none; padding: 0; image: url(:/art/x.png); }
QToolButton#closePane:hover { border-image: none; image: url(:/art/x-hot.png); }
QToolButton#closePane:pressed { image: url(:/art/x-down.png); }
QComboBox, QLineEdit { background: white; border: 1px solid #7f9db9; padding: 1px 2px; min-height: 17px; }
QAbstractSpinBox QLineEdit { border: none; padding: 0; min-height: 0; }
QComboBox::drop-down { width: 17px; border: none; }
QComboBox::down-arrow { image: url(:/art/dropdown.png); width: 15px; height: 17px; }
QComboBox::down-arrow:hover { image: url(:/art/dropdown-hot.png); }
QComboBox QAbstractItemView { background: white; border: 1px solid #7f9db9; }
QTreeView::branch:has-children:closed { image: url(:/art/plus.png); }
QTreeView::branch:has-children:open { image: url(:/art/minus.png); }
QHeaderView::section { border-image: url(:/art/column.png) 3; border: 3px solid transparent;
                       min-height: 13px; padding: 0 3px; }
QHeaderView::section:hover { border-image: url(:/art/column-hot.png) 3; }
QHeaderView::section:pressed { border-image: url(:/art/column-down.png) 3; }
QToolTip { color: black; background: #ffffe1; border: 1px solid black; padding: 2px; }
)").arg(font.families().join("\", \"")).arg(font.pixelSize()));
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
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    return scroll;
}

QIcon art(const QString &name) {
    if (name == "age")
        return art("lock");
    if (name == "cryptomator")
        return QIcon::fromTheme("org.cryptomator.Cryptomator", art("folder"));
    if (name == "veracrypt")
        return QIcon::fromTheme("veracrypt", art("drive"));
    static QHash<QString, QIcon> icons;
    if (!icons.contains(name)) {
        QIcon icon(":/art/" + name + ".png");
        const auto small = ":/art/" + name + "-sm.png";
        if (QFile::exists(small))
            icon.addFile(small, {16, 16});
        icons.insert(name, icon);
    }
    return icons.value(name);
}

QIcon fileIcon(const Entry &entry) {
    auto icon = art(entry.icon);
    if (!entry.file.isSymLink())
        return icon;

    QIcon link;
    for (int size : {16, 32, 48}) {
        auto pixmap = icon.pixmap(size);
        QPainter painter(&pixmap);
        const int side = size == 16 ? 7 : 12;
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

void IconView::fitGrid() {
    const int line = qMax(16, fontMetrics().height());
    // In left-to-right flow QListView reserves room for a vertical scrollbar
    // before deciding how many cells fit, even if the final row fits onscreen.
    const int gutter = style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, this);
    const int available = grouped ? viewport()->width() - 16
                        : mode == View::List ? viewport()->width() : maximumViewportSize().width() - gutter;
    const int width = qMax(1, available - 1);
    const auto column = [width](int ideal) {
        return width / qMax(1, width / ideal);
    };
    QSize grid;
    switch (mode) {
    case View::Tiles: grid = {column(220), qMax(68, line * 3 + 14)}; break;
    case View::Icons: grid = {column(100), 52 + line * 2}; break;
    case View::Thumbnails: grid = {column(138), 116 + line * 2}; break;
    case View::Filmstrip: {
        const int row = qBound(36, height() - gutter, 116 + line * 2);
        grid = {qMin(132, row + 20), row};
        break;
    }
    case View::List: grid = {column(204), qMax(25, line + 6)}; break;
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
                top += 36;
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
    heading.setBold(true);
    heading.setPixelSize(qMax(14, font().pixelSize()));
    p.setFont(heading);
    for (const auto &[y, label] : std::as_const(headings)) {
        const int top = y - verticalOffset();
        p.setPen(QColor("#21538b"));
        p.drawText(QRect(17, top + 8, width() - 30, 24), Qt::AlignVCenter, label);
        const int start = 30 + p.fontMetrics().horizontalAdvance(label);
        p.fillRect(start, top + 20, viewport()->width() - start - 18, 1, QColor("#cedff1"));
    }
}

QPixmap FileDelegate::thumbnail(const Entry &entry) const {
    const auto path = entry.path();
    const QString key = path + ":" + QString::number(entry.size) + ":"
                      + QString::number(entry.file.lastModified().toMSecsSinceEpoch());
    QPixmap pix;
    // Only launch work from a visible paint. Completion requests another paint,
    // so fast scrolling never builds a queue of off-screen images.
    if (QPixmapCache::find(key, &pix) || loading.contains(key) || loading.size() >= 3)
        return pix;
    loading.insert(key);
    auto *job = new QFutureWatcher<QImage>(view);
    connect(job, &QFutureWatcher<QImage>::finished, this, [this, job, key] {
        loading.remove(key);
        const auto image = job->future().takeResult();
        QPixmapCache::insert(key, image.isNull() ? art("image").pixmap(48) : QPixmap::fromImage(image));
        view->viewport()->update();
        job->deleteLater();
    });
    job->setFuture(QtConcurrent::run(readImage, path, QSize(116, 96)));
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
    const bool list = view->mode == View::List;
    const bool preview = view->mode == View::Thumbnails || view->mode == View::Filmstrip;
    const int line = qMax(16, option.fontMetrics.height());
    const auto rect = option.rect;
    const auto surface = rect.adjusted(3, list ? 0 : 2, -3, list ? -1 : -2);

    p->save();
    p->setClipRect(rect, Qt::IntersectClip);
    p->setFont(option.font);
    if (selected || hovered || focused) {
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(focused ? QColor("#4381ce") : selected ? QColor("#9cc5f3") : QColor("#d9eaff"));
        p->setBrush(selected ? QColor("#d3e8ff") : hovered ? QColor("#edf6ff") : QColor(Qt::transparent));
        p->drawRoundedRect(surface.adjusted(0, 0, -1, -1), 4, 4);
        p->setRenderHint(QPainter::Antialiasing, false);
    }

    const bool compact = preview && rect.height() < 100;
    const int iconSize = list ? 16 : tile || preview ? 48 : 32;
    const int imageHeight = compact ? rect.height() - 10 : preview ? rect.height() - 2 * line - 18 : 32;
    const QPoint center = list || tile ? QPoint(rect.left() + iconSize / 2 + 10, rect.center().y())
                          : QPoint(rect.center().x(), rect.top() + (compact ? 5 : 9) + imageHeight / 2);
    QPixmap icon;
    if (preview && entry.icon == "image")
        icon = thumbnail(entry);
    if (icon.isNull())
        icon = fileIcon(entry).pixmap(iconSize);
    QSize size = icon.deviceIndependentSize().toSize();
    if (preview && (size.height() > imageHeight || size.width() > rect.width() - 16))
        size.scale(qMax(1, rect.width() - 16), qMax(1, imageHeight), Qt::KeepAspectRatio);
    QRect image(QPoint(), size);
    image.moveCenter(center);
    p->setRenderHint(QPainter::SmoothPixmapTransform, true);
    p->drawPixmap(image, icon);
    if (compact) {
        p->restore();
        return;
    }

    const int left = list || tile ? iconSize + 18 : 8;
    const int width = qMax(1, rect.width() - left - 8);
    auto lines = list ? QStringList{option.fontMetrics.elidedText(entry.name, Qt::ElideMiddle, width)}
                      : nameLines(entry.name, option.font, width);
    QString info;
    const bool meter = tile && entry.disk() && entry.free >= 0 && entry.size > 0;
    if (tile && entry.disk()) {
        lines = {option.fontMetrics.elidedText(entry.name, Qt::ElideMiddle, width)};
        info = meter ? tr("%1 free of %2").arg(prettySize(entry.free), prettySize(entry.size))
                     : entry.type + " · " + prettySize(entry.capacity);
        if (meter && option.fontMetrics.horizontalAdvance(info) > width)
            info = tr("Free Space: %1").arg(prettySize(entry.free));
    } else if (tile && !entry.group.isEmpty()) {
        const auto home = QDir::homePath();
        const auto path = entry.path();
        info = path == home || path.startsWith(home + "/") ? "~" + path.mid(home.size()) : path;
    } else if (tile && !entry.file.isDir()) {
        const auto size = prettySize(entry.size);
        auto type = entry.type;
        const int space = width - option.fontMetrics.horizontalAdvance(" · " + size);
        if (option.fontMetrics.horizontalAdvance(type) > space)
            type = entry.file.suffix().toUpper();
        info = !type.isEmpty() && option.fontMetrics.horizontalAdvance(type) <= space ? type + " · " + size : size;
    }
    const int height = line * (lines.size() + !info.isEmpty()) + (meter ? 13 : 0);
    int y = rect.top() + (list || tile ? (rect.height() - height) / 2 : imageHeight + 14);
    const int x = rect.left() + left;
    const int flags = int(Qt::AlignVCenter | (list || tile ? Qt::AlignLeft : Qt::AlignHCenter)) | Qt::TextSingleLine;
    p->setPen(selected ? QColor("#0b3875") : QColor("#172f4b"));
    for (const auto &label : std::as_const(lines)) {
        p->drawText(QRect(x, y, width, line), flags, label);
        y += line;
    }
    if (meter) {
        const double used = qBound(0.0, 1.0 - double(entry.free) / entry.size, 1.0);
        p->fillRect(x, y + 4, width, 6, QColor("#dde7f3"));
        p->fillRect(x, y + 4, qRound(used * width), 6, used > 0.9 ? QColor("#c84b33") : QColor("#347ed5"));
        y += 13;
    }
    if (!info.isEmpty()) {
        p->setPen(selected ? QColor("#285987") : QColor("#506783"));
        p->drawText(QRect(x, y, width, line), flags, option.fontMetrics.elidedText(info, Qt::ElideMiddle, width));
    }
    p->restore();
}

void FileDelegate::updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option,
                                        const QModelIndex &) const {
    const auto rect = option.rect;
    const int left = view->mode == View::Tiles ? 62 : view->mode == View::List ? 30 : 0;
    const int y = left ? rect.center().y() - 11 : rect.bottom() - 28;
    editor->setGeometry(rect.left() + left, y, rect.width() - left, 23);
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
