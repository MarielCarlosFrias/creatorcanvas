#include "DocumentExporter.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFuture>
#include <QPromise>
#include <QTemporaryDir>
#include <QThread>

#include "core/Document.h"
#include "core/serialization/ProjectFile.h"
#include "core/color/IccProfiles.h"
#include "core/image/ImageLimits.h"
#include "rendering/CanvasRenderer.h"
#include "rendering/IRenderer.h"

#include <QImage>
#include <QImageWriter>
#include <QPainter>
#include <QSet>
#include <QPdfWriter>
#include <QPageSize>
#include <QSaveFile>

#include <limits>

namespace cc {

namespace {

QString normalizedImageFormat(const QString& format)
{
    const QString normalized = format.trimmed().toLower();
    return normalized == QLatin1String("jpg")
        ? QStringLiteral("jpeg") : normalized;
}

bool scaledRasterSize(const QSizeF& sourceSize, double scale, QSize* outputSize,
                      QString* errorMessage)
{
    const auto fail = [errorMessage](const QString& message) {
        if (errorMessage)
            *errorMessage = message;
        return false;
    };
    if (!outputSize)
        return fail(QStringLiteral("Invalid output dimensions."));
    if (!std::isfinite(scale) || scale <= 0.0
        || !std::isfinite(sourceSize.width()) || sourceSize.width() <= 0.0
        || !std::isfinite(sourceSize.height()) || sourceSize.height() <= 0.0) {
        return fail(QStringLiteral("Export scale and dimensions must be finite and positive."));
    }

    const double scaledWidth = sourceSize.width() * scale;
    const double scaledHeight = sourceSize.height() * scale;
    constexpr double maxDimension = static_cast<double>(std::numeric_limits<int>::max());
    if (!std::isfinite(scaledWidth) || !std::isfinite(scaledHeight)
        || scaledWidth > maxDimension || scaledHeight > maxDimension) {
        return fail(QStringLiteral("Export dimensions are too large."));
    }

    const int width = qMax(1, static_cast<int>(scaledWidth));
    const int height = qMax(1, static_cast<int>(scaledHeight));
    const QSize candidate(width, height);
    if (!ImageLimits::isSupportedSize(candidate))
        return fail(QStringLiteral("Export exceeds the 256 MP safety limit."));
    *outputSize = candidate;
    return true;
}

/// Composites |image| onto an opaque white background.
bool flattenOntoWhite(const QImage& image, QImage& out, QString* errorMessage)
{
    out = QImage(image.size(), QImage::Format_RGB32);
    if (out.isNull()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Failed to allocate memory for flattening.");
        return false;
    }
    out.fill(Qt::white);
    QPainter painter(&out);
    painter.drawImage(0, 0, image);
    painter.end();
    return true;
}

} // namespace

QImage renderDocumentForExport(const Document& doc, double scale,
                               bool transparentBackground,
                               QString* errorMessage)
{
    QSize outputSize;
    if (!scaledRasterSize(QSizeF(doc.width(), doc.height()), scale,
                          &outputSize, errorMessage))
        return {};

    QImage image(outputSize, QImage::Format_ARGB32);
    if (image.isNull()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Failed to allocate memory for export (image dimensions too large).");
        return {};
    }
    image.fill(Qt::transparent);

    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);
        QTransform transform;
        transform.scale(scale, scale);
        RenderOptions options;
        options.drawCheckerboard = false;
        options.canvasBorder = Qt::transparent; // export: no editor border
        renderDocument(doc, &painter, transform, options);
    }

    if (!transparentBackground) {
        QImage flat;
        if (!flattenOntoWhite(image, flat, errorMessage))
            return {};
        return flat;
    }
    return image;
}

QFuture<AsyncRenderDocumentResult> readyRenderResult(AsyncRenderDocumentResult result)
{
    QPromise<AsyncRenderDocumentResult> promise;
    promise.start();
    promise.addResult(std::move(result));
    promise.finish();
    return promise.future();
}

