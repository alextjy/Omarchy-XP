#include "language.h"
#include "explorer.h"

#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLibraryInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QWindow>

Language::Language() {
    path = qEnvironmentVariable("OMARCHY_LANGUAGE_FILE");
    if (path.isEmpty())
        path = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/omarchy/language";
    path = QFileInfo(path).absoluteFilePath();
    refresh();
}

void Language::refresh() {
    QFile setting(path);
    QString code = setting.open(QIODevice::ReadOnly) ? QString::fromUtf8(setting.read(64)).trimmed() : QString();
    static const QRegularExpression validCode(
        R"(^([a-z]{2,3})(?:[-_]Latn)?(?:[-_]([a-z]{2}|[0-9]{3}))?(?:\.utf-?8)?$)",
        QRegularExpression::CaseInsensitiveOption);
    const auto match = validCode.match(code);
    code = match.hasMatch() ? match.captured(1).toLower() : "en";
    const bool useSpanish = code == "es";
    if (match.hasCaptured(2))
        code += "-" + match.captured(2).toUpper();
    // Match Omarchy Translations.qml's regional fallback while keeping the
    // regional locale for Qt controls, dates and numerical formatting.
    QString catalogCode = code;
    if (!QFile::exists(":/i18n/" + code + ".json")) {
        catalogCode = useSpanish ? "es-MX" : code.section('-', 0, 0);
        if (!QFile::exists(":/i18n/" + catalogCode + ".json"))
            catalogCode = code = "en";
    }
    if (code == current)
        return;

    const bool reloading = !current.isEmpty();
    if (reloading) {
        qApp->removeTranslator(this);
        qApp->removeTranslator(&controls);
    }
    current = code;
    QLocale::setDefault(QLocale(code));
    QApplication::setLayoutDirection(QLocale().textDirection());
    strings = {};
    QFile catalog(":/i18n/" + catalogCode + ".json");
    if (catalog.open(QIODevice::ReadOnly))
        strings = QJsonDocument::fromJson(catalog.readAll()).object();
    if (controls.load(QLocale(), "qtbase", "_", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        QCoreApplication::installTranslator(&controls);
    if (!strings.isEmpty())
        QCoreApplication::installTranslator(this);
    if (qobject_cast<QApplication *>(QCoreApplication::instance()))
        QApplication::setApplicationDisplayName(locationName(computer));
    if (reloading) {
        K1::applyFont();
        emit changed();
    }
}

void Language::followChanges() {
    connect(&watcher, &QFileSystemWatcher::fileChanged, this, &Language::refreshWhenIdle);
    connect(&watcher, &QFileSystemWatcher::directoryChanged, this, &Language::refreshWhenIdle);
    refreshWhenIdle();
}

void Language::refreshWhenIdle() {
    // FileManager1 and LocalSend can hide dialogs without closing the last
    // primary window. Wait for each visible surface before reloading all text.
    watchChanges(watcher, {path});
    disconnect(waiting);
    for (auto *window : QGuiApplication::topLevelWindows()) {
        if (!window->isVisible())
            continue;
        waiting = connect(window, &QWindow::visibleChanged, this, &Language::refreshWhenIdle, Qt::QueuedConnection);
        return;
    }
    refresh();
}

QString Language::translate(const char *, const char *text, const char *, int) const {
    return strings.value(QString::fromUtf8(text)).toString();
}

QString fileCount(quint64 count) {
    return (count == 1 ? QObject::tr("%1 file") : QObject::tr("%1 files")).arg(QLocale().toString(count));
}

QString folderCount(quint64 count) {
    return (count == 1 ? QObject::tr("%1 folder") : QObject::tr("%1 folders")).arg(QLocale().toString(count));
}

QString itemCount(quint64 count) {
    return (count == 1 ? QObject::tr("%1 item") : QObject::tr("%1 items")).arg(QLocale().toString(count));
}

QString objectCount(quint64 count) {
    return (count == 1 ? QObject::tr("%1 object") : QObject::tr("%1 objects")).arg(QLocale().toString(count));
}

QString displayTime(const QTime &time) {
    // Preserve seconds in status reports, without a time zone on every row.
    const QLocale locale;
    return locale.toString(time, locale.timeFormat(QLocale::LongFormat).remove('t').trimmed());
}

QString displayTimestamp(const QDateTime &time) {
    if (!time.isValid())
        return {};
    return QLocale().toString(time.date(), QLocale::ShortFormat) + " " + displayTime(time.time());
}
