#include "terminal.h"

#include <QDir>
#include <QKeyEvent>
#include <QPainter>
#include <QScrollBar>
#include <fcntl.h>
#include <libtsm.h>
#include <pty.h>
#include <unistd.h>
#include <utmp.h>

UpdateTerminal::UpdateTerminal(QWidget *parent) : QAbstractScrollArea(parent) {
    QFont mono("monospace");
    mono.setStyleHint(QFont::Monospace);
    mono.setPixelSize(14);
    setFont(mono);
    cell = {fontMetrics().horizontalAdvance('M'), fontMetrics().height()};
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumHeight(120);
    viewport()->setCursor(Qt::IBeamCursor);
    connect(&reader, &QSocketNotifier::activated, this, &UpdateTerminal::drain);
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
    reader.setEnabled(true);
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
    drain();
    ::close(master);
    master = -1;
    emit completed(code);
}

void UpdateTerminal::send(const char *data, size_t length) {
    while (master >= 0 && length) {
        const auto written = ::write(master, data, length);
        if (written < 0 && errno == EINTR)
            continue;
        if (written <= 0)
            break;
        data += written;
        length -= written;
    }
}

void UpdateTerminal::keyPressEvent(QKeyEvent *event) {
    if (master < 0 || (event->modifiers() & Qt::ShiftModifier &&
                      (event->key() == Qt::Key_PageUp || event->key() == Qt::Key_PageDown)))
        return QAbstractScrollArea::keyPressEvent(event);

    verticalScrollBar()->setValue(verticalScrollBar()->maximum());
    QByteArray bytes = event->text().toUtf8();
    switch (event->key()) {
    case Qt::Key_Enter:
    case Qt::Key_Return: bytes = "\r"; break;
    case Qt::Key_Backspace: bytes = "\x7f"; break;
    case Qt::Key_Escape: bytes = "\x1b"; break;
    case Qt::Key_Left: bytes = "\x1b[D"; break;
    case Qt::Key_Right: bytes = "\x1b[C"; break;
    case Qt::Key_Up: bytes = "\x1b[A"; break;
    case Qt::Key_Down: bytes = "\x1b[B"; break;
    default: break;
    }
    send(bytes.constData(), bytes.size());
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
    painter.fillRect(viewport()->rect(), Qt::black);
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
    setStyleSheet("QPlainTextEdit { background: black; color: #eeeeee; }");
    connect(terminal, &UpdateTerminal::output, this, &TerminalOutput::appendOutput);
}

void TerminalOutput::appendOutput(const QByteArray &bytes) {
    // CSI, OSC and UTF-8 sequences may span reads. Preserve each progress
    // redraw on its own line even when the live terminal clears the screen.
    const QString decoded = decoder(bytes);
    QString text;
    text.reserve(decoded.size());
    for (QChar ch : decoded) {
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
