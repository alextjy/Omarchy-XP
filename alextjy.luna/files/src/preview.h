#pragma once

#include <QStringList>

class QWidget;
class QDialog;
class QJsonObject;

namespace Preview {
struct Sheet {
    struct Row {
        int number;
        QStringList cells;
    };
    QString name;
    QList<Row> rows;
    int columns = 0;
};

struct Document {
    QString text;
    QList<Sheet> sheets;
    QList<int> headings;
    QString error;
    bool truncated = false;
};

QDialog *show(QWidget *parent, const QString &path);
void compress(QWidget *parent, const QStringList &paths);
QString encodePicture(const QString &path, const QString &output, const QByteArray &format, int quality, int limit);
QString writePicture(const QString &path, const QByteArray &format, int quality, int limit,
                     QString &output, const QString &destination = {});
Document readDocument(const QString &path);
QString documentText(const QString &path);
QJsonObject read(const QString &path, const QJsonObject &args);
}
