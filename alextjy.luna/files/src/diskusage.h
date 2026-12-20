#pragma once

#include <QPromise>
#include <QSet>
#include <QStorageInfo>
#include <deque>
#include <memory>

namespace DiskUsage {
enum class Metric { Size, Files, Age };

struct Node {
    QString name;
    qint64 allocated = 0;
    qint64 apparent = 0;
    qint64 modified = 0;
    quint64 device = 0;
    quint64 inode = 0;
    qint64 changed = 0;
    long changedNanos = 0;
    int parent = -1;
    int first = -1;
    int children = 0;
    int files = 0;
    int folders = 0;

    bool directory() const { return first >= 0; }
    qint64 bytes(bool logical) const { return logical ? apparent : allocated; }
    qint64 weight(Metric metric, bool logical) const {
        return metric == Metric::Files ? files : bytes(logical);
    }
};

// Each directory owns a contiguous range of child indices. Only the root
// stores an absolute path. The worker publishes the tree once it is complete.
struct Tree {
    std::deque<Node> nodes;
    QString error;
    QStorageInfo volume;
    int skipped = 0;
    int unreadable = 0;
    bool hidden = true;

    QString path(int id) const;
    int find(const QString &path) const;
    int markedAncestor(int id, const QSet<int> &marks) const;
    bool canRemove(int id) const;
    bool unchanged(int id) const;
};

using Snapshot = std::shared_ptr<const Tree>;
Snapshot scan(const QString &folder, bool hidden, QPromise<Snapshot> *progress = nullptr);
void toggleMark(const Tree &tree, QSet<int> &marks, int id);
}
