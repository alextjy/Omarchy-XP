#pragma once

#include "operations.h"
#include <QJsonObject>

namespace Archives {
struct Item {
    QString path;
    bool directory;
    qint64 size;
    qint64 modified;
    bool encrypted = false;
    qint64 packed = -1;
    QString method = {};
    QString crc = {};
    bool link = false;
};

struct Listing {
    QList<Item> items;
    QString error;
    bool encrypted = false;
    bool encryptedNames = false;
};

using Phase = Files::ArchivePhase;
using Progress = std::function<void(qint64, qint64, Phase, const QString &)>;

struct Task {
    const std::atomic_bool *stop = nullptr;
    Progress progress = {};
    bool passwordRequired = false;
    Phase phase = Phase::Processing;
    int volumes = 0;

    bool canceled() const { return stop && stop->load(); }
    void report(qint64 bytes, qint64 total) const {
        if (progress)
            progress(bytes, total, phase, {});
    }
    void member(const QString &path) const {
        if (progress)
            progress(0, 0, phase, path);
    }
    void begin(Phase next) {
        phase = next;
        member({});
    }
    QString passwordError();
};

QStringList formats();
QJsonObject appImageMetadata(const QString &path, qint64 offset);
QStringList extensions();
QString patterns();
QString suffix(const QString &path);
QString baseName(const QString &path);
bool supportsEncryption(const QString &extension);
QString passwordError(const QByteArray &passphrase);
Listing list(const QString &path, const std::atomic_bool *stop = nullptr, const QByteArray &passphrase = {});
QString create(const Files::Change &change, const QString &output, Task &task);
QString extract(const Files::Change &change, const QString &folder, Task &task);
QString test(const Files::Change &change, Task &task);
QString update(const Files::Change &change, const QString &output, Task &task);
QString volumeName(const QString &path, int index);
}
