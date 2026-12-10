#include "PaintTool.h"
#include "ToolCommit.h"
#include <QMouseEvent>
#include <QPainter>
#include "core/layers/Layer.h"
#include "core/history/DocumentCommands.h"
#include "core/history/CommandStack.h"
#include "localization/i18nservice.h"
#include "core/selection/SelectionOperations.h"
#include <cstring>

namespace cc {

void PaintTool::activate(const ToolContext& ctx)
{
    m_isPainting = false;
    if (ctx.requestStatusMessage) {
        const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.paintHelp")
                                     : QStringLiteral("Paint: Click and drag to paint. Select brush type, color, and size above.");
        ctx.requestStatusMessage(msg);
    }
}

void PaintTool::deactivate(const ToolContext& ctx)
{
    cancel(ctx);
}

void PaintTool::paintMaskSegment(const QPointF& prevLocal, const QPointF& curLocal)
{
    if (m_workingImage.isNull())
        return;
    // A Qt Format_Alpha8 mask value is OPACITY, not grayscale. Painting uses
    // the RGB source-over pipeline, so rebuild an OPAQUE GRAY base
    // (RGB=G=B=mask value, A=255); then extract LUMINANCE back to mask
    // intensity (black conceals, white reveals).
    const QImage maskIn = m_workingImage.convertToFormat(QImage::Format_Alpha8);
    QImage paintBase(maskIn.size(), QImage::Format_ARGB32);
    paintBase.fill(Qt::white);
    for (int y = 0; y < maskIn.height(); ++y) {
        QRgb* dstLine = reinterpret_cast<QRgb*>(paintBase.scanLine(y));
        const uchar* srcLine = maskIn.constScanLine(y);
        for (int x = 0; x < maskIn.width(); ++x) {
            const int v = srcLine[x];
            dstLine[x] = qRgba(v, v, v, 255);
        }
    }
    ImageProcessing::BrushParams maskParams = m_params;
    if (maskParams.type == ImageProcessing::BrushType::Eraser) {
        // On a mask, the eraser REVEALS (paint white), it does not punch
        // transparent holes in an opaque-gray base.
        maskParams.type = ImageProcessing::BrushType::Brush;
        maskParams.color = Qt::white;
    }
    ImageProcessing::paintStrokeInPlace(paintBase, prevLocal, curLocal, maskParams);
    const QImage painted = paintBase.convertToFormat(QImage::Format_ARGB32);
    QImage extracted(painted.size(), QImage::Format_Alpha8);
    extracted.fill(255);
    for (int y = 0; y < painted.height(); ++y) {
        uchar* dst = extracted.scanLine(y);
        const QRgb* srcLine = reinterpret_cast<const QRgb*>(painted.constScanLine(y));
        for (int x = 0; x < painted.width(); ++x)
            dst[x] = static_cast<uchar>(qGray(srcLine[x]));
    }
    m_workingImage = extracted;
}

void PaintTool::mousePressMask(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    if (!ctx.document || ctx.selectedLayerId.isNull())
        return; // mask painting targets the selected image layer (no auto-create)
    Layer* layer = ctx.document->findLayer(ctx.selectedLayerId);
    if (!layer || layer->type() != LayerType::Image)
        return;
    if (!SelectionOperations::canEditPixels(*ctx.document, layer->id())) {
        reportPixelsLocked(ctx);
        return;
    }
    auto* img = static_cast<ImageLayer*>(layer);

    // Mask size must match bitmap for rendering; reuse existing full-size
    // mask, else start from fully-visible (255) and create it.
    QSize maskSize(img->naturalWidth, img->naturalHeight);
    const QImage pixels = ctx.document->assets().decodedImage(img->assetId);
    if (!pixels.isNull() && pixels.size().isValid())
        maskSize = pixels.size();
    if (maskSize.isEmpty())
        maskSize = QSize(ctx.document->width(), ctx.document->height());

    // `m_originalMask` = real snapshot for Undo (may be empty = no mask).
    // `m_workingImage` starts from existing mask or fully-visible (255).
    QImage prior = img->alphaMask.isNull()
        ? QImage() : img->alphaMask.convertToFormat(QImage::Format_Alpha8);
    m_originalMask = prior;
    QImage workingBase = prior;
    if (workingBase.isNull() || workingBase.size() != maskSize) {
        workingBase = QImage(maskSize, QImage::Format_Alpha8);
        workingBase.fill(255); // no mask (or mismatched) = fully visible
    }
    m_workingImage = workingBase;
    m_activeLayerId = layer->id();

    m_prevPointLocal = documentToLayerPoint(*ctx.document, *layer, docPos);
    paintMaskSegment(m_prevPointLocal, m_prevPointLocal);
    m_isPainting = true;

    // Live preview: render in-progress mask; committed once at release.
    img->alphaMask = m_workingImage;
    img->maskedRenderCache = QImage();
    img->maskedRenderSourceKey = 0;
    img->maskedRenderMaskKey = 0;
    ctx.document->touchLayer(img->id());
    if (ctx.requestUpdate) ctx.requestUpdate();
    event->accept();
}

void PaintTool::mouseMoveMask(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    if (!m_isPainting || !ctx.document || m_activeLayerId.isNull())
        return;
    Layer* layer = ctx.document->findLayer(m_activeLayerId);
    if (!layer || layer->type() != LayerType::Image)
        return;
    const QPointF localPos = documentToLayerPoint(*ctx.document, *layer, docPos);
    paintMaskSegment(m_prevPointLocal, localPos);
    m_prevPointLocal = localPos;

    auto* img = static_cast<ImageLayer*>(layer);
    img->alphaMask = m_workingImage;
    img->maskedRenderCache = QImage();
    img->maskedRenderSourceKey = 0;
    img->maskedRenderMaskKey = 0;
    ctx.document->touchLayer(img->id());
    if (ctx.requestUpdate) ctx.requestUpdate();
    event->accept();
}

void PaintTool::mouseReleaseMask(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event); Q_UNUSED(docPos);
    if (!m_isPainting || !ctx.document || m_activeLayerId.isNull()) {
        m_isPainting = false;
        return;
    }
    m_isPainting = false;
    Layer* layer = ctx.document->findLayer(m_activeLayerId);
    if (!layer || layer->type() != LayerType::Image) { m_workingImage = QImage(); return; }

