#pragma once

#include <QHash>
#include <QMutex>
#include <QPromise>
#include <QString>
#include <atomic>
#include <memory>

namespace Files {
enum class Action { NewFolder, NewFile, Copy, Move, Link, Trash, Erase, Restore, Compress, Extract, ExtractHere,
                    TestArchive, UpdateArchive };

enum class Conflict { KeepBoth, Skip, ReplaceFiles };

enum class ArchivePhase { Scanning, Checking, Processing, Verifying, Saving };

// The dialog samples this snapshot on its own timer. Codec callbacks never
// queue a GUI event for every file or every buffer.
struct ArchiveActivity {
    QMutex mutex;
    int item = -1;
    ArchivePhase phase = ArchivePhase::Scanning;
    QString member;
    qint64 done = 0;
    qint64 total = 0;
};

struct ArchiveOptions {
    bool encryptNames = false;
    bool solid = true;
    bool verify = false;
    qint64 volumeSize = 0;
    Conflict conflict = Conflict::KeepBoth;
    QStringList remove;
    QString renameFrom;
    QString renameTo;
};

struct Mount {
    int id = 0;
    QByteArray type;
    QByteArray source;
    bool readOnly = false;
};

using Mounts = QHash<QString, Mount>;

Mounts mountTable();

// Keep the selected filesystem open through conflict prompts, staging and
// publication. A detached mount must never redirect a copy to its parent disk.
class CopyDirectory {
public:
    explicit CopyDirectory(const QString &path);
    ~CopyDirectory();
    Q_DISABLE_COPY(CopyDirectory)
    QString path() const;
    bool matches(const QString &folder) const;

private:
    const int descriptor;
};

// An independently mounted vault or volume can disappear while a conflict
// prompt is open. Keep the validated directory and source identities together.
struct MountedDestination {
    QString folder;
    QStringList sources;
    QList<QByteArray> identities;
    std::shared_ptr<CopyDirectory> directory;
};

struct Change {
    Action action;
    QString from;
    QString to;
    // Undo may run after a different process replaced the destination.
    QByteArray expected = {};
    QByteArray replace = {};
    QStringList members = {};
    // Renaming back changes ctime again. Keep the identity from before
    // the original move so older undo steps can follow the same file.
    QByteArray previous = {};
    QByteArray passphrase = {};
    int compressionLevel = -1; // Use the format's default unless the user chose a level.
    ArchiveOptions archive = {};
    std::shared_ptr<CopyDirectory> directory = {};

    bool isArchive() const {
        return action == Action::Compress || action == Action::Extract || action == Action::ExtractHere
            || action == Action::TestArchive || action == Action::UpdateArchive;
    }
};

struct Result {
    QString error;
    QList<Change> undo;
    QStringList created;
    QHash<QByteArray, QByteArray> restored;
    int completed = 0;
    bool passwordRequired = false;
};

bool exists(const QString &path);
bool validName(const QString &name);
QByteArray identity(const QString &path);
QString availableName(const QString &path, const QStringList &reserved = {});
QString external(const QString &program, const QStringList &arguments, const std::atomic_bool *stop = nullptr);
Result apply(const QList<Change> &changes, QPromise<Result> *progress = nullptr,
             const std::atomic_bool *stop = nullptr, ArchiveActivity *activity = nullptr);
}
