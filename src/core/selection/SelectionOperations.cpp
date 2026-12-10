#include "SelectionOperations.h"

#include "core/history/CommandStack.h"
#include "core/history/DocumentCommands.h"
#include "core/layers/Layer.h"

#include <QPainter>

#include <cmath>

namespace cc {

bool SelectionOperations::canEditPixels(const Document& doc,
                                         const LayerId& id,
                                         QString* whyNot)
{
    const Layer* layer = doc.findLayer(id);
    if (!layer) {
        if (whyNot)
            *whyNot = QStringLiteral("Layer not found.");
        return false;
    }
    const LayerLocks locks = doc.effectiveLocks(id);
    if (locks.pixels || locks.all) {
        if (whyNot)
            *whyNot = QStringLiteral("The layer is locked (image pixels).");
        return false;
    }
    return true;
}

QImage SelectionOperations::applySelectionMask(const QImage& original,
                                               const QImage& modified,
                                               const QImage& selection)
{
    if (selection.isNull() || original.isNull() || modified.isNull())
        return modified;
    if (selection.size() != original.size() || selection.size() != modified.size())
        return modified; // selection in a different space: don't guess
    if (original.size() != modified.size())
        return modified; // operation resized (crop etc.): can't mask

    const QImage sel = selection.convertToFormat(QImage::Format_Alpha8);
    // Fast path: fully selected (all 255) = just return modified.
    bool allSelected = true;
    for (int y = 0; y < sel.height() && allSelected; ++y) {
        const uchar* row = sel.constScanLine(y);
        for (int x = 0; x < sel.width(); ++x) {
            if (row[x] != 255) { allSelected = false; break; }
        }
    }
    if (allSelected)
        return modified;

    QImage out = original.convertToFormat(QImage::Format_ARGB32);
    const QImage mod = modified.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < out.height(); ++y) {
        QRgb* dst = reinterpret_cast<QRgb*>(out.scanLine(y));
        const QRgb* src = reinterpret_cast<const QRgb*>(mod.constScanLine(y));
        const uchar* mask = sel.constScanLine(y);
        for (int x = 0; x < out.width(); ++x) {
            if (mask[x] == 255)
                dst[x] = src[x];              // fully selected: modified
            else if (mask[x] == 0)
                continue;                      // not selected: keep original
            else {
                // Partial: lerp per channel (including alpha).
                const int m = mask[x];
                dst[x] = qRgba(
                    qRed(dst[x]) +   (qRed(src[x])   - qRed(dst[x]))   * m / 255,
                    qGreen(dst[x]) + (qGreen(src[x]) - qGreen(dst[x])) * m / 255,
                    qBlue(dst[x]) +  (qBlue(src[x])  - qBlue(dst[x]))  * m / 255,
                    qAlpha(dst[x]) + (qAlpha(src[x]) - qAlpha(dst[x])) * m / 255);
            }
        }
    }
    return out;
}

QImage SelectionOperations::selectionMaskInLayerSpace(
    const Document& document, const ImageLayer& image,
    const QImage& selection, SelectionSpace space)
{
    if (selection.isNull())
        return {};
    const QImage bitmap = document.assets().decodedImage(image.assetId);
    if (bitmap.isNull())
        return {};

    const QImage source = selection.convertToFormat(QImage::Format_Alpha8);
    if (space == SelectionSpace::Layer)
        return source.size() == bitmap.size() ? source : QImage();

    QTransform layerToDocument = image.transform.matrix(image.contentBounds());
    for (GroupLayer* parent = document.parentOf(image.id());
         parent && parent != document.rootGroup();
         parent = document.parentOf(parent->id())) {
        // QPainter(..., combine=true) e o renderer compõem layer × parent.
        layerToDocument = layerToDocument
            * parent->transform.matrix(parent->contentBounds());
    }
    if (!layerToDocument.isInvertible())
        return {};

    QImage result(bitmap.size(), QImage::Format_Alpha8);
    result.fill(0);
    for (int y = 0; y < bitmap.height(); ++y) {
        uchar* dst = result.scanLine(y);
        for (int x = 0; x < bitmap.width(); ++x) {
            const QPointF documentPoint =
                layerToDocument.map(QPointF(x + 0.5, y + 0.5));
            if (!std::isfinite(documentPoint.x())
                || !std::isfinite(documentPoint.y()))
                continue;
            const int sx = static_cast<int>(std::floor(documentPoint.x()));
            const int sy = static_cast<int>(std::floor(documentPoint.y()));
            if (sx >= 0 && sy >= 0 && sx < source.width() && sy < source.height())
                dst[x] = source.constScanLine(sy)[sx];
        }
    }
    return result;
}