    // Final pixel-selection restriction (mask can only be painted inside the
    // current selection when one exists), matching pixel painting semantics:
    // per-pixel lerp original->painted by selection coverage (255 keeps
    // painted, 0 keeps original, in between blends).
    QImage finalMask = m_workingImage.convertToFormat(QImage::Format_Alpha8);
    QImage selection;
    if (ctx.document && !ctx.document->pixelSelection().isNull())
        selection = ctx.document->pixelSelection().convertToFormat(QImage::Format_Alpha8);
    // Baseline for selection restriction: existing mask or fully-visible.
    QImage originalBase = m_originalMask;
    if (originalBase.isNull() || originalBase.size() != finalMask.size()) {
        originalBase = QImage(finalMask.size(), QImage::Format_Alpha8);
        originalBase.fill(255);
    }
    if (!selection.isNull() && selection.size() == originalBase.size()
        && finalMask.size() == originalBase.size()) {
        QImage restricted(originalBase.size(), QImage::Format_Alpha8);
        for (int y = 0; y < restricted.height(); ++y) {
            const uchar* orig = originalBase.constScanLine(y);
            const uchar* painted = finalMask.constScanLine(y);
            const uchar* sel = selection.constScanLine(y);
            uchar* dst = restricted.scanLine(y);
            for (int x = 0; x < restricted.width(); ++x) {
                const int s = sel[x];
                dst[x] = static_cast<uchar>((orig[x] * (255 - s) + painted[x] * s + 127) / 255);
            }
        }
        finalMask = restricted;
    }

    // Undo preview; then commit as ONE history step (old -> new mask).
    auto* img = static_cast<ImageLayer*>(layer);
    img->alphaMask = m_originalMask; // restore; command will apply new
    img->maskedRenderCache = QImage();
    img->maskedRenderSourceKey = 0;
    img->maskedRenderMaskKey = 0;

