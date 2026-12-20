#pragma once

#include <QListView>
#include <QStyledItemDelegate>
#include "catalog.h"

class QScrollArea;
class QToolButton;
class QVBoxLayout;

namespace Sidebar {
QScrollArea *bluePane();
QVBoxLayout *panel(QScrollArea *area);
QVBoxLayout *groupBox(QVBoxLayout *parent, const QString &title, QSet<QString> *collapsed = nullptr,
                      bool special = false);
QToolButton *link(QVBoxLayout *layout, const QString &title, const QString &icon, std::function<void()> action);
}

void applySkin();
void applySkinFont();
void resizeForScreen(QWidget *window, QSize preferred);
QWidget *scrollPage(QWidget *content);
QFont lunaFont(int pixelSize);
QIcon art(const QString &name);
QIcon fileIcon(const Entry &entry);
QImage readImage(const QString &file, QSize size);

enum class View { Filmstrip, Thumbnails, Tiles, Icons, List, Details };

class IconView : public QListView {
    Q_OBJECT
public:
    explicit IconView(Catalog *catalog);
    void configure(View mode, bool grouped);
    void selectAll() override;
    void doItemsLayout() override;
    View mode = View::Tiles;

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void updateGeometries() override;

private:
    void fitGrid();
    Catalog *catalog;
    bool grouped = false;
    QList<QPair<int, QString>> headings;
    int contentHeight = 0;
};

class NameDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void setEditorData(QWidget *editor, const QModelIndex &index) const override;
};

class FileDelegate : public NameDelegate {
public:
    explicit FileDelegate(IconView *view) : NameDelegate(view), view(view) {}
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return view->gridSize(); }
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option,
                              const QModelIndex &index) const override;

private:
    QPixmap thumbnail(const Entry &entry) const;
    IconView *view;
    mutable QSet<QString> loading;
};