QImage SelectionOperations::maskInDocumentSpace(
    const Document& document, const ImageLayer& image,
    const QImage& selection, SelectionSpace space)
{
    if (selection.isNull())
        return {};
    const QImage source = selection.convertToFormat(QImage::Format_Alpha8);
    const int docW = document.width();
    const int docH = document.height();
    if (docW < 1 || docH < 1)
        return {};
    if (space == SelectionSpace::Document) {
        return source.size() == QSize(docW, docH) ? source : QImage();
    }

    const QImage bitmap = document.assets().decodedImage(image.assetId);
    if (bitmap.isNull())
        return {};
    if (source.size() != bitmap.size())
        return {};

    QTransform layerToDocument = image.transform.matrix(image.contentBounds());
    for (GroupLayer* parent = document.parentOf(image.id());
         parent && parent != document.rootGroup();
         parent = document.parentOf(parent->id())) {
        // QPainter(..., combine=true) e o renderer compõem layer × parent.
        layerToDocument = layerToDocument
            * parent->transform.matrix(parent->contentBounds());
    }
    if (!layerToDocument.isInvertible())
        return {};

    QImage result(docW, docH, QImage::Format_Alpha8);
    result.fill(0);
    QPainter painter(&result);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.setTransform(layerToDocument);
    painter.drawImage(QPointF(0, 0), source);
    painter.end();
    return result;
}

QImage SelectionOperations::inverted(const QImage& selection)
{
    QImage result = selection.convertToFormat(QImage::Format_Alpha8);
    for (int y = 0; y < result.height(); ++y) {
        uchar* row = result.scanLine(y);
        for (int x = 0; x < result.width(); ++x)
            row[x] = 255 - row[x];
    }
    return result;
}

bool SelectionOperations::extract(const QImage& source, const QImage& selection,
                                  QImage* image, QRect* bounds)
{
    if (!image || !bounds || source.isNull() || selection.isNull()
        || source.size() != selection.size())
        return false;
    const QImage alpha = selection.convertToFormat(QImage::Format_Alpha8);
    QRect area;
    for (int y = 0; y < alpha.height(); ++y) {
        const uchar* row = alpha.constScanLine(y);
        for (int x = 0; x < alpha.width(); ++x)
            if (row[x] > 8)
                area |= QRect(x, y, 1, 1);
    }
    if (!area.isValid())
        return false;
    QImage result = source.copy(area).convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < result.height(); ++y) {
        QRgb* dst = reinterpret_cast<QRgb*>(result.scanLine(y));
        const uchar* src = alpha.constScanLine(area.y() + y) + area.x();
        for (int x = 0; x < result.width(); ++x)
            dst[x] = qRgba(qRed(dst[x]), qGreen(dst[x]), qBlue(dst[x]),
                          (qAlpha(dst[x]) * src[x]) / 255);
    }
    *image = std::move(result);
    *bounds = area;
    return true;
}

