#include "treemap.h"
#include "k1.h"
#include "catalog.h"

#include <QDateTime>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <cmath>
#include <numeric>

namespace DiskUsage {
namespace {
constexpr int tileLimit = 96;
constexpr int legendHeight = 26;

enum Kind { Folder, Code, Media, Document, Synced, Cache, Git };
struct Swatch {
    QColor color;
    QString title;
};

QList<Swatch> legend(Metric metric) {
    if (metric == Metric::Age)
        return {{K1::plotGreen, QObject::tr("This week")}, {K1::plotBlue, QObject::tr("This month")},
                {K1::plotViolet, QObject::tr("This year")}, {K1::plotOrange, QObject::tr("Older")}};
    return {{K1::plotBlue, QObject::tr("Other")}, {K1::plotTeal, QObject::tr("Code")},
            {K1::plotViolet, QObject::tr("Media")}, {K1::plotGreen, QObject::tr("Documents")},
            {K1::plotTurquoise, QObject::tr("Synced")}, {K1::plotAmber, QObject::tr("Cache / builds")},
            {K1::plotRed, "Git"}};
}

bool candidate(const Tree &tree, int id) {
    const auto &node = tree.nodes[id];
    if (!node.directory())
        return false;
    static const QSet<QString> caches{".cache", "__pycache__", ".pytest_cache", ".stversions",
                                      ".mypy_cache", ".ruff_cache", ".parcel-cache"};
    if (caches.contains(node.name))
        return true;
    static const QHash<QString, QStringList> manifests{
        {"node_modules", {"package.json"}}, {"target", {"Cargo.toml", "pom.xml"}},
        {"build", {"CMakeLists.txt", "meson.build", "build.gradle", "build.gradle.kts"}},
        {"dist", {"package.json", "pyproject.toml"}}, {".next", {"package.json"}}
    };
    const auto found = manifests.constFind(node.name);
    if (found == manifests.cend())
        return false;
    const auto &parent = tree.nodes[node.parent];
    for (int child = parent.first; child < parent.first + parent.children; ++child)
        if (found->contains(tree.nodes[child].name))
            return true;
    return false;
}

int category(const Tree &tree, int id, int inherited) {
    const auto &node = tree.nodes[id];
    static const QHash<QString, Kind> directories{
        {"src", Code}, {"projects", Code}, {"code", Code}, {".git", Git}, {"sync", Synced},
        {"syncthing", Synced}, {"dropbox", Synced}, {"nextcloud", Synced},
        {"pictures", Media}, {"videos", Media},
        {"music", Media}, {"movies", Media}, {"documents", Document}, {"desktop", Document}
    };
    static const QSet<QString> media{"png", "jpg", "jpeg", "heic", "gif", "webp", "mp4", "mkv",
                                     "mov", "avi", "mp3", "wav", "flac", "webm", "m4a"};
    static const QSet<QString> documents{"doc", "docx", "pdf", "txt", "xls", "xlsx", "ppt", "pptx",
                                         "md", "odt", "ods", "epub"};
    static const QSet<QString> source{"c", "h", "cpp", "rs", "go", "py", "js", "ts", "java", "qml"};
    if (node.directory()) {
        if (candidate(tree, id))
            return Cache;
        const auto found = directories.constFind(node.name.toLower());
        return found == directories.cend() ? inherited : int(found.value());
    }
    if (inherited == Cache || inherited == Git)
        return inherited;
    const auto suffix = node.name.sliced(node.name.lastIndexOf('.') + 1).toLower();
    if (media.contains(suffix))
        return Media;
    if (documents.contains(suffix))
        return Document;
    return source.contains(suffix) ? Code : inherited;
}

int age(qint64 seconds) {
    const auto days = (QDateTime::currentSecsSinceEpoch() - seconds) / 86400;
    return days < 7 ? 0 : days < 30 ? 1 : days < 365 ? 2 : 3;
}

QString value(const Node &node, Metric metric, bool logical) {
    return metric == Metric::Files ? QLocale().toString(node.files) : prettySize(node.bytes(logical));
}

// Adapted from tobi/disktree's squarify (MIT, see LICENSE). Grow a strip
// while its worst aspect ratio improves. With descending areas only the
// largest and smallest member can have the worst ratio.
QList<QRect> squarify(QList<double> weights, QRectF area) {
    const double total = std::accumulate(weights.cbegin(), weights.cend(), 0.0);
    if (total <= 0 || area.isEmpty())
        return {};
    const double scale = area.width() * area.height() / total;
    for (auto &weight : weights)
        weight *= scale;
    QList<QRect> result;
    for (int start = 0; start < weights.size() && !area.isEmpty();) {
        const bool vertical = area.width() > area.height();
        const auto side = qMin(area.width(), area.height());
        auto ratio = [&](double sum, int last) {
            const double width = sum / side;
            return qMax(weights[start] / (width * width), width * width / weights[last]);
        };
        double sum = weights[start];
        int end = start + 1;
        while (end < weights.size() && ratio(sum + weights[end], end) <= ratio(sum, end - 1))
            sum += weights[end++];
        const auto strip = sum / side;
        double offset = vertical ? area.top() : area.left();
        for (int i = start; i < end; ++i) {
            const double length = weights[i] / strip;
            const QRectF tile = vertical ? QRectF(area.left(), offset, strip, length)
                                         : QRectF(offset, area.top(), length, strip);
            result.append(tile.intersected(area).toRect());
            offset += length;
        }
        if (vertical)
            area.setLeft(area.left() + strip);
        else
            area.setTop(area.top() + strip);
        start = end;
    }
    return result;
}
}

QList<int> rankedItems(const Tree &tree, int folder, Metric metric, bool logical,
                       const QString &filter, bool candidates) {
    QList<int> result;
    QList<int> pending{folder};
    while (!pending.isEmpty()) {
        const auto &parent = tree.nodes[pending.takeLast()];
        for (int id = parent.first; id < parent.first + parent.children; ++id) {
            const auto &node = tree.nodes[id];
            if ((!candidates || candidate(tree, id))
                && (filter.isEmpty() || node.name.contains(filter, Qt::CaseInsensitive)))
                result.append(id);
            else if (node.children)
                pending.append(id);
        }
    }
    std::sort(result.begin(), result.end(), [&](int a, int b) {
        const auto &left = tree.nodes[a], &right = tree.nodes[b];
        const auto x = left.weight(metric, logical), y = right.weight(metric, logical);
        return x == y ? left.name < right.name : x > y;
    });
    return result;
}

Treemap::Treemap() {
    setObjectName("diskMap");
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(240, 180);
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::Base);
    setAccessibleName(tr("Disk usage"));
}

