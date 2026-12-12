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

namespace {
int channelValue(QRgb px, PaintChannel ch)
{
    switch (ch) {
    case PaintChannel::Red:   return qRed(px);
    case PaintChannel::Green: return qGreen(px);
    case PaintChannel::Blue:  return qBlue(px);
    case PaintChannel::Alpha: return qAlpha(px);
    default: return 0;
    }
}

QRgb withChannelValue(QRgb px, PaintChannel ch, int v)
{
    const int r = qRed(px), g = qGreen(px), b = qBlue(px), a = qAlpha(px);
    switch (ch) {
    case PaintChannel::Red:   return qRgba(v, g, b, a);
    case PaintChannel::Green: return qRgba(r, v, b, a);
    case PaintChannel::Blue:  return qRgba(r, g, v, a);
    case PaintChannel::Alpha: return qRgba(r, g, b, v);
    default: return px;
    }
}
} // namespace

void PaintTool::paintChannelSegment(const QPointF& prevLocal, const QPointF& curLocal, PaintChannel channel)
{
    if (m_workingImage.isNull() || channel == PaintChannel::None)
        return;
    const QImage current = m_workingImage.convertToFormat(QImage::Format_ARGB32);

    // Render the stroke into an OPAQUE-GRAY base carrying ONLY this
    // channel's current value, then merge extracted luminance back into
    // `channel`, leaving the other channels untouched. Pen source-over
    // blending happens on the channel value, as in Photoshop channel
    // painting; black conceals, white reveals for alpha/mask-like channels.
    QImage paintBase(current.size(), QImage::Format_ARGB32);
    paintBase.fill(Qt::white);
    for (int y = 0; y < current.height(); ++y) {
        QRgb* dstLine = reinterpret_cast<QRgb*>(paintBase.scanLine(y));
        const QRgb* srcLine = reinterpret_cast<const QRgb*>(current.constScanLine(y));
        for (int x = 0; x < current.width(); ++x) {
            const int v = channelValue(srcLine[x], channel);
            dstLine[x] = qRgba(v, v, v, 255);
        }
    }

    ImageProcessing::BrushParams chParams = m_params;
    const QColor penColor = m_params.color;
    int penValue = 0;
    switch (channel) {
    case PaintChannel::Red:   penValue = penColor.red(); break;
    case PaintChannel::Green: penValue = penColor.green(); break;
    case PaintChannel::Blue:  penValue = penColor.blue(); break;
    case PaintChannel::Alpha: penValue = penColor.alpha(); break;
    default: break;
    }
    if (chParams.type == ImageProcessing::BrushType::Eraser) {
        // eraser reveals/restores toward white for this channel
        chParams.type = ImageProcessing::BrushType::Brush;
        penValue = 255;
    }
    chParams.color = QColor(penValue, penValue, penValue, penColor.alpha());

    ImageProcessing::paintStrokeInPlace(paintBase, prevLocal, curLocal, chParams);

    const QImage painted = paintBase.convertToFormat(QImage::Format_ARGB32);
    QImage out = current;
    for (int y = 0; y < out.height(); ++y) {
        QRgb* dstLine = reinterpret_cast<QRgb*>(out.scanLine(y));
        const QRgb* srcLine = reinterpret_cast<const QRgb*>(painted.constScanLine(y));
        for (int x = 0; x < out.width(); ++x) {
            const int nv = qGray(srcLine[x]);
            dstLine[x] = withChannelValue(dstLine[x], channel, nv);
        }
    }
    m_workingImage = out;
}

QPointF PaintTool::shiftLineStart(QMouseEvent* event, const QPointF& localPos, const LayerId& layerId)
{
    const bool shiftLine = event && event->modifiers().testFlag(Qt::ShiftModifier)
        && m_hasLineAnchor && m_lineAnchorLayerId == layerId;
    const QPointF start = shiftLine ? m_lineAnchorLocal : localPos;
    m_lineAnchorLocal = localPos;
    m_lineAnchorLayerId = layerId;
    m_hasLineAnchor = true;
    return start;
}

