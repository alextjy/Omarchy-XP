#pragma once

#include <QAbstractScrollArea>
#include <QPlainTextEdit>
#include <QProcess>
#include <QSocketNotifier>
#include <QStringDecoder>

struct tsm_screen;
struct tsm_vte;

// The updater owns the controlling tty. sudo and package prompts control
// echo themselves, and keyboard input is never copied to the update report.
class UpdateTerminal : public QAbstractScrollArea {
    Q_OBJECT
public:
    explicit UpdateTerminal(QWidget *parent = nullptr);
    ~UpdateTerminal() override;
    void run(const QString &program, const QStringList &arguments);
    void interrupt() { send("\x03", 1); }

signals:
    void output(const QByteArray &bytes);
    void completed(int code);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;

private:
    void drain();
    void resizeScreen();
    void syncScrollBar();
    void finish(int code);
    void display(const QByteArray &bytes);
    void send(const char *data, size_t length);

    QProcess process;
    int master = -1;
    QSocketNotifier reader{QSocketNotifier::Read, this};
    tsm_screen *screen = nullptr;
    tsm_vte *vte = nullptr;
    QSize cell;
};

// A selectable history alongside the live VT screen. Only PTY output enters
// this document, including when the child turns off echo to read a password.
class TerminalOutput : public QPlainTextEdit {
public:
    explicit TerminalOutput(UpdateTerminal *terminal);

private:
    void appendOutput(const QByteArray &bytes);
    enum class Escape { None, Start, Intermediate, Csi, String, StringEnd };
    Escape escape = Escape::None;
    QStringDecoder decoder{QStringDecoder::Utf8};
    bool carriageReturn = false;
};
