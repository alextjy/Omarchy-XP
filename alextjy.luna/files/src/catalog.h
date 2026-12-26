#pragma once

#include <QAbstractTableModel>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QIcon>
#include <QJsonObject>
#include <optional>

inline const QString computer = "computer:///";
inline const QString recycleBin = "trash:///";

struct Location {
    QString path;
    QString pattern = {};
    QString contents = {};
    bool recursive = true;

    bool searching() const { return !pattern.isEmpty() || !contents.isEmpty(); }
    bool folder() const { return path != computer && path != recycleBin; }
    bool operator==(const Location &) const = default;
};

struct Entry {
    QFileInfo file;
    QString name;
    QString icon;
    QString type;
    QString group;
    QString original;
    qint64 size = 0;
    qint64 free = -1;
    QStringList mounts = {};
    qint64 capacity = 0;
    QByteArray encryptedDevice = {};

    QString path() const { return file.filePath(); }
    bool disk() const { return capacity > 0; }
    bool operator==(const Entry &) const = default;
};

struct FileTotals {
    qint64 bytes = 0;
    qint64 largestFile = 0;
    qint64 allocated = 0;
    qint64 files = 0;
    qint64 folders = 0;
    QSize dimensions;
};

void measureFiles(QPromise<FileTotals> &job, const QList<Entry> &entries);
class QSettings;
QString folderViewKey(const Location &location, bool remember);
int savedView(const QSettings &settings, const Location &location);
bool toolbarVisible(const QSettings &settings);
QStringList toolbarOrder(const QSettings &settings);

QString prettySize(qint64 bytes);
QString locationName(const QString &path);
QJsonObject folderIcons();
QString locationIcon(const QString &path, const QJsonObject &icons = folderIcons());
QStringList favoritePaths();
void saveFavorites(const QStringList &paths);
QList<Entry> drives();
QList<Entry> diskEntries(const QByteArray &json);
QList<Entry> computerEntries(const QList<Entry> &disks);
QStringList trashFolders();
QString trashInfo(const QString &path);
Entry fileEntry(const QFileInfo &file);
QList<Entry> scan(const Location &location, bool hidden, QPromise<QList<Entry>> *job = nullptr);

class Catalog : public QAbstractTableModel {
    Q_OBJECT
public:
    enum Column { Name, Size, Type, Modified, Folder };
    struct Order {
        int column = Name;
        Qt::SortOrder direction = Qt::AscendingOrder;
        bool sortFavorites = false;

        bool operator==(const Order &) const = default;
        void arrange(QList<Entry> &items) const;
    };
    explicit Catalog(QObject *parent);
    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QMimeData *mimeData(const QModelIndexList &indexes) const override;
    QStringList mimeTypes() const override { return {"text/uri-list"}; }
    Qt::DropActions supportedDragActions() const override { return Qt::CopyAction | Qt::MoveAction | Qt::LinkAction; }
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    void sort(int column, Qt::SortOrder order) override;
    void resetLocation(const Location &location, const QString &filter, Order order);
    void replace(QList<Entry> rows, const Location &location, std::optional<Order> sortedBy = {});
    void setFilter(const QString &filter);
    Order order() const { return ordering; }
    int totalCount() const { return items.size(); }
    const Entry &at(int row) const { return items.at(filter.isEmpty() ? row : matches.at(row)); }
    QModelIndex find(const QString &path) const;

signals:
    void renamed(QString path, QString name);

private:
    void updateMatches();
    Location current;
    QList<Entry> items;
    QString filter;
    QList<int> matches;
    Order ordering;
};
