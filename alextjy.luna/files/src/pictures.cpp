#include "preview.h"
#include "conversion.h"

#include <QImageReader>
#include <QImageWriter>
#include <QPainter>
#include <QDir>
#include <QTemporaryDir>

QString Preview::encodePicture(const QString &path, const QString &output, const QByteArray &format,
                               int quality, int limit) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (limit > 0 && size.isValid() && qMax(size.width(), size.height()) > limit)
        reader.setScaledSize(size.scaled(limit, limit, Qt::KeepAspectRatio));
    auto image = reader.read();
    if (image.isNull())
        return reader.errorString();
    if (format == "jpg" && image.hasAlphaChannel()) {
        QImage opaque(image.size(), QImage::Format_RGB32);
        opaque.fill(Qt::white);
        QPainter(&opaque).drawImage(0, 0, image);
        image = opaque;
    }
    QImageWriter writer(output, format);
    if (format == "png")
        writer.setCompression(100);
    else
        writer.setQuality(quality);
    writer.setOptimizedWrite(true);
    return writer.write(image) ? QString() : writer.errorString();
}

QString Preview::writePicture(const QString &path, const QByteArray &format, int quality, int limit,
                              QString &output, const QString &destination) {
    if (!destination.isEmpty()) {
        QTemporaryDir staging(QFileInfo(destination).absoluteDir().filePath(".luna-picture-XXXXXX"));
        if (!staging.isValid())
            return staging.errorString();
        QFile image(staging.filePath("picture"));
        const auto error = encodePicture(path, image.fileName(), format, quality, limit);
        if (!error.isEmpty())
            return error;
        if (!image.rename(destination))
            return image.errorString();
        output = destination;
        return {};
    }
    const auto result = Conversion::convert(path, {QString::fromLatin1(format), quality, limit}, false);
    output = result.path;
    return result.error;
}
