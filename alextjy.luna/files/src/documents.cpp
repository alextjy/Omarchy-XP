#include "preview.h"

#include <QCollator>
#include <QFileInfo>
#include <QMap>
#include <QStringDecoder>
#include <QXmlStreamReader>
#include <archive.h>
#include <archive_entry.h>
#include <memory>

namespace {
constexpr qsizetype textLimit = 1024 * 1024;
constexpr qsizetype xmlLimit = 16 * textLimit;

using Preview::Document;
using Preview::Sheet;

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

QStringView attribute(const QXmlStreamReader &xml, QStringView key) {
    for (const auto &attribute : xml.attributes())
        if (attribute.name() == key)
            return attribute.value();
    return {};
}

int columnIndex(QStringView address, int fallback) {
    int value = 0;
    for (auto c : address) {
        if (c < u'A' || c > u'Z' || value >= 16384)
            break;
        value = value * 26 + c.unicode() - 'A' + 1;
    }
    return value ? value - 1 : fallback;
}

// ODS repeats entire rows and runs of cells, including the empty remainder
// of the sheet. Keep the original row numbers and only expand populated runs.
struct SheetReader {
    Document &document;
    int rowNumber = 1;
    int rowCopies = 1;
    int column = 0;
    int cellCopies = 1;
    int cellsLeft = 100000;
    qsizetype textLeft = textLimit;
    QStringList cells = {};

    void beginSheet(QString name) {
        if (name.isEmpty())
            name = QObject::tr("Sheet %1").arg(document.sheets.size() + 1);
        document.sheets.append({name, {}, 0});
        rowNumber = 1;
    }

    void beginRow(const QXmlStreamReader &xml) {
        if (document.sheets.isEmpty())
            beginSheet({});
        rowNumber = qMin(1048576, qMax(rowNumber, attribute(xml, u"r").toInt()));
        rowCopies = qBound(1, attribute(xml, u"number-rows-repeated").toInt(), 1048576);
        column = 0;
        cells.clear();
    }

    void beginCell(const QXmlStreamReader &xml) {
        column = columnIndex(attribute(xml, u"r"), column);
        cellCopies = qBound(1, attribute(xml, u"number-columns-repeated").toInt(), 16384);
    }

    void addCell(const QString &value) {
        if (!value.isEmpty()) {
            const qint64 end = qint64(column) + cellCopies;
            const qint64 length = value.size() * cellCopies * qint64(rowCopies);
            if (end > 16384 || end * rowCopies > cellsLeft || length > textLeft) {
                document.truncated = true;
                return;
            }
            textLeft -= length;
            if (cells.size() < end)
                cells.resize(end);
            for (int i = column; i < end; ++i)
                cells[i] = value;
        }
        column = qMin(column + cellCopies, 16384);
    }

