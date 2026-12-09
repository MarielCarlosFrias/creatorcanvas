#include "AIEnhance.h"

#include "core/image/ImageLimits.h"

#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>

namespace cc {
namespace {

AIEnhanceResult failure(AIEnhanceStatus status, const QString& error)
{
    AIEnhanceResult result;
    result.status = status;
    result.error = error;
    return result;
}

bool validImage(const QImage& image)
{
    return !image.isNull() && image.width() >= 1 && image.height() >= 1
           && qint64(image.width()) * image.height() <= ImageLimits::kMaxPixels;
}

} // namespace

bool AIEnhance::isAvailable()
{
    return !backendPath().isEmpty();
}

QString AIEnhance::backendPath()
{
    const QString configured = qEnvironmentVariable("CC_AI_ENHANCE_COMMAND").trimmed();
    if (configured.isEmpty())
        return {};
    if (configured.contains(QLatin1Char('/')) || configured.contains(QLatin1Char('\\'))) {
        QFileInfo fileInfo(configured);
        return fileInfo.isExecutable() ? fileInfo.absoluteFilePath() : QString();
    }
    return QStandardPaths::findExecutable(configured);
}

AIEnhanceResult AIEnhance::enhance(const QImage& image, int timeoutMs)
{
    if (image.isNull() || image.width() < 1 || image.height() < 1)
        return failure(AIEnhanceStatus::Failed, QStringLiteral("Input image is null or empty."));
    if (qint64(image.width()) * image.height() > ImageLimits::kMaxPixels)
        return failure(AIEnhanceStatus::Failed, QStringLiteral("Input image exceeds the pixel safety limit."));
    if (timeoutMs < 1)
        return failure(AIEnhanceStatus::Failed, QStringLiteral("AI Enhance timeout must be positive."));

    const QString executable = backendPath();
    if (executable.isEmpty())
        return failure(AIEnhanceStatus::Unavailable, QStringLiteral("AI Enhance backend is not configured."));

    QTemporaryDir temporaryDir;
    if (!temporaryDir.isValid())
        return failure(AIEnhanceStatus::Failed, QStringLiteral("Could not create temporary directory."));
    const QString inputPath = temporaryDir.filePath(QStringLiteral("input.png"));
    const QString outputPath = temporaryDir.filePath(QStringLiteral("output.png"));
    if (!image.save(inputPath, "PNG"))
        return failure(AIEnhanceStatus::Failed, QStringLiteral("Could not encode temporary input PNG."));

    QElapsedTimer timer;
    timer.start();
    QProcess process;
    process.start(executable, QStringList{inputPath, outputPath});
    int remainingMs = timeoutMs - int(timer.elapsed());
    if (remainingMs < 1 || !process.waitForStarted(qMin(remainingMs, 10000))) {
        process.kill();
        process.waitForFinished(1000);
        return failure(AIEnhanceStatus::Failed, QStringLiteral("Could not start AI Enhance backend."));
    }
    remainingMs = timeoutMs - int(timer.elapsed());
    if (remainingMs < 1 || !process.waitForFinished(remainingMs)) {
        process.kill();
        process.waitForFinished(1000);
        return failure(AIEnhanceStatus::Failed, QStringLiteral("AI Enhance timed out."));
    }

    const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        QString error = QStringLiteral("AI Enhance backend failed.");
        if (!stderrText.isEmpty())
            error += QStringLiteral(" ") + stderrText;
        return failure(AIEnhanceStatus::Failed, error);
    }
    if (!QFile::exists(outputPath))
        return failure(AIEnhanceStatus::Failed, QStringLiteral("AI Enhance backend produced no output."));

    QImageReader reader(outputPath);
    const QSize outputSize = reader.size();
    if (outputSize.isValid()) {
        if (outputSize.width() < 1 || outputSize.height() < 1
            || qint64(outputSize.width()) * outputSize.height() > ImageLimits::kMaxPixels)
            return failure(AIEnhanceStatus::Failed, QStringLiteral("AI Enhance output exceeds the pixel safety limit."));
    }
    QImage output = reader.read();
    if (!validImage(output)) {
        QString error = QStringLiteral("AI Enhance output is not a valid image within safety limits.");
        if (!reader.errorString().isEmpty())
            error += QStringLiteral(" ") + reader.errorString();
        return failure(AIEnhanceStatus::Failed, error);
    }

    AIEnhanceResult result;
    result.status = AIEnhanceStatus::Ok;
    result.image = std::move(output);
    return result;
}

} // namespace cc
