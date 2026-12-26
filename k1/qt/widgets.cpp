#include "k1_widgets.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QAbstractSpinBox>
#include <QFile>
#include <QFontDatabase>
#include <QFormLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QProgressBar>
#include <QProxyStyle>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QStyledItemDelegate>
#include <QStyleOptionSlider>
#include <QTabBar>
#include <QTabWidget>
#include <QTextLayout>
#include <QToolButton>
#include <QVBoxLayout>
#include <qdrawutil.h>

namespace {
QLinearGradient railFill() {
    QLinearGradient fill(0, 0, K1::rail, 0);
    fill.setColorAt(0, QColor(K1::railStart));
    fill.setColorAt(1, QColor(K1::railEnd));
    return fill;
}

// Measure and paint with the same line breaks. Keep words intact even when
// the label needs a second line, but allow a long identifier to wrap.
int railLabel(const QRect &area, const QFont &font, const QString &label, QPainter *painter = nullptr) {
    QTextLayout layout(label, font);
    QTextOption options;
    options.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(options);
    layout.beginLayout();
    qreal height = 0;
    for (auto line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(area.width());
        line.setPosition({0, height});
        height += line.height();
    }
    layout.endLayout();
    if (painter)
        layout.draw(painter, {qreal(area.left()), area.top() + (area.height() - height) / 2});
    return qCeil((height + K1::gap) / K1::tight) * K1::tight;
}

// Retain QTabBar's hit testing, scrolling, shortcuts and accessible tab list.
// Only the west-facing labels differ from Qt's rotated tabs.
class NavigationBar final : public QTabBar {
public:
    NavigationBar() {
        setExpanding(false);
        setDrawBase(false);
        setUsesScrollButtons(true);
        setIconSize({20, 20});
        setElideMode(Qt::ElideNone);
        setMouseTracking(true);
    }

protected:
    QSize tabSizeHint(int index) const override {
        if (shape() != RoundedWest)
            return QTabBar::tabSizeHint(index);
        QFont label = font();
        label.setWeight(QFont::DemiBold);
        const int width = K1::rail - 1 - 2 * K1::inset - (tabIcon(index).isNull() ? 0 : iconSize().width() + K1::gap);
        const int height = railLabel({0, 0, width, 0}, label, K1::buttonLabel(tabText(index)));
        return {K1::rail, qMax(K1::navHeight, height)};
    }

    void paintEvent(QPaintEvent *event) override {
        if (shape() == RoundedWest) {
            QPainter painter(this);
            painter.fillRect(rect(), railFill());
            painter.fillRect(width() - 1, 0, 1, height(), QColor(K1::railBorder));
        }
        QTabBar::paintEvent(event);
    }
};

class PageTabs final : public QTabWidget {
public:
    PageTabs() {
        setTabBar(new NavigationBar);
        setDocumentMode(true);
        setTabPosition(West);
        tabBar()->setExpanding(false);
        tabBar()->setDrawBase(false);
    }

protected:
    void paintEvent(QPaintEvent *event) override {
        if (tabPosition() == West) {
            QPainter painter(this);
            painter.fillRect(0, 0, K1::rail, height(), railFill());
            painter.fillRect(K1::rail - 1, 0, 1, height(), QColor(K1::railBorder));
        }
        QTabWidget::paintEvent(event);
    }

    void resizeEvent(QResizeEvent *event) override {
        const auto position = width() >= K1::rail + 470 ? West : North;
        if (position != tabPosition())
            setTabPosition(position);
        QTabWidget::resizeEvent(event);
    }
};

// Carry a vertical rail through sibling headers and footers. Give the
// whole width back to the page when navigation moves above the content.
class RailEnd final : public QWidget {
public:
    RailEnd(QWidget *rail, const QString &section, QWidget *parent)
        : QWidget(parent), rail(rail), section(section) {
        setProperty("k1", "railEnd");
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
        rail->installEventFilter(this);
        sync();
    }

    QSize sizeHint() const override { return {extent, 0}; }

protected:
    bool eventFilter(QObject *, QEvent *event) override {
        if (event->type() == QEvent::Resize || event->type() == QEvent::Show || event->type() == QEvent::Hide)
            sync();
        return false;
    }

    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.fillRect(rect(), railFill());
        painter.fillRect(width() - 1, 0, 1, height(), QColor(K1::railBorder));
        if (!section.isEmpty()) {
            auto label = K1::font(K1::caption);
            label.setWeight(QFont::DemiBold);
            painter.setFont(label);
            painter.setPen(QColor(K1::muted));
            painter.drawText(rect().adjusted(K1::inset, 0, -K1::inset, 0),
                             Qt::AlignVCenter | Qt::AlignLeading, section);
        }
    }

private:
    void sync() {
        const auto *tabs = qobject_cast<QTabBar *>(rail);
        // A narrow, full-page task selector takes the place of the content.
        const bool side = rail->isVisible() && (tabs ? tabs->shape() == QTabBar::RoundedWest
                                                      : rail->width() < parentWidget()->width());
        const int next = side ? rail->width() : 0;
        if (next == extent)
            return;
        extent = next;
        setMaximumWidth(extent);
        updateGeometry();
    }

