#pragma once

#include <QJsonObject>
#include <QProcess>
#include <QSet>
#include <QTemporaryFile>
#include <QWidget>
#include <memory>

class QBoxLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QSplitter;
class QScrollArea;
class QTabBar;
class QTextEdit;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

inline const QStringList corePackageSources{"Omarchy", "Pacman", "AUR", "mise", "Plugins"};
inline const QStringList packageSources = corePackageSources + QStringList{"npm", "uv", "Flatpak", "AppImage"};
QString sourceTitle(const QString &source);
QString packageHelper(const QString &name);

class PackageBrowser final : public QWidget {
    Q_OBJECT
public:
    PackageBrowser();
    ~PackageBrowser() override;
    void refresh();
    void setReport(QJsonObject report);
    void enableUpdates(bool enabled);
    bool loading() const;
    QWidget *navigation() const;
    int installedCount() const;
    QString summary() const { return listSummary; }
    QStringList issues() const { return errors; }
    QIcon sourceIcon(const QString &source) const { return icons.value(source); }

signals:
    void statusChanged();
    void packageRequested(const QStringList &arguments, const QString &title);

private:
    class DetailLabel;
    enum Page { Installed, Updates, Discover };
    enum Reason { All, Explicit, Dependency, Orphan };
    struct ListState {
        QString text;
        QString current;
        QSet<QString> selected;
        int scroll = 0;
        int column = 0;
        Qt::SortOrder order = Qt::AscendingOrder;
    };
    struct Search {
        QString text;
        QString source;
        QJsonObject results;
    };
    void resizeEvent(QResizeEvent *event) override;
    void fitPanes();
    void connectQuery(QProcess &process, bool search);
    void selectSource(const QString &source);
    void rememberList();
    void selectPage(int index);
    void updateSearch();
    bool matchesSearch() const;
    void findPackages();
    void indexPackages();
    void populate(bool restore = true);
    void filter(bool matchName = false);
    void showListStatus(const QList<QJsonObject> &visible);
    void selectionChanged();
    void showDetails();
    void addDependencies(QTreeWidgetItem *parent, const QString &field, const QJsonObject &pkg);
    QList<QJsonObject> targets(const QString &action) const;
    void copyNames();
    void chooseAppImage(bool replace);
    void editAppImage();
    bool configureAppImage(const QJsonObject &installed, const QString &path = {}, const QByteArray &identity = {});
    void manage(const QString &action);
    bool confirm(const QList<QJsonObject> &plan, const QString &action, const QString &verb,
                 const QString &heading, bool repository);

    QScrollArea *sidebar;
    QToolButton *filterMenu;
    QHash<QString, QToolButton *> filters;
    QHash<Reason, QToolButton *> reasons;
    QWidget *reasonPane;
    QHash<QString, QIcon> icons;
    QTabBar *tabs;
    QHBoxLayout *toolbar;
    QLabel *pageTitle;
    QLineEdit *term;
    QPushButton *search;
    QToolButton *addImage;
    QPushButton *editImage;
    QPushButton *replaceImage;
    QLabel *empty;
    QPushButton *findOnline;
    QTreeWidget *table;
    QSplitter *split;
    QWidget *list;
    QWidget *details;
    QBoxLayout *detailHeader;
    QToolButton *toggleDetails;
    QWidget *detailContent;
    DetailLabel *title;
    DetailLabel *description;
    QTextEdit *updateDetails;
    QLabel *metadata;
    QTreeWidget *dependencies;
    QTreeWidget *dependents;
    QPushButton *install;
    QPushButton *remove;
    QPushButton *upgrade;
    QPushButton *back;

    QProcess inventory;
    QProcess lookup;
    std::unique_ptr<QTemporaryFile> imageOptions;
    QJsonObject local;
    QJsonObject report;
    Search discovery;
    QHash<QString, QJsonObject> packages;
    QHash<QString, QJsonObject> updates;
    QList<QJsonObject> history;
    QList<QJsonObject> selection;
    Page page = Installed;
    Reason reason = All;
    QHash<Page, ListState> views;
    QString listSummary;
    QString channel;
    QStringList errors;
    bool canUpdate = false;
};
