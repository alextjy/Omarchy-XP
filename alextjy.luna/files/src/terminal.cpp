#include "terminal.h"
#include "k1.h"
#include "skin.h"

#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QDir>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QScrollBar>
#include <fcntl.h>
#include <libtsm.h>
#include <pty.h>
#include <unistd.h>
#include <utmp.h>

UpdateTerminal::UpdateTerminal(QWidget *parent) : QAbstractScrollArea(parent) {
    setFont(K1::monoFont(K1::small));
    cell = {fontMetrics().horizontalAdvance('M'), fontMetrics().height()};
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    setFocusPolicy(Qt::StrongFocus);
    setInputMethodHints(Qt::ImhSensitiveData | Qt::ImhNoPredictiveText);
    setMinimumHeight(120);
    viewport()->setCursor(Qt::IBeamCursor);
    setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        if (master < 0)
            return;
        auto *menu = new QMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        auto *action = menu->addAction(tr("Paste"), this, &UpdateTerminal::paste);
        action->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
        menu->popup(viewport()->mapToGlobal(pos));
    });
    connect(&reader, &QSocketNotifier::activated, this, &UpdateTerminal::drain);
    connect(&writer, &QSocketNotifier::activated, this, &UpdateTerminal::flushInput);
    connect(&process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        finish(status == QProcess::NormalExit ? code : -1);
    });
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            display(process.errorString().toUtf8());
            finish(-1);
        }
    });
}

UpdateTerminal::~UpdateTerminal() {
    process.disconnect(this);
    reader.setEnabled(false);
    writer.setEnabled(false);
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(1000);
    }
    if (master >= 0)
        ::close(master);
    if (vte)
        tsm_vte_unref(vte);
    if (screen)
        tsm_screen_unref(screen);
}

void UpdateTerminal::run(const QString &program, const QStringList &arguments) {
    const auto writeBack = [](tsm_vte *, const char *bytes, size_t size, void *data) {
        static_cast<UpdateTerminal *>(data)->send(bytes, size);
    };
    int slave;
    if (tsm_screen_new(&screen, nullptr, nullptr) < 0 ||
        tsm_vte_new(&vte, screen, writeBack, this, nullptr, nullptr) < 0 ||
        openpty(&master, &slave, nullptr, nullptr, nullptr) < 0) {
        emit completed(-1);
        return;
    }
    tsm_screen_set_max_sb(screen, 10000);
    if (fcntl(master, F_SETFL, O_NONBLOCK) < 0) {
        ::close(slave);
        ::close(master);
        master = -1;
        emit completed(-1);
        return;
    }
    reader.setSocket(master);
    writer.setSocket(master);
    reader.setEnabled(true);
    setAttribute(Qt::WA_InputMethodEnabled);
    resizeScreen();

    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("TERM", "xterm-256color");
    process.setProcessEnvironment(environment);
    process.setWorkingDirectory(QDir::homePath());
    process.setInputChannelMode(QProcess::ForwardedInputChannel);
    process.setProcessChannelMode(QProcess::ForwardedChannels);
    process.setChildProcessModifier([this, slave] {
        ::close(master);
        if (login_tty(slave) < 0)
            process.failChildProcessModifier("login_tty", errno);
    });
    process.start(program, arguments);
    ::close(slave);
    setFocus();
}

void UpdateTerminal::drain() {
    char buffer[16384];
    qsizetype received = 0;
    for (;;) {
        const auto size = ::read(master, buffer, sizeof buffer);
        if (size > 0) {
            tsm_vte_input(vte, buffer, size);
            emit output(QByteArray(buffer, size));
            // Yield during long package builds. finish() disables the
            // notifier first so the final drain always consumes the tail.
            received += size;
            if (reader.isEnabled() && received >= 256 * 1024)
                break;
        } else if (size == 0 || errno != EINTR) {
            if (size == 0 || errno != EAGAIN)
                reader.setEnabled(false);
            break;
        }
    }
    syncScrollBar();
    viewport()->update();
}

void UpdateTerminal::display(const QByteArray &bytes) {
    tsm_vte_input(vte, bytes.constData(), bytes.size());
    emit output(bytes);
    viewport()->update();
}

void UpdateTerminal::finish(int code) {
    reader.setEnabled(false);
    writer.setEnabled(false);
    pendingInput.clear();
    setAttribute(Qt::WA_InputMethodEnabled, false);
    drain();
    ::close(master);
    master = -1;
    emit completed(code);
}

bool UpdateTerminal::send(const char *data, size_t length) {
    if (master < 0 || !length)
        return false;
    pendingInput.append(data, length);
    return flushInput();
}