QFuture<AsyncRenderDocumentResult> renderDocumentForExportAsync(
    const Document& doc, double scale, bool transparentBackground,
    std::shared_ptr<std::atomic<bool>> cancelled)
{
    auto cancellation = cancelled ? std::move(cancelled)
                                  : std::make_shared<std::atomic<bool>>(false);
    auto temporary = std::make_shared<QTemporaryDir>();
    auto promise = std::make_shared<QPromise<AsyncRenderDocumentResult>>();

    auto cancelledResult = [cancellation]() {
        AsyncRenderDocumentResult result;
        result.cancelled = cancellation->load();
        result.error = QStringLiteral("Cancelled.");
        return result;
    };

    if (cancellation->load())
        return readyRenderResult(cancelledResult());
    if (!temporary->isValid()) {
        AsyncRenderDocumentResult result;
        result.error = QStringLiteral("Could not create temporary snapshot directory.");
        return readyRenderResult(std::move(result));
    }

    const QString snapshotPath = temporary->filePath(QStringLiteral("render-snapshot.creatorcanvas"));
    QString snapshotError;
    if (!saveDocument(doc, snapshotPath, &snapshotError)) {
        AsyncRenderDocumentResult result;
        result.error = snapshotError.isEmpty()
            ? QStringLiteral("Could not snapshot document for async rendering.") : snapshotError;
        return readyRenderResult(std::move(result));
    }
    if (cancellation->load())
        return readyRenderResult(cancelledResult());

    promise->start();
    QFuture<AsyncRenderDocumentResult> future = promise->future();

    QThread* worker = QThread::create(
        [promise, temporary, cancellation, cancelledResult, snapshotPath,
         scale, transparentBackground]() mutable {
            AsyncRenderDocumentResult result;
            try {
                if (cancellation->load()) {
                    result = cancelledResult();
                } else {
                    QString loadError;
                    std::unique_ptr<Document> snapshot = loadDocument(snapshotPath, &loadError);
                    if (!snapshot) {
                        result.error = loadError.isEmpty()
                            ? QStringLiteral("Could not reload async rendering snapshot.") : loadError;
                    } else if (cancellation->load()) {
                        result = cancelledResult();
                    } else {
                        QString renderError;
                        result.image = renderDocumentForExport(*snapshot, scale,
                                                               transparentBackground, &renderError);
                        if (cancellation->load()) {
                            result = cancelledResult();
                            result.image = {};
                        } else if (result.image.isNull()) {
                            result.error = renderError.isEmpty()
                                ? QStringLiteral("Async rendering failed.") : renderError;
                        } else {
                            result.ok = true;
                        }
                    }
                }
            } catch (const std::exception& exception) {
                result = {};
                result.error = QString::fromUtf8(exception.what());
            } catch (...) {
                result = {};
                result.error = QStringLiteral("Unknown async rendering failure.");
            }
            promise->addResult(result);
            promise->finish();
        });
    QObject::connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
    return future;
}

QImage renderLayerForExport(const Document& doc, const QUuid& layerId,
                            double scale, bool transparentBackground,
                            QString* errorMessage)
{
    const Layer* layer = doc.findLayer(layerId);
    if (!layer) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Layer not found.");
        return {};
    }

    QSize outputSize;
    if (!scaledRasterSize(QSizeF(doc.width(), doc.height()), scale,
                          &outputSize, errorMessage))
        return {};

    QImage image(outputSize, QImage::Format_ARGB32);
    if (image.isNull()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Failed to allocate memory for layer export.");
        return {};
    }
    image.fill(Qt::transparent);

    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);
        QTransform transform;
        transform.scale(scale, scale);
        // renderSiblingLayers pinta no sistema de coordenadas actual do
        // painter (não recebe docToDevice como renderDocument).
        painter.setTransform(transform);
        RenderOptions options;
        options.drawCheckerboard = false;
        options.canvasBorder = Qt::transparent;
        renderSiblingLayers(doc, {layerId}, &painter, options);
    }

    if (!transparentBackground) {
        QImage flat;
        if (!flattenOntoWhite(image, flat, errorMessage))
            return {};
        return flat;
    }
    return image;
}