    QWidget *rail;
    QString section;
    int extent = -1;
};

class RailButton final : public QToolButton {
public:
    explicit RailButton(const QString &title, const QIcon &icon, K1::RailRole role) : role(role) {
        K1::railLink(this, title, icon);
        if (section()) {
            setProperty("k1", "section");
            setArrowType(Qt::RightArrow);
            connect(this, &QToolButton::toggled, this, [this](bool expanded) {
                setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
            });
        }
        setCheckable(section() || destination());
        setAttribute(Qt::WA_Hover);
        setFocusPolicy(Qt::TabFocus);
        QSizePolicy policy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        policy.setHeightForWidth(true);
        setSizePolicy(policy);
    }

    QSize sizeHint() const override { return {K1::rail, heightForWidth(K1::rail)}; }
    QSize minimumSizeHint() const override { return {0, baseHeight()}; }

    int heightForWidth(int width) const override {
        if (destination())
            return baseHeight();
        return qMax(baseHeight(), railLabel(labelArea(width, 0), labelFont(width), label()));
    }

protected:
    void nextCheckState() override {
        // The caller selects a destination only after navigation succeeds.
        if (!destination())
            QToolButton::nextCheckState();
    }

    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        if (active() || isDown())
            painter.fillRect(rect(), QColor(K1::active));
        else if (underMouse() && isEnabled())
            painter.fillRect(rect(), QColor(K1::mark));
        if (active())
            painter.fillRect(visual({0, 0, K1::stripe, height()}), QColor(K1::accent));
        if (hasFocus()) {
            painter.setPen(QPen(QColor(K1::focus), 1, Qt::DotLine));
            painter.drawRect(rect().adjusted(2, 2, -3, -3));
        }

        const int size = glyphSize(width());
        const int left = section() ? width() - inset(width()) - size : inset(width());
        const QRect box = visual({left, (height() - size) / 2, size, size});
        if (section())
            drawChevron(painter, box);
        else
            icon().paint(&painter, box, Qt::AlignCenter, isEnabled() ? QIcon::Normal : QIcon::Disabled);

        painter.setFont(labelFont(width()));
        painter.setPen(QColor(!isEnabled() ? K1::disabled : active() ? K1::activeText :
                             section() ? K1::muted : option() ? K1::link : K1::railText));
        const auto area = visual(labelArea(width(), height()));
        if (destination()) {
            const auto title = painter.fontMetrics().elidedText(label(), Qt::ElideMiddle, area.width());
            painter.drawText(area, Qt::AlignVCenter | Qt::AlignLeading | Qt::TextSingleLine, title);
        } else {
            railLabel(area, painter.font(), label(), &painter);
        }
    }

private:
    bool section() const { return role == K1::RailRole::Section; }
    bool destination() const { return role == K1::RailRole::Destination; }
    bool option() const { return role == K1::RailRole::Option; }
    bool active() const { return destination() && isChecked(); }
    int baseHeight() const { return section() || option() ? K1::buttonHeight : K1::navHeight; }
    bool narrow(int width) const { return width < K1::rail - K1::group; }
    int inset(int width) const { return narrow(width) ? K1::gap : K1::inset; }
    int glyphSize(int width) const { return section() || narrow(width) || option() ? K1::group : 20; }
    QString label() const { return text().replace("&&", "&"); }

    QFont labelFont(int width) const {
        auto face = font();
        face.setPixelSize(section() || option() ? K1::caption : narrow(width) ? K1::small : K1::body);
        face.setWeight(section() || active() ? QFont::DemiBold : QFont::Normal);
        return face;
    }

    QRect visual(const QRect &area) const {
        return QStyle::visualRect(layoutDirection(), rect(), area);
    }

    QRect labelArea(int width, int height) const {
        const int offset = glyphSize(width) + (narrow(width) ? K1::tight : K1::gap);
        return {inset(width) + (section() ? 0 : offset), 0, qMax(1, width - 2 * inset(width) - offset), height};
    }

    void drawChevron(QPainter &painter, const QRect &box) const {
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(box.topLeft());
        painter.setPen(QPen(QColor(K1::muted), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (arrowType() == Qt::DownArrow)
            painter.drawPolyline(QPolygon{{4, 6}, {8, 10}, {12, 6}});
        else if (isRightToLeft())
            painter.drawPolyline(QPolygon{{10, 4}, {6, 8}, {10, 12}});
        else
            painter.drawPolyline(QPolygon{{6, 4}, {10, 8}, {6, 12}});
        painter.restore();
    }

    K1::RailRole role;
};

class RowDelegate final : public QStyledItemDelegate {
public:
    RowDelegate(QAbstractItemView *view, int height) : QStyledItemDelegate(view), height(height) {}

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        auto size = QStyledItemDelegate::sizeHint(option, index);
        return {size.width() + 2 * K1::gap, qMax(height, size.height() + K1::gap)};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const bool selected = option.state & QStyle::State_Selected;
        const auto rect = option.rect;
        if (selected || option.state & QStyle::State_MouseOver)
            painter->fillRect(rect, QColor(selected ? K1::mark : K1::hover));
        QStyleOptionViewItem cell(option);
        cell.rect.adjust(K1::gap, 0, -K1::gap, -1);
        if (index.column() > 0)
            cell.decorationSize = QSize(K1::group, K1::group);
        QStyledItemDelegate::paint(painter, cell, index);
        painter->fillRect(rect.left(), rect.bottom(), rect.width(), 1, QColor(K1::rule));
        if (selected && index.column() == 0)
            painter->fillRect(rect.left(), rect.top(), K1::stripe, rect.height(), QColor(K1::accent));
    }

private:
    int height;
};
}

