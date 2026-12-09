#include "OCR.h"

#include <QElapsedTimer>
#include <QFile>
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
    if (executable.isEmpty())
        return failure(OCRStatus::Unavailable, QStringLiteral("Tesseract executable is not available."));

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
