#pragma once

#include <QLineEdit>

class QToolButton;
class QMenu;

class AddressEdit final : public QLineEdit {
    Q_OBJECT
public:
    AddressEdit();
    void setLocation(const QString &path);
    void editPath();

signals:
    void navigate(const QString &path);
    void openTab(const QString &path);

protected:
    bool eventFilter(QObject *object, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void arrange();
    void showPath();
    QString location;
    bool editing = false;
    QList<QToolButton *> segments;
    QToolButton *overflow;
    QMenu *ancestors;
};
