#pragma once

#include "diskusage.h"
#include <QWidget>

namespace DiskUsage {
QList<int> rankedItems(const Tree &tree, int folder, Metric metric, bool logical,
                       const QString &filter = {}, bool candidates = false);

class Treemap final : public QWidget {
    Q_OBJECT
public:
    Treemap();
    void display(Snapshot tree, const QList<int> &items, Metric metric, bool logical, int depth);
    void highlight(int selection, const QSet<int> &marks);
    void moveSelection(int key);
    void zoomBy(double factor, QPointF anchor);

signals:
    void selected(int id);
    void activated(int id);
    void markRequested(int id);
    void showRequested(int id);
    void upRequested();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    bool event(QEvent *event) override;

private:
    struct Tile {
        QRect rect;
        int id;
        int level;
        int category;
        int others;
        bool expanded;
    };
    void layoutTiles();
    void place(const QList<int> &ids, QRect area, int level, int category);
    int hit(QPoint point) const;
    void constrainPan();
    double zoom = 1;
    QPointF origin;
    QPointF drag;
    Snapshot tree;
    QList<int> items;
    Metric metric = Metric::Size;
    bool logical = false;
    int depth = 4;
    int selection = -1;
    QSet<int> marks;
    QList<Tile> tiles;
};
}
