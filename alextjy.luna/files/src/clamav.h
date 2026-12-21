#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QSet>
#include <QTimer>
#include <QWidget>
#include <functional>

class QTreeWidget;
class QPushButton;
class QComboBox;
class QLabel;
class QProcess;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QJsonObject;

namespace ClamAV {
struct Detection {
    QDateTime time;
    QString path;
    QString threat;
    QString origin = {};
    QString key() const;
    bool operator==(const Detection &) const = default;
};

struct History {
    QDateTime updated;
    QList<Detection> detections;
    QHash<QString, QString> handled;
    void readLine(QString line, QDateTime time = {});
    void readJournal(const QByteArray &data);
    void sortAndMerge();
    void loadLocal();
    QList<Detection> filtered(bool includeHandled) const;
    int recentDetections(const QDateTime &now) const;
};

QString dataDirectory();
QStringList scanOptions();
bool saveDetections(const QList<Detection> &items);
void askAgent(QWidget *parent, const QJsonObject &report);
QJsonObject analysis(const QJsonObject &evidence);
QList<Detection> isolatedItems();
QString detectionLabel(const QString &value);
bool confirmDetection(const Detection &item, const std::function<bool()> &cancelled = {});

class Threats : public QWidget {
    Q_OBJECT
public:
    Threats();
    void display(const History &history, bool readable, bool partial);
    void showPending();
    void setBusy(bool busy);

signals:
    void working(bool busy);
    void checkFile(const QString &path, const Detection &item);

private:
    int selectedRow() const;
    void populate();
    void controls();
    void apply(const QString &action);

    History history;
    QList<Detection> rows;
    QComboBox *filter;
    QTreeWidget *table;
    QLabel *note;
    QPushButton *quarantine, *remove, *dismiss, *restore;
    QPushButton *virusTotal, *agent;
    bool busy = false, readable = false, partial = false;
};

class Scan : public QWidget {
    Q_OBJECT
public:
    Scan();
    void setBusy(bool busy);
    void quickScan();

signals:
    void changed();
    void working(bool busy);
    void review();
    void checkFile(const QString &path);

private:
    enum class Phase { Idle, Scanning, Stopping };
    void startScan();
    void readOutput(bool final);
    void finish(int code);
    void options();
    void targets();

    QProcess *process;
    QComboBox *mode;
    QLineEdit *path;
    QPlainTextEdit *output;
    QProgressBar *progress;
    QLabel *summary;
    QWidget *settings;
    QPushButton *start, *cancel, *results, *agent;
    QByteArray buffer;
    QSet<QString> matches;
    QStringList signatures;
    QString lastScanned;
    int scanned = 0, found = 0;
    Phase phase = Phase::Idle;
    QTimer stopDeadline;
    bool saveFailed = false;
};

QJsonObject control(const QString &operation, const QJsonObject &args);
QJsonObject controlScan(QJsonObject changes, bool reset = false);
QString handle(const Detection &item, const QString &action, bool isolated);
int printStatus();
int editConfiguration(const QString &name, const QString &file);
int run();
}
