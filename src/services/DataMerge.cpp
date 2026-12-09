#include "DataMerge.h"

#include "TemplateVariables.h"

#include <QMap>
#include <QSet>

namespace cc {
CsvTable parseCsv(const QString& csvInput)
{
    CsvTable table;
    QString csv = csvInput;
    if (csv.startsWith(QChar::ByteOrderMark))
        csv.remove(0, 1);

    QList<QStringList> records;
    QStringList record;
    QString field;
    bool inQuotes = false;
    bool fieldQuoted = false;
    bool quoteClosed = false;
    bool atFieldStart = true;
    bool fieldHasContent = false;

    auto appendField = [&]() {
        record << field;
        field.clear();
        fieldQuoted = false;
        quoteClosed = false;
        atFieldStart = true;
        fieldHasContent = false;
    };

    auto appendRecord = [&]() {
        appendField();
        records << record;
        record.clear();
    };

    int i = 0;
    while (i < csv.size()) {
        const QChar ch = csv.at(i);

        if (inQuotes) {
            if (ch == QLatin1Char('"')) {
                if (i + 1 < csv.size() && csv.at(i + 1) == QLatin1Char('"')) {
                    field += QLatin1Char('"');
                    fieldHasContent = true;
                    i += 2;
                    continue;
                }
                inQuotes = false;
                quoteClosed = true;
                ++i;
                continue;
            }
            field += ch;
            fieldHasContent = true;
            ++i;
            continue;
        }

        if (quoteClosed) {
            if (ch == QLatin1Char(',')) {
                appendField();
                ++i;
                continue;
            }
            if (ch == QLatin1Char('\n')) {
                appendRecord();
                ++i;
                continue;
            }
            if (ch == QLatin1Char('\r')) {
                appendRecord();
                if (i + 1 < csv.size() && csv.at(i + 1) == QLatin1Char('\n'))
                    ++i;
                ++i;
                continue;
            }
            table.errors << QStringLiteral("Unexpected content after closing quote at character %1.").arg(i);
            table.ok = false;
            return table;
        }

        if (ch == QLatin1Char(',')) {
            appendField();
            ++i;
            continue;
        }
        if (ch == QLatin1Char('\n')) {
            const bool blank = record.isEmpty() && field.isEmpty() && !fieldHasContent
                               && !fieldQuoted && !quoteClosed && atFieldStart;
            if (blank) {
                ++i;
                continue;
            }
            appendRecord();
            ++i;
            continue;
        }
        if (ch == QLatin1Char('\r')) {
            const bool blank = record.isEmpty() && field.isEmpty() && !fieldHasContent
                               && !fieldQuoted && !quoteClosed && atFieldStart;
            if (blank) {
                if (i + 1 < csv.size() && csv.at(i + 1) == QLatin1Char('\n'))
                    ++i;
                ++i;
                continue;
            }
            appendRecord();
            if (i + 1 < csv.size() && csv.at(i + 1) == QLatin1Char('\n'))
                ++i;
            ++i;
            continue;
        }
        if (ch == QLatin1Char('"')) {
            if (!atFieldStart) {
                table.errors << QStringLiteral("Quote inside unquoted field at character %1.").arg(i);
                table.ok = false;
                return table;
            }
            inQuotes = true;
            fieldQuoted = true;
            atFieldStart = false;
            ++i;
            continue;
        }

        field += ch;
        fieldHasContent = true;
        atFieldStart = false;
        ++i;
    }

    if (inQuotes) {
        table.errors << QStringLiteral("Unclosed quoted field.");
        table.ok = false;
        return table;
    }
    if (quoteClosed || !atFieldStart || !field.isEmpty() || !record.isEmpty() || fieldQuoted) {
        appendField();
        records << record;
    }

    if (records.isEmpty()) {
        table.errors << QStringLiteral("CSV contains no header record.");
        table.ok = false;
        return table;
    }

    table.headers = records.takeFirst();
    QSet<QString> seenHeaders;
    for (int column = 0; column < table.headers.size(); ++column) {
        const QString header = table.headers.at(column);
        if (header.isEmpty()) {
            table.errors << QStringLiteral("Empty header in column %1.").arg(column + 1);
            table.ok = false;
        }
        if (seenHeaders.contains(header)) {
            table.errors << QStringLiteral("Duplicate header '%1'.").arg(header);
            table.ok = false;
        }
        seenHeaders.insert(header);
    }
    table.rows = records;

    for (int row = 0; row < table.rows.size(); ++row) {
        if (table.rows.at(row).size() != table.headers.size()) {
            table.errors << QStringLiteral("Record %1 has %2 fields; expected %3.")
                                .arg(row + 1)
                                .arg(table.rows.at(row).size())
                                .arg(table.headers.size());
            table.ok = false;
        }
    }
    return table;
}

DataMergeResult mergeCsv(const QString& templ, const QByteArray& csvUtf8, bool requireAll)
{
    QString csv = QString::fromUtf8(csvUtf8);
    return mergeCsv(templ, parseCsv(csv), requireAll);
}

DataMergeResult mergeCsv(const QString& templ, const CsvTable& table, bool requireAll)
{
    DataMergeResult result;
    result.errors = table.errors;
    result.ok = table.ok;
    if (!table.ok) {
        return result;
    }

    // Check template syntax once before rendering any records.
    const TemplateRenderResult probe = renderTemplate(templ, {}, false);
    if (!probe.ok) {
        result.errors += probe.errors;
        result.ok = false;
        return result;
    }

    for (int row = 0; row < table.rows.size(); ++row) {
        const QStringList& values = table.rows.at(row);
        if (values.size() != table.headers.size()) {
            result.errors << QStringLiteral("Record %1 has %2 fields; expected %3.")
                                 .arg(row + 1)
                                 .arg(values.size())
                                 .arg(table.headers.size());
            result.ok = false;
            continue;
        }

        QMap<QString, QString> variables;
        for (int column = 0; column < table.headers.size(); ++column)
            variables.insert(table.headers.at(column), values.at(column));

        const TemplateRenderResult rendered = renderTemplate(templ, variables, requireAll);
        result.outputs << rendered.output;
        if (!rendered.ok) {
            result.ok = false;
            for (const QString& error : rendered.errors)
                result.errors << QStringLiteral("Record %1: %2").arg(row + 1).arg(error);
        }
    }
    return result;
}

} // namespace cc
