#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

namespace cc {

struct CsvTable {
    QStringList headers;
    QList<QStringList> rows; // values in header order; one entry per data record
    QStringList errors;
    bool ok = true;
};

struct DataMergeResult {
    QStringList outputs; // one rendered document per data record
    QStringList errors;
    bool ok = true;
};

/// Parse RFC-4180-style CSV: quoted fields, `""`, embedded commas/newlines,
/// CRLF/CR/LF, optional UTF-8 BOM. Blank physical lines outside quotes are
/// ignored. Header names must be non-empty and unique.
CsvTable parseCsv(const QString& csv);

DataMergeResult mergeCsv(const QString& templ,
                         const QByteArray& csvUtf8,
                         bool requireAll = true);

DataMergeResult mergeCsv(const QString& templ,
                         const CsvTable& table,
                         bool requireAll = true);

} // namespace cc
