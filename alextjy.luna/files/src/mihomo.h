#pragma once

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QWidget>
#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QStackedWidget;
class QTreeWidget;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QToolButton;
namespace K1 { class ValueLabel; }

class MihomoWindow final : public QWidget {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.alextjy.LunaMihomo")
public:
    MihomoWindow();

public slots:
    Q_SCRIPTABLE void present();

private:
    QWidget *generalPage();
    QWidget *portsPage();
    QWidget *tunPage();
    QWidget *groupsPage();
    QWidget *controllerPage();
    QWidget *advancedPage();
    QWidget *activityPage();
    QComboBox *choice(const QString &key, const QList<QPair<QString, QString>> &options);
    QCheckBox *check(const QString &key, const QString &label);
    QLineEdit *textField(const QString &key, const QString &hint);
    QLineEdit *listField(const QString &key, const QString &hint = {});
    QSpinBox *number(const QString &key);
    bool ready() const { return connected && !pending; }
    void controls();
    void notice(const QString &message, bool error = false);
    void request(const QByteArray &method, const QByteArray &path, const QJsonObject &body,
                 std::function<void(const QJsonObject &)> done);
    void refresh();
    void load(const QJsonObject &config);
    QJsonObject values(bool changedOnly = false) const;
    void apply(bool closeAfter);
    void sendChanges(const QJsonObject &edits, const QJsonObject &patch, bool closeAfter);
    void reloadFile();
    void loadYaml();
    void replaceConfig(const QJsonObject &body);
    void readActivity();
    void filterActivity();
    void activityControls();
    void runActivity(bool secondary);
    void readGroups(const QString &expected = {});
    void listNodes();
    void testLatency();
    void showLatency();
    void switchNode();

    inline static const QStringList portKeys{"mixed-port", "port", "socks-port", "redir-port", "tproxy-port"};
    QNetworkAccessManager network;
    QTabWidget *tabs;
    QLabel *status;
    QLabel *message;
    QPushButton *refreshButton;
    QPushButton *applyButton;
    QPushButton *okButton;
    QPushButton *reloadButton;
    QPushButton *yamlButton;
    QComboBox *host;
    QSpinBox *port;
    QLineEdit *secret;
    QWidget *controller;
    QWidget *groups;
    QWidget *ports;
    QWidget *activity;
    QListWidget *categories;
    QStackedWidget *sections;
    QComboBox *report;
    QTreeWidget *records;
    QLineEdit *recordSearch;
    QPushButton *recordAction;
    QPushButton *otherAction;
    QComboBox *group;
    QTreeWidget *nodes;
    QLineEdit *nodeSearch;
    QToolButton *probeSettings;
    QLineEdit *testUrl;
    QSpinBox *testTimeout;
    QPushButton *unpinButton;
    QPushButton *testButton;
    QMap<QString, QJsonObject> delays;
    QPushButton *switchButton;
    K1::ValueLabel *selectedNode;
    QMap<QString, QWidget *> fields;
    QMap<QString, QJsonValue> defaults;
    QJsonObject original;
    QString yamlDraft;
    QNetworkReply *pending = nullptr;
    bool connected = false;
};

int runMihomo();