bool UpdateTerminal::writeInput(const QByteArray &bytes) {
    if (master < 0 || bytes.isEmpty())
        return false;
    verticalScrollBar()->setValue(verticalScrollBar()->maximum());
    const bool accepted = send(bytes.constData(), bytes.size());
    if (accepted)
        emit inputSent();
    return accepted;
}

bool UpdateTerminal::flushInput() {
    while (!pendingInput.isEmpty()) {
        const auto written = ::write(master, pendingInput.constData(), pendingInput.size());
        if (written < 0 && errno == EINTR)
            continue;
        if (written < 0 && errno == EAGAIN) {
            writer.setEnabled(true);
            return true;
        }
        if (written <= 0) {
            pendingInput.clear();
            writer.setEnabled(false);
            return false;
        }
        pendingInput.remove(0, written);
    }
    writer.setEnabled(false);
    return true;
}

bool UpdateTerminal::event(QEvent *event) {
    // QWidget normally moves focus before keyPressEvent can see Tab.
    if (master >= 0 && event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Tab && key->modifiers() == Qt::NoModifier) {
            keyPressEvent(key);
            return true;
        }
    }
    return QAbstractScrollArea::event(event);
}

void UpdateTerminal::inputMethodEvent(QInputMethodEvent *event) {
    writeInput(event->commitString().toUtf8());
    event->accept();
}

QVariant UpdateTerminal::inputMethodQuery(Qt::InputMethodQuery query) const {
    if (screen && query == Qt::ImCursorRectangle) {
        const QPoint cursor(tsm_screen_get_cursor_x(screen) * cell.width(),
                            tsm_screen_get_cursor_y(screen) * cell.height());
        return QRect(viewport()->pos() + cursor, cell);
    }
    return QAbstractScrollArea::inputMethodQuery(query);
}

void UpdateTerminal::paste() {
    // A clipboard newline must not answer this or the following prompt.
    auto text = QApplication::clipboard()->text();
    text.removeIf([](QChar ch) { return ch.category() == QChar::Other_Control; });
    writeInput(text.toUtf8());
    setFocus();
}

void UpdateTerminal::keyPressEvent(QKeyEvent *event) {
    if (master < 0 || (event->modifiers() & Qt::ShiftModifier &&
                      (event->key() == Qt::Key_PageUp || event->key() == Qt::Key_PageDown)))
        return QAbstractScrollArea::keyPressEvent(event);

    const auto modifiers = event->modifiers();
    if ((event->key() == Qt::Key_V && modifiers == (Qt::ControlModifier | Qt::ShiftModifier)) ||
        (event->key() == Qt::Key_Insert && modifiers == Qt::ShiftModifier)) {
        paste();
        return;
    }
    if (modifiers == Qt::ControlModifier && event->key() >= Qt::Key_A && event->key() <= Qt::Key_Z) {
        const char control = event->key() - Qt::Key_A + 1;
        writeInput(QByteArray(1, control));
        return;
    }
    const auto cursorKey = [this](char key) {
        const bool application = tsm_vte_get_flags(vte) & TSM_VTE_FLAG_CURSOR_KEY_MODE;
        return QByteArray(application ? "\x1bO" : "\x1b[") + key;
    };
    QByteArray bytes = event->text().toUtf8();
    switch (event->key()) {
    case Qt::Key_Tab: bytes = "\t"; break;
    case Qt::Key_Enter:
    case Qt::Key_Return: bytes = "\r"; break;
    case Qt::Key_Backspace: bytes = "\x7f"; break;
    case Qt::Key_Escape: bytes = "\x1b"; break;
    case Qt::Key_Delete: bytes = "\x1b[3~"; break;
    case Qt::Key_Home: bytes = cursorKey('H'); break;
    case Qt::Key_End: bytes = cursorKey('F'); break;
    case Qt::Key_PageUp: bytes = "\x1b[5~"; break;
    case Qt::Key_PageDown: bytes = "\x1b[6~"; break;
    case Qt::Key_Left: bytes = cursorKey('D'); break;
    case Qt::Key_Right: bytes = cursorKey('C'); break;
    case Qt::Key_Up: bytes = cursorKey('A'); break;
    case Qt::Key_Down: bytes = cursorKey('B'); break;
    default: break;
    }
    writeInput(bytes);
}

void UpdateTerminal::scrollContentsBy(int, int dy) {
    if (dy > 0)
        tsm_screen_sb_up(screen, dy);
    else if (dy < 0)
        tsm_screen_sb_down(screen, -dy);
    viewport()->update();
}

void UpdateTerminal::resizeEvent(QResizeEvent *event) {
    QAbstractScrollArea::resizeEvent(event);
    resizeScreen();
}