bool writeExportedImage(const QImage& image, const QString& filePath,
                        const QString& format, int quality,
                        const QByteArray& iccProfile, ColorSpace colorSpace,
                        QString* errorMessage)
{
    if (image.isNull()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("There is no rendered image to export.");
        return false;
    }

    const QString normalizedFormat = normalizedImageFormat(format);
    QImage toSave = image;
    if (normalizedFormat == QLatin1String("jpeg")
        && (image.hasAlphaChannel() || image.format() != QImage::Format_RGB32)) {
        QImage flat;
        if (!flattenOntoWhite(image, flat, errorMessage))
            return false;
        toSave = flat;
    }

    // Abrir cedo deteta destinos inválidos antes de gastar tempo a codificar.
    // O ficheiro antigo permanece intacto até ao único commit no fim.
    QSaveFile output(filePath);
    if (!output.open(QIODevice::WriteOnly)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Could not open the image file for writing: %1")
                .arg(output.errorString());
        }
        return false;
    }

    QByteArray encoded;
    QBuffer buffer(&encoded);
    if (!buffer.open(QIODevice::WriteOnly)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Could not allocate the image encoding buffer.");
        output.cancelWriting();
        return false;
    }

    QImageWriter writer(&buffer, normalizedFormat.toLatin1());
    writer.setQuality(quality);
    if (!writer.write(toSave)) {
        if (errorMessage) {
            const QString detail = writer.errorString();
            *errorMessage = detail.isEmpty()
                ? QStringLiteral("Could not encode the image file.")
                : QStringLiteral("Could not encode the image file: %1").arg(detail);
        }
        output.cancelWriting();
        return false;
    }
    buffer.close();

    // Incorporar ICC antes de escrever o destino evita dois commits e torna
    // uma falha de metadados um erro explícito, não um falso sucesso sem ICC.
    const QByteArray resolvedProfile = iccProfile.isEmpty()
        ? iccProfileFor(colorSpace) : iccProfile;
    if (!resolvedProfile.isEmpty()
        && !tagImageDataWithProfile(encoded, normalizedFormat, resolvedProfile, colorSpace)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Could not embed the colour profile in the encoded image.");
        output.cancelWriting();
        return false;
    }

    if (output.write(encoded) != encoded.size()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Could not write the encoded image: %1")
                .arg(output.errorString());
        }
        output.cancelWriting();
        return false;
    }
    if (!output.commit()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Could not finish writing the image file: %1")
                .arg(output.errorString());
        }
        return false;
    }
    return true;
}

bool exportDocumentToImage(const Document& doc, const QString& filePath,
                           const QString& format, int quality, double scale,
                           QString* errorMessage, bool transparentBackground)
{
    const QString normalizedFormat = normalizedImageFormat(format);
    const QImage image = renderDocumentForExport(
        doc, scale, transparentBackground || normalizedFormat == QLatin1String("jpeg"),
        errorMessage);
    return !image.isNull()
        && writeExportedImage(image, filePath, normalizedFormat, quality,
                              doc.iccProfile(), doc.colorSpace(), errorMessage);
}

bool exportLayerToImage(const Document& doc, const QUuid& layerId,
                        const QString& filePath, const QString& format,
                        int quality, double scale,
                        QString* errorMessage, bool transparentBackground)
{
    const QString normalizedFormat = normalizedImageFormat(format);
    const QImage image = renderLayerForExport(
        doc, layerId, scale, transparentBackground || normalizedFormat == QLatin1String("jpeg"),
        errorMessage);
    return !image.isNull()
        && writeExportedImage(image, filePath, normalizedFormat, quality,
                              doc.iccProfile(), doc.colorSpace(), errorMessage);
}

bool exportSliceToImage(const Document& doc, const QRectF& sliceRect,
                        const QString& filePath, const QString& format,
                        int quality, double scale,
                        QString* errorMessage)
{
    if (!std::isfinite(sliceRect.x()) || !std::isfinite(sliceRect.y())) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Slice origin must be finite.");
        return false;
    }
    QSize outputSize;
    if (!scaledRasterSize(sliceRect.size(), scale, &outputSize, errorMessage))
        return false;

    QImage image(outputSize, QImage::Format_ARGB32);
    if (image.isNull()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Failed to allocate memory for slice export.");
        return false;
    }
    image.fill(Qt::transparent);

    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);
        QTransform transform;
        transform.scale(scale, scale);
        transform.translate(-sliceRect.x(), -sliceRect.y());
        RenderOptions options;
        options.drawCheckerboard = false;
        options.canvasBorder = Qt::transparent;
        renderDocument(doc, &painter, transform, options);
    }

    return writeExportedImage(image, filePath, format, quality,
                              doc.iccProfile(), doc.colorSpace(), errorMessage);
}

