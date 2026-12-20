#include "preview.h"

#include <QCollator>
#include <QFileInfo>
#include <QHash>
#include <QStringDecoder>
#include <QXmlStreamReader>
#include <archive.h>
#include <archive_entry.h>
#include <memory>

namespace {
constexpr qsizetype textLimit = 1024 * 1024;
constexpr qsizetype xmlLimit = 16 * textLimit;

QString clipped(QString text) {
    if (text.size() > textLimit)
        return text.left(textLimit) + "\n\n" + QObject::tr("Preview truncated.");
    return text;
}

bool isDocumentPart(const QString &name, const QString &suffix) {
    if (suffix.startsWith("od"))
        return name == "content.xml";
    if (suffix.startsWith("doc"))
        return name == "word/document.xml";
    if (suffix.startsWith("ppt"))
        return name.startsWith("ppt/slides/slide") && name.endsWith(".xml");
    return name == "xl/sharedStrings.xml" ||
           (name.startsWith("xl/worksheets/sheet") && name.endsWith(".xml"));
}

// Read only the document payload, without extracting files or following
// external relationships. Bound both decompression and XML expansion.
QMap<QString, QByteArray> parts(const QString &path, const QString &suffix) {
    std::unique_ptr<archive, decltype(&archive_read_free)> zip(archive_read_new(), archive_read_free);
    archive_read_support_format_zip(zip.get());
    if (archive_read_open_filename(zip.get(), QFile::encodeName(path), 65536) != ARCHIVE_OK)
        return {};
    QMap<QString, QByteArray> result;
    qsizetype budget = xmlLimit;
    archive_entry *entry;
    for (int n = 0; n < 10000 && archive_read_next_header(zip.get(), &entry) == ARCHIVE_OK; ++n) {
        const auto name = QString::fromUtf8(archive_entry_pathname_utf8(entry));
        if (!isDocumentPart(name, suffix))
            continue;
        QByteArray bytes;
        char buffer[32768];
        for (;;) {
            auto count = archive_read_data(zip.get(), buffer, sizeof buffer);
            if (count < 0 || count > budget)
                return {};
            if (count == 0)
                break;
            bytes.append(buffer, count);
            budget -= count;
        }
        result.insert(name, bytes);
    }
    return result;
}

QString officeText(const QString &path, const QString &suffix) {
    auto payload = parts(path, suffix);
    QStringList strings;
    QString output;
    auto names = payload.keys();
    QCollator order(QLocale::English);
    order.setNumericMode(true);
    std::sort(names.begin(), names.end(), order);
    // Excel cells can refer to a separate shared string table by index.
    for (const auto &name : names) {
        QXmlStreamReader xml(payload.value(name));
        const bool shared = name == "xl/sharedStrings.xml";
        bool lookup = false;
        bool paragraph = false;
        bool inCell = false;
        QString cell;
        if (!shared && (name.startsWith("ppt/") || name.startsWith("xl/")))
            output += "\n— " + QFileInfo(name).baseName() + " —\n";
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isDTD() || xml.hasError())
                return {};
            const auto tag = xml.name();
            if (xml.isStartElement()) {
                if (tag == u"si" || tag == u"c" || tag == u"table-cell") {
                    inCell = true;
                    lookup = xml.attributes().value("t") == u"s";
                    cell.clear();
                } else if (tag == u"t" || tag == u"v") {
                    (inCell ? cell : output) += xml.readElementText();
                } else if (tag == u"p" || tag == u"h") {
                    paragraph = true;
                } else if (tag == u"tab" || tag == u"s" || tag == u"br" || tag == u"line-break") {
                    (inCell ? cell : output) += tag == u"tab" ? '\t' : tag == u"s" ? ' ' : '\n';
                }
            } else if (xml.isCharacters() && paragraph && suffix.startsWith("od")) {
                (inCell ? cell : output) += xml.text();
            } else if (xml.isEndElement()) {
                if (tag == u"si" || tag == u"c" || tag == u"table-cell") {
                    if (shared)
                        strings.append(cell);
                    else
                        output += (lookup ? strings.value(cell.toInt()) : cell) + "\t";
                    inCell = false;
                } else if (tag == u"p" || tag == u"h") {
                    paragraph = false;
                    if (!inCell)
                        output += '\n';
                } else if (tag == u"row" || tag == u"table-row" || tag == u"tr") {
                    output += '\n';
                }
            }
            if (output.size() > textLimit)
                return clipped(output);
        }
    }
    return output.trimmed();
}
}

QString Preview::documentText(const QString &path) {
    const auto suffix = QFileInfo(path).suffix().toLower();
    const QStringList office{"docx", "docm", "pptx", "pptm", "xlsx", "xlsm", "odt", "odp", "ods"};
    const auto unavailable = QObject::tr("A preview is unavailable for this file.");
    if (office.contains(suffix)) {
        const auto text = officeText(path, suffix);
        return text.isEmpty() ? unavailable : text;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return file.errorString();
    const auto bytes = file.read(4 * textLimit + 4);
    const auto encoding = QStringConverter::encodingForData(bytes).value_or(QStringConverter::Utf8);
    if (encoding == QStringConverter::Utf8 && bytes.contains('\0'))
        return unavailable;
    QStringDecoder decode(encoding);
    return clipped(decode(bytes));
}
