#include "preview.h"
#include "operations.h"
#include "skin.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QComboBox>
#include <QDir>
#include <QFormLayout>
#include <QImageReader>
#include <QImageWriter>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QProgressDialog>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QtConcurrentRun>

QString Preview::writePicture(const QString &path, const QByteArray &format, int quality, int limit, QString &output) {
    output.clear();
    QFileInfo source(path);
    if (!source.isFile())
        return QObject::tr("Cannot open %1.").arg(path);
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
    const auto folder = source.absoluteDir();
    QTemporaryDir stage(folder.filePath(".luna-picture-XXXXXX"));
    if (!stage.isValid())
        return stage.errorString();
    const auto file = stage.filePath("image");
    QImageWriter writer(file, format);
    if (format == "png")
        writer.setCompression(100);
    else
        writer.setQuality(quality);
    writer.setOptimizedWrite(true);
    if (!writer.write(image))
        return writer.errorString();
    const auto name = source.completeBaseName() + "-compressed." + QString::fromLatin1(format);
    const auto destination = Files::availableName(folder.filePath(name));
    auto result = Files::apply({{Files::Action::Move, file, destination}});
    if (result.error.isEmpty())
        output = destination;
    return result.error;
}

void Preview::compress(QWidget *parent, const QStringList &paths) {
    if (paths.isEmpty())
        return;
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Compress pictures"));
    dialog.setWindowIcon(art("pictures"));
    auto *form = new QFormLayout(&dialog);
    auto *format = new QComboBox;
    for (const QByteArray &type : QList<QByteArray>{"jpg", "webp", "png"})
        if (QImageWriter::supportedImageFormats().contains(type))
            format->addItem(QString::fromLatin1(type.toUpper()), type);
    auto *quality = new QSpinBox;
    quality->setRange(1, 100);
    quality->setValue(82);
    quality->setSuffix("%");
    auto *limit = new QSpinBox;
    limit->setRange(0, 32768);
    limit->setSpecialValueText(QObject::tr("Original dimensions"));
    limit->setSuffix(QObject::tr(" px"));
    limit->setSingleStep(256);
    form->addRow(QObject::tr("Format"), format);
    form->addRow(QObject::tr("Quality"), quality);
    form->addRow(QObject::tr("Longest side"), limit);
    auto *note = new QLabel(QObject::tr("Save a copy of each picture next to the original with the suffix -compressed. "
                                       "JPEG uses a white background. Animated pictures use the first frame."));
    note->setWordWrap(true);
    note->setMinimumWidth(300);
    form->addRow(note);
    QObject::connect(format, &QComboBox::currentIndexChanged, &dialog, [=] {
        quality->setEnabled(format->currentData() != "png");
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(format->count() > 0);
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (!dialog.exec())
        return;

    QProgressDialog progress(QObject::tr("Compress pictures"), QObject::tr("Cancel"), 0, paths.size(), parent);
    progress.setWindowTitle(dialog.windowTitle());
    progress.setMinimumDuration(0);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    QFutureWatcher<QString> job;
    auto future = QtConcurrent::run([paths, type = format->currentData().toByteArray(), q = quality->value(),
                                     bound = limit->value()](QPromise<QString> &promise) {
        qint64 before = 0, after = 0;
        int completed = 0;
        QStringList errors;
        promise.setProgressRange(0, paths.size());
        for (const auto &path : paths) {
            if (promise.isCanceled())
                return;
            QString output;
            const auto error = writePicture(path, type, q, bound, output);
            if (error.isEmpty()) {
                before += QFileInfo(path).size();
                after += QFileInfo(output).size();
                ++completed;
            } else {
                errors << QFileInfo(path).fileName() + " — " + error;
            }
            promise.setProgressValue(completed + errors.size());
        }
        const auto saved = completed == 1 ? QObject::tr("%1 picture saved. %2 → %3")
                                          : QObject::tr("%1 pictures saved. %2 → %3");
        auto message = saved.arg(QLocale().toString(completed), prettySize(before), prettySize(after));
        if (!errors.isEmpty())
            message += "\n\n" + errors.mid(0, 10).join('\n');
        promise.addResult(message);
    });
    QObject::connect(&job, &QFutureWatcherBase::progressValueChanged, &progress, &QProgressDialog::setValue);
    QObject::connect(&progress, &QProgressDialog::canceled, &job, &QFutureWatcherBase::cancel);
    QObject::connect(&job, &QFutureWatcherBase::finished, &progress, &QDialog::accept);
    job.setFuture(future);
    if (progress.exec() == QDialog::Accepted && !future.isCanceled() && future.isFinished()) {
        QMessageBox message(QMessageBox::Information, dialog.windowTitle(), future.result(), QMessageBox::Ok, parent);
        message.setTextFormat(Qt::PlainText);
        message.exec();
    } else {
        future.cancel();
    }
}
