#pragma once

#include <QFuture>
#include <QImage>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QUuid>
#include <QVector>

#include <atomic>
#include <memory>

#include "core/color/ColorSpace.h"

namespace cc {

class Document;

/// Composes the document into an image without writing it. The returned
/// image owns/shares only raster data, so it can safely be encoded by a worker
/// after this synchronous render has completed. JPEG/opaque exports are
/// flattened onto white here, exactly as in exportDocumentToImage(). All
/// render/export entry points require a finite positive scale and reject
/// outputs above 256 MP before allocating or opening the destination.
QImage renderDocumentForExport(const Document& doc, double scale,
                               bool transparentBackground = true,
                               QString* errorMessage = nullptr);

struct AsyncRenderDocumentResult {
    QImage image;
    QString error;
    bool ok = false;
    bool cancelled = false;
};

/// Snapshot + render + deliver on a worker. The snapshot is created on the
/// caller thread before returning; no `Document` pointer or renderer caches
/// cross threads. Cancellation is checked around snapshot/load/render; it
/// cannot interrupt work already inside the synchronous renderer.
QFuture<AsyncRenderDocumentResult> renderDocumentForExportAsync(
    const Document& doc, double scale = 1.0, bool transparentBackground = true,
    std::shared_ptr<std::atomic<bool>> cancelled = nullptr);

/// Composes one layer using the same dimensions and rules as layer export.
QImage renderLayerForExport(const Document& doc, const QUuid& layerId,
                            double scale, bool transparentBackground = true,
                            QString* errorMessage = nullptr);

/// Encodes an already-composed image and embeds the document colour profile.
/// Contains no Document/renderer access and is safe to call from a worker.
bool writeExportedImage(const QImage& image, const QString& filePath,
                        const QString& format, int quality,
                        const QByteArray& iccProfile, ColorSpace colorSpace,
                        QString* errorMessage = nullptr);


struct SocialExportPreset {
    QString id;
    QString labelKey;
    QSize size;
};

struct SocialExportResult {
    QString presetId;
    QString outputPath;
    bool ok = false;
    QString error;
};

QVector<SocialExportPreset> socialExportPresets();

/// Renders one finished package for common creator formats. Each output is
/// independently checked and atomically written; one failure does not discard
/// outputs that already succeeded. `overwrite=false` protects existing files
/// and outputs reserved earlier in this package.
bool exportSocialPackage(const Document& doc, const QString& outputDirectory,
                         const QString& baseName, bool overwrite = false,
                         QVector<SocialExportResult>* results = nullptr,
                         QString* errorMessage = nullptr);

/// Renders the document offscreen (no checkerboard, no overlays, no border)
/// and saves it as an image file. |format| accepts "png", "jpeg"/"jpg" or
/// "webp", case-insensitively; |quality| applies to jpeg/webp; |scale|
/// multiplies the canvas size;
/// |transparentBackground| keeps the alpha channel when the format allows it
/// (JPEG is always opaque). Returns false with a human-readable
/// |errorMessage| on failure.
bool exportDocumentToImage(const Document& doc, const QString& filePath,
                           const QString& format, int quality, double scale,
                           QString* errorMessage = nullptr,
                           bool transparentBackground = true);

/// Renders a single layer to an image file with transparency.
bool exportLayerToImage(const Document& doc, const QUuid& layerId,
                        const QString& filePath, const QString& format,
                        int quality, double scale,
                        QString* errorMessage = nullptr,
                        bool transparentBackground = true);

/// Renders a rectangular region/slice of the document (Web Slice export)
bool exportSliceToImage(const Document& doc, const QRectF& sliceRect,
                        const QString& filePath, const QString& format,
                        int quality, double scale,
                        QString* errorMessage = nullptr);

/// Renders the document into a single-page PDF without the interactive
/// CachingRenderer, so shapes, paths and simple text are painted directly as
/// PDF vector operators whenever the renderer supports it. Bitmap layers and
/// features requiring raster compositing (for example clipping/adjustment
/// stacks or raster effects) are necessarily embedded as images. |scale|
/// multiplies the canvas size.
bool exportDocumentToPdf(const Document& doc, const QString& filePath,
                         double scale, QString* errorMessage = nullptr);

} // namespace cc
