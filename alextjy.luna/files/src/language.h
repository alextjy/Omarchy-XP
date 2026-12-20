#pragma once

#include <QDateTime>
#include <QFileSystemWatcher>
#include <QJsonObject>
#include <QTranslator>

class Language final : public QTranslator {
    Q_OBJECT
public:
    Language();
    void followChanges();
    QString translate(const char *, const char *text, const char *, int) const override;
    bool isEmpty() const override { return strings.isEmpty(); }

signals:
    void changed();

private:
    void refresh();
    void refreshWhenIdle();
    QString path;
    QString current;
    QJsonObject strings;
    QTranslator controls;
    QFileSystemWatcher watcher;
    QMetaObject::Connection waiting;
};

QString fileCount(quint64 count);
QString folderCount(quint64 count);
QString itemCount(quint64 count);
QString objectCount(quint64 count);
QString displayTime(const QTime &time);
QString displayTimestamp(const QDateTime &time);