void PaintTool::mousePressChannel(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!ctx.document || ctx.selectedLayerId.isNull())
        return;
    Layer* layer = ctx.document->findLayer(ctx.selectedLayerId);
    if (!layer || layer->type() != LayerType::Image)
        return;
    if (!SelectionOperations::canEditPixels(*ctx.document, layer->id())) {
        reportPixelsLocked(ctx);
        return;
    }
    auto* img = static_cast<ImageLayer*>(layer);
    const QImage pixels = ctx.document->assets().decodedImage(img->assetId);
    if (pixels.isNull())
        return;

    m_activeLayerId = layer->id();
    m_origAssetId = img->assetId;
    m_origWidth = img->naturalWidth;
    m_origHeight = img->naturalHeight;
    m_origTransform = layer->transform;
    m_channel = ctx.paintIntoChannel;

    m_workingImage = pixels.copy().convertToFormat(QImage::Format_ARGB32);
    m_originalImage = pixels.copy();

    const QPointF localPos = documentToLayerPoint(*ctx.document, *layer, docPos);
    m_prevPointLocal = shiftLineStart(event, localPos, layer->id());
    paintChannelSegment(m_prevPointLocal, localPos, m_channel);
    m_isPainting = true;

    if (ctx.setLayerPreview) ctx.setLayerPreview(m_activeLayerId, m_workingImage);
    if (ctx.requestUpdate) ctx.requestUpdate();
    event->accept();
}

void PaintTool::mouseMoveChannel(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    if (!m_isPainting || !ctx.document || m_activeLayerId.isNull())
        return;
    Layer* layer = ctx.document->findLayer(m_activeLayerId);
    if (!layer || layer->type() != LayerType::Image)
        return;
    const QPointF localPos = documentToLayerPoint(*ctx.document, *layer, docPos);
    paintChannelSegment(m_prevPointLocal, localPos, m_channel);
    m_prevPointLocal = localPos;
    m_lineAnchorLocal = localPos;
    m_lineAnchorLayerId = m_activeLayerId;
    m_hasLineAnchor = true;
    if (ctx.setLayerPreview) ctx.setLayerPreview(m_activeLayerId, m_workingImage);
    if (ctx.requestUpdate) ctx.requestUpdate();
    event->accept();
}

