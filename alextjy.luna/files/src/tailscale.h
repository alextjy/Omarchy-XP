#pragma once

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTime>
#include <QTimer>
#include <QWidget>
#include <functional>

QJsonObject legacyTailscaleSettings(const QJsonObject &raw);

class QLabel;
class QComboBox;
class QLineEdit;
class QPushButton;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;
class NetworkField;

class NetworkPlaces final : public QWidget {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.alextjy.LunaTailscale")
public:
    NetworkPlaces();
    ~NetworkPlaces() override;

public slots:
    Q_SCRIPTABLE void present(bool settings);

protected:
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    enum class SettingsPage { None, General, Routing };
    enum class Interruption { None, Cancelled, TimedOut };

    void fitPanes();
    QWidget *connectionBar();
    QWidget *taskPane();
    QWidget *devicePane();
    QWidget *localOverview();
    QWidget *selectionBar();
    QWidget *statusBar();
    void refreshIfVisible();
    void setStatus(const QJsonObject &next);
    void readBackground(QProcess *&query, const QStringList &args,
                        std::function<void(bool, const QJsonDocument &, const QString &)> complete);
    void refresh();
    void refreshProfiles();
    void clearProfiles();
    void start(const QStringList &args, bool elevated = false);
    void interrupt(Interruption reason);
    void finish(bool success);
    void controls();
    void populateIdentity();
    void populate();
    void filter();
    void updateSelection();
    QTreeWidgetItem *selectedDevice() const;
    void copyAddress(const QString &address);
    void testConnection();
    void showDevice();
    void showTools(const QString &command = {}, const QString &arguments = {});
    void switchAccount();
    void loginOutput();
    void editSettings(const QJsonObject &prefs, SettingsPage page);

    QWidget *taskPanel;
    QWidget *devicePanel;
    QLabel *logo;
    QToolButton *paneSwitch;
    QLabel *headline;
    NetworkField *identity;
    QWidget *overview;
    NetworkField *computer;
    NetworkField *addresses;
    NetworkField *tailnet;
    NetworkField *dns;
    QLabel *dnsTitle;
    NetworkField *exitNode;
    NetworkField *expiry;
    QLabel *count;
    QLabel *totals;
    QWidget *networkDetails;
    QWidget *placeholder;
    QLabel *empty;
    QPushButton *resetFilter;
    QWidget *deviceActions;
    NetworkField *selection;
    QToolButton *copyDevice;
    QToolButton *test;
    QToolButton *details;
    NetworkField *message;
    QLabel *hint;
    QPushButton *showNotice;
    QLabel *version;
    QPushButton *toggle;
    QPushButton *reload;
    QToolButton *properties;
    QToolButton *routing;
    QToolButton *tools;
    QToolButton *copy;
    QToolButton *accounts;
    QToolButton *add;
    QToolButton *logout;
    QTreeWidget *devices;
    QLineEdit *search;
    QComboBox *deviceFilter;
    QProcess process;
    QProcess *pollQuery = nullptr;
    QProcess *profileQuery = nullptr;
    QElapsedTimer profileAge;
    QTimer timeout;
    QTimer copied;
    QTime lastRefresh;
    int online = 0;
    QJsonObject status;
    QJsonArray profiles;
    QStringList pendingChanges;
    QStringList authorize;
    QString error;
    QString notice;
    QString loginMessage;
    QByteArray loginBuffer;
    SettingsPage requestedPage = SettingsPage::None;
    Interruption interruption = Interruption::None;
    bool profilesDenied = false;
    bool refreshPending = false;
};

QString tailscaleDeviceName(const QJsonObject &device);
int runTailscale(bool settings);