bool exportDocumentToPdf(const Document& doc, const QString& filePath,
                         double scale, QString* errorMessage)
{
    const auto fail = [errorMessage](const QString& message) {
        if (errorMessage)
            *errorMessage = message;
        return false;
    };
    QSize outputSize;
    if (!scaledRasterSize(QSizeF(doc.width(), doc.height()), scale,
                          &outputSize, errorMessage))
        return false;
    if (!std::isfinite(scale) || scale <= 0.0)
        return fail(QStringLiteral("PDF scale must be finite and positive."));

    const double s = scale;
    const double wPx = doc.width() * s;
    const double hPx = doc.height() * s;

    QSaveFile output(filePath);
    if (!output.open(QIODevice::WriteOnly)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Could not open the PDF file for writing.");
        return false;
    }

    bool painterOk = false;
    {
        QPdfWriter writer(&output);
        // 96 dpi lógico: 1 px do documento = 1 unidade lógica do painter.
        writer.setResolution(96);
        // QPageSize em pontos: 1 px @96dpi = 72/96 pt.
        writer.setPageSize(QPageSize(QSizeF(wPx * 72.0 / 96.0, hPx * 72.0 / 96.0),
                                     QPageSize::Point));
        writer.setPageMargins(QMarginsF(0, 0, 0, 0));

        QPainter painter(&writer);
        if (!painter.isActive()) {
            output.cancelWriting();
            if (errorMessage)
                *errorMessage = QStringLiteral("Could not start the PDF writer.");
            return false;
        }
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        QTransform transform;
        transform.scale(s, s);
        RenderOptions options;
        options.drawCheckerboard = false;
        options.canvasBorder = Qt::transparent;

        // Não usar renderDocument(): esse entry point escolhe o CachingRenderer
        // global, que pode substituir formas e texto por pixmaps. Uma instância
        // do renderer base pinta directamente e preserva operadores vectoriais.
        SoftwareRenderer vectorCapableRenderer;
        vectorCapableRenderer.renderDocument(doc, &painter, transform, options);
        painterOk = painter.end();
    }

    output.flush();
    const bool generatedPdf = output.pos() > 4;
    if (!painterOk || output.error() != QFile::NoError || !generatedPdf) {
        output.cancelWriting();
        if (errorMessage)
            *errorMessage = QStringLiteral("Could not render or write the complete PDF document.");
        return false;
    }
    if (!output.commit())
        return fail(QStringLiteral("Could not finish writing the PDF document."));
    return true;
}


QVector<SocialExportPreset> socialExportPresets()
{
    return {
        {QStringLiteral("youtube_thumbnail"), QStringLiteral("YouTube thumbnail"), QSize(1280, 720)},
        {QStringLiteral("instagram_square"), QStringLiteral("Instagram square"), QSize(1080, 1080)},
        {QStringLiteral("instagram_portrait"), QStringLiteral("Instagram portrait"), QSize(1080, 1350)},
        {QStringLiteral("story_tiktok"), QStringLiteral("Story / TikTok"), QSize(1080, 1920)},
        {QStringLiteral("x_banner"), QStringLiteral("X banner"), QSize(1500, 500)},
        {QStringLiteral("linkedin"), QStringLiteral("LinkedIn"), QSize(1200, 627)},
    };
}

namespace {

QString socialSafeStem(QString name)
{
    name = name.trimmed();
    if (name.isEmpty())
        name = QStringLiteral("export");
    for (QChar& ch : name) {
        if (!ch.isLetterOrNumber() && ch != QLatin1Char('_') && ch != QLatin1Char('-')
            && ch != QLatin1Char('.'))
            ch = QLatin1Char('_');
    }
    while (name.startsWith(QLatin1Char('.')) || name.startsWith(QLatin1Char(' ')))
        name.remove(0, 1);
    while (name.endsWith(QLatin1Char('.')) || name.endsWith(QLatin1Char(' ')))
        name.chop(1);
    return name.isEmpty() ? QStringLiteral("export") : name;
}

} // namespace