QVBoxLayout *K1::dialogLayout(QWidget *window) {
    const int available = window->screen()->availableGeometry().width() - 2 * frameEdge;
    window->setMinimumWidth(qMax(window->minimumWidth(), qMin(dialogWidth, available)));
    auto *layout = new QVBoxLayout(window);
    layout->setContentsMargins(pad, group, pad, group);
    layout->setSpacing(group);
    return layout;
}

QVBoxLayout *K1::controlGroup(QVBoxLayout *layout) {
    auto *controls = new QVBoxLayout;
    controls->setSpacing(gap);
    layout->addLayout(controls);
    return controls;
}

QFormLayout *K1::form(QVBoxLayout *layout) {
    auto *fields = new QFormLayout;
    fields->setRowWrapPolicy(QFormLayout::WrapLongRows);
    fields->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    fields->setHorizontalSpacing(group);
    fields->setVerticalSpacing(gap);
    layout->addLayout(fields);
    return fields;
}

QVBoxLayout *K1::toolLayout(QWidget *window) {
    window->setAutoFillBackground(true);
    window->setBackgroundRole(QPalette::Base);
    auto *layout = new QVBoxLayout(window);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    return layout;
}

QHBoxLayout *K1::header(QWidget *banner) {
    banner->setAttribute(Qt::WA_StyledBackground);
    banner->setProperty("k1", "header");
    auto *layout = new QHBoxLayout(banner);
    layout->setContentsMargins(pad, inset, pad, inset);
    layout->setSpacing(gap);
    return layout;
}

void K1::band(QVBoxLayout *layout, QWidget *content, QWidget *navigation, const QString &section) {
    if (!navigation) {
        layout->addWidget(content);
        return;
    }
    auto *tabs = qobject_cast<QTabWidget *>(navigation);
    auto *row = new QHBoxLayout;
    row->setSpacing(0);
    row->addWidget(new RailEnd(tabs ? tabs->tabBar() : navigation, section, layout->parentWidget()));
    row->addWidget(content, 1);
    layout->addLayout(row);
}

QHBoxLayout *K1::footer(QVBoxLayout *layout, QWidget *navigation) {
    auto *bar = new QFrame;
    bar->setProperty("k1", "footer");
    band(layout, bar, navigation);
    auto *actions = new QHBoxLayout(bar);
    actions->setContentsMargins(pad, gap, pad, gap);
    actions->setSpacing(gap);
    return actions;
}

void K1::headingLabel(QLabel *label) {
    label->setProperty("k1", "heading");
}

QTabBar *K1::navigation() {
    auto *bar = new NavigationBar;
    bar->setShape(QTabBar::RoundedWest);
    return bar;
}

QTabWidget *K1::pages() {
    return new PageTabs;
}

QScrollArea *K1::railArea() {
    auto *area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setFrameShape(QFrame::NoFrame);
    area->viewport()->setObjectName("blue");
    return area;
}

QString K1::buttonLabel(QString title) {
    // Menu mnemonics are redundant on stand-alone labels. Keep literal "&&".
    static const QRegularExpression suffix(R"(\s*\(&.\)$)");
    title.remove(suffix);
    QString label;
    for (int i = 0; i < title.size(); ++i) {
        if (title[i] == '&') {
            ++i;
            if (i == title.size())
                break;
        }
        label += title[i];
    }
    return label;
}

void K1::railLink(QToolButton *button, const QString &title, const QIcon &icon) {
    button->setProperty("k1", "link");
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    button->setText(QString(title).replace("&", "&&"));
    button->setAccessibleName(title);
    button->setToolTip(title);
    button->setIcon(icon);
    button->setCursor(Qt::PointingHandCursor);
    button->setIconSize({group, group});
}

QToolButton *K1::railButton(const QString &title, const QIcon &icon, RailRole role) {
    return new RailButton(title, icon, role);
}