void Treemap::display(Snapshot snapshot, const QList<int> &ids, Metric mode, bool apparent, int levels) {
    tree = std::move(snapshot);
    items = ids;
    metric = mode;
    logical = apparent;
    depth = levels;
    origin = {};
    zoom = 1;
    layoutTiles();
}

void Treemap::highlight(int id, const QSet<int> &marked) {
    selection = id;
    marks = marked;
    update();
}

void Treemap::resizeEvent(QResizeEvent *) {
    constrainPan();
    layoutTiles();
}

void Treemap::layoutTiles() {
    tiles.clear();
    if (tree) {
        const QSize canvas = QSize(width() - 2, height() - legendHeight - 1) * zoom;
        place(items, QRect(origin.toPoint() + QPoint(1, 1), canvas), 0, Folder);
    }
    update();
}

void Treemap::place(const QList<int> &ids, QRect area, int level, int inherited) {
    if (ids.isEmpty())
        return;
    QList<double> weights;
    const int count = qMin(tileLimit, int(ids.size()));
    // When everything is sparse or empty, give every item a hit target.
    const bool equal = tree->nodes[ids.first()].weight(metric, logical) == 0;
    double tail = 0;
    for (int i = 0; i < ids.size(); ++i) {
        const double weight = equal ? 1 : tree->nodes[ids[i]].weight(metric, logical);
        if (weight <= 0)
            break;
        if (i < count)
            weights.append(weight);
        else
            tail += weight;
    }
    // Keep the area of small entries and make them reachable via the list.
    int aggregate = -1;
    if (tail > 0) {
        aggregate = std::lower_bound(weights.cbegin(), weights.cend(), tail, std::greater<>()) - weights.cbegin();
        weights.insert(aggregate, tail);
    }
    const auto rectangles = squarify(weights, area);
    // Mixed-script file names can use a taller fallback face.
    const int header = qMax(fontMetrics().height(), font().pixelSize() + 5) + (level ? 4 : 7);
    for (int i = 0; i < rectangles.size(); ++i) {
        const auto box = rectangles[i].adjusted(0, 0, level ? -1 : -3, level ? -1 : -3);
        if (box.width() < 3 || box.height() < 3 || !rect().intersects(box))
            continue;
        if (i == aggregate) {
            tiles.append({box, -1, level, 0, int(ids.size()) - count, false});
            continue;
        }
        const int id = ids[i - (aggregate >= 0 && i > aggregate)];
        const auto &node = tree->nodes[id];
        const int kind = metric == Metric::Age ? age(node.modified) : category(*tree, id, inherited);
        const bool expand = node.children && level + 1 < depth && box.height() > header + 20 && box.width() > 55;
        tiles.append({box, id, level, kind, 0, expand});
        if (expand)
            place(rankedItems(*tree, id, metric, logical), box.adjusted(2, header, -1, -1), level + 1, kind);
    }
}

