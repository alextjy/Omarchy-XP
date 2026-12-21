#pragma once

#include <QGuiApplication>
#include <QPointer>
#include <QStyleHints>
#include <QWheelEvent>

// Qt Wayland reports 12 angle units per surface unit. Keep Qt's integer
// pixel rounding error out of the conversion, especially for slow gestures.
class ScrollDistance {
    QPointer<QObject> target;
    qreal remainder = 0;
    bool scaled = false;

    // Preserve timestamp, device, gesture phase and horizontal movement.
    struct Update : QWheelEvent {
        Update(const QWheelEvent &event, int pixels) : QWheelEvent(event) {
            m_pixelDelta.setY(pixels);
        }
    };

public:
    bool filter(QObject *receiver, QEvent *event) {
        if (event->type() != QEvent::Wheel || dynamic_cast<Update *>(event))
            return false;
        auto *wheel = static_cast<QWheelEvent *>(event);
        if (target != receiver || wheel->phase() != Qt::ScrollUpdate) {
            target = receiver;
            remainder = 0;
            scaled = false;
        }
        const int angle = wheel->angleDelta().y();
        const int pixels = wheel->pixelDelta().y();
        if (wheel->source() != Qt::MouseEventSynthesizedBySystem ||
            wheel->phase() != Qt::ScrollUpdate || !angle || wheel->modifiers() != Qt::NoModifier)
            return false;

        // A handler may have already converted these deltas. Allow one
        // pixel for Wayland's carry between successive rounded frames.
        if (qAbs(pixels * 12.0 - angle) >= 12)
            scaled = true;
        if (scaled)
            return false;
        const qreal step = QGuiApplication::styleHints()->wheelScrollLines() * 24.0;
        const qreal distance = remainder + angle * step / 120.0;
        const int adjusted = qRound(distance);
        remainder = distance - adjusted;
        if (adjusted == pixels)
            return false;
        Update update(*wheel, adjusted);
        QCoreApplication::sendEvent(receiver, &update);
        wheel->setAccepted(update.isAccepted());
        return true;
    }
};