void UpdateTerminal::resizeScreen() {
    if (!screen)
        return;
    winsize size{};
    size.ws_col = qMax(1, viewport()->width() / cell.width());
    size.ws_row = qMax(1, viewport()->height() / cell.height());
    tsm_screen_resize(screen, size.ws_col, size.ws_row);
    verticalScrollBar()->setPageStep(size.ws_row);
    syncScrollBar();
    if (master >= 0)
        ioctl(master, TIOCSWINSZ, &size);
}

void UpdateTerminal::syncScrollBar() {
    QSignalBlocker block(verticalScrollBar());
    verticalScrollBar()->setMaximum(tsm_screen_sb_get_line_count(screen));
    verticalScrollBar()->setValue(tsm_screen_sb_get_line_pos(screen));
}

void UpdateTerminal::paintEvent(QPaintEvent *) {
    QPainter painter(viewport());
    painter.fillRect(viewport()->rect(), QColor(K1::black));
    if (!screen)
        return;
    struct Canvas {
        QPainter &painter;
        QSize cell;
        int ascent;
    } canvas{painter, cell, fontMetrics().ascent()};
    tsm_screen_draw(screen, [](tsm_screen *, uint64_t, const uint32_t *text, size_t length,
                               unsigned width, unsigned x, unsigned y, const tsm_screen_attr *attr,
                               tsm_age_t, void *data) {
        auto &canvas = *static_cast<Canvas *>(data);
        auto &painter = canvas.painter;
        QColor fg(attr->fr, attr->fg, attr->fb), bg(attr->br, attr->bg, attr->bb);
        if (attr->inverse)
            std::swap(fg, bg);
        const QPoint at(x * canvas.cell.width(), y * canvas.cell.height());
        painter.fillRect(QRect(at, QSize(width * canvas.cell.width(), canvas.cell.height())), bg);
        if (length) {
            painter.setPen(fg);
            const auto *chars = reinterpret_cast<const char32_t *>(text);
            painter.drawText(at + QPoint(0, canvas.ascent), QString::fromUcs4(chars, length));
        }
        return 0;
    }, &canvas);
}

TerminalOutput::TerminalOutput(UpdateTerminal *terminal) {
    setReadOnly(true);
    setUndoRedoEnabled(false);
    setFont(terminal->font());
    setStyleSheet(QString("QPlainTextEdit { background: %1; color: %2; border: none; }").arg(K1::ink, K1::paper));
    connect(terminal, &UpdateTerminal::output, this, &TerminalOutput::appendOutput);
}

void TerminalOutput::appendOutput(const QByteArray &bytes) {
    // CSI, OSC and UTF-8 sequences may span reads. Preserve each progress
    // redraw on its own line even when the live terminal clears the screen.
    const QString decoded = decoder(bytes);
    QString text;
    text.reserve(decoded.size());
    for (QChar ch : decoded) {
        // CAN and SUB abort an unfinished escape sequence, including OSC.
        if (ch == '\x18' || ch == '\x1a') {
            escape = Escape::None;
            continue;
        }
        if (escape == Escape::String || escape == Escape::StringEnd) {
            if (ch == '\a' || (escape == Escape::StringEnd && ch == '\\'))
                escape = Escape::None;
            else
                escape = ch == '\x1b' ? Escape::StringEnd : Escape::String;
            continue;
        }
        if (ch == '\x1b') {
            escape = Escape::Start;
            continue;
        }
        if (escape == Escape::Start) {
            if (ch == '[')
                escape = Escape::Csi;
            else if (QStringLiteral("]PX^_").contains(ch))
                escape = Escape::String;
            else
                escape = ch >= ' ' && ch <= '/' ? Escape::Intermediate : Escape::None;
            continue;
        }
        if (escape != Escape::None) {
            if (ch >= (escape == Escape::Csi ? '@' : '0') && ch <= '~') {
                if (escape == Escape::Csi && (ch == 'J' || ch == 'H') && !carriageReturn)
                    text += '\n';
                escape = Escape::None;
            }
            continue;
        }
        if (ch == '\r' || ch == '\n') {
            if (!carriageReturn)
                text += '\n';
            carriageReturn = ch == '\r';
        } else if (ch == '\t' || ch.unicode() >= 32) {
            text += ch;
            carriageReturn = false;
        }
    }
    if (text.isEmpty())
        return;
    auto *bar = verticalScrollBar();
    const bool follow = !isVisible() || bar->value() == bar->maximum();
    QTextCursor end(document());
    end.movePosition(QTextCursor::End);
    end.insertText(text);
    if (follow)
        bar->setValue(bar->maximum());
}