    void endRow() {
        if (!cells.isEmpty()) {
            auto &sheet = document.sheets.last();
            sheet.columns = qMax(sheet.columns, int(cells.size()));
            cellsLeft -= cells.size() * rowCopies;
            for (int i = 0; i < rowCopies; ++i)
                sheet.rows.append({rowNumber + i, cells});
        }
        rowNumber += rowCopies;
    }
};

Document officeDocument(const QString &path, const QString &suffix) {
    const auto payload = parts(path, suffix);
    const bool spreadsheet = suffix.startsWith("xls") || suffix == "ods";
    const bool openDocument = suffix.startsWith("od");
    Document document;
    SheetReader sheet{document};
    QStringList strings;
    auto &output = document.text;
    int slide = 0;
    const auto newSlide = [&] {
        if (!output.isEmpty())
            output += '\n';
        document.headings.append(output.size());
        output += QObject::tr("Slide %1").arg(++slide) + "\n";
    };
    auto names = payload.keys();
    QCollator order(QLocale::English);
    order.setNumericMode(true);
    std::sort(names.begin(), names.end(), order);
    for (const auto &name : names) {
        QXmlStreamReader xml(payload.value(name));
        const bool shared = name == "xl/sharedStrings.xml";
        bool lookup = false;
        bool paragraph = false;
        bool inCell = false;
        QString cell;
        if (name.startsWith("ppt/"))
            newSlide();
        if (!shared && name.startsWith("xl/"))
            sheet.beginSheet({});
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isDTD() || xml.hasError())
                return {};
            const auto tag = xml.name();
            if (xml.isStartElement()) {
                if (spreadsheet && tag == u"table") {
                    sheet.beginSheet(attribute(xml, u"name").toString());
                } else if (spreadsheet && (tag == u"row" || tag == u"table-row")) {
                    sheet.beginRow(xml);
                } else if (spreadsheet && (tag == u"si" || tag == u"c" || tag == u"table-cell" ||
                                            tag == u"covered-table-cell")) {
                    if (!shared)
                        sheet.beginCell(xml);
                    inCell = true;
                    lookup = xml.attributes().value("t") == u"s";
                    cell.clear();
                } else if (!openDocument && (tag == u"t" || tag == u"v")) {
                    (inCell ? cell : output) += xml.readElementText();
                } else if (suffix == "odp" && tag == u"page") {
                    newSlide();
                } else if (tag == u"p" || tag == u"h") {
                    paragraph = true;
                    if (inCell && !cell.isEmpty())
                        cell += '\n';
                    if (tag == u"h" && !spreadsheet)
                        document.headings.append(output.size());
                } else if (tag == u"pStyle") {
                    const auto style = attribute(xml, u"val");
                    if (style == u"Title" || style.startsWith(u"Heading"))
                        document.headings.append(output.size());
                } else if (tag == u"tab" || tag == u"s" || tag == u"br" || tag == u"line-break") {
                    (inCell ? cell : output) += tag == u"tab" ? '\t' : tag == u"s" ? ' ' : '\n';
                }
            } else if (xml.isCharacters() && paragraph && openDocument) {
                (inCell ? cell : output) += xml.text();
            } else if (xml.isEndElement()) {
                if (inCell && (tag == u"si" || tag == u"c" || tag == u"table-cell" || tag == u"covered-table-cell")) {
                    if (shared)
                        strings.append(cell);
                    else if (lookup) {
                        bool ok = false;
                        const int index = cell.toInt(&ok);
                        sheet.addCell(ok ? strings.value(index) : QString());
                    } else {
                        sheet.addCell(cell);
                    }
                    inCell = false;
                } else if (tag == u"p" || tag == u"h") {
                    paragraph = false;
                    if (!inCell)
                        output += '\n';
                } else if (spreadsheet && (tag == u"row" || tag == u"table-row")) {
                    sheet.endRow();
                } else if (tag == u"tr" || tag == u"table-row") {
                    output += '\n';
                }
            }
            if (document.truncated || output.size() > textLimit) {
                document.truncated = true;
                output.truncate(textLimit);
                return document;
            }
        }
    }
    while (output.endsWith('\n'))
        output.chop(1);
    return document;
}
}

Preview::Document Preview::readDocument(const QString &path) {
    const auto suffix = QFileInfo(path).suffix().toLower();
    const QStringList office{"docx", "docm", "pptx", "pptm", "xlsx", "xlsm", "odt", "odp", "ods"};
    Document document;
    document.error = QObject::tr("A preview is unavailable for this file.");
    if (office.contains(suffix)) {
        auto result = officeDocument(path, suffix);
        if (result.text.isEmpty() && result.sheets.isEmpty())
            return document;
        return result;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        document.error = file.errorString();
        return document;
    }
    const auto bytes = file.read(4 * textLimit + 4);
    const auto encoding = QStringConverter::encodingForData(bytes).value_or(QStringConverter::Utf8);
    if (encoding == QStringConverter::Utf8 && bytes.contains('\0'))
        return document;
    QStringDecoder decode(encoding);
    document.error.clear();
    document.text = decode(bytes);
    if (document.text.size() > textLimit) {
        document.truncated = true;
        document.text.truncate(textLimit);
    }
    return document;
}

QString Preview::documentText(const QString &path) {
    const auto document = readDocument(path);
    if (!document.error.isEmpty())
        return document.error;
    auto text = document.text;
    for (const auto &sheet : document.sheets) {
        text += sheet.name + '\n';
        for (const auto &row : sheet.rows)
            text += row.cells.join('\t') + '\n';
    }
    if (document.truncated)
        text += "\n\n" + QObject::tr("Preview truncated.");
    return text;
}