QVBoxLayout *K1::panel(QScrollArea *area) {
    if (auto *old = area->takeWidget())
        old->deleteLater();
    auto *content = new QWidget;
    content->setProperty("k1", "rail");
    content->setAttribute(Qt::WA_StyledBackground);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(inset, inset, inset, inset);
    layout->setSpacing(gap);
    area->setWidget(content);
    content->setAutoFillBackground(false);
    return layout;
}

QVBoxLayout *K1::railLayout(QScrollArea *area) {
    area->setStyleSheet(QStringLiteral(R"(
        QWidget[k1="rail"] { background: qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 %1,stop:1 %2);
                              border-right: 1px solid %3; }
        QToolButton[k1="link"], QToolButton[k1="section"] { color: %4; border: none; border-radius: 0;
                                               padding: 0 12px; text-align: left; min-height: %5px; }
        QToolButton[k1="section"] { color: %6; font-size: %7px; font-weight: 600; min-height: 32px;
                               background: transparent; }
        QToolButton[k1="link"]:hover, QToolButton[k1="section"]:hover { background: %8; }
        QToolButton[k1="link"]:focus, QToolButton[k1="section"]:focus { border: 1px dotted %4; }
        QToolButton[k1="link"]:disabled { color: %9; }
    )").arg(railStart, railEnd, railBorder, railText, QString::number(navHeight),
            muted, QString::number(caption), hover, disabled));
    auto *panel = K1::panel(area);
    panel->setSpacing(tight);
    panel->setContentsMargins(0, gap, 0, gap);
    return panel;
}

QVBoxLayout *K1::railGroup(QVBoxLayout *panel, const QString &title, bool expanded,
                            const std::function<void(bool)> &onToggled) {
    auto *box = new QVBoxLayout;
    box->setSpacing(0);
    panel->addLayout(box);
    auto *heading = railButton(title, {}, RailRole::Section);
    heading->setObjectName("section");
    heading->setChecked(expanded);
    box->addWidget(heading);
    auto *body = new QWidget;
    auto *links = new QVBoxLayout(body);
    links->setContentsMargins(0, 0, 0, 0);
    links->setSpacing(0);
    box->addWidget(body);
    body->setVisible(expanded);
    QObject::connect(heading, &QToolButton::toggled, body, &QWidget::setVisible);
    if (onToggled)
        QObject::connect(heading, &QToolButton::toggled, body, onToggled);
    return links;
}

K1::ValueLabel::ValueLabel(Qt::TextElideMode mode) : mode(mode) {
    setTextFormat(Qt::PlainText);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
}

void K1::ValueLabel::display(const QString &value) {
    if (!text().isEmpty() && full == value)
        return;
    full = value;
    setAccessibleName(full);
    setToolTip(Qt::convertFromPlainText(full));
    updateText();
}

void K1::ValueLabel::resizeEvent(QResizeEvent *event) {
    QLabel::resizeEvent(event);
    updateText();
}

void K1::ValueLabel::updateText() {
    const auto line = QString(full).replace('\n', ' ');
    setText(line.isEmpty() ? QStringLiteral("—") : fontMetrics().elidedText(line, mode, contentsRect().width()));
}

void K1::rows(QAbstractItemView *view, int height) {
    view->setFrameShape(QFrame::NoFrame);
    view->setMouseTracking(true);
    view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    view->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    view->setIconSize(height >= item ? QSize(32, 32) : QSize(20, 20));
    auto palette = view->palette();
    palette.setColor(QPalette::Highlight, QColor(mark));
    palette.setColor(QPalette::HighlightedText, QColor(selectedText));
    view->setPalette(palette);
    view->setItemDelegate(new RowDelegate(view, height));
}

// K1 stores each control's normal, hot, pressed and disabled states vertically.
class K1WidgetStyle final : public QProxyStyle {
    static void drawNavigationTab(const QStyleOptionTab &tab, QPainter *painter) {
        const bool selected = tab.state & State_Selected;
        const bool enabled = tab.state & State_Enabled;
        const auto area = tab.rect.adjusted(0, 0, -1, 0);
        painter->save();
        if (selected || (enabled && tab.state & State_MouseOver))
            painter->fillRect(area, QColor(selected ? K1::active : K1::hover));
        if (selected)
            painter->fillRect(area.left(), area.top(), K1::stripe, area.height(), QColor(K1::accent));
        auto text = area.adjusted(K1::inset, 0, -K1::inset, 0);
        if (!tab.icon.isNull()) {
            QRect icon(text.topLeft(), tab.iconSize);
            icon.moveCenter({icon.center().x(), text.center().y()});
            tab.icon.paint(painter, icon, Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
            text.setLeft(icon.right() + 1 + K1::gap);
        }
        QFont font = painter->font();
        if (selected)
            font.setWeight(QFont::DemiBold);
        painter->setFont(font);
        painter->setPen(QColor(!enabled ? K1::disabled : selected ? K1::activeText : K1::railText));
        railLabel(text, font, K1::buttonLabel(tab.text), painter);
        if (tab.state & State_HasFocus) {
            painter->setPen(QPen(QColor(K1::focus), 1, Qt::DotLine));
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(area.adjusted(4, 2, -3, -3));
        }
        painter->restore();
    }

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
        const QPixmap chunk(":/k1/controls/progresschunk.png");
        const bool reverse = bar.invertedAppearance != (bar.direction == Qt::RightToLeft);
        for (int n = qMax(first, 0); n < last; ++n) {
            const int left = reverse ? area.right() - 5 - 8 * n : area.left() + 8 * n;
            painter->drawPixmap(QRect(left, area.y(), 6, area.height()), chunk, QRect(0, 0, 8, 12));
        }
        painter->restore();
    }

