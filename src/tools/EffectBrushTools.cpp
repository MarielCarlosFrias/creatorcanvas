#include "EffectBrushTools.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <cmath>

#include "ToolCommit.h"
#include "core/Document.h"
#include "core/layers/Layer.h"
#include "core/selection/SelectionOperations.h"
#include "localization/i18nservice.h"

namespace cc {

namespace {

ImageLayer* resolveImageTarget(const ToolContext& ctx, const QPointF& docPos)
{
    Layer* layer = nullptr;
    if (!ctx.selectedLayerId.isNull())
        layer = ctx.document->findLayer(ctx.selectedLayerId);
    if (!layer || layer->type() != LayerType::Image) {
        layer = topmostImageLayerAt(ctx, docPos);
        if (layer && ctx.selectLayer && ctx.selectedLayerId != layer->id())
            ctx.selectLayer(layer->id());
    }
    return (layer && layer->type() == LayerType::Image)
               ? static_cast<ImageLayer*>(layer) : nullptr;
}

} // namespace

// --- History Brush ---

void HistoryBrushTool::activate(const ToolContext& ctx)
{
    if (ctx.requestStatusMessage) {
        const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.historyBrushHelp")
                                     : QStringLiteral("History Brush: paint from a previous state (choose it in the options above).");
        ctx.requestStatusMessage(msg);
    }
}

void HistoryBrushTool::deactivate(const ToolContext& ctx)
{
    cancel(ctx);
}

bool HistoryBrushTool::loadSource(const ToolContext& ctx)
{
    if (m_snapshotIndex < 0 || m_snapshotIndex >= m_snapshots.size())
        return false;
    const LayerId assetId = m_snapshots.at(m_snapshotIndex);
    if (m_sourceAsset == assetId && !m_sourceBitmap.isNull())
        return true;
    m_sourceBitmap = ctx.document->assets().decodedImage(assetId);
    m_sourceAsset = assetId;
    return !m_sourceBitmap.isNull();
}

void HistoryBrushTool::stampSegment(const QPointF& prevLocal, const QPointF& curLocal)
{
    if (m_workingImage.isNull() || m_sourceBitmap.isNull())
        return;
    QPainter painter(&m_workingImage);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setOpacity(m_opacity);
    const double dist = QLineF(prevLocal, curLocal).length();
    const double spacing = std::max(1.0, m_size * 0.35);
    const int stamps = std::max(1, static_cast<int>(std::ceil(dist / spacing)));
    const qreal r = m_size / 2.0;
    for (int i = 0; i <= stamps; ++i) {
        const double t = stamps > 0 ? static_cast<double>(i) / stamps : 0.0;
        const QPointF pt = prevLocal + (curLocal - prevLocal) * t;
        QPainterPath clip;
        clip.addEllipse(pt, r, r);
        painter.save();
        painter.setClipPath(clip);
        // Fonte alinhada ao bitmap da camada (mesmo espaço local).
        painter.drawImage(QRectF(QPointF(0, 0), m_workingImage.size()), m_sourceBitmap);
        painter.restore();
    }
}

void HistoryBrushTool::clearGesture()
{
    m_isPainting = false;
    m_workingImage = QImage();
    m_originalImage = QImage();
}

void HistoryBrushTool::cancel(const ToolContext& ctx)
{
    m_hasLineAnchor = false;
    if (m_isPainting && ctx.clearLayerPreview)
        ctx.clearLayerPreview();
    clearGesture();
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void HistoryBrushTool::mouseLeave(const ToolContext& ctx)
{
    m_hoverValid = false;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void HistoryBrushTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!ctx.document || !event || event->button() != Qt::LeftButton)
        return;
    ImageLayer* img = resolveTarget(ctx, docPos);
    if (!img || !SelectionOperations::canEditPixels(*ctx.document, img->id())) {
        reportPixelsLocked(ctx);
        event->accept();
        return;
    }
    if (!loadSource(ctx)) {
        if (ctx.requestStatusMessage) {
            const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.historyBrushNoSnapshot")
                                         : QStringLiteral("No history snapshot yet - make an edit first, then paint it back.");
            ctx.requestStatusMessage(msg);
        }
        event->accept();
        return;
    }
    m_layerId = img->id();
    m_origAssetId = img->assetId;
    m_origWidth = img->naturalWidth;
    m_origHeight = img->naturalHeight;
    m_origTransform = img->transform;
    const QImage pixels = ctx.document->assets().decodedImage(img->assetId);
    if (pixels.isNull())
        return;
    m_workingImage = pixels.copy().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    m_originalImage = pixels.copy();
    const QPointF localPos = documentToLayerPoint(*ctx.document, *img, docPos);
    const bool shiftLine = event->modifiers().testFlag(Qt::ShiftModifier)
        && m_hasLineAnchor && m_lineAnchorLayerId == img->id();
    const QPointF startLocal = shiftLine ? m_lineAnchorLocal : localPos;
    m_prevLocal = localPos;
    m_lineAnchorLocal = localPos;
    m_lineAnchorLayerId = img->id();
    m_hasLineAnchor = true;
    m_hoverLocal = m_prevLocal;
    m_hoverValid = true;
    m_isPainting = true;
    stampSegment(startLocal, localPos);
    if (ctx.setLayerPreview)
        ctx.setLayerPreview(m_layerId, m_workingImage);
    if (ctx.requestUpdate)
        ctx.requestUpdate();
    event->accept();
}

void HistoryBrushTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    if (!ctx.document)
        return;
    ImageLayer* img = resolveTarget(ctx, docPos);
    if (!img)
        return;
    const QPointF local = documentToLayerPoint(*ctx.document, *img, docPos);
    m_hoverLocal = local;
    m_hoverValid = true;
    if (m_isPainting && m_layerId == img->id()) {
        stampSegment(m_prevLocal, local);
        m_prevLocal = local;
        m_lineAnchorLocal = local;
        m_lineAnchorLayerId = m_layerId;
        m_hasLineAnchor = true;
        if (ctx.setLayerPreview)
            ctx.setLayerPreview(m_layerId, m_workingImage);
    }
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void HistoryBrushTool::mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    Q_UNUSED(docPos);
    if (!m_isPainting || !ctx.document)
        return;
    m_isPainting = false;
    if (!m_workingImage.isNull() && m_workingImage != m_originalImage) {
        const QString cmdName = ctx.i18n ? ctx.i18n->t("editor", "canvas.command.historyBrush")
                                         : QStringLiteral("History Brush");
        commitImageBitmap(ctx, m_layerId, m_origAssetId, m_origWidth, m_origHeight,
                          m_origTransform, m_workingImage, cmdName);
    } else if (ctx.clearLayerPreview) {
        ctx.clearLayerPreview();
    }
    clearGesture();
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void HistoryBrushTool::drawOverlay(QPainter* painter, const ToolContext& ctx)
{
    if (!m_hoverValid || !ctx.document || !painter || m_layerId.isNull())
        return;
    Layer* layer = ctx.document->findLayer(m_layerId);
    if (!layer)
        return;
    const QTransform m = layerToDocumentTransform(*ctx.document, *layer) * ctx.docToDevice;
    const QPointF devP = m.map(m_hoverLocal);
    const double radius = layerBrushScreenRadius(ctx, *layer, m_size * 0.5);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(QPen(QColor(255, 255, 255, 220), 1.5, Qt::DashLine));
    painter->setBrush(QColor(255, 255, 255, 25));
    painter->drawEllipse(devP, radius, radius);
    painter->restore();
}

ImageLayer* HistoryBrushTool::resolveTarget(const ToolContext& ctx, const QPointF& docPos)
{
    return resolveImageTarget(ctx, docPos);
}

// --- Liquify ---

void LiquifyTool::activate(const ToolContext& ctx)
{
    if (ctx.requestStatusMessage) {
        const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.liquifyHelp")
                                     : QStringLiteral("Liquify: drag to push pixels; choose the warp mode above.");
        ctx.requestStatusMessage(msg);
    }
}

void LiquifyTool::deactivate(const ToolContext& ctx)
{
    cancel(ctx);
}

void LiquifyTool::clearGesture()
{
    m_isPainting = false;
    m_workingImage = QImage();
    m_originalImage = QImage();
}

void LiquifyTool::cancel(const ToolContext& ctx)
{
    m_hasLineAnchor = false;
    if (m_isPainting && ctx.clearLayerPreview)
        ctx.clearLayerPreview();
    clearGesture();
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void LiquifyTool::mouseLeave(const ToolContext& ctx)
{
    m_hoverValid = false;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void LiquifyTool::warpStamp(const QPointF& centerLocal, const QPointF& dir)
{
    if (m_workingImage.isNull())
        return;
    const int r = std::max(2, m_size / 2);
    const int cx = qRound(centerLocal.x());
    const int cy = qRound(centerLocal.y());
    const QRect bbox(cx - r, cy - r, r * 2 + 1, r * 2 + 1);
    const QRect clipped = bbox.intersected(m_workingImage.rect());
    if (clipped.isEmpty())
        return;
    // Amostrar do sub-rectângulo pré-carimbo (evita feedback dentro do carimbo).
    const QImage sub = m_workingImage.copy(clipped);
    auto sampleBilinear = [&sub](double sx, double sy) -> QRgb {
        sx = std::clamp(sx, 0.0, sub.width() - 1.0);
        sy = std::clamp(sy, 0.0, sub.height() - 1.0);
        const int x0 = static_cast<int>(std::floor(sx));
        const int y0 = static_cast<int>(std::floor(sy));
        const int x1 = std::min(x0 + 1, sub.width() - 1);
        const int y1 = std::min(y0 + 1, sub.height() - 1);
        const double fx = sx - x0;
        const double fy = sy - y0;
        auto grid = [&sub](int gx, int gy) -> QRgb {
            return reinterpret_cast<const QRgb*>(sub.constScanLine(gy))[gx];
        };
        const QRgb p00 = grid(x0, y0), p10 = grid(x1, y0);
        const QRgb p01 = grid(x0, y1), p11 = grid(x1, y1);
        auto mixCh = [](int a, int b, int c, int d, double fx, double fy) {
            const double top = a + (b - a) * fx;
            const double bot = c + (d - c) * fx;
            return qRound(top + (bot - top) * fy);
        };
        return qRgba(mixCh(qRed(p00), qRed(p10), qRed(p01), qRed(p11), fx, fy),
                     mixCh(qGreen(p00), qGreen(p10), qGreen(p01), qGreen(p11), fx, fy),
                     mixCh(qBlue(p00), qBlue(p10), qBlue(p01), qBlue(p11), fx, fy),
                     mixCh(qAlpha(p00), qAlpha(p10), qAlpha(p01), qAlpha(p11), fx, fy));
    };

    const double strength = m_strength;
    for (int y = clipped.y(); y <= clipped.bottom(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(m_workingImage.scanLine(y));
        for (int x = clipped.x(); x <= clipped.right(); ++x) {
            const double dx = x - centerLocal.x();
            const double dy = y - centerLocal.y();
            const double d = std::hypot(dx, dy);
            if (d > r)
                continue;
            const double falloff = 0.5 * (1.0 + std::cos(M_PI * d / r));
            double sx = x;
            double sy = y;
            switch (m_mode) {
            case 1: // Twirl CW
            case 2: { // Twirl CCW
                const double sign = m_mode == 1 ? 1.0 : -1.0;
                const double ang = -sign * strength * falloff * (M_PI / 2.0);
                const double c = std::cos(ang);
                const double s = std::sin(ang);
                sx = centerLocal.x() + dx * c - dy * s;
                sy = centerLocal.y() + dx * s + dy * c;
                break;
            }
            case 3: { // Pucker (comprime para o centro)
                const double f = 1.0 + strength * falloff * 0.6;
                sx = centerLocal.x() + dx * f;
                sy = centerLocal.y() + dy * f;
                break;
            }
            case 4: { // Bloat (expande a partir do centro)
                const double f = std::max(0.05, 1.0 - strength * falloff * 0.6);
                sx = centerLocal.x() + dx * f;
                sy = centerLocal.y() + dy * f;
                break;
            }
            case 0:
            default: { // Forward Warp
                const double mag = strength * r * 0.5 * falloff;
                sx = x - dir.x() * mag;
                sy = y - dir.y() * mag;
                break;
            }
            }
            row[x] = sampleBilinear(sx - clipped.x(), sy - clipped.y());
        }
    }
}

void LiquifyTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!ctx.document || !event || event->button() != Qt::LeftButton)
        return;
    ImageLayer* img = resolveTarget(ctx, docPos);
    if (!img || !SelectionOperations::canEditPixels(*ctx.document, img->id())) {
        reportPixelsLocked(ctx);
        event->accept();
        return;
    }
    m_layerId = img->id();
    m_origAssetId = img->assetId;
    m_origWidth = img->naturalWidth;
    m_origHeight = img->naturalHeight;
    m_origTransform = img->transform;
    const QImage pixels = ctx.document->assets().decodedImage(img->assetId);
    if (pixels.isNull())
        return;
    m_workingImage = pixels.copy().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    m_originalImage = pixels.copy();
    const QPointF localPos = documentToLayerPoint(*ctx.document, *img, docPos);
    const bool shiftLine = event->modifiers().testFlag(Qt::ShiftModifier)
        && m_hasLineAnchor && m_lineAnchorLayerId == img->id();
    const QPointF startLocal = shiftLine ? m_lineAnchorLocal : localPos;
    m_prevLocal = localPos;
    m_lineAnchorLocal = localPos;
    m_lineAnchorLayerId = img->id();
    m_hasLineAnchor = true;
    m_hoverLocal = m_prevLocal;
    m_hoverValid = true;
    m_isPainting = true;
    if (shiftLine) {
        // Deforma ao longo do segmento âncora->clique (como um arrasto rápido).
        const double dist = QLineF(startLocal, localPos).length();
        const double spacing = std::max(2.0, m_size * 0.25);
        const int stamps = std::max(1, static_cast<int>(std::ceil(dist / spacing)));
        const QPointF segDir = dist > 0.0 ? (localPos - startLocal) / dist : QPointF(0, 0);
        for (int i = 1; i <= stamps; ++i) {
            const double t = static_cast<double>(i) / stamps;
            warpStamp(startLocal + (localPos - startLocal) * t, segDir);
        }
    } else if (m_mode != 0) {
        warpStamp(m_prevLocal, QPointF(0, 0));
    }
    if (ctx.setLayerPreview)
        ctx.setLayerPreview(m_layerId, m_workingImage);
    if (ctx.requestUpdate)
        ctx.requestUpdate();
    event->accept();
}

void LiquifyTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    if (!ctx.document)
        return;
    ImageLayer* img = resolveTarget(ctx, docPos);
    if (!img)
        return;
    const QPointF local = documentToLayerPoint(*ctx.document, *img, docPos);
    m_hoverLocal = local;
    m_hoverValid = true;
    if (m_isPainting && m_layerId == img->id()) {
        const double dist = QLineF(m_prevLocal, local).length();
        const double spacing = std::max(2.0, m_size * 0.25);
        const int stamps = std::max(1, static_cast<int>(std::ceil(dist / spacing)));
        const QPointF segDir = dist > 0.0 ? (local - m_prevLocal) / dist : QPointF(0, 0);
        for (int i = 1; i <= stamps; ++i) {
            const double t = static_cast<double>(i) / stamps;
            warpStamp(m_prevLocal + (local - m_prevLocal) * t, segDir);
        }
        m_prevLocal = local;
        m_lineAnchorLocal = local;
        m_lineAnchorLayerId = m_layerId;
        m_hasLineAnchor = true;
        if (ctx.setLayerPreview)
            ctx.setLayerPreview(m_layerId, m_workingImage);
    }
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void LiquifyTool::mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    Q_UNUSED(docPos);
    if (!m_isPainting || !ctx.document)
        return;
    m_isPainting = false;
    if (!m_workingImage.isNull() && m_workingImage != m_originalImage) {
        const QString cmdName = ctx.i18n ? ctx.i18n->t("editor", "canvas.command.liquify")
                                         : QStringLiteral("Liquify");
        commitImageBitmap(ctx, m_layerId, m_origAssetId, m_origWidth, m_origHeight,
                          m_origTransform, m_workingImage, cmdName);
    } else if (ctx.clearLayerPreview) {
        ctx.clearLayerPreview();
    }
    clearGesture();
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void LiquifyTool::drawOverlay(QPainter* painter, const ToolContext& ctx)
{
    if (!m_hoverValid || !ctx.document || !painter || m_layerId.isNull())
        return;
    Layer* layer = ctx.document->findLayer(m_layerId);
    if (!layer)
        return;
    const QTransform m = layerToDocumentTransform(*ctx.document, *layer) * ctx.docToDevice;
    const QPointF devP = m.map(m_hoverLocal);
    const double radius = layerBrushScreenRadius(ctx, *layer, m_size * 0.5);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(QPen(QColor(255, 255, 255, 220), 1.5, Qt::DashLine));
    painter->setBrush(QColor(255, 255, 255, 25));
    painter->drawEllipse(devP, radius, radius);
    painter->restore();
}

ImageLayer* LiquifyTool::resolveTarget(const ToolContext& ctx, const QPointF& docPos)
{
    return resolveImageTarget(ctx, docPos);
}

} // namespace cc
