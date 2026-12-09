#include "batchcoordinator.h"

#include "localization/i18nservice.h"
#include "services/BatchProcessor.h"

#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QCursor>
#include <QGuiApplication>

namespace cc {

QString BatchCoordinator::outputPathFor(const BatchJob& job, const QString& inputPath)
{
    const QFileInfo info(inputPath);
    const QString suffix = batchOutputSuffix(inputPath, job.outputFormat);
    return job.outputDir + QDir::separator() + info.baseName()
           + QLatin1Char('.') + suffix;
}

QString BatchCoordinator::validateJob(const BatchJob& job)
{
    if (job.files.isEmpty())
        return QStringLiteral("No input files selected.");
    if (job.outputDir.isEmpty())
        return QStringLiteral("No output directory selected.");
    if (job.operations.isEmpty())
        return QStringLiteral("No batch operations selected.");
    if (job.operations.contains(QLatin1String("resize"))
        && (job.resizeSize.width() < 1 || job.resizeSize.height() < 1))
        return QStringLiteral("Resize operation requires valid dimensions.");
    return {};
}

bool BatchCoordinator::processFile(const QString& inputPath, const QString& outputPath,
                                   const QStringList& operations, const QSize& resizeSize,
                                   bool keepAspectRatio, const QByteArray& outputFormat,
                                   int outputQuality, bool overwrite,
                                   QString* errorMessage,
                                   const std::function<bool()>& isCancelled)
{
    BatchImageOptions options;
    options.operations = operations;
    options.resizeSize = resizeSize;
    options.keepAspectRatio = keepAspectRatio;
    options.outputFormat = outputFormat;
    options.outputQuality = outputQuality;
    options.overwrite = overwrite;
    options.isCancelled = isCancelled;
    QString error;
    bool ok = false;
    try {
        ok = processBatchImageFile(inputPath, outputPath, options, &error);
    } catch (const std::exception& e) {
        ok = false;
        error = QString::fromUtf8(e.what());
    } catch (...) {
        ok = false;
        error = QStringLiteral("Unknown per-file error.");
    }
    if (!ok && errorMessage)
        *errorMessage = error;
    if (!ok && !error.isEmpty())
        qWarning() << "Batch processing failed for" << inputPath << ":" << error;
    return ok;
}

BatchRunSummary BatchCoordinator::run(
    const BatchJob& job,
    I18nService* i18n,
    const std::function<bool(int, const QString&)>& progress)
{
    BatchRunSummary summary;
    const auto tr = [i18n](const QString& key, const QString& fallback) {
        return i18n ? i18n->t("editor", key) : fallback;
    };

    QSet<QString> sourcePaths;
    QSet<QString> reservedOutputs;
    for (const QString& inputPath : job.files)
        sourcePaths.insert(QFileInfo(inputPath).absoluteFilePath());

    for (const QString& inputPath : job.files) {
        if (progress && !progress(summary.processed, QFileInfo(inputPath).fileName())) {
            summary.canceled = true;
            break;
        }

        const QFileInfo info(inputPath);
        if (!info.exists()) {
            summary.errors.append(tr("batch.error.notfound", QStringLiteral("File not found: %1"))
                                  .arg(info.fileName()));
            ++summary.processed;
            continue;
        }

        const QString outPath = outputPathFor(job, inputPath);
        const QString outputKey = QFileInfo(outPath).absoluteFilePath();
        if (sourcePaths.contains(outputKey) && !job.overwrite) {
            summary.errors.append(tr("batch.error.outputCollision",
                                     QStringLiteral("Output would overwrite an input: %1"))
                                  .arg(info.fileName()));
            ++summary.processed;
            continue;
        }
        if (reservedOutputs.contains(outputKey)) {
            summary.errors.append(tr("batch.error.outputCollision",
                                     QStringLiteral("Output collision: %1"))
                                  .arg(info.fileName()));
            ++summary.processed;
            continue;
        }
        if (QFileInfo::exists(outPath) && !job.overwrite) {
            summary.errors.append(tr("batch.error.exists", QStringLiteral("Output already exists: %1"))
                                  .arg(info.fileName()));
            ++summary.processed;
            continue;
        }

        QString error;
        bool ok = false;
        {
            QGuiApplication::setOverrideCursor(QCursor(Qt::WaitCursor));
            ok = processFile(
                inputPath, outPath, job.operations, job.resizeSize,
                job.keepAspectRatio, job.outputFormat,
                job.outputQuality, job.overwrite, &error,
                [&]() -> bool {
                    return progress
                        && !progress(summary.processed, QFileInfo(inputPath).fileName());
                });
            QGuiApplication::restoreOverrideCursor();
        }

        if (ok) {
            reservedOutputs.insert(outputKey);
            ++summary.succeeded;
        } else if (error == QLatin1String("Cancelled.")) {
            summary.canceled = true;
            ++summary.processed;
            break;
        } else {
            summary.errors.append(tr("batch.error.process", QStringLiteral("Could not process %1: %2"))
                                  .arg(info.fileName(), error));
        }
        ++summary.processed;
    }
    return summary;
}

} // namespace cc