    bool identical = finalMask.size() == m_originalMask.size();
    if (identical) {
        for (int y = 0; y < finalMask.height() && identical; ++y) {
            if (std::memcmp(finalMask.constScanLine(y), m_originalMask.constScanLine(y),
                            static_cast<std::size_t>(finalMask.width())) != 0)
                identical = false;
        }
    }
    if (!identical) {
        if (ctx.history) {
            ctx.history->execute(std::make_unique<LayerPropertyCommand<QImage>>(
                *ctx.document, m_activeLayerId, QStringLiteral("layer.editMask"),
                &Document::setLayerAlphaMask, m_originalMask, finalMask));
        } else {
            ctx.document->setLayerAlphaMask(m_activeLayerId, finalMask);
        }
    } else {
        ctx.document->touchLayer(m_activeLayerId);
    }
    m_workingImage = QImage();
    if (ctx.requestUpdate) ctx.requestUpdate();
    event->accept();
}

void PaintTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (event->button() != Qt::LeftButton || !ctx.document)
        return;
    if (ctx.paintIntoMask) { mousePressMask(event, docPos, ctx); return; }

    m_currentDocPos = docPos;

    Layer* layer = nullptr;
    if (!ctx.selectedLayerId.isNull())
        layer = ctx.document->findLayer(ctx.selectedLayerId);

    if (!layer || layer->type() != LayerType::Image) {
        layer = topmostImageLayerAt(ctx, docPos);
        if (layer && ctx.selectLayer)
            ctx.selectLayer(layer->id());
    }

    if (!layer || layer->type() != LayerType::Image) {
        auto newImgLayer = std::make_unique<ImageLayer>();
        newImgLayer->name = ctx.i18n ? ctx.i18n->t("editor", "canvas.layer.paint") : QStringLiteral("Painting");
        newImgLayer->naturalWidth = ctx.document->width();
        newImgLayer->naturalHeight = ctx.document->height();
        newImgLayer->transform.position = QPointF(ctx.document->width() / 2.0, ctx.document->height() / 2.0);

        QImage blank(ctx.document->width(), ctx.document->height(), QImage::Format_ARGB32_Premultiplied);
        blank.fill(Qt::transparent);
        LayerId assetId = ctx.document->assets().addImage(blank);
        newImgLayer->assetId = assetId;

        const LayerId createdId = newImgLayer->id();
        if (ctx.history) {
            ctx.history->execute(std::make_unique<AddLayerCommand>(*ctx.document, std::move(newImgLayer)));
        } else {
            ctx.document->addLayer(std::move(newImgLayer));
        }
        if (ctx.selectLayer)
            ctx.selectLayer(createdId);
        layer = ctx.document->findLayer(createdId);
    }

    if (!layer || layer->type() != LayerType::Image)
        return;

    if (!SelectionOperations::canEditPixels(*ctx.document, layer->id())) {
        reportPixelsLocked(ctx);
        event->accept();
        return;
    }

    auto* img = static_cast<ImageLayer*>(layer);
    const QPointF localPos = documentToLayerPoint(*ctx.document, *layer, docPos);

    m_activeLayerId = layer->id();
    m_origAssetId = img->assetId;
    m_origWidth = img->naturalWidth;
    m_origHeight = img->naturalHeight;
    m_origTransform = layer->transform;

    // Cópia DETACHED do bitmap: decodedImage() devolve a imagem
    // compartilhada com o cache do AssetStore — pintar nela corromperia o
    // cache (e o QPainter só desfaria o compartilhamento por acidente).
    m_workingImage = ctx.document->assets().decodedImage(img->assetId);
    if (!m_workingImage.isNull())
        m_workingImage = m_workingImage.copy();
    if (m_workingImage.isNull()) {
        m_workingImage = QImage(img->naturalWidth > 0 ? img->naturalWidth : ctx.document->width(),
                                img->naturalHeight > 0 ? img->naturalHeight : ctx.document->height(),
                                QImage::Format_ARGB32_Premultiplied);
        m_workingImage.fill(Qt::transparent);
    }
    m_originalImage = m_workingImage.copy();

    m_prevPointLocal = localPos;
    m_isPainting = true;

    ImageProcessing::paintStrokeInPlace(
        m_workingImage, m_prevPointLocal, localPos,
        m_params);

    if (ctx.setLayerPreview)
        ctx.setLayerPreview(m_activeLayerId, m_workingImage);

    if (ctx.requestUpdate)
        ctx.requestUpdate();
    event->accept();
}

void PaintTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    m_currentDocPos = docPos;
    m_hoverValid = true;
    if (ctx.paintIntoMask) { mouseMoveMask(event, docPos, ctx); return; }

    if (m_isPainting && ctx.document && !m_activeLayerId.isNull()) {
        Layer* layer = ctx.document->findLayer(m_activeLayerId);
        if (layer && layer->type() == LayerType::Image) {
            const QPointF localPos = documentToLayerPoint(*ctx.document, *layer, docPos);

            ImageProcessing::paintStrokeInPlace(
                m_workingImage, m_prevPointLocal, localPos,
                m_params);

            m_prevPointLocal = localPos;

            if (ctx.setLayerPreview)
                ctx.setLayerPreview(m_activeLayerId, m_workingImage);

            if (ctx.requestUpdate)
                ctx.requestUpdate();
            return;
        }
    }

    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void PaintTool::mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event); Q_UNUSED(docPos);
    if (ctx.paintIntoMask) { mouseReleaseMask(event, docPos, ctx); return; }
    if (m_isPainting && ctx.document && !m_activeLayerId.isNull() && !m_workingImage.isNull()) {
        m_isPainting = false;
        Layer* layer = ctx.document->findLayer(m_activeLayerId);
        if (layer && layer->type() == LayerType::Image) {
            auto* img = static_cast<ImageLayer*>(layer);

            // A prévia é mantida fluida durante o traço; a máscara é aplicada
            // uma vez aqui para que inclusive imagens grandes não travem o PC.
            m_workingImage = constrainToPixelSelection(ctx, m_originalImage, m_workingImage);

            const QImage& original = m_originalImage;
            if (!original.isNull() && m_workingImage.size() == original.size()
                && m_workingImage.format() == original.format()) {
                bool identical = true;
                if (m_workingImage.height() == original.height()) {
                    for (int y = 0; y < m_workingImage.height() && identical; ++y) {
                        if (std::memcmp(m_workingImage.constScanLine(y),
                                        original.constScanLine(y),
                                        m_workingImage.bytesPerLine()) != 0) {
                            identical = false;
                        }
                    }
                } else {
                    identical = false;
                }
                if (identical) {
                    if (ctx.clearLayerPreview)
                        ctx.clearLayerPreview();
                    m_workingImage = QImage();
                    m_originalImage = QImage();
                    if (ctx.requestUpdate)
                        ctx.requestUpdate();
                    return;
                }
            }

            const LayerId finalAssetId = ctx.document->assets().addImage(m_workingImage);
            if (finalAssetId.isNull()) {
                if (ctx.requestUpdate)
                    ctx.requestUpdate();
                return;
            }
            const QString cmdName = ctx.i18n ? ctx.i18n->t("editor", "canvas.layer.paint") : QStringLiteral("Painting");

            if (ctx.clearLayerPreview)
                ctx.clearLayerPreview();

            if (ctx.history) {
                ctx.history->execute(std::make_unique<ModifyImageLayerCommand>(
                    *ctx.document, img->id(),
                    m_origAssetId, m_origWidth, m_origHeight, m_origTransform,
                    finalAssetId, img->naturalWidth, img->naturalHeight, layer->transform,
                    cmdName
                ));
            } else {
                ctx.document->setImageLayerAsset(img->id(), finalAssetId,
                                                 img->naturalWidth, img->naturalHeight);
            }
        }
    }

    m_isPainting = false;
    m_workingImage = QImage();
    m_originalImage = QImage();
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void PaintTool::drawOverlay(QPainter* painter, const ToolContext& ctx)
{
    if (!m_hoverValid)
        return;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QPointF devP = ctx.docToDevice.map(m_currentDocPos);
    const double radius = std::max(2.0, (m_params.size * 0.5) * ctx.zoom);

    QPen cursorPen(QColor(255, 255, 255, 200), 1.0);
    painter->setPen(cursorPen);
    painter->setBrush(Qt::NoBrush);
    painter->drawEllipse(devP, radius, radius);

    cursorPen.setColor(QColor(0, 0, 0, 120));
    cursorPen.setStyle(Qt::DotLine);
    painter->setPen(cursorPen);
    painter->drawEllipse(devP, radius + 1.0, radius + 1.0);

    painter->restore();
}

void PaintTool::cancel(const ToolContext& ctx)
{
    if (m_isPainting && ctx.clearLayerPreview && !m_activeLayerId.isNull())
        ctx.clearLayerPreview();
    m_isPainting = false;
    m_workingImage = QImage();
    m_originalImage = QImage();
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

} // namespace cc