void PaintTool::mouseReleaseChannel(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event); Q_UNUSED(docPos);
    if (!m_isPainting || !ctx.document || m_activeLayerId.isNull()) {
        m_isPainting = false;
        return;
    }
    m_isPainting = false;
    Layer* layer = ctx.document->findLayer(m_activeLayerId);
    if (!layer || layer->type() != LayerType::Image) { m_workingImage = QImage(); return; }
    auto* img = static_cast<ImageLayer*>(layer);

    // selection restriction: per-pixel lerp original->painted inside current
    // pixel selection (mask value s=255 keeps painted, s=0 keeps original)
    QImage originalForRestrict = m_originalImage.convertToFormat(QImage::Format_ARGB32);
    QImage finalImage = m_workingImage.convertToFormat(QImage::Format_ARGB32);
    QImage selection;
    if (!ctx.document->pixelSelection().isNull())
        selection = ctx.document->pixelSelection().convertToFormat(QImage::Format_Alpha8);
    // NOTE: selection space conversion matches PaintTool pixel painting
    // (applySelectionMask checks size + passes through when space differs);
    // when in Document space and size matches canvas, restrict applies per
    // pixel only if mask size == image size (document-space images); layer-
    // space marquee selections require layer-space conversion already done.
    if (!selection.isNull() && selection.size() == originalForRestrict.size()
        && finalImage.size() == originalForRestrict.size()) {
        QImage restricted(originalForRestrict.size(), QImage::Format_ARGB32);
        for (int y = 0; y < restricted.height(); ++y) {
            const QRgb* origLine = reinterpret_cast<const QRgb*>(originalForRestrict.constScanLine(y));
            const QRgb* paintedLine = reinterpret_cast<const QRgb*>(finalImage.constScanLine(y));
            const uchar* selLine = selection.constScanLine(y);
            QRgb* dstLine = reinterpret_cast<QRgb*>(restricted.scanLine(y));
            for (int x = 0; x < restricted.width(); ++x) {
                const int s = selLine[x];
                const QRgb a = origLine[x], b = paintedLine[x];
                const int r = (qRed(a) * (255 - s) + qRed(b) * s + 127) / 255;
                const int g = (qGreen(a) * (255 - s) + qGreen(b) * s + 127) / 255;
                const int bl = (qBlue(a) * (255 - s) + qBlue(b) * s + 127) / 255;
                const int al = (qAlpha(a) * (255 - s) + qAlpha(b) * s + 127) / 255;
                dstLine[x] = qRgba(r, g, bl, al);
            }
        }
        finalImage = restricted;
    } else {
        // honest minimal: reuse SelectionOperations::applySelectionMask which
        // handles size + space checks itself (returns modified if unmapped)
        finalImage = SelectionOperations::applySelectionMask(
                         originalForRestrict, finalImage, ctx.document->pixelSelection())
                         .convertToFormat(QImage::Format_ARGB32);
    }

    if (ctx.clearLayerPreview) ctx.clearLayerPreview();

    const QImage originalAsStored = m_originalImage.convertToFormat(QImage::Format_ARGB32);
    if (finalImage != originalAsStored) {
        const LayerId finalAssetId = ctx.document->assets().addImage(finalImage);
        if (!finalAssetId.isNull()) {
            const QString cmdName = ctx.i18n ? ctx.i18n->t("editor", "canvas.layer.paint")
                                             : QStringLiteral("Paint Channel");
            if (ctx.history) {
                ctx.history->execute(std::make_unique<ModifyImageLayerCommand>(
                    *ctx.document, img->id(),
                    m_origAssetId, m_origWidth, m_origHeight, m_origTransform,
                    finalAssetId, img->naturalWidth, img->naturalHeight, layer->transform,
                    cmdName));
            } else {
                ctx.document->setImageLayerAsset(img->id(), finalAssetId,
                                                 img->naturalWidth, img->naturalHeight);
            }
        }
    }
    m_workingImage = QImage();
    m_originalImage = QImage();
    m_channel = PaintChannel::None;
    if (ctx.requestUpdate) ctx.requestUpdate();
    event->accept();
}

void PaintTool::mousePressMask(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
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

    const QPointF localPos = documentToLayerPoint(*ctx.document, *layer, docPos);
    m_prevPointLocal = shiftLineStart(event, localPos, layer->id());
    paintMaskSegment(m_prevPointLocal, localPos);
    m_isPainting = true;
    m_paintingMask = true;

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
    m_lineAnchorLocal = localPos;
    m_lineAnchorLayerId = m_activeLayerId;
    m_hasLineAnchor = true;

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
        m_paintingMask = false;
        return;
    }
    m_isPainting = false;
    m_paintingMask = false;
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
    // Pressão do tablet (1.0 com rato): multiplica a opacidade do traço.
    m_params.pressure = ctx.eventPressure;
    m_mixerLoaded = false;
    m_mixerLoad = 0.0;
    if (ctx.paintIntoMask) { mousePressMask(event, docPos, ctx); return; }
    if (ctx.paintIntoChannel != PaintChannel::None) { mousePressChannel(event, docPos, ctx); return; }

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

    // Shift+clique: reta do fim do traço anterior até este ponto
    // (comportamento clássico das ferramentas de pincel).
    m_prevPointLocal = shiftLineStart(event, localPos, layer->id());
    m_isPainting = true;

    if (m_params.type == ImageProcessing::BrushType::MixerBrush)
        paintMixerSegment(m_prevPointLocal, localPos);
    else
        ImageProcessing::paintStrokeInPlace(
            m_workingImage, m_prevPointLocal, localPos,
            m_params);

    if (ctx.setLayerPreview)
        ctx.setLayerPreview(m_activeLayerId, m_workingImage);

    if (ctx.requestUpdate)
        ctx.requestUpdate();
    event->accept();
}

