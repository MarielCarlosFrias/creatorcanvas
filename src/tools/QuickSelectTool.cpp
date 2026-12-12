#include "QuickSelectTool.h"

#include <QMouseEvent>
#include <QPainter>
#include <new>

#include "ToolCommit.h"
#include "core/Document.h"
#include "core/commands/SelectionCommands.h"
#include "core/layers/Layer.h"
#include "core/selection/SelectionEngine.h"
#include "core/selection/SelectionOperations.h"
#include "localization/i18nservice.h"

namespace cc {

void QuickSelectTool::activate(const ToolContext& ctx)
{
    if (ctx.requestStatusMessage) {
        const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.quickSelectHelp")
                                     : QStringLiteral("Quick Selection: paint over the subject - the selection grows along its edges. Shift adds, Alt subtracts.");
        ctx.requestStatusMessage(msg);
    }
}

void QuickSelectTool::deactivate(const ToolContext& ctx)
{
    cancel(ctx);
}

ImageLayer* QuickSelectTool::resolveTarget(const ToolContext& ctx, const QPointF& docPos)
{
    Layer* layer = nullptr;
    if (!ctx.selectedLayerId.isNull())
        layer = ctx.document->findLayer(ctx.selectedLayerId);
    if (!layer || layer->type() != LayerType::Image)
        layer = topmostImageLayerAt(ctx, docPos);
    if (layer && layer->type() != LayerType::Image)
        layer = nullptr;
    return static_cast<ImageLayer*>(layer);
}

void QuickSelectTool::clearGesture()
{
    m_painting = false;
    m_accum = QImage();
    m_base = QImage();
    m_tint = QImage();
    m_tintDirty = true;
}

void QuickSelectTool::cancel(const ToolContext& ctx)
{
    clearGesture();
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void QuickSelectTool::mouseLeave(const ToolContext& ctx)
{
    m_hoverValid = false;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void QuickSelectTool::rebuildTint()
{
    if (m_accum.isNull()) {
        m_tint = QImage();
        m_tintDirty = false;
        return;
    }
    m_tint = QImage(m_accum.size(), QImage::Format_ARGB32_Premultiplied);
    m_tint.fill(Qt::transparent);
    for (int y = 0; y < m_accum.height(); ++y) {
        const uchar* mRow = m_accum.constScanLine(y);
        QRgb* tRow = reinterpret_cast<QRgb*>(m_tint.scanLine(y));
        for (int x = 0; x < m_accum.width(); ++x) {
            const int a = mRow[x] * 97 / 255;
            tRow[x] = qRgba(a, a * 40 / 255, a * 40 / 255, a);
        }
    }
    m_tintDirty = false;
}

void QuickSelectTool::stampAt(const QPointF& localPos, Qt::KeyboardModifiers mods)
{
    if (m_source.isNull() || m_accum.isNull())
        return;
    const int cx = qRound(localPos.x());
    const int cy = qRound(localPos.y());
    const int r = m_brushSize / 2;
    // Área de crescimento: redor do pincel (a varinha contiguous fica dentro).
    const int grow = m_brushSize;
    const QRect area(cx - r - grow, cy - r - grow,
                     (r + grow) * 2 + 1, (r + grow) * 2 + 1);
    const QRect clipped = area.intersected(m_source.rect());
    if (clipped.isEmpty() || !clipped.contains(cx, cy))
        return;

    QImage grown;
    try {
        grown = SelectionEngine::magicWand(m_source, clipped, cx, cy,
                                           static_cast<float>(m_tolerance),
                                           /*contiguous=*/true, /*antiAlias=*/false)
                    .convertToFormat(QImage::Format_Alpha8);
    } catch (const std::bad_alloc&) {
        return;
    } catch (...) {
        return;
    }

    // Modo efetivo: modificadores ao vivo vencem o modo fixado.
    int mode = m_combineMode;
    if (mods.testFlag(Qt::ShiftModifier) && mods.testFlag(Qt::AltModifier))
        mode = 2;
    else if (mods.testFlag(Qt::ShiftModifier))
        mode = 0; // add
    else if (mods.testFlag(Qt::AltModifier))
        mode = 1; // subtract

    const int w = m_accum.width();
    const int h = m_accum.height();
    const int x0 = std::max(0, cx - r);
    const int x1 = std::min(w - 1, cx + r);
    const int y0 = std::max(0, cy - r);
    const int y1 = std::min(h - 1, cy + r);
    const int gw = grown.width();
    const int ax = clipped.x();
    const int ay = clipped.y();
    for (int y = y0; y <= y1; ++y) {
        uchar* row = m_accum.scanLine(y);
        const uchar* growRow = (y - ay >= 0 && y - ay < grown.height())
                                   ? grown.constScanLine(y - ay) : nullptr;
        for (int x = x0; x <= x1; ++x) {
            const double d = std::hypot(x - cx, y - cy);
            if (d > r)
                continue;
            const int gv = growRow ? growRow[x - ax] : 0;
            if (mode == 2) { // intersect: fica com a sobreposição crescimento∩atual
                row[x] = static_cast<uchar>(std::min<int>(row[x], gv));
            } else if (mode == 1) { // subtract dentro do pincel
                if (gv > 0 && d <= r)
                    row[x] = 0;
            } else if (mode == 3) { // new: substitui dentro do pincel
                row[x] = static_cast<uchar>(gv);
            } else { // add
                row[x] = static_cast<uchar>(std::max<int>(row[x], gv));
            }
        }
    }
    if (mode == 2) {
        // Intersect também fora do pincel: fora da área crescida perde.
        for (int y = 0; y < h; ++y) {
            uchar* row = m_accum.scanLine(y);
            const uchar* growRow = (y - ay >= 0 && y - ay < grown.height())
                                       ? grown.constScanLine(y - ay) : nullptr;
            for (int x = 0; x < w; ++x) {
                if (x < x0 || x > x1 || y < y0 || y > y1) {
                    const int gv = (growRow && x - ax >= 0 && x - ax < gw) ? growRow[x - ax] : 0;
                    row[x] = static_cast<uchar>(std::min<int>(row[x], gv));
                }
            }
        }
    }
    m_tintDirty = true;
}

void QuickSelectTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!ctx.document || !event || event->button() != Qt::LeftButton)
        return;
    ImageLayer* img = resolveTarget(ctx, docPos);
    if (!img || !SelectionOperations::canEditPixels(*ctx.document, img->id())) {
        reportPixelsLocked(ctx);
        event->accept();
        return;
    }
    if (ctx.selectLayer && ctx.selectedLayerId != img->id())
        ctx.selectLayer(img->id());

    m_layerId = img->id();
    if (m_sourceAsset != img->assetId || m_source.isNull()) {
        m_source = ctx.document->assets().decodedImage(img->assetId);
        m_sourceAsset = img->assetId;
    }
    if (m_source.isNull())
        return;

    // Seleção inicial convertida para o espaço local da camada.
    QImage base = ctx.document->pixelSelection();
    if (!base.isNull() && base.size() != m_source.size()) {
        base = SelectionOperations::selectionMaskInLayerSpace(
            *ctx.document, *img, base, ctx.document->pixelSelectionSpace());
    } else if (!base.isNull()) {
        base = base.convertToFormat(QImage::Format_Alpha8);
    }
    if (base.isNull() || base.size() != m_source.size()) {
        base = QImage(m_source.size(), QImage::Format_Alpha8);
        base.fill(0); // QImage não inicializa os píxeis!
    }
    if (base.format() != QImage::Format_Alpha8)
        base = base.convertToFormat(QImage::Format_Alpha8);
    if (!base.isNull() && base.size() == m_source.size() && m_combineMode == 3)
        base.fill(0); // New: começa do zero
    // Cópia profunda: m_accum e base partilhariam o buffer (COW nem sempre
    // destaca em scanLine) e os carimbos mutariam m_base silenciosamente.
    m_accum = base.copy();
    m_base = base;

    m_lastLocal = documentToLayerPoint(*ctx.document, *img, docPos);
    m_hoverLocal = m_lastLocal;
    m_hoverValid = true;
    m_painting = true;
    stampAt(m_lastLocal, event->modifiers());
    if (ctx.requestUpdate)
        ctx.requestUpdate();
    event->accept();
}

void QuickSelectTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!ctx.document)
        return;
    ImageLayer* img = resolveTarget(ctx, docPos);
    if (!img)
        return;
    const QPointF local = documentToLayerPoint(*ctx.document, *img, docPos);
    m_hoverLocal = local;
    m_hoverValid = true;
    if (!m_painting || m_layerId != img->id()) {
        if (ctx.requestUpdate)
            ctx.requestUpdate();
        return;
    }
    const Qt::KeyboardModifiers mods = event ? event->modifiers() : Qt::NoModifier;
    const double dist = QLineF(m_lastLocal, local).length();
    const double step = std::max(2.0, m_brushSize * 0.5);
    const int stamps = std::max(1, static_cast<int>(std::ceil(dist / step)));
    for (int i = 1; i <= stamps; ++i) {
        const double t = static_cast<double>(i) / stamps;
        stampAt(m_lastLocal + (local - m_lastLocal) * t, mods);
    }
    m_lastLocal = local;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void QuickSelectTool::mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    Q_UNUSED(docPos);
    if (!m_painting || !ctx.document)
        return;
    m_painting = false;
    if (m_feather > 0 && !m_accum.isNull())
        m_accum = SelectionEngine::feather(m_accum, static_cast<float>(m_feather));
    if (!m_accum.isNull() && m_accum != m_base) {
        executeSetPixelSelection(*ctx.document, ctx.history, m_accum,
                                 QStringLiteral("selection.quickSelect"),
                                 SelectionSpace::Layer);
    }
    clearGesture();
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void QuickSelectTool::drawOverlay(QPainter* painter, const ToolContext& ctx)
{
    if (!painter || !ctx.document)
        return;
    if (m_tintDirty)
        rebuildTint();
    if (!m_tint.isNull() && !m_layerId.isNull()) {
        if (Layer* layer = ctx.document->findLayer(m_layerId)) {
            const QTransform m = layerToDocumentTransform(*ctx.document, *layer) * ctx.docToDevice;
            painter->save();
            painter->setTransform(m);
            painter->drawImage(0, 0, m_tint);
            painter->restore();
        }
    }
    if (!m_hoverValid || m_layerId.isNull())
        return;
    Layer* layer = ctx.document->findLayer(m_layerId);
    if (!layer)
        return;
    const QTransform m = layerToDocumentTransform(*ctx.document, *layer) * ctx.docToDevice;
    const QPointF devP = m.map(m_hoverLocal);
    const double radius = layerBrushScreenRadius(ctx, *layer, m_brushSize * 0.5);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(QPen(QColor(255, 255, 255, 220), 1.5, Qt::DashLine));
    painter->setBrush(QColor(255, 255, 255, 25));
    painter->drawEllipse(devP, radius, radius);
    painter->restore();
}

} // namespace cc
