#include "conversion.h"
#include "archives.h"
#include "preview.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImageReader>
#include <QImageWriter>
#include <QMimeDatabase>
#include <QProcess>
#include <QTemporaryDir>
#include <QUrl>
#include <csignal>

namespace Conversion {
Kind kind(const QString &path) {
    const auto suffix = QFileInfo(path).suffix().toLower();
    static const QHash<QString, Kind> documents{
        {"pdf", Kind::Pdf}, {"doc", Kind::Document}, {"docx", Kind::Document}, {"odt", Kind::Document},
        {"rtf", Kind::Document}, {"txt", Kind::Document}, {"html", Kind::Document}, {"htm", Kind::Document},
        {"xls", Kind::Spreadsheet}, {"xlsx", Kind::Spreadsheet}, {"ods", Kind::Spreadsheet},
        {"csv", Kind::Spreadsheet}, {"ppt", Kind::Presentation}, {"pptx", Kind::Presentation},
        {"odp", Kind::Presentation}};
    if (const auto it = documents.constFind(suffix); it != documents.cend())
        return *it;
    const auto mime = QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name();
    if (mime.startsWith("image/"))
        return Kind::Image;
    if (mime.startsWith("video/") || suffix == "m4v" || suffix == "m2ts")
        return Kind::Video;
    if (mime.startsWith("audio/") || suffix == "m4a" || suffix == "opus" || suffix == "ogg")
        return Kind::Audio;
    return Kind::Other;
}

QStringList formats(Kind type, Mode mode) {
    QStringList choices;
    switch (type) {
    case Kind::Image:
        choices = mode == Mode::Compress ? QStringList{"jpg", "webp", "png"} : QStringList{"webp", "png", "jpg"};
        choices << "avif" << "heic" << "tiff" << "bmp" << "gif" << "pdf";
        break;
    case Kind::Video:
        choices = {"mp4", "mkv", "webm", "mov", "mp3", "m4a", "wav"};
        break;
    case Kind::Audio:
        choices = {"mp3", "m4a", "opus", "ogg", "flac", "wav"};
        break;
    case Kind::Pdf:
        choices = {"docx", "txt"};
        if (mode == Mode::Compress)
            choices.prepend("pdf");
        if (mode != Mode::Upload)
            choices << "png" << "jpg";
        break;
    case Kind::Document: choices = {"pdf", "docx", "odt", "rtf", "txt"}; break;
    case Kind::Spreadsheet: choices = {"pdf", "xlsx", "ods", "csv"}; break;
    case Kind::Presentation: choices = {"pdf", "pptx", "odp"}; break;
    case Kind::Other: break;
    }
    if (mode == Mode::Compress)
        choices << "zip" << "7z";
    return choices;
}

static bool archive(const QString &format) {
    return format == "zip" || format == "7z";
}

QList<Component> dependencies(const QString &path, const Options &options) {
    if (archive(options.format))
        return {};
    switch (kind(path)) {
    case Kind::Image: {
        const auto suffix = QFileInfo(path).suffix().toLower().toLatin1();
        static const auto readers = QImageReader::supportedImageFormats();
        static const auto writers = QImageWriter::supportedImageFormats();
        if (readers.contains(suffix) && writers.contains(options.format.toLatin1()))
            return {};
        static const QList<QByteArray> heif{"heic", "heif", "avif"};
        if (heif.contains(suffix) || heif.contains(options.format.toLatin1()))
            return {Component::ImageMagick, Component::LibHeif};
        return {Component::ImageMagick};
    }
    case Kind::Audio:
    case Kind::Video: return {Component::FFmpeg};
    case Kind::Pdf: return {Component::Ghostscript};
    case Kind::Document:
    case Kind::Spreadsheet:
    case Kind::Presentation: return {Component::LibreOffice};
    case Kind::Other: return {};
    }
    Q_UNREACHABLE();
}

static QStringList mediaArguments(const QString &source, const Options &options, bool copyStreams) {
    const auto &format = options.format;
    const int level = options.preset;
    const auto bitrate = QStringList{"96k", "160k", "256k"}.at(level);
    QStringList args{"-nostdin", "-hide_banner", "-loglevel", "error", "-xerror", "-n",
                     "-protocol_whitelist", "file", "-threads", "2", "-filter_threads", "2", "-i", source};
    static const QHash<QString, QString> audio{
        {"mp3", "libmp3lame"}, {"m4a", "aac"}, {"opus", "libopus"}, {"ogg", "libvorbis"},
        {"flac", "flac"}, {"wav", "pcm_s16le"}};
    if (audio.contains(format)) {
        args << "-map" << "0:a:0" << "-vn" << "-c:a" << audio.value(format);
        if (format == "flac" || format == "wav")
            return args;
        // Keep mono sources mono. Quality-based encoding avoids padding quiet sections to a fixed bit rate.
        args << "-af" << "aformat=channel_layouts=mono|stereo";
        if (format == "mp3")
            args << "-q:a" << QStringList{"7", "4", "1"}.at(level);
        else if (format == "ogg")
            args << "-q:a" << QStringList{"2", "5", "8"}.at(level);
        else if (format == "opus")
            args << "-b:a" << QStringList{"48k", "80k", "160k"}.at(level);
        else
            args << "-b:a" << bitrate;
        return args;
    }
    const bool web = format == "webm";
    args << "-map" << "0:V:0" << "-map" << "0:a:0?";
    if (copyStreams) {
        args << "-c" << "copy";
        return args;
    }
    args << "-c:v" << (web ? "libvpx-vp9" : "libx264") << "-threads" << "4" << "-pix_fmt" << "yuv420p";
    if (web)
        args << "-b:v" << "0" << "-crf" << QString::number(40 - level * 6)
             << "-row-mt" << "1" << "-cpu-used" << "4" << "-c:a" << "libopus";
    else
        args << "-preset" << "veryfast" << "-crf" << QString::number(29 - level * 5) << "-c:a" << "aac";
    args << "-b:a" << bitrate;
    if (options.limit > 0)
        args << "-vf" << QString("scale=w='min(iw,%1)':h='min(ih,%1)':force_original_aspect_ratio=decrease:"
                                "force_divisible_by=2").arg(options.limit);
    else
        args << "-vf" << "pad=ceil(iw/2)*2:ceil(ih/2)*2";
    return args;
}

static QStringList pdfArguments(const QString &source, const Options &options, bool pages) {
    const auto &format = options.format;
    static const QHash<QString, QString> devices{{"pdf", "pdfwrite"}, {"txt", "txtwrite"}, {"docx", "docxwrite"},
                                                {"png", "png16m"}, {"jpg", "jpeg"}};
    QStringList args{"-q", "-dSAFER", "-dBATCH", "-dNOPAUSE", "-dPDFSTOPONERROR", "-sDEVICE=" + devices.value(format)};
    if (format == "pdf")
        args << "-dPDFSETTINGS=/" + QStringList{"screen", "ebook", "printer"}.at(options.preset)
             << "-dDetectDuplicateImages=true" << "-dCompressFonts=true";
    if (pages)
        args << "-r" + QStringList{"96", "150", "300"}.at(options.preset)
             << "-dTextAlphaBits=4" << "-dGraphicsAlphaBits=4";
    // Only generated relative names enter Ghostscript's printf-style output pattern.
    args << "-sOutputFile=" + (pages ? QString("pages/%04d.") : QString("output.")) + format << "-f" << source;
    return args;
}

static QStringList officeArguments(const QString &source, const Options &options, const QDir &stage) {
    QString filter = options.format;
    if (filter == "pdf") {
        const auto type = kind(source);
        const QString program = type == Kind::Spreadsheet ? "calc" : type == Kind::Presentation ? "impress" : "writer";
        filter += ":" + program + "_pdf_Export:";
        filter += QString(R"({"ReduceImageResolution":{"type":"boolean","value":"true"},)"
                          R"("MaxImageResolution":{"type":"long","value":"%1"},)"
                          R"("Quality":{"type":"long","value":"%2"}})")
                      .arg(QStringList{"75", "150", "300"}.at(options.preset)).arg(60 + 15 * options.preset);
    }
    // Keep this conversion independent of an open office window and its user profile.
    return {"-env:UserInstallation=" + QUrl::fromLocalFile(stage.filePath("profile")).toString(QUrl::FullyEncoded),
            "--headless", "--norestore", "--convert-to", filter, "--outdir", stage.path(), source};
}

static QString runTool(QProcess &process, Component engine, const QStringList &args, const std::atomic_bool &stop) {
    const auto program = componentExecutable(engine);
    if (program.isEmpty())
        return QObject::tr("Conversion tool unavailable.");
    process.start(program, args);
    if (!process.waitForStarted(10000))
        return process.errorString();
    QElapsedTimer timer;
    timer.start();
    QByteArray error;
    while (process.state() != QProcess::NotRunning) {
        if (stop || timer.hasExpired(engine == Component::FFmpeg ? 6 * 3600000 : 30 * 60000)) {
            // LibreOffice launches a child. Stop the whole private session before deleting its profile.
            ::kill(-process.processId(), SIGKILL);
            process.waitForFinished();
            return stop ? QObject::tr("Cancelled") : QObject::tr("Conversion timed out.");
        }
        process.waitForFinished(100);
        error = (error + process.readAllStandardError()).right(1024);
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode()) {
        const auto detail = QString::fromLocal8Bit(error).simplified();
        return detail.isEmpty() ? QObject::tr("Conversion failed.") : QObject::tr("Conversion failed. %1").arg(detail);
    }
    return {};
}

static QString external(Component engine, const QString &source, const Options &options,
                        const QDir &stage, bool pages, const std::atomic_bool &stop) {
    QProcess process;
    process.setWorkingDirectory(stage.path());
    process.setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession);
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardInputFile(QProcess::nullDevice());
    QStringList args;
    switch (engine) {
    case Component::ImageMagick:
        // Read from stdin so glob characters and frame selectors in file names stay literal.
        process.setStandardInputFile(source);
        args << "-limit" << "thread" << "2" << "-limit" << "memory" << "256MiB" << "-[0]" << "-auto-orient";
        if (options.limit > 0)
            args << "-resize" << QString("%1x%1>").arg(options.limit);
        if (options.format == "jpg")
            args << "-background" << "white" << "-alpha" << "remove";
        args << "-quality" << QString::number(options.quality) << "output." + options.format;
        break;
    case Component::FFmpeg: {
        const auto &format = options.format;
        const auto output = "output." + format;
        if (options.mode == Mode::Convert && options.limit == 0 && options.preset == 2 &&
            (format == "mp4" || format == "mkv" || format == "mov")) {
            // Keep the original streams when the new container accepts both codecs.
            args = mediaArguments(source, options, true);
            args << output;
            const auto error = runTool(process, engine, args, stop);
            if (error.isEmpty() || stop || process.exitStatus() != QProcess::NormalExit || !process.exitCode())
                return error;
            if (stage.exists(output) && !QFile::remove(stage.filePath(output)))
                return error;
        }
        args = mediaArguments(source, options, false);
        args << output;
        break;
    }
    case Component::Ghostscript:
        args = pdfArguments(source, options, pages);
        break;
    case Component::LibreOffice:
        args = officeArguments(source, options, stage);
        break;
    default: Q_UNREACHABLE();
    }