    void spinBox(const QStyleOptionSpinBox &spin, QPainter *painter, const QWidget *widget) const {
        if (spin.subControls & SC_SpinBoxFrame) {
            painter->fillRect(spin.rect, QColor(spin.state & State_HasFocus ? K1::accent : K1::field));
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
            const QPixmap background(":/k1/controls/spinbuttonbackground" + direction + ".png");
            painter->drawPixmap(button, background, QRect(0, index * 16, 15, 16));
            painter->drawPixmap(button.center() - QPoint(3, 2), QPixmap(":/k1/controls/spin" + direction + "glyph.png"),
                                QRect(0, index * 6, 7, 6));
        }
    }

    void slider(const QStyleOptionSlider &bar, QPainter *painter, const QWidget *widget) const {
        const auto handle = subControlRect(CC_Slider, &bar, SC_SliderHandle, widget);
        if (bar.subControls & SC_SliderGroove) {
            const auto groove = subControlRect(CC_Slider, &bar, SC_SliderGroove, widget);
            const QPixmap track(":/k1/controls/slidertrack.png");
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
            painter->drawPixmap(handle.center() - QPoint(5, 10), QPixmap(":/k1/controls/trackbarhorizontal.png"),
                                QRect(0, index * 21, 11, 21));
        }
    }

    static QString messageIcon(StandardPixmap kind) {
        switch (kind) {
        case SP_MessageBoxInformation: return QStringLiteral(":/k1/icons/standard/info.png");
        case SP_MessageBoxWarning: return QStringLiteral(":/k1/icons/standard/warning.png");
        case SP_MessageBoxCritical: return QStringLiteral(":/k1/icons/standard/remove.png");
        case SP_MessageBoxQuestion: return QStringLiteral(":/k1/icons/standard/help.png");
        default: return {};
        }
    }

public:
    K1WidgetStyle() : QProxyStyle("Windows") {}

    QIcon standardIcon(StandardPixmap kind, const QStyleOption *option, const QWidget *widget) const override {
        const auto path = messageIcon(kind);
        return path.isEmpty() ? QProxyStyle::standardIcon(kind, option, widget) : QIcon(path);
    }

    QPixmap standardPixmap(StandardPixmap kind, const QStyleOption *option, const QWidget *widget) const override {
        const auto path = messageIcon(kind);
        if (path.isEmpty())
            return QProxyStyle::standardPixmap(kind, option, widget);
        const int size = pixelMetric(PM_MessageBoxIconSize, option, widget);
        return QIcon(path).pixmap(QSize(size, size), widget ? widget->devicePixelRatioF() : qApp->devicePixelRatio());
    }

    void polish(QWidget *widget) override {
        QProxyStyle::polish(widget);
        if (qobject_cast<QPushButton *>(widget) || qobject_cast<QAbstractSpinBox *>(widget)
            || qobject_cast<QTabBar *>(widget) || qobject_cast<QSlider *>(widget))
            widget->setAttribute(Qt::WA_Hover);
    }

    QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size,
                           const QWidget *widget) const override {
        if (type == CT_PushButton)
            return (size + QSize(K1::pad, K1::gap)).expandedTo(QSize(76, K1::buttonHeight));
        if (type == CT_TabBarTab)
            return QProxyStyle::sizeFromContents(type, option, size, widget).expandedTo(QSize(0, K1::navHeight));
        if (type == CT_SpinBox || type == CT_CheckBox || type == CT_RadioButton)
            return QProxyStyle::sizeFromContents(type, option, size, widget).expandedTo(QSize(0, K1::buttonHeight));
        return QProxyStyle::sizeFromContents(type, option, size, widget);
    }

    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                     const QWidget *widget) const override {
        if (element == CE_TabBarTab) {
            const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option);
            if (tab && tab->shape == QTabBar::RoundedWest)
                return drawNavigationTab(*tab, painter);
        }
        if (element == CE_ProgressBarGroove || element == CE_ProgressBarContents) {
            const auto *bar = qstyleoption_cast<const QStyleOptionProgressBar *>(option);
            const auto *meter = qobject_cast<const QProgressBar *>(widget);
            if (bar && meter && meter->orientation() == Qt::Horizontal) {
                if (element == CE_ProgressBarContents)
                    return progressChunks(*bar, painter);
                const QPixmap border(":/k1/controls/progresstrack.png");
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
                qDrawBorderPixmap(painter, rect, edges, QPixmap(":/k1/controls/tabitem.png"),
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
        const QPixmap face(":/k1/controls/button-" + faces.at(index) + ".png");
        const QMargins slices(8, 9, 8, 9);
        painter->save();
        painter->setRenderHint(QPainter::SmoothPixmapTransform, false);
        qDrawBorderPixmap(painter, button->rect, slices, face, face.rect(), slices);
        QStyleOptionButton label(*button);
        if (!QGuiApplication::keyboardModifiers().testFlag(Qt::AltModifier))
            label.text = K1::buttonLabel(label.text).replace("&", "&&");
        label.rect.adjust(4, 1, -4, -1);
        label.palette.setColor(QPalette::ButtonText, QColor(index == 3 ? K1::disabled : K1::text));
        QProxyStyle::drawControl(CE_PushButtonLabel, &label, painter, widget);
        if (button->state & State_HasFocus) {
            painter->setRenderHint(QPainter::Antialiasing, false);
            QPen focus(QColor(K1::focus), 1, Qt::SolidLine, Qt::FlatCap);
            focus.setDashPattern({1, 1});
            painter->setPen(focus);
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(button->rect.adjusted(4, 4, -5, -5));
        }
        painter->restore();
    }

    int pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const override {
        if (metric == PM_LayoutHorizontalSpacing || metric == PM_LayoutVerticalSpacing)
            return K1::gap;
        if (metric == PM_LayoutLeftMargin || metric == PM_LayoutTopMargin ||
            metric == PM_LayoutRightMargin || metric == PM_LayoutBottomMargin)
            return widget && widget->isWindow() ? K1::group : K1::inset;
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
            painter->save();
            painter->setPen(QColor(K1::line));
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(option->rect.adjusted(0, 0, -1, -1));
            painter->restore();
            return;
        }
        if (element != PE_IndicatorCheckBox)
            return QProxyStyle::drawPrimitive(element, option, painter, widget);
        const auto state = option->state;
        const int base = state & State_NoChange ? 8 : state & State_On ? 4 : 0;
        const QPoint top = option->rect.center() - QPoint(6, 6);
        painter->drawPixmap(top, QPixmap(":/k1/controls/checkbox.png"), QRect(0, 13 * (base + frame(state)), 13, 13));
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
        painter->drawPixmap(bar->rect, QPixmap(":/k1/controls/scrollshaft" + axis + ".png"), QRect(0, 0, 17, 17));
        for (const auto sub : {SC_ScrollBarSubLine, SC_ScrollBarAddLine}) {
            const int direction = (vertical ? 0 : 2) + (sub == SC_ScrollBarAddLine);
            const int index = direction * 4 + state(sub);
            const QRect button = part(sub);
            painter->drawPixmap(button, QPixmap(":/k1/controls/scrollarrows.png"), QRect(0, 17 * index, 17, 17));
            painter->drawPixmap(button.center() - QPoint(4, 4), QPixmap(":/k1/controls/scrollarrowglyphs.png"),
                                QRect(0, 9 * index, 9, 9));
        }
        if (bar->minimum == bar->maximum)
            return;
        const int index = state(SC_ScrollBarSlider);
        const QRect slider = vertical ? part(SC_ScrollBarSlider).adjusted(1, 0, -1, 0)
                                      : part(SC_ScrollBarSlider).adjusted(0, 1, 0, -1);
        const QPixmap thumb(":/k1/controls/scrollthumb" + axis + ".png");
        const QMargins border(3, 3, 3, 3);
        const int h = thumb.height() / 4;
        qDrawBorderPixmap(painter, slider, border, thumb, QRect(0, index * h, thumb.width(), h), border);
        if ((vertical ? slider.height() : slider.width()) >= 20)
            painter->drawPixmap(slider.center() - QPoint(3, 3), QPixmap(":/k1/controls/scrollthumbgripper" + axis + ".png"),
                                QRect(0, 8 * index, 8, 8));
    }
};

static const QJsonObject &fontFamilies() {
    static const auto families = [] {
        for (const auto *name : {"inter", "jetbrains_mono", "noto_serif"})
            QFontDatabase::addApplicationFont(QStringLiteral(":/k1/fonts/%1.ttf").arg(name));
        QFile preferences(":/k1/fonts/families.json");
        if (!preferences.open(QIODevice::ReadOnly))
            return QJsonObject{};
        return QJsonDocument::fromJson(preferences.readAll()).object();
    }();
    return families;
}

