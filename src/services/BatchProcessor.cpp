#include "BatchProcessor.h"

#include <QFileInfo>
#include <QImageReader>
#include <QTransform>

#include "core/Document.h"
#include "core/image/ImageLimits.h"
#include "core/layers/Layer.h"
#include "imageio/DocumentExporter.h"
#include "imageio/ImageImporter.h"
#include "imageio/SvgExporter.h"

namespace cc {

QString batchOutputSuffix(const QString& inputPath, const QByteArray& outputFormat)
{
    if (!outputFormat.isEmpty())
        return QString::fromLatin1(outputFormat).toLower();

    const QByteArray detected = QImageReader::imageFormat(inputPath).toLower();
    if (detected == QByteArray("jpeg")) {
        return QFileInfo(inputPath).suffix().toLower() == QLatin1String("jpg")
            ? QStringLiteral("jpg") : QStringLiteral("jpeg");
    }
    if (detected == QByteArray("png") || detected == QByteArray("webp"))
        return QString::fromLatin1(detected);
    return QStringLiteral("png");
}

bool processBatchImageFile(const QString& inputPath, const QString& outputPath,
                           const BatchImageOptions& options,
                           QString* errorMessage)
{
    auto fail = [&](const QString& message) {
        if (errorMessage)
            *errorMessage = message;
        return false;
    };
    auto cancelled = [&]() { return options.isCancelled && options.isCancelled(); };
    auto rejectIfCancelled = [&]() {
        if (!cancelled()) return true;
        fail(QStringLiteral("Cancelled."));
        return false;
    };

    if (!rejectIfCancelled()) return false;
    ImportResult imported = importImageFromFile(inputPath);
    if (imported.status != ImportStatus::Ok)
        return fail(imported.errorMessage.isEmpty()
                        ? QStringLiteral("Could not import the input image.")
                        : imported.errorMessage);
    QImage result = imported.image;
    if (result.isNull())
        return fail(QStringLiteral("The input image is empty."));
    if (!rejectIfCancelled()) return false;

    for (const QString& op : options.operations) {
        if (!rejectIfCancelled()) return false;
        if (op == QLatin1String("resize")) {
            if (options.resizeSize.width() < 1 || options.resizeSize.height() < 1)
                return fail(QStringLiteral("Invalid resize dimensions."));
            const Qt::AspectRatioMode aspectMode = options.keepAspectRatio
                ? Qt::KeepAspectRatio : Qt::IgnoreAspectRatio;
            const QSize outputSize = result.size().scaled(options.resizeSize, aspectMode);
            if (!ImageLimits::isSupportedSize(outputSize))
                return fail(QStringLiteral("Output exceeds the 256 MP safety limit."));
            result = result.scaled(options.resizeSize, aspectMode, Qt::SmoothTransformation);
        } else if (op == QLatin1String("rotate90")) {
            result = result.transformed(QTransform().rotate(90), Qt::SmoothTransformation);
        } else if (op == QLatin1String("rotate180")) {
            result = result.transformed(QTransform().rotate(180), Qt::SmoothTransformation);
        } else if (op == QLatin1String("rotate270")) {
            result = result.transformed(QTransform().rotate(270), Qt::SmoothTransformation);
        } else if (op == QLatin1String("flip-horizontal")) {
            result = result.transformed(QTransform().scale(-1.0, 1.0),
                                        Qt::SmoothTransformation);
        } else if (op == QLatin1String("flip-vertical")) {
            result = result.transformed(QTransform().scale(1.0, -1.0),
                                        Qt::SmoothTransformation);
        }
        // convert e quality são aplicados na gravação/exportação.
    }
    if (!rejectIfCancelled()) return false;
    if (result.isNull())
        return fail(QStringLiteral("Could not transform the output image."));
    if (!ImageLimits::isSupportedSize(result.size()))
        return fail(QStringLiteral("Output exceeds the 256 MP safety limit."));

    QByteArray format = options.outputFormat.toLower();
    if (format.isEmpty()) {
        // Sem conversão explícita, preservar os formatos raster suportados
        // pelo exportador ICC. PSD/BMP continuam a usar PNG como fallback.
        format = imported.format.toLatin1();
        if (format == QByteArray("jpg"))
            format = QByteArray("jpeg");
        if (format != QByteArray("png") && format != QByteArray("jpeg")
            && format != QByteArray("webp"))
            format = QByteArray("png");
    }
    QString finalPath = outputPath;
    if (QFileInfo(finalPath).suffix().isEmpty())
        finalPath += QStringLiteral(".") + QString::fromLatin1(format);
    if (QFileInfo::exists(finalPath) && !options.overwrite)
        return fail(QStringLiteral("The output file already exists."));
    if (!rejectIfCancelled()) return false;

    if (format == QByteArray("pdf") || format == QByteArray("svg")) {
        Document document(result.width(), result.height());
        auto layer = std::make_unique<ImageLayer>();
        layer->name = QFileInfo(inputPath).baseName();
        layer->assetId = document.assets().addImage(result);
        if (layer->assetId.isNull())
            return fail(QStringLiteral("Could not create the output image asset."));
        layer->naturalWidth = result.width();
        layer->naturalHeight = result.height();
        layer->transform.position = QPointF(result.width() / 2.0,
                                            result.height() / 2.0);
        if (!document.addLayer(std::move(layer)))
            return fail(QStringLiteral("Could not create the output document."));
        if (!rejectIfCancelled()) return false;

        QString exportError;
        const bool ok = format == QByteArray("pdf")
            ? exportDocumentToPdf(document, finalPath, 1.0, &exportError)
            : exportDocumentToSvg(document, finalPath, 1.0, &exportError);
        return ok ? true : fail(exportError.isEmpty()
                                    ? QStringLiteral("Could not export the document.")
                                    : exportError);
    }

    // Usar o mesmo writer da exportação principal: preserva o ICC importado,
    // normaliza aliases e só substitui o destino depois de codificar e escrever
    // todos os bytes com sucesso.
    if (!rejectIfCancelled()) return false;
    QString exportError;
    const bool ok = writeExportedImage(
        result, finalPath, QString::fromLatin1(format), options.outputQuality,
        imported.iccProfile, imported.colorSpace.value_or(ColorSpace::sRGB),
        &exportError);
    return ok ? true : fail(exportError.isEmpty()
                                ? QStringLiteral("Could not write the output image.")
                                : exportError);
}

} // namespace cc
