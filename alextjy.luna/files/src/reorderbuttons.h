#pragma once

#include <QBoxLayout>
#include <QToolButton>
#include <functional>

// Only the listed buttons participate. Navigation buttons, "Add to
// Favorites" and other commands in the same layout stay in place.
class ReorderButtons final : public QObject {
public:
    ReorderButtons(QBoxLayout *layout, const QList<QToolButton *> &buttons,
                   std::function<void(int, int)> move);

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    int destination(QToolButton *source, QPoint point);
    void reset();

    QBoxLayout *layout;
    QList<QToolButton *> buttons;
    std::function<void(int, int)> move;
    QWidget *marker;
    QCursor originalCursor;
    QPoint origin;
    QToolButton *pressed = nullptr;
    bool dragging = false;
};
