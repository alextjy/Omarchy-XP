#pragma once

#include "archives.h"

#include <QDir>
#include <QSet>
#include <archive.h>
#include <archive_entry.h>
#include <memory>
#include <sys/stat.h>

namespace Archives {
struct Source {
    QString file;
    QString name;
    struct stat info;
    QByteArray link;
};

bool openRegular(QFile &file, const QString &path, const struct stat *expected = nullptr);
QString memberPath(const QString &name);
QString unsafePath();
bool selected(const QString &name, const QSet<QString> &members, QSet<QString> *remaining = nullptr);
using Entry = std::unique_ptr<archive_entry, decltype(&archive_entry_free)>;

// Both readers write through the same path checks, including link targets.
class Disk {
public:
    explicit Disk(const QString &folder);
    QString begin(archive_entry *entry, const QString &name);
    QString write(const void *buffer, size_t size, qint64 offset);
    QString finish();
    QString close();

private:
    QDir root;
    std::unique_ptr<archive, decltype(&archive_write_free)> writer{archive_write_disk_new(), archive_write_free};
};

struct Existing {
    quint32 index;
    QString newPath;
};

QString writeSeven(const Files::Change &change, const QList<Source> &sources, const QString &output,
                   Task &task, const QList<Existing> &kept = {});
QString readSeven(const Files::Change &change, unsigned char format, Listing *listing, Disk *disk, Task &task);
}
