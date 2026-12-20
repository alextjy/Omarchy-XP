#pragma once

#include <QStringList>

class QWidget;
class QDialog;

namespace Preview {
QDialog *show(QWidget *parent, const QString &path);
void compress(QWidget *parent, const QStringList &paths);
QString writePicture(const QString &path, const QByteArray &format, int quality, int limit, QString &output);
QString documentText(const QString &path);
}