QFont K1::font(int pixelSize) {
    const auto &families = fontFamilies();
    // Re-evaluate the region when the application changes language.
    const auto code = QLocale().name().replace('_', '-');
    auto names = families.value(families.contains(code) ? code : code.section('-', 0, 0)).toVariant().toStringList();
    names += families.value("default").toVariant().toStringList();
    names.prepend(K1::sans);
    names.removeDuplicates();
    names.removeIf([](const QString &name) { return !QFontDatabase::hasFamily(name); });
    names.append("sans-serif");

    QFont font;
    font.setFamilies(names);
    font.setPixelSize(pixelSize);
    return font;
}

QFont K1::monoFont(int pixelSize) {
    auto font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    auto names = fontFamilies().value("code").toVariant().toStringList();
    names << font.family() << "monospace";
    font.setFamilies(names);
    font.setStyleHint(QFont::Monospace);
    font.setPixelSize(pixelSize);
    return font;
}

void K1::install() {
    QApplication::setStyle(new K1WidgetStyle);
    QPalette colors{QColor(K1::dialog)};
    colors.setColor(QPalette::Window, QColor(K1::dialog));
    colors.setColor(QPalette::Base, QColor(K1::paper));
    colors.setColor(QPalette::AlternateBase, QColor(K1::railStart));
    colors.setColor(QPalette::Highlight, QColor(K1::blue));
    colors.setColor(QPalette::HighlightedText, QColor(K1::paper));
    colors.setColor(QPalette::ToolTipBase, QColor(K1::tooltip));
    colors.setColor(QPalette::ToolTipText, QColor(K1::ink));
    colors.setColor(QPalette::Link, QColor(K1::link));
    colors.setColor(QPalette::PlaceholderText, QColor(K1::muted));
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
        colors.setColor(role, QColor(K1::text));
        colors.setColor(QPalette::Disabled, role, QColor(K1::disabled));
    }
    QApplication::setPalette(colors);
    K1::applyFont();
}

QFont K1::readingFont(int pixelSize) {
    auto face = K1::font(pixelSize);
    auto names = fontFamilies().value("reading").toVariant().toStringList();
    const auto traditional = names.indexOf(QRegularExpression(".* CJK TC$"));
    if (traditional > 1 && QLocale().script() == QLocale::TraditionalHanScript)
        names.move(traditional, 1);
    names += face.families();
    names.removeDuplicates();
    face.setFamilies(names);
    return face;
}

void K1::applyFont() {
    const auto font = K1::font(K1::body);
    QApplication::setFont(font);
    // Qt may reapply the platform font after a Wayland dialog is measured.
    // Keep its text metrics stable when the surface gets keyboard focus.
    const auto typography = QStringLiteral(R"(
QPushButton, QMessageBox QLabel, QInputDialog QLabel, QInputDialog QLineEdit {
    font-family: "%1"; font-size: %2px;
}
QWidget[k1="header"] QLabel, QWidget[k1="footer"] QLabel, QLabel[k1="caption"] {
    font-size: %3px; color: %4;
}
QLabel[k1="heading"], QWidget[k1="header"] QLabel[k1="heading"] {
    font-size: %5px; color: %6; font-weight: 600;
}
QGroupBox { color: %6; font-size: %7px; margin-top: 8px; padding-top: 8px;
            border: none; border-top: 1px solid %8; }
QGroupBox::title { subcontrol-origin: margin; left: 0; padding: 0 8px 0 0; }
)").arg(font.families().join("\", \""), QString::number(font.pixelSize()), QString::number(K1::caption),
        K1::muted, QString::number(K1::heading), K1::activeText, QString::number(K1::small), K1::line);
    const auto surfaces = QStringLiteral(R"(
QWidget[k1="header"] { background: %1; border: none; border-bottom: 1px solid %2; }
QWidget[k1="footer"] { background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 %3,stop:1 %4);
                       border: none; border-top: 1px solid %2; }
QMenuBar { background: palette(window); padding-left: 4px; }
QMenuBar::item { background: transparent; padding: 4px 8px; }
QMenuBar::item:selected, QMenu::item:selected { color: %5; background: %6; }
QMenu { background: %1; border: 1px solid %2; padding: 4px; }
QMenu::item { padding: 4px 24px 4px 28px; }
QMenu::item:disabled { color: %7; }
QMenu::separator { height: 1px; background: %8; margin: 4px; }
QHeaderView::section { background: %3; color: %9; border: none; border-right: 1px solid %8;
                       border-bottom: 1px solid %2; min-height: 20px; padding: 4px 8px; }