    return runTool(process, engine, args, stop);
}

Output convert(const QString &path, const Options &options, const std::atomic_bool &stop, const QString &destination) {
    const QFileInfo source(path);
    const auto &format = options.format;
    const auto type = kind(path);
    if (!source.isFile() || !source.isReadable())
        return {{}, QObject::tr("Cannot open %1.").arg(path)};
    if (!formats(type, options.mode).contains(format) || options.preset < 0 || options.preset > 2)
        return {{}, QObject::tr("Unsupported format.")};
    if (stop)
        return {{}, QObject::tr("Cancelled")};

    const auto folder = destination.isEmpty() ? source.absoluteDir() : QDir(destination);
    QTemporaryDir temporary(folder.filePath(".luna-convert-XXXXXX"));
    if (!temporary.isValid())
        return {{}, temporary.errorString()};
    const QDir stage(temporary.path());
    const bool pages = type == Kind::Pdf && (format == "jpg" || format == "png");
    if (pages && !stage.mkdir("pages"))
        return {{}, QObject::tr("Invalid destination.")};
    const auto engines = dependencies(path, options);
    const auto input = source.absoluteFilePath();
    auto output = stage.filePath(pages ? "pages" : "output." + format);
    QString error;
    if (archive(format)) {
        Archives::Task task{&stop};
        Files::Change change{Files::Action::Compress, input, output, {}, {}, {input}};
        change.compressionLevel = 3 + 3 * options.preset;
        error = Archives::create(change, output, task);
    } else if (!engines.isEmpty()) {
        error = external(engines.first(), input, options, stage, pages, stop);
        if (engines.first() == Component::LibreOffice)
            output = stage.filePath(source.completeBaseName() + "." + format);
    } else {
        error = Preview::encodePicture(input, output, format.toLatin1(), options.quality, options.limit);
    }
    if (stop || !error.isEmpty())
        return {{}, stop ? QObject::tr("Cancelled") : error};

    qint64 bytes = 0;
    const auto files = pages ? QDir(output).entryInfoList(QDir::Files) : QFileInfoList{QFileInfo(output)};
    for (const auto &file : files) {
        if (!file.isFile() || file.isSymLink() || file.size() <= 0)
            return {{}, QObject::tr("No output was produced.")};
        bytes += file.size();
    }
    if (!bytes)
        return {{}, QObject::tr("No output was produced.")};
    auto stem = source.completeBaseName();
    if (stem.isEmpty() || archive(format))
        stem = source.fileName();
    if (options.mode != Mode::Convert && !pages)
        stem += "-compressed";
    const auto name = stem + (pages ? "-pages" : "." + format);
    const auto target = Files::availableName(folder.filePath(name));
    const auto result = Files::apply({{Files::Action::Move, output, target}}, nullptr, &stop);
    if (!result.completed)
        return {{}, result.error.isEmpty() ? QObject::tr("Cancelled") : result.error};
    return {target, {}, bytes};
}
}
