#include "OCR.h"

#include "OfflineOcr.h"

#include <QElapsedTimer>
#include <QFile>
#include <QFont>
#include <QFontMetrics>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>

namespace cc {
namespace {

OCRResult failure(OCRStatus status, const QString& error)
{
    OCRResult result;
    result.status = status;
    result.error = error;
    return result;
}

QFont simpleOcrFont()
{
    QFont font(QStringLiteral("Monospace"));
    font.setStyleHint(QFont::Monospace);
    font.setPixelSize(24);
    font.setKerning(false);
    font.setStyleStrategy(QFont::NoAntialias);
    return font;
}

QImage renderSimpleOcrCell(const QChar& ch, const QFont& font,
                           int cellWidth, int cellHeight, int ascent)
{
    QImage cell(cellWidth, cellHeight, QImage::Format_ARGB32);
    cell.fill(Qt::white);
    QPainter painter(&cell);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setRenderHint(QPainter::TextAntialiasing, false);
    painter.setFont(font);
    painter.setPen(Qt::black);
    if (ch != QLatin1Char(' '))
        painter.drawText(0, ascent, QString(ch));
    painter.end();
    return cell;
}

} // namespace

bool OCR::isAvailable()
{
    return !backendPath().isEmpty();
}

QString OCR::backendPath()
{
    return QStandardPaths::findExecutable(QStringLiteral("tesseract"));
}

bool OCR::validLanguage(const QString& language)
{
    if (language.isEmpty() || language.size() > 128)
        return false;
    static const QRegularExpression languagePattern(
        QStringLiteral(R"(^[A-Za-z0-9_]+(\+[A-Za-z0-9_]+)*$)"));
    return languagePattern.match(language).hasMatch();
}

OCRResult OCR::recognizeSimpleText(const QImage& image)
{
    if (image.isNull() || image.width() < 1 || image.height() < 1)
        return failure(OCRStatus::Failed, QStringLiteral("Input image is null or empty."));

    // Flatten transparency onto white without changing source pixels.
    QImage source(image.size(), QImage::Format_ARGB32);
    source.fill(Qt::white);
    QPainter flattenPainter(&source);
    flattenPainter.drawImage(0, 0, image);
    flattenPainter.end();

    const QFont font = simpleOcrFont();
    const QFontMetrics metrics(font);
    int cellWidth = metrics.horizontalAdvance(QLatin1Char('M'));
    if (cellWidth < 1)
        cellWidth = metrics.maxWidth();
    const int cellHeight = metrics.height();
    const int ascent = metrics.ascent();
    if (cellWidth < 1 || cellHeight < 1
        || source.height() != cellHeight || source.width() % cellWidth != 0
        || source.width() / cellWidth > 4096)
        return failure(OCRStatus::Failed,
                       QStringLiteral("Image is not one clean monospace line at supported size."));

    QString candidates;
    for (int i = 0; i < 26; ++i) {
        candidates += QLatin1Char('A' + i);
        candidates += QLatin1Char('a' + i);
    }
    for (int i = 0; i < 10; ++i)
        candidates += QLatin1Char('0' + i);

    QList<QPair<QChar, QImage>> templates;
    templates.reserve(candidates.size() + 1);
    for (const QChar& ch : candidates)
        templates << qMakePair(ch, renderSimpleOcrCell(ch, font, cellWidth, cellHeight, ascent));
    templates << qMakePair(QLatin1Char(' '),
                           renderSimpleOcrCell(QLatin1Char(' '), font, cellWidth, cellHeight, ascent));

    QString recognized;
    const int cellCount = source.width() / cellWidth;
    recognized.reserve(cellCount);
    for (int cellIndex = 0; cellIndex < cellCount; ++cellIndex) {
        const QImage cell = source.copy(cellIndex * cellWidth, 0, cellWidth, cellHeight);
        bool matched = false;
        for (const auto& entry : templates) {
            if (cell == entry.second) {
                recognized += entry.first;
                matched = true;
                break;
            }
        }
        if (!matched)
            return failure(OCRStatus::Failed,
                           QStringLiteral("Could not match printed character in cell %1.").arg(cellIndex + 1));
    }

    OCRResult result;
    result.status = OCRStatus::Ok;
    result.text = recognized;
    return result;
}

OCRResult OCR::recognizeText(const QImage& image, const QString& language, int timeoutMs)
{
    if (image.isNull())
        return failure(OCRStatus::Failed, QStringLiteral("Input image is null."));
    if (image.width() < 1 || image.height() < 1)
        return failure(OCRStatus::Failed, QStringLiteral("Input image is empty."));
    if (!validLanguage(language))
        return failure(OCRStatus::Failed, QStringLiteral("Invalid OCR language id."));
    if (timeoutMs < 1)
        return failure(OCRStatus::Failed, QStringLiteral("OCR timeout must be positive."));

    const QString executable = backendPath();
    if (executable.isEmpty()) {
        // No external backend: use the fully offline engine (multi-line,
        // proportional fonts, embedded glyph templates), then the strict
        // integer-cell monospace fallback as a last resort.
        const OCRResult offline = OfflineOcr::recognize(image);
        if (offline.status == OCRStatus::Ok)
            return offline;
        const OCRResult simple = recognizeSimpleText(image);
        if (simple.status == OCRStatus::Ok)
            return simple;
        OCRResult result = failure(OCRStatus::Unavailable,
                                   QStringLiteral("No Tesseract backend; offline OCR found no readable text."));
        if (!offline.error.isEmpty())
            result.error += QStringLiteral(" ") + offline.error;
        if (!simple.error.isEmpty())
            result.error += QStringLiteral(" ") + simple.error;
        return result;
    }

    QTemporaryDir temporaryDir;
    if (!temporaryDir.isValid())
        return failure(OCRStatus::Failed, QStringLiteral("Could not create temporary directory."));

    // Flatten transparency onto white; PNG remains inside QTemporaryDir.
    QImage rendered(image.size(), QImage::Format_RGB32);
    rendered.fill(Qt::white);
    QPainter painter(&rendered);
    painter.drawImage(0, 0, image);
    painter.end();

    const QString inputPath = temporaryDir.filePath(QStringLiteral("input.png"));
    if (!rendered.save(inputPath, "PNG"))
        return failure(OCRStatus::Failed, QStringLiteral("Could not encode temporary PNG."));
    const QString outputBase = temporaryDir.filePath(QStringLiteral("output"));

    QProcess process;
    QStringList arguments;
    arguments << inputPath << outputBase << QStringLiteral("-l") << language;
    QElapsedTimer timer;
    timer.start();
    process.start(executable, arguments);
    int remainingMs = timeoutMs - int(timer.elapsed());
    if (remainingMs < 1 || !process.waitForStarted(qMin(remainingMs, 10000))) {
        process.kill();
        process.waitForFinished(1000);
        return failure(OCRStatus::Failed, QStringLiteral("Could not start Tesseract."));
    }
    remainingMs = timeoutMs - int(timer.elapsed());
    if (remainingMs < 1 || !process.waitForFinished(remainingMs)) {
        process.kill();
        process.waitForFinished(1000);
        return failure(OCRStatus::Failed, QStringLiteral("OCR timed out."));
    }

    const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        QString error = QStringLiteral("Tesseract failed.");
        if (!stderrText.isEmpty())
            error += QStringLiteral(" ") + stderrText;
        return failure(OCRStatus::Failed, error);
    }

    QFile outputFile(outputBase + QStringLiteral(".txt"));
    if (!outputFile.open(QIODevice::ReadOnly)) {
        QString error = QStringLiteral("Tesseract produced no text output.");
        if (!stderrText.isEmpty())
            error += QStringLiteral(" ") + stderrText;
        return failure(OCRStatus::Failed, error);
    }
    const QByteArray output = outputFile.readAll();
    outputFile.close();

    OCRResult result;
    result.status = OCRStatus::Ok;
    result.text = QString::fromUtf8(output);
    return result;
}

} // namespace cc