void Treemap::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setPen(QColor(K1::field));
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
    if (!tree)
        return;
    const auto colors = legend(metric);
    const auto font = fontMetrics();
    const int line = qMax(font.height(), this->font().pixelSize() + 5);
    painter.setClipRect(rect().adjusted(1, 1, -1, -legendHeight));
    QRect highlight;
    for (const auto &tile : std::as_const(tiles)) {
        const auto &box = tile.rect;
        const bool marked = tree->markedAncestor(tile.id, marks) >= 0;
        const QColor color = marked ? QColor(K1::plotSelected) : tile.others ? QColor(K1::plotOther) : colors[tile.category].color;
        painter.fillRect(box, color.lighter(117 + qMin(12, tile.level * 4)));
        painter.setPen(color.darker(113));
        painter.drawRect(box.adjusted(0, 0, -1, -1));
        if (!tile.level)
            painter.fillRect(box.left(), box.top(), box.width(), 3, color.darker(113));
        if (metric != Metric::Age && tile.category == Cache) {
            QColor hatch(K1::warmInk);
            hatch.setAlpha(38);
            painter.fillRect(box, QBrush(hatch, Qt::BDiagPattern));
        }
        if (tile.id == selection)
            highlight = box;
        auto label = box.adjusted(4, tile.level ? 2 : 5, -4, -2);
        if (label.width() < 16 || label.height() < line)
            continue;
        const QString name = tile.others ? tr("%1 more").arg(tile.others) : tree->nodes[tile.id].name;
        const auto size = tile.others ? QString() : value(tree->nodes[tile.id], metric, logical);
        const int sizeWidth = font.horizontalAdvance(size);
        painter.setPen(QColor(K1::railText));
        const bool twoLines = !tile.expanded && label.height() >= 2 * line && sizeWidth <= label.width();
        label.setHeight(line);
        if (twoLines)
            painter.drawText(label.translated(0, line), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, size);
        else if (label.width() > sizeWidth + 60) {
            painter.drawText(label, Qt::AlignVCenter | Qt::AlignRight | Qt::TextSingleLine, size);
            label.adjust(0, 0, -sizeWidth - 8, 0);
        }
        painter.setPen(QColor(K1::text));
        painter.drawText(label, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                         font.elidedText(name, Qt::ElideMiddle, label.width()));
    }
    if (tiles.isEmpty())
        painter.drawText(rect(), Qt::AlignCenter, tr("No items to display"));
    if (!highlight.isEmpty()) {
        painter.setPen(QPen(QColor(K1::warning), 3));
        painter.drawRect(highlight.adjusted(1, 1, -2, -2));
        painter.setPen(QPen(QColor(K1::hot), 2));
        painter.drawRect(highlight.adjusted(2, 2, -3, -3));
    }
    painter.setClipping(false);
    int left = 7;
    const int y = height() - legendHeight / 2;
    for (const auto &item : colors) {
        const auto length = font.horizontalAdvance(item.title);
        if (left + length + 19 > width())
            break;
        painter.fillRect(left, y - 5, 10, 10, item.color);
        painter.setPen(QColor(K1::railText));
        painter.drawText(QRect(left + 14, y - 11, length + 2, 22), Qt::AlignVCenter, item.title);
        left += length + 28;
    }
}

