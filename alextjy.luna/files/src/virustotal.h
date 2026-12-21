#pragma once

#include "clamav.h"
#include <QJsonObject>
#include <QTimer>

class QFutureWatcherBase;
class QNetworkAccessManager;
class QNetworkReply;
class QHttpMultiPart;

namespace ClamAV {
class VirusTotal : public QWidget {
    Q_OBJECT
public:
    explicit VirusTotal(QNetworkAccessManager *manager = nullptr);
    ~VirusTotal() override;
    void setFile(const QString &path, const Detection &item = {});

private:
    enum class Step { Lookup, UploadUrl, Upload, Analysis };
    bool busy() const { return preparing || reply || timer.isActive(); }
    void prepare(bool upload);
    void request(Step step, const QUrl &url);
    void received(Step step, const QJsonObject &response);
    void poll();
    void showReport(const QJsonObject &attributes, bool lookup);
    void stop();
    void finish(const QString &message);
    void controls();

    QNetworkAccessManager *network;
    QNetworkReply *reply = nullptr;
    QFutureWatcherBase *preparing = nullptr;
    QHttpMultiPart *form = nullptr;
    QTimer timer;
    QString folder, digest, analysis;
    int polls = 0;
    Detection detection;
    QJsonObject report;
    QLineEdit *key, *file;
    QPushButton *browse, *recent, *lookup, *upload, *cancel, *resume, *agent;
    QLabel *status;
    QPlainTextEdit *details;
};
}