QHeaderView::section:hover { background: %4; }
QHeaderView::section:pressed { background: %6; }
)").arg(K1::paper, K1::line, K1::railStart, K1::railEnd, K1::selectedText, K1::mark,
        K1::disabled, K1::rule, K1::railText);
    const auto tools = QStringLiteral(R"(
QToolButton { border: 1px solid transparent; padding: 4px 4px; color: %1; border-radius: %2px; }
QToolButton:hover { background: %3; border-color: %4; }
QToolButton:checked { background: %5; border-color: %4; color: %6; }
QToolButton:pressed { background: %5; border-color: %6; }
QToolButton:focus { border: 1px dotted %7; }
QToolButton:disabled { color: %8; }
QToolButton::menu-indicator { image: none; }
QToolButton[popupMode="MenuButtonPopup"] { padding-right: 12px; }
QToolButton[popupMode="MenuButtonPopup"]::menu-button { width: 12px; border: none; }
QToolButton[popupMode="MenuButtonPopup"][toolButtonStyle="ToolButtonTextBesideIcon"] {
    padding-right: 20px;
}
QToolButton[popupMode="MenuButtonPopup"][toolButtonStyle="ToolButtonTextBesideIcon"]::menu-button {
    width: 24px; border-left: 1px solid %4;
}
QToolButton[popupMode="MenuButtonPopup"][toolButtonStyle="ToolButtonTextBesideIcon"]::menu-arrow {
    image: url(:/k1/controls/dropdown.png); width: 15px; height: 17px;
}
QToolButton[k1="dismiss"] { border: none; padding: 0; image: url(:/k1/controls/x.png); }
QToolButton[k1="dismiss"]:hover { border-image: none; image: url(:/k1/controls/x-hot.png); }
QToolButton[k1="dismiss"]:pressed { image: url(:/k1/controls/x-down.png); }
)").arg(K1::link, QString::number(K1::radius), K1::hover, K1::line, K1::active,
        K1::activeText, K1::focus, K1::disabled);
    const auto inputs = QStringLiteral(R"(
QComboBox, QLineEdit { background: %1; border: 1px solid %2; padding: 4px 8px; min-height: %3px; }
QPlainTextEdit, QTextEdit { border: 1px solid %2; }
QComboBox:focus, QLineEdit:focus, QPlainTextEdit:focus, QTextEdit:focus { border-color: %4; }
QComboBox:disabled, QLineEdit:disabled { background: %5; }
QAbstractSpinBox QLineEdit, QComboBox QLineEdit { border: none; padding: 0; min-height: 0; }
QComboBox::drop-down { width: 21px; border: none; }
QComboBox::down-arrow { image: url(:/k1/controls/dropdown.png); width: 15px; height: 17px; }
QComboBox::down-arrow:hover { image: url(:/k1/controls/dropdown-hot.png); }
QComboBox QAbstractItemView { background: %1; border: 1px solid %2; }
QComboBox QAbstractItemView::item { min-height: %6px; padding: 0 4px; }
QTreeView::branch:has-children:closed { image: url(:/k1/controls/plus.png); }
QTreeView::branch:has-children:open { image: url(:/k1/controls/minus.png); }
QToolTip { color: %7; background: %8; border: 1px solid %2; padding: 4px; }
)").arg(K1::paper, K1::field, QString::number(K1::buttonHeight - 10), K1::accent, K1::railStart,
        QString::number(K1::buttonHeight), K1::ink, K1::tooltip);
    qApp->setStyleSheet(typography + surfaces + tools + inputs);
}

K1::Transfer::Transfer(QWidget *parent) : QWidget(parent) {
    setFixedHeight(touch);
    motion.setStartValue(0.0);
    motion.setEndValue(1.0);
    motion.setLoopCount(-1);
    motion.setDuration(transferMs);
    motion.setEasingCurve(QEasingCurve::InOutCubic);
    connect(&motion, &QVariantAnimation::valueChanged, this, [this] { update(); });
}

void K1::Transfer::setIcons(const QIcon &start, const QIcon &object, const QIcon &end) {
    source = start;
    item = object;
    destination = end;
    update();
}

void K1::Transfer::setRunning(bool play) {
    running = play;
    if (running && isVisible() && !item.isNull()) {
        if (motion.state() == QAbstractAnimation::Stopped)
            motion.start();
        else if (motion.state() == QAbstractAnimation::Paused)
            motion.resume();
    } else if (motion.state() == QAbstractAnimation::Running) {
        motion.pause();
    }
}

void K1::Transfer::showEvent(QShowEvent *) {
    setRunning(running);
}

void K1::Transfer::hideEvent(QHideEvent *) {
    if (motion.state() == QAbstractAnimation::Running)
        motion.pause();
}

void K1::Transfer::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    const int distance = qMin(width() - touch, touch * 3);
    const int direction = isRightToLeft() ? -1 : 1;
    const int start = (width() - direction * distance) / 2;
    const int end = width() - start;
    const auto square = [this](int center, int side) {
        return QRect(center - side / 2, (height() - side) / 2, side, side);
    };
    // The item passes behind the endpoints. No opacity or shape changes.
    const double t = motion.state() == QAbstractAnimation::Stopped ? 0.5 : motion.currentValue().toDouble();
    item.paint(&painter, square(qRound(start + (end - start) * t), pad));
    source.paint(&painter, square(start, row));
    destination.paint(&painter, square(end, row));
}
