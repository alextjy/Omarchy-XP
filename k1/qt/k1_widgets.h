#pragma once

#include "k1.h"
#include <QFont>
#include <QIcon>
#include <QLabel>
#include <QVariantAnimation>
#include <QWidget>
#include <functional>

class QAbstractItemView;
class QFormLayout;
class QHBoxLayout;
class QScrollArea;
class QTabBar;
class QTabWidget;
class QToolButton;
class QVBoxLayout;

namespace K1 {
enum class RailRole { Section, Destination, Action, Option };
void install();
void applyFont();
QString buttonLabel(QString title);
void railLink(QToolButton *button, const QString &title, const QIcon &icon);
QToolButton *railButton(const QString &title, const QIcon &icon, RailRole role = RailRole::Action);
QFont font(int pixelSize = body);
QScrollArea *railArea();
QVBoxLayout *panel(QScrollArea *area);
QVBoxLayout *toolLayout(QWidget *window);
QVBoxLayout *dialogLayout(QWidget *window);
QVBoxLayout *controlGroup(QVBoxLayout *layout);
QFormLayout *form(QVBoxLayout *layout);
QHBoxLayout *header(QWidget *banner);
void band(QVBoxLayout *layout, QWidget *content, QWidget *navigation, const QString &section = {});
QHBoxLayout *footer(QVBoxLayout *layout, QWidget *navigation = nullptr);
void headingLabel(QLabel *label);
QTabBar *navigation();
QTabWidget *pages();
QVBoxLayout *railLayout(QScrollArea *area);
QVBoxLayout *railGroup(QVBoxLayout *panel, const QString &title, bool expanded = true,
                       const std::function<void(bool)> &onToggled = {});
void rows(QAbstractItemView *view, int height);
QFont monoFont(int pixelSize = small);
QFont readingFont(int pixelSize = body);

// Accessible names and tooltips retain the unabridged value.
class ValueLabel final : public QLabel {
public:
    explicit ValueLabel(Qt::TextElideMode mode = Qt::ElideMiddle);
    void display(const QString &value);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void updateText();
    Qt::TextElideMode mode;
    QString full;
};

class Transfer final : public QWidget {
public:
    explicit Transfer(QWidget *parent = nullptr);
    void setIcons(const QIcon &source, const QIcon &item, const QIcon &destination);
    void setRunning(bool running);

protected:
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;

private:
    QIcon source, item, destination;
    QVariantAnimation motion;
    bool running = false;
};
}
