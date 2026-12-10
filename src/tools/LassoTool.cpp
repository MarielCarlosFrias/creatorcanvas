#include "LassoTool.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

#include "localization/i18nservice.h"
#include "core/image/ImageProcessing.h"
#include "core/history/DocumentCommands.h"
#include "core/selection/SelectionEngine.h"
#include "core/selection/SelectionOperations.h"
#include "core/layers/Layer.h"

namespace cc {

namespace {
constexpr double kCloseRadiusPx = 8.0;
}

void LassoTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!ctx.document)
        return;
    if (event && event->button() != Qt::LeftButton)
        return;
    m_currentDoc = docPos;
    m_hoverValid = true;

    if (!m_polygonal) {
        // Freehand: drag accumulates vertices; release commits.
        m_points.clear();
        m_points << docPos;
        m_dragging = true;
        if (ctx.requestUpdate) ctx.requestUpdate();
        event->accept();
        return;
    }

    // Polygonal: click adds vertex; click near first closes.
    if (!m_points.isEmpty()
        && (m_points.first() - docPos).manhattanLength() < kCloseRadiusPx) {
        commit(event ? event->modifiers() : Qt::NoModifier, ctx);
        event->accept();
        return;
    }
    m_points << docPos;
    if (ctx.requestUpdate) ctx.requestUpdate();
    event->accept();
}

void LassoTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    m_currentDoc = docPos;
    m_hoverValid = true;
    if (!m_polygonal && m_dragging)
        m_points << docPos;
    if (ctx.requestUpdate) ctx.requestUpdate();
}

void LassoTool::mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(docPos);
    if (m_polygonal)
        return; // waits for Enter / click-near-first
    if (!m_dragging)
        return;
    m_dragging = false;
    commit(event ? event->modifiers() : Qt::NoModifier, ctx);
}

void LassoTool::keyPress(QKeyEvent* event, const ToolContext& ctx)
{
    if (!event) return;
    if (event->key() == Qt::Key_Escape) {
        cancel(ctx);
        event->accept();
        return;
    }
    if (m_polygonal && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
        commit(event->modifiers(), ctx);
        event->accept();
    }
}

void LassoTool::commit(Qt::KeyboardModifiers mods, const ToolContext& ctx)
{
    if (!ctx.document)
        return;
    const bool adding = mods.testFlag(Qt::ShiftModifier);
    const bool subtracting = mods.testFlag(Qt::AltModifier);

    // Build closed polygon. Need at least 3 vertices + non-trivial area.
    QPolygonF polygon = m_points;
    if (polygon.size() < 3) { m_points.clear(); m_dragging=false; if (ctx.requestUpdate) ctx.requestUpdate(); return; }
    if (!m_polygonal && polygon.size() > 2) {
        // freehand accumulated; keep as-is
    }
    // Close ring if not already.
    if (polygon.first() != polygon.last())
        polygon << polygon.first();

    const int docW = ctx.document->width();
    const int docH = ctx.document->height();
    const QSize docSize(docW, docH);
    if (docW < 1 || docH < 1) { m_points.clear(); return; }

    // Convert QPolygonF -> vector<QPointF> (drop duplicated closing point;
    // SelectionEngine::polygon closes itself).
    std::vector<QPointF> pts;
    pts.reserve(static_cast<std::size_t>(polygon.size()));
    for (const QPointF& p : polygon)
        pts.push_back(p);
    if (!pts.empty() && pts.front() == pts.back())
        pts.pop_back();
    if (pts.size() < 3) { m_points.clear(); if (ctx.requestUpdate) ctx.requestUpdate(); return; }

    QImage incomingDoc = SelectionEngine::polygon(pts, QRect(0, 0, docW, docH), /*antiAlias=*/true);
    if (!incomingDoc.isNull())
        incomingDoc = incomingDoc.convertToFormat(QImage::Format_Alpha8);
    if (!incomingDoc.isNull() && incomingDoc.size() != docSize)
        incomingDoc = QImage(); // safety
    if (!incomingDoc.isNull() && m_feather > 0)
        incomingDoc = SelectionEngine::feather(incomingDoc, static_cast<float>(m_feather));

    if (incomingDoc.isNull()) { m_points.clear(); if (ctx.requestUpdate) ctx.requestUpdate(); return; }

    if (adding || subtracting) {
        const QImage current = ctx.document->pixelSelection();
        QImage currentDoc;
        if (!current.isNull()) {
            if (ctx.document->pixelSelectionSpace() == SelectionSpace::Document) {
                currentDoc = current;
            } else {
                Layer* layer = ctx.selectedLayerId.isNull() ? nullptr : ctx.document->findLayer(ctx.selectedLayerId);
                if (layer && layer->type() == LayerType::Image) {
                    currentDoc = SelectionOperations::maskInDocumentSpace(
                        *ctx.document, *static_cast<ImageLayer*>(layer), current, SelectionSpace::Layer);
                }
            }
        }
        QImage combined;
        if (current.isNull()) {
            combined = incomingDoc;
        } else if (!currentDoc.isNull() && currentDoc.size() == docSize) {
            if (adding && subtracting) {
                combined = SelectionEngine::combine(currentDoc, incomingDoc, QRect(0, 0, docW, docH), SelectionMode::Intersect);
            } else if (subtracting) {
                combined = ImageProcessing::combineSelections(currentDoc, incomingDoc, true);
            } else {
                combined = ImageProcessing::combineSelections(currentDoc, incomingDoc, false);
            }
        } else {
            combined = incomingDoc; // can't map current; replace
        }
        executeSetPixelSelection(*ctx.document, ctx.history, combined,
                                 QStringLiteral("selection.lasso"), SelectionSpace::Document);
    } else {
        executeSetPixelSelection(*ctx.document, ctx.history, incomingDoc,
                                 QStringLiteral("selection.lasso"), SelectionSpace::Document);
    }

    m_points.clear();
    m_dragging = false;
    if (ctx.requestStatusMessage) {
        ctx.requestStatusMessage(
            ctx.i18n ? ctx.i18n->t("editor", "canvas.status.marqueeDone")
                     : QStringLiteral("Selection created."));
    }
    if (ctx.requestUpdate) ctx.requestUpdate();
}

void LassoTool::cancel(const ToolContext& ctx)
{
    m_points.clear();
    m_dragging = false;
    if (ctx.requestUpdate) ctx.requestUpdate();
}

void LassoTool::drawOverlay(QPainter* painter, const ToolContext& ctx)
{
    if (m_points.isEmpty() || !painter) return;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    // transform doc->device
    QTransform toDevice = ctx.docToDevice;
    painter->setPen(QPen(QColor(255,255,255,220), 1.0, Qt::SolidLine));
    painter->setBrush(Qt::NoBrush);
    QPolygonF devicePoly;
    for (const QPointF& p : m_points) devicePoly << toDevice.map(p);
    painter->drawPolyline(devicePoly);
    if (m_hoverValid) {
        const QPointF hover = toDevice.map(m_currentDoc);
        if (!m_points.isEmpty()) painter->drawLine(devicePoly.last(), hover);  // rubber band
        // inner contrast
        painter->setPen(QPen(QColor(0,0,0,120),1.0,Qt::DotLine));
        painter->drawPolyline(devicePoly);
    }
    // mark first point + close proximity
    if (m_polygonal && !m_points.isEmpty()) {
        const QPointF firstDev = toDevice.map(m_points.first());
        painter->setPen(QPen(QColor(255,255,255,200),1.0));
        painter->drawEllipse(firstDev, 3.0, 3.0);
    }
    painter->restore();
}

} // namespace cc