void PaintTool::paintMixerSegment(const QPointF& prevLocal, const QPointF& curLocal)
{
    if (m_workingImage.isNull())
        return;
    const int r = std::max(1, m_params.size / 2);
    auto sampleAverage = [this, r](const QPointF& center) {
        long sr = 0, sg = 0, sb = 0, sa = 0, count = 0;
        const int cx = qRound(center.x());
        const int cy = qRound(center.y());
        for (int y = std::max(0, cy - r); y <= std::min(m_workingImage.height() - 1, cy + r); ++y) {
            for (int x = std::max(0, cx - r); x <= std::min(m_workingImage.width() - 1, cx + r); ++x) {
                if (std::hypot(x - center.x(), y - center.y()) > r)
                    continue;
                const QColor c = m_workingImage.pixelColor(x, y);
                sr += c.red(); sg += c.green(); sb += c.blue(); sa += c.alpha();
                ++count;
            }
        }
        if (count == 0)
            return m_params.color;
        return QColor(static_cast<int>(sr / count), static_cast<int>(sg / count),
                      static_cast<int>(sb / count), static_cast<int>(sa / count));
    };

    const double dist = QLineF(prevLocal, curLocal).length();
    const double spacing = std::max(1.0, m_params.size * 0.5);
    const int stamps = std::max(1, static_cast<int>(std::ceil(dist / spacing)));
    const double wet = std::clamp(m_params.mixWetness, 0.0, 1.0);
    const double stepLen = stamps > 0 ? dist / stamps : 0.0;
    for (int i = 0; i <= stamps; ++i) {
        const double t = stamps > 0 ? static_cast<double>(i) / stamps : 0.0;
        const QPointF pt = prevLocal + (curLocal - prevLocal) * t;
        const QColor sampled = sampleAverage(pt);
        if (!m_mixerLoaded) {
            // Primeiro toque: o pincel carrega a cor do canvas (reservatório cheio).
            m_mixerColor = sampled;
            m_mixerLoaded = true;
            m_mixerLoad = 1.0;
        } else {
            // Recolhe tinta do canvas: mais quando há capacidade livre.
            const double pickup = wet * (1.0 - m_mixerLoad * 0.5);
            m_mixerColor = QColor(
                qRound(m_mixerColor.red() * (1.0 - pickup) + sampled.red() * pickup),
                qRound(m_mixerColor.green() * (1.0 - pickup) + sampled.green() * pickup),
                qRound(m_mixerColor.blue() * (1.0 - pickup) + sampled.blue() * pickup),
                qRound(m_mixerColor.alpha() * (1.0 - pickup) + sampled.alpha() * pickup));
        }
        // Deposita: opacidade proporcional à carga restante no reservatório.
        ImageProcessing::BrushParams p = m_params;
        p.type = ImageProcessing::BrushType::Brush;
        p.color = m_mixerColor;
        p.opacity = m_params.opacity * (0.35 + 0.65 * m_mixerLoad);
        ImageProcessing::paintStrokeInPlace(m_workingImage, pt, pt, p);
        // O reservatório esgota com a distância percorrida (menos com Wet alto).
        const double depletion = stepLen / std::max(1.0, m_params.size * 6.0) * (1.0 - wet * 0.4);
        m_mixerLoad = std::clamp(m_mixerLoad - depletion, 0.08, 1.0);
    }
}

void PaintTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    m_params.pressure = ctx.eventPressure;
    m_currentDocPos = docPos;
    m_hoverValid = true;
    if (ctx.paintIntoMask) { mouseMoveMask(event, docPos, ctx); return; }
    if (ctx.paintIntoChannel != PaintChannel::None) { mouseMoveChannel(event, docPos, ctx); return; }

    if (m_isPainting && ctx.document && !m_activeLayerId.isNull()) {
        Layer* layer = ctx.document->findLayer(m_activeLayerId);
        if (layer && layer->type() == LayerType::Image) {
            const QPointF localPos = documentToLayerPoint(*ctx.document, *layer, docPos);

            if (m_params.type == ImageProcessing::BrushType::MixerBrush)
                paintMixerSegment(m_prevPointLocal, localPos);
            else
                ImageProcessing::paintStrokeInPlace(
                    m_workingImage, m_prevPointLocal, localPos,
                    m_params);

            m_prevPointLocal = localPos;
            m_lineAnchorLocal = localPos;
            m_lineAnchorLayerId = m_activeLayerId;
            m_hasLineAnchor = true;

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
    if (ctx.paintIntoChannel != PaintChannel::None) { mouseReleaseChannel(event, docPos, ctx); return; }
    if (m_isPainting && ctx.document && !m_activeLayerId.isNull() && !m_workingImage.isNull()) {
        m_isPainting = false;
        Layer* layer = ctx.document->findLayer(m_activeLayerId);
        if (layer && layer->type() == LayerType::Image) {
            auto* img = static_cast<ImageLayer*>(layer);

            // A prévia é mantida fluida durante o traço; a máscara é aplicada
            // uma vez aqui para que inclusive imagens grandes não travem o PC.
            m_workingImage = constrainToPixelSelection(ctx, *img, m_originalImage, m_workingImage);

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

void PaintTool::mouseLeave(const ToolContext& ctx)
{
    m_hoverValid = false;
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
    double radius = std::max(2.0, (m_params.size * 0.5) * ctx.zoom);
    if (ctx.document && !m_activeLayerId.isNull()) {
        if (Layer* layer = ctx.document->findLayer(m_activeLayerId); layer)
            radius = layerBrushScreenRadius(ctx, *layer, m_params.size * 0.5);
    }

    if (ctx.brushTipCursor) {
        // Cursor com a forma real da ponta: miniatura da textura (com
        // rotação para o pincel Rotation) ou disco sólido na cor actual.
        const int diam = std::max(2, static_cast<int>(std::round(radius * 2.0)));
        const bool textured = (m_params.type == ImageProcessing::BrushType::Texture
                               || m_params.type == ImageProcessing::BrushType::PatternStamp
                               || m_params.type == ImageProcessing::BrushType::Rotation)
                              && !m_params.texture.isNull();
        if (textured) {
            const QImage thumb = m_params.texture.scaled(
                diam, diam, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            painter->save();
            painter->translate(devP);
            if (m_params.type == ImageProcessing::BrushType::Rotation)
                painter->rotate(m_params.rotation);
            QPainterPath clip;
            clip.addEllipse(QPointF(0, 0), radius, radius);
            painter->setClipPath(clip);
            painter->setOpacity(std::clamp(m_params.opacity * m_params.pressure, 0.0, 1.0));
            painter->drawImage(QPointF(-thumb.width() / 2.0, -thumb.height() / 2.0), thumb);
            painter->restore();
        } else {
            QColor c = m_params.color;
            c.setAlphaF(0.45 * std::clamp(m_params.opacity * m_params.pressure, 0.0, 1.0));
            painter->setPen(QPen(QColor(255, 255, 255, 200), 1.0));
            painter->setBrush(c);
            painter->drawEllipse(devP, radius, radius);
        }
        painter->restore();
        return;
    }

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
    m_hasLineAnchor = false;
    // Se estávamos a pintar numa máscara, o live-preview escreveu
    // img->alphaMask directamente (sem comando no histórico). Restaurar o
    // snapshot — senão trocar de ferramenta/Esc no meio do traço deixava a
    // máscara alterada e o Ctrl+Z não conseguia desfazer.
    if (m_isPainting && m_paintingMask && ctx.document && !m_activeLayerId.isNull()) {
        if (Layer* layer = ctx.document->findLayer(m_activeLayerId);
            layer && layer->type() == LayerType::Image) {
            auto* img = static_cast<ImageLayer*>(layer);
            img->alphaMask = m_originalMask;
            img->maskedRenderCache = QImage();
            img->maskedRenderSourceKey = 0;
            img->maskedRenderMaskKey = 0;
            ctx.document->touchLayer(img->id());
        }
    }
    if (m_isPainting && ctx.clearLayerPreview && !m_activeLayerId.isNull())
        ctx.clearLayerPreview();
    m_isPainting = false;
    m_paintingMask = false;
    m_workingImage = QImage();
    m_originalImage = QImage();
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

} // namespace cc
