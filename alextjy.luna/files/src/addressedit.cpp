#include "addressedit.h"
#include "catalog.h"
#include "k1.h"

#include <QApplication>
#include <QClipboard>
#include <QFileInfo>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QProcess>
#include <QTimer>
#include <QToolButton>
#include <memory>

namespace {
void addTerminalAction(QMenu &menu, const QString &path) {
    if (!path.startsWith('/') || !QFileInfo(path).isDir())
        return;
    menu.addSeparator();
    menu.addAction(QObject::tr("Open in terminal"), &menu, [path, &menu] {
        if (!QProcess::startDetached("xdg-terminal-exec", {}, path))
            QMessageBox::warning(menu.parentWidget(), QObject::tr("Open in terminal"),
                                 QObject::tr("Cannot open the default terminal in %1.").arg(path));
    });
}
}

AddressEdit::AddressEdit() : overflow(new QToolButton(this)), ancestors(new QMenu(this)) {
    setStyleSheet(QString(R"(
        QToolButton { padding: 0; border: 1px solid transparent; border-radius: %1px; background: %2; color: %3; }
        QToolButton[current="true"] { color: %4; font-weight: 600; }
        QToolButton:hover { border-color: %5; background: %6; }
        QToolButton:pressed { background: %7; }
    )").arg(QString::number(K1::radius), K1::paper, K1::muted, K1::activeText,
             K1::line, K1::hover, K1::active));
    overflow->setText("«");
    overflow->setToolTip(tr("Parent folders"));
    overflow->setAccessibleName(overflow->toolTip());
    overflow->setFocusPolicy(Qt::NoFocus);
    overflow->setMenu(ancestors);
    overflow->setPopupMode(QToolButton::InstantPopup);
    overflow->hide();
}

void AddressEdit::setLocation(const QString &path) {
    location = path;
    for (auto *button : std::as_const(segments)) {
        button->hide();
        button->deleteLater();
    }
    segments.clear();
    auto add = [this](const QString &name, const QString &path) {
        auto *button = new QToolButton(this);
        button->setFocusPolicy(Qt::NoFocus);
        button->setCursor(Qt::PointingHandCursor);
        button->setProperty("path", path);
        button->setProperty("current", path == location);
        button->installEventFilter(this);
        button->setAccessibleName(name);
        button->setAccessibleDescription(path);
        button->setToolTip(Qt::convertFromPlainText(path));
        button->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(button, &QToolButton::clicked, this, [this, path] { emit navigate(path); });
        connect(button, &QWidget::customContextMenuRequested, this, [this, button, path](QPoint point) {
            QMenu menu(this);
            menu.addAction(tr("Go to folder"), this, [this, path] { emit navigate(path); });
            menu.addAction(tr("Open in New Tab"), this, [this, path] { emit openTab(path); });
            menu.addAction(tr("Copy path"), this, [path] { QApplication::clipboard()->setText(path); });
            addTerminalAction(menu, path);
            menu.exec(button->mapToGlobal(point));
        });
        segments.append(button);
    };
    if (path.startsWith('/')) {
        add("/", "/");
        QString parent;
        for (const auto &folder : path.split('/', Qt::SkipEmptyParts)) {
            parent += '/' + folder;
            add(folder, parent);
        }
    } else {
        add(locationName(path), path);
    }
    showPath();
}

void AddressEdit::arrange() {
    if (editing || segments.isEmpty())
        return;
    // Always reserve a click target for switching to the plain path.
    constexpr int gap = 11;
    int available = qMax(0, width() - 36);
    int first = segments.size();
    for (int i = segments.size() - 1; i >= 0; --i) {
        auto *button = segments.at(i);
        button->ensurePolished();
        const int w = button->fontMetrics().horizontalAdvance(button->accessibleName()) + 12;
        const int room = qMax(0, available - (i ? 23 : 0));
        if (w > room && first < segments.size())
            break;
        button->setFixedWidth(qMin(w, room));
        button->setText(button->fontMetrics().elidedText(button->accessibleName(), Qt::ElideMiddle,
                                                  qMax(0, button->width() - 8)).replace("&", "&&"));
        available -= w + gap;
        first = i;
    }
    ancestors->clear();
    overflow->setGeometry(0, 0, 21, height());
    overflow->setVisible(first > 0);
    int x = first ? 23 : 0;
    for (int i = 0; i < segments.size(); ++i) {
        auto *button = segments.at(i);
        button->setVisible(i >= first);
        if (i < first) {
            const auto path = button->property("path").toString();
            ancestors->addAction(button->accessibleName().replace("&", "&&"), this, [this, path] { emit navigate(path); });
        } else {
            button->setGeometry(x, 0, button->width(), height());
            x += button->width() + gap;
        }
    }
    update();
}

bool AddressEdit::eventFilter(QObject *object, QEvent *event) {
    if (event->type() == QEvent::MouseButtonPress &&
        static_cast<QMouseEvent *>(event)->button() == Qt::MiddleButton) {
        emit openTab(object->property("path").toString());
        return true;
    }
    return QLineEdit::eventFilter(object, event);
}

void AddressEdit::editPath() {
    editing = true;
    overflow->hide();
    for (auto *button : std::as_const(segments))
        button->hide();
    setFocus(Qt::ShortcutFocusReason);
    selectAll();
    update();
}

void AddressEdit::showPath() {
    editing = false;
    setText(location.startsWith('/') ? location : locationName(location));
    arrange();
}

void AddressEdit::resizeEvent(QResizeEvent *event) {
    QLineEdit::resizeEvent(event);
    arrange();
}

void AddressEdit::focusInEvent(QFocusEvent *event) {
    QLineEdit::focusInEvent(event);
    if (event->reason() == Qt::TabFocusReason || event->reason() == Qt::BacktabFocusReason
        || event->reason() == Qt::OtherFocusReason)
        editPath();
}

void AddressEdit::focusOutEvent(QFocusEvent *event) {
    QLineEdit::focusOutEvent(event);
    if (editing && event->reason() != Qt::PopupFocusReason)
        QTimer::singleShot(0, this, [this] {
            if (editing && !hasFocus())
                showPath();
        });
}

void AddressEdit::mousePressEvent(QMouseEvent *event) {
    if (!editing && event->button() == Qt::LeftButton) {
        editPath();
        return;
    }
    QLineEdit::mousePressEvent(event);
}

void AddressEdit::contextMenuEvent(QContextMenuEvent *event) {
    std::unique_ptr<QMenu> menu(editing ? createStandardContextMenu() : new QMenu(this));
    if (!editing)
        menu->addAction(tr("Copy current path"), this, [this] { QApplication::clipboard()->setText(location); });
    addTerminalAction(*menu, location);
    menu->exec(event->globalPos());
}

void AddressEdit::paintEvent(QPaintEvent *event) {
    if (editing)
        return QLineEdit::paintEvent(event);
    QPainter painter(this);
    painter.fillRect(rect(), palette().base());
    painter.setPen(QColor(K1::muted));
    for (auto *button : std::as_const(segments))
        if (button->isVisible() && button != segments.last())
            painter.drawText(QRect(button->geometry().right() + 1, 0, 11, height()), Qt::AlignCenter, "›");
}