int Treemap::hit(QPoint point) const {
    if (point.y() >= height() - legendHeight)
        return -1;
    for (auto it = tiles.crbegin(); it != tiles.crend(); ++it)
        if (it->rect.contains(point))
            return it->id;
    return -1;
}

bool Treemap::event(QEvent *event) {
    if (event->type() == QEvent::ToolTip) {
        const auto *help = static_cast<QHelpEvent *>(event);
        const auto id = hit(help->pos());
        if (id >= 0) {
            const auto &node = tree->nodes[id];
            QToolTip::showText(help->globalPos(), tree->path(id) + "\n" + prettySize(node.bytes(logical)), this);
        } else {
            QToolTip::hideText();
        }
        return true;
    }
    return QWidget::event(event);
}

void Treemap::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::MiddleButton) {
        drag = event->position() - origin;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    const int id = hit(event->pos());
    if (id < 0)
        return;
    if (event->button() == Qt::RightButton)
        emit showRequested(id);
    else if (event->modifiers().testFlag(Qt::ControlModifier))
        emit markRequested(id);
    else
        emit selected(id);
}

void Treemap::mouseDoubleClickEvent(QMouseEvent *event) {
    const int id = hit(event->pos());
    if (id >= 0 && event->button() == Qt::LeftButton)
        emit activated(id);
}

void Treemap::constrainPan() {
    origin.setX(qBound((1 - zoom) * (width() - 2), origin.x(), 0.0));
    origin.setY(qBound((1 - zoom) * (height() - legendHeight - 1), origin.y(), 0.0));
}

void Treemap::zoomBy(double factor, QPointF anchor) {
    const double next = qBound(1.0, zoom * factor, 12.0);
    if (next == zoom)
        return;
    origin = anchor - (anchor - origin) * (next / zoom);
    zoom = next;
    constrainPan();
    layoutTiles();
}

void Treemap::mouseMoveEvent(QMouseEvent *event) {
    if (event->buttons().testFlag(Qt::MiddleButton)) {
        const auto previous = origin.toPoint();
        origin = event->position() - drag;
        constrainPan();
        if (origin.toPoint() != previous)
            layoutTiles();
    }
}

void Treemap::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::MiddleButton)
        unsetCursor();
}

void Treemap::wheelEvent(QWheelEvent *event) {
    if (event->modifiers().testFlag(Qt::ControlModifier))
        zoomBy(std::pow(1.25, event->angleDelta().y() / 120.0), event->position());
    else if (event->angleDelta().y() < 0)
        emit upRequested();
    else if (event->angleDelta().y() > 0) {
        const int id = hit(event->position().toPoint());
        if (id > 0 && tree->nodes[id].directory())
            emit activated(id);
    }
}

void Treemap::moveSelection(int key) {
    if (items.isEmpty())
        return;
    const auto current = std::find_if(tiles.cbegin(), tiles.cend(), [&](const Tile &tile) {
        return tile.id == selection;
    });
    if (current == tiles.cend()) {
        emit selected(items.first());
        return;
    }
    const bool horizontal = key == Qt::Key_Left || key == Qt::Key_Right;
    const int sign = key == Qt::Key_Left || key == Qt::Key_Up ? -1 : 1;
    double best = std::numeric_limits<double>::infinity();
    int next = -1;
    for (const auto &tile : std::as_const(tiles)) {
        if (tile.id < 0 || tree->nodes[tile.id].parent != tree->nodes[selection].parent)
            continue;
        const auto delta = tile.rect.center() - current->rect.center();
        const auto along = sign * (horizontal ? delta.x() : delta.y());
        const auto score = along + 2.0 * std::abs(horizontal ? delta.y() : delta.x());
        if (along > 0 && score < best) {
            best = score;
            next = tile.id;
        }
    }
    if (next >= 0)
        emit selected(next);
}
}