bool SelectionOperations::extractToLayer(Document& document, CommandStack* history,
                                          const LayerId& sourceId, bool cut,
                                          LayerId* createdId)
{
    if (!history)
        return false;
    Layer* sourceLayer = document.findLayer(sourceId);
    if (!sourceLayer || sourceLayer->type() != LayerType::Image
        || document.pixelSelection().isNull())
        return false;
    if (cut && !canEditPixels(document, sourceId))
        return false;
    auto* imageLayer = static_cast<ImageLayer*>(sourceLayer);
    const QImage sourceBitmap = document.assets().decodedImage(imageLayer->assetId);
    const QImage layerSelection = selectionMaskInLayerSpace(
        document, *imageLayer, document.pixelSelection(),
        document.pixelSelectionSpace());
    if (sourceBitmap.isNull() || layerSelection.isNull())
        return false;

    QImage copy;
    QRect bounds;
    if (!extract(sourceBitmap, layerSelection, &copy, &bounds))
        return false;

    auto newLayer = std::make_unique<ImageLayer>();
    newLayer->name = QStringLiteral("Selection copy");
    newLayer->assetId = document.assets().addImage(copy);
    newLayer->naturalWidth = copy.width();
    newLayer->naturalHeight = copy.height();
    newLayer->transform = imageLayer->transform;
    const QPointF oldTopLeft =
        imageLayer->transform.matrix(imageLayer->contentBounds())
            .map(QPointF(bounds.topLeft()));
    AffineTransform zeroPos = newLayer->transform;
    zeroPos.position = QPointF(0.0, 0.0);
    const QPointF mappedZero =
        zeroPos.matrix(newLayer->contentBounds()).map(QPointF(0.0, 0.0));
    newLayer->transform.position = oldTopLeft - mappedZero;

    const LayerId newId = newLayer->id();
    GroupLayer* parent = document.parentOf(sourceId);
    if (!parent)
        parent = document.rootGroup();
    const int insertIndex = document.indexOf(sourceId) + 1;

    auto compound = std::make_unique<CompoundCommand>(
        cut ? QStringLiteral("selection.cutToLayer")
            : QStringLiteral("selection.copyToLayer"));
    compound->addCommand(std::make_unique<AddLayerCommand>(
        document, std::move(newLayer), parent, insertIndex));
    if (cut) {
        QImage cleared = sourceBitmap.convertToFormat(QImage::Format_ARGB32);
        const QImage alpha = layerSelection.convertToFormat(QImage::Format_Alpha8);
        for (int y = 0; y < cleared.height(); ++y) {
            QRgb* row = reinterpret_cast<QRgb*>(cleared.scanLine(y));
            const uchar* mask = alpha.constScanLine(y);
            for (int x = 0; x < cleared.width(); ++x) {
                if (mask[x] > 0) {
                    const int remainAlpha = (qAlpha(row[x]) * (255 - mask[x])) / 255;
                    row[x] = qRgba(qRed(row[x]), qGreen(row[x]), qBlue(row[x]), remainAlpha);
                }
            }
        }
        const LayerId clearedAssetId = document.assets().addImage(cleared);
        compound->addCommand(std::make_unique<ModifyImageLayerCommand>(
            document, sourceId,
            imageLayer->assetId, imageLayer->naturalWidth, imageLayer->naturalHeight, imageLayer->transform,
            clearedAssetId, cleared.width(), cleared.height(), imageLayer->transform,
            QStringLiteral("selection.cutSource")));
    }
    compound->addCommand(std::make_unique<SetPixelSelectionCommand>(
        document, document.pixelSelection(), document.pixelSelectionSpace(),
        QImage(), SelectionSpace::Document, QStringLiteral("selection.clear")));
    history->execute(std::move(compound));
    if (createdId)
        *createdId = newId;
    return true;
}

bool SelectionOperations::createMaskFromSelection(Document& document, CommandStack* history,
                                                  const LayerId& layerId, bool keepInside)
{
    Layer* layer = document.findLayer(layerId);
    if (!layer || layer->type() != LayerType::Image || document.pixelSelection().isNull())
        return false;
    if (!canEditPixels(document, layerId))
        return false;
    auto* image = static_cast<ImageLayer*>(layer);
    const QImage layerSelection = selectionMaskInLayerSpace(
        document, *image, document.pixelSelection(),
        document.pixelSelectionSpace());
    if (layerSelection.isNull())
        return false;

    QImage operation = keepInside ? layerSelection.convertToFormat(QImage::Format_Alpha8)
                                  : inverted(layerSelection);
    QImage mask = image->alphaMask.isNull() || image->alphaMask.size() != operation.size()
        ? operation : image->alphaMask.convertToFormat(QImage::Format_Alpha8);
    if (!image->alphaMask.isNull() && image->alphaMask.size() == operation.size()) {
        for (int y = 0; y < mask.height(); ++y) {
            uchar* dst = mask.scanLine(y);
            const uchar* src = operation.constScanLine(y);
            for (int x = 0; x < mask.width(); ++x)
                dst[x] = static_cast<uchar>((int(dst[x]) * int(src[x])) / 255);
        }
    }
    const QImage oldMask = image->alphaMask;
    if (history) {
        auto compound = std::make_unique<CompoundCommand>(
            QStringLiteral("layer.mask"));
        compound->addCommand(std::make_unique<LayerPropertyCommand<QImage>>(
            document, layerId, QStringLiteral("layer.mask"),
            &Document::setLayerAlphaMask, oldMask, mask));
        compound->addCommand(std::make_unique<SetPixelSelectionCommand>(
            document, document.pixelSelection(), document.pixelSelectionSpace(),
            QImage(), SelectionSpace::Document, QStringLiteral("selection.clear")));
        history->execute(std::move(compound));
    } else {
        document.setLayerAlphaMask(layerId, mask);
        document.clearPixelSelection();
    }
    return true;
}

} // namespace cc
