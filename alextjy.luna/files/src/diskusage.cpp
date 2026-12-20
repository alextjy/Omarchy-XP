#include "diskusage.h"
#include "catalog.h"
#include "language.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace DiskUsage {
namespace {
bool under(const QString &path, const QString &parent) {
    return path == parent || parent == "/" || path.startsWith(parent + '/');
}

struct Mount {
    QString path;
    QByteArray root;
    QByteArray btrfs;
};

QList<Mount> mountTable() {
    QFile file("/proc/self/mountinfo");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QList<Mount> result;
    for (const auto &line : file.readAll().split('\n')) {
        const auto fields = line.split(' ');
        const auto split = fields.indexOf("-", 6);
        if (split < 6 || split + 2 >= fields.size())
            continue;
        auto path = fields.at(4);
        path.replace("\\040", " ").replace("\\011", "\t").replace("\\012", "\n").replace("\\134", "\\");
        result.append({QFile::decodeName(path), fields.at(3),
                       fields.at(split + 1) == "btrfs" ? fields.at(split + 2) : QByteArray()});
    }
    return result;
}

struct Boundaries {
    QSet<QString> skip;
    QSet<QString> subvolumes;

    explicit Boundaries(const QString &root) {
        const auto mounts = mountTable();
        Mount base;
        for (const auto &mount : mounts)
            if (mount.path.size() > base.path.size() && under(root, mount.path))
                base = mount;
        QSet<QByteArray> seen{base.root};
        for (const auto &mount : mounts) {
            if (mount.path == root || !under(mount.path, root))
                continue;
            // Omarchy commonly mounts /home as a second Btrfs subvolume.
            if (!base.btrfs.isEmpty() && mount.btrfs == base.btrfs && !seen.contains(mount.root)
                && !mount.root.contains("snapshot") && !mount.path.contains("/.snapshots")) {
                subvolumes.insert(mount.path);
                seen.insert(mount.root);
            } else {
                skip.insert(mount.path);
            }
        }
    }
};

Node entry(const QString &name, int parent, const struct stat &st) {
    Node node;
    node.name = name;
    node.parent = parent;
    if (S_ISREG(st.st_mode) || S_ISLNK(st.st_mode)) {
        node.allocated = st.st_blocks * 512;
        node.apparent = st.st_size;
    }
    node.modified = st.st_mtime;
    node.device = st.st_dev;
    node.inode = st.st_ino;
    node.changed = st.st_ctim.tv_sec;
    node.changedNanos = st.st_ctim.tv_nsec;
    if (S_ISDIR(st.st_mode))
        node.first = 0;
    else if (S_ISREG(st.st_mode))
        node.files = 1;
    return node;
}

struct CloseDir {
    void operator()(DIR *dir) const { ::closedir(dir); }
};

std::unique_ptr<DIR, CloseDir> openFolder(const QString &path, const Node &node) {
    const auto fd = ::open(QFile::encodeName(path), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
        return {};
    struct stat st;
    if (::fstat(fd, &st) == 0 && node.inode == st.st_ino && node.device == st.st_dev) {
        if (auto *dir = ::fdopendir(fd))
            return std::unique_ptr<DIR, CloseDir>(dir);
    }
    ::close(fd);
    return {};
}
}

Snapshot scan(const QString &folder, bool hidden, QPromise<Snapshot> *progress) {
    auto tree = std::make_shared<Tree>();
    tree->hidden = hidden;
    const auto root = QFileInfo(folder).canonicalFilePath();
    struct stat st;
    if (root.isEmpty() || ::lstat(QFile::encodeName(root), &st) || !S_ISDIR(st.st_mode)) {
        tree->error = QObject::tr("Cannot open %1.").arg(folder);
        return tree;
    }
    tree->volume = QStorageInfo(root);
    const Boundaries boundaries(root);
    auto &nodes = tree->nodes;
    nodes.push_back(entry(root, -1, st));
    QSet<QPair<quint64, quint64>> links;
    QElapsedTimer timer;
    timer.start();
    qint64 bytes = nodes.front().allocated;
    if (progress)
        progress->setProgressRange(0, INT_MAX);

    for (int id = 0; id < int(nodes.size()); ++id) {
        if (progress && progress->isCanceled())
            return {};
        auto &parent = nodes[id];
        if (!parent.directory())
            continue;
        const auto path = tree->path(id);
        auto dir = openFolder(path, parent);
        if (!dir) {
            if (!id) {
                tree->error = QObject::tr("Cannot open %1.").arg(path);
                return tree;
            }
            ++tree->unreadable;
            continue;
        }
        parent.first = nodes.size();
        const QString prefix = path == "/" ? path : path + '/';
        while (true) {
            if (progress && progress->isCanceled())
                return {};
            errno = 0;
            const auto *record = ::readdir(dir.get());
            if (!record) {
                if (errno)
                    ++tree->unreadable;
                break;
            }
            const QByteArray raw(record->d_name);
            if (raw == "." || raw == ".." || (!hidden && raw.startsWith('.')))
                continue;
            const auto name = QFile::decodeName(raw);
            if (QFile::encodeName(name) != raw) {
                ++tree->unreadable;
                continue;
            }
            if (boundaries.skip.contains(prefix + name)) {
                ++tree->skipped;
                continue;
            }
            if (::fstatat(dirfd(dir.get()), record->d_name, &st, AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT)) {
                ++tree->unreadable;
                continue;
            }
            if (parent.device != st.st_dev && !boundaries.subvolumes.contains(prefix + name)) {
                ++tree->skipped;
                continue;
            }
            auto node = entry(name, id, st);
            if (S_ISREG(st.st_mode) && st.st_nlink > 1) {
                const QPair<quint64, quint64> key{st.st_dev, st.st_ino};
                if (links.contains(key))
                    node.allocated = node.apparent = 0;
                links.insert(key);
            }
            nodes.push_back(std::move(node));
            ++parent.children;
            bytes += nodes.back().allocated;
            if (progress && timer.elapsed() >= 150) {
                progress->setProgressValueAndText(nodes.size(), QObject::tr("Scanning… %1 · %2")
                    .arg(itemCount(nodes.size())).arg(prettySize(bytes)));
                timer.restart();
            }
        }
    }

    // Children always follow their parent, even in very deep directories.
    for (int id = int(nodes.size()) - 1; id > 0; --id) {
        if (progress && progress->isCanceled())
            return {};
        const auto &child = nodes[id];
        auto &parent = nodes[child.parent];
        parent.allocated += child.allocated;
        parent.apparent += child.apparent;
        parent.files += child.files;
        parent.folders += child.folders + child.directory();
    }
    return tree;
}

QString Tree::path(int id) const {
    if (!id)
        return nodes.front().name;
    QStringList parts;
    while (id > 0) {
        parts.prepend(nodes[id].name);
        id = nodes[id].parent;
    }
    return QDir(nodes.front().name).filePath(parts.join('/'));
}

int Tree::find(const QString &target) const {
    const auto &root = nodes.front().name;
    if (!under(target, root))
        return -1;
    int id = 0;
    for (const auto &part : target.mid(root.size()).split('/', Qt::SkipEmptyParts)) {
        const auto &parent = nodes[id];
        id = -1;
        for (int child = parent.first; child < parent.first + parent.children; ++child) {
            if (nodes[child].name == part) {
                id = child;
                break;
            }
        }
        if (id < 0)
            return -1;
    }
    return id;
}

int Tree::markedAncestor(int id, const QSet<int> &marks) const {
    while (id > 0 && !marks.contains(id))
        id = nodes[id].parent;
    return id > 0 ? id : -1;
}

void toggleMark(const Tree &tree, QSet<int> &marks, int id) {
    if (id <= 0)
        return;
    const int marked = tree.markedAncestor(id, marks);
    if (marked >= 0) {
        marks.remove(marked);
        return;
    }
    marks.removeIf([&](int child) {
        while (child > 0 && child != id)
            child = tree.nodes[child].parent;
        return child == id;
    });
    marks.insert(id);
}

bool Tree::unchanged(int id) const {
    const auto &node = nodes[id];
    struct stat st;
    return ::lstat(QFile::encodeName(path(id)), &st) == 0
        && node.device == st.st_dev && node.inode == st.st_ino
        && node.changed == st.st_ctim.tv_sec && node.changedNanos == st.st_ctim.tv_nsec;
}

bool Tree::canRemove(int id) const {
    if (id <= 0)
        return false;
    const QString target = path(id);
    if (under(QDir::homePath(), target) || QFileInfo(target).dir().canonicalPath() != path(nodes[id].parent))
        return false;
    for (auto *reserved : {"/bin", "/boot", "/dev", "/etc", "/lib", "/lib64", "/proc",
                           "/root", "/run", "/sbin", "/sys", "/usr", "/var/lib", "/nix/store"})
        if (under(target, reserved) || under(reserved, target))
            return false;
    const auto mounts = mountTable();
    return !mounts.isEmpty() && std::none_of(mounts.cbegin(), mounts.cend(), [&](const Mount &mount) {
        return under(mount.path, target);
    });
}
}