bool exportSocialPackage(const Document& doc, const QString& outputDirectory,
                         const QString& baseName, bool overwrite,
                         QVector<SocialExportResult>* results,
                         QString* errorMessage)
{
    const auto fail = [errorMessage](const QString& message) {
        if (errorMessage) *errorMessage = message;
        return false;
    };
    if (results)
        results->clear();
    if (outputDirectory.isEmpty())
        return fail(QStringLiteral("Choose an output directory."));

    QDir dir(outputDirectory);
    if (!dir.mkpath(QStringLiteral(".")))
        return fail(QStringLiteral("Could not create the output directory."));

    QString renderError;
    QImage source;
    try {
        source = renderDocumentForExport(doc, 1.0, true, &renderError);
    } catch (const std::exception& e) {
        renderError = QString::fromUtf8(e.what());
    } catch (...) {
        renderError = QStringLiteral("Unknown rendering error.");
    }
    if (source.isNull()) {
        const QString message = renderError.isEmpty()
            ? QStringLiteral("Could not render the document.") : renderError;
        if (results) {
            for (const SocialExportPreset& preset : socialExportPresets())
                results->push_back({preset.id, QString(), false, message});
        }
        return fail(message);
    }

    const QString stem = socialSafeStem(baseName);
    bool allOk = true;
    QString firstError;
    QSet<QString> reserved;
    for (const SocialExportPreset& preset : socialExportPresets()) {
        SocialExportResult outputResult;
        outputResult.presetId = preset.id;
        const QString outputName = stem + QLatin1Char('_') + preset.id + QStringLiteral(".png");
        outputResult.outputPath = dir.filePath(outputName);
        const QString outputKey = QFileInfo(outputResult.outputPath).absoluteFilePath();

        auto recordFailure = [&](const QString& message) {
            outputResult.ok = false;
            outputResult.error = message;
            if (firstError.isEmpty()) firstError = message;
            allOk = false;
            if (results) results->push_back(outputResult);
        };

        if (!ImageLimits::isSupportedSize(preset.size)) {
            recordFailure(QStringLiteral("Output exceeds the 256 MP safety limit."));
            continue;
        }
        if (reserved.contains(outputKey)) {
            recordFailure(QStringLiteral("Output collision."));
            continue;
        }
        if (QFileInfo::exists(outputResult.outputPath) && !overwrite) {
            recordFailure(QStringLiteral("The output file already exists."));
            continue;
        }
        reserved.insert(outputKey);

        QImage canvas(preset.size, QImage::Format_ARGB32);
        if (canvas.isNull()) {
            recordFailure(QStringLiteral("Could not allocate the output image."));
            continue;
        }
        canvas.fill(Qt::transparent);
        const QImage scaled = source.scaled(preset.size, Qt::KeepAspectRatio,
                                            Qt::SmoothTransformation);
        if (scaled.isNull()) {
            recordFailure(QStringLiteral("Could not scale the source image."));
            continue;
        }
        {
            QPainter painter(&canvas);
            if (!painter.isActive()) {
                recordFailure(QStringLiteral("Could not start output rendering."));
                continue;
            }
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
            painter.drawImage(QPointF((preset.size.width() - scaled.width()) / 2.0,
                                      (preset.size.height() - scaled.height()) / 2.0),
                              scaled);
        }

        QString writeError;
        try {
            outputResult.ok = writeExportedImage(
                canvas, outputResult.outputPath, QStringLiteral("png"), 95,
                doc.iccProfile(), doc.colorSpace(), &writeError);
        } catch (const std::exception& e) {
            outputResult.ok = false;
            writeError = QString::fromUtf8(e.what());
        } catch (...) {
            outputResult.ok = false;
            writeError = QStringLiteral("Unknown output error.");
        }
        outputResult.error = outputResult.ok ? QString() : writeError;
        if (!outputResult.ok) {
            allOk = false;
            if (firstError.isEmpty()) firstError = writeError;
        }
        if (results) results->push_back(outputResult);
    }

    if (!allOk) {
        if (errorMessage) *errorMessage = firstError.isEmpty()
            ? QStringLiteral("One or more social exports failed.") : firstError;
        return false;
    }
    if (errorMessage) errorMessage->clear();
    return true;
}

} // namespace cc
