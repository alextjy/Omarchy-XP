#pragma once

#include "components.h"

#include <QStringList>
#include <atomic>

namespace Conversion {
enum class Kind { Image, Video, Audio, Pdf, Document, Spreadsheet, Presentation, Other };
enum class Mode { Compress, Convert, Upload };
struct Options {
    QString format;
    int quality = 82;
    int limit = 0;
    int preset = 1;
    Mode mode = Mode::Compress;
};

struct Output {
    QString path;
    QString error;
    qint64 bytes = 0;
};

Kind kind(const QString &path);
QStringList formats(Kind type, Mode mode);
QList<Component> dependencies(const QString &path, const Options &options);
// A batch can supply a private destination for the current upload.
Output convert(const QString &path, const Options &options, const std::atomic_bool &stop,
               const QString &destination = {});
}
