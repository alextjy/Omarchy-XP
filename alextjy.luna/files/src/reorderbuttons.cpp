#include "reorderbuttons.h"
#include "k1.h"

#include <QApplication>
#include <QMouseEvent>
#include <QScrollArea>

ReorderButtons::ReorderButtons(QBoxLayout *layout, const QList<QToolButton *> &buttons,
                               std::function<void(int, int)> move)
    : QObject(layout), layout(layout), buttons(buttons), move(std::move(move)),
      marker(new QWidget(layout->parentWidget())) {
    marker->setAttribute(Qt::WA_TransparentForMouseEvents);
    marker->setStyleSheet(QString("background: %1;").arg(K1::accent));
    marker->hide();
    for (auto *button : buttons)
        button->installEventFilter(this);
}

void ReorderButtons::reset() {
    marker->hide();
    pressed->setDown(false);
    if (dragging)
        pressed->setCursor(originalCursor);
    pressed = nullptr;
    dragging = false;
}

int ReorderButtons::destination(QToolButton *source, QPoint point) {
    const bool vertical = layout->direction() == QBoxLayout::TopToBottom;
    auto bounds = buttons.first()->geometry().united(buttons.last()->geometry());
    // Allow the pointer to stray a little across the narrow axis.
    if (!bounds.adjusted(-16, -12, 16, 12).contains(point)) {
        marker->hide();
        return -1;
    }
    int slot = 0;
    for (auto *button : std::as_const(buttons)) {
        const auto center = button->geometry().center();
        const int offset = vertical ? point.y() - center.y() : point.x() - center.x();
        if (offset < 0 || (offset == 0 && slot < buttons.indexOf(source)))
            break;
        ++slot;
    }
    const bool end = slot == buttons.size();
    const auto rect = end ? buttons.last()->geometry() : buttons.at(slot)->geometry();
    if (vertical)
        marker->setGeometry(rect.left(), end ? rect.bottom() : rect.top() - 1, rect.width(), 2);
    else
        marker->setGeometry(end ? rect.right() : rect.left() - 1, rect.top(), 2, rect.height());
    marker->show();
    marker->raise();
    return slot > buttons.indexOf(source) ? slot - 1 : slot;
}

bool ReorderButtons::eventFilter(QObject *object, QEvent *event) {
    auto *button = static_cast<QToolButton *>(object);
    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick) {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton) {
            pressed = button;
            origin = mouse->position().toPoint();
            originalCursor = button->cursor();
            // Delay activation until release so a long press can still start a drag.
            button->setDown(true);
            return true;
        }
        return false;
    }
    if (button != pressed)
        return false;
    if (event->type() == QEvent::Hide || event->type() == QEvent::UngrabMouse) {
        reset();
        return false;
    }
    if (event->type() != QEvent::MouseMove && event->type() != QEvent::MouseButtonRelease)
        return false;
    const auto *mouse = static_cast<QMouseEvent *>(event);
    const bool released = event->type() == QEvent::MouseButtonRelease;
    if (released && mouse->button() != Qt::LeftButton)
        return false;
    const auto point = mouse->position().toPoint();
    if (!dragging && (point - origin).manhattanLength() < QApplication::startDragDistance()) {
        if (released) {
            reset();
            if (button->rect().contains(point))
                button->click();
        }
        return true;
    }
    dragging = true;
    button->setDown(false);
    button->setCursor(Qt::ClosedHandCursor);
    if (!released && layout->direction() == QBoxLayout::TopToBottom) {
        for (auto *parent = button->parentWidget(); parent; parent = parent->parentWidget()) {
            if (auto *area = qobject_cast<QScrollArea *>(parent)) {
                const auto local = button->mapTo(area->widget(), point);
                area->ensureVisible(local.x(), local.y(), 0, 24);
                break;
            }
        }
    }
    const int to = destination(button, button->mapToParent(point));
    if (released) {
        reset();
        const int from = buttons.indexOf(button);
        if (to >= 0 && to != from) {
            layout->removeWidget(button);
            layout->insertWidget(to, button);
            buttons.move(from, to);
            move(from, to);
        }
    }
    return true;
}
