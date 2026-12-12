#include "ViewTools.h"

#include <QMouseEvent>
#include <QPainter>

#include <algorithm>
#include <cmath>

#include "localization/i18nservice.h"

namespace cc {

// --- Hand ---

void HandTool::activate(const ToolContext& ctx)
{
    if (ctx.requestStatusMessage) {
        const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.handHelp")
                                     : QStringLiteral("Hand: drag to pan the view. Space+drag works with any tool.");
        ctx.requestStatusMessage(msg);
    }
}

void HandTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(docPos);
    if (!event || event->button() != Qt::LeftButton)
        return;
    m_panning = true;
    m_lastWidgetPos = event->pos();
    event->accept();
}

void HandTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(docPos);
    if (!m_panning || !event)
        return;
    const QPoint delta = event->pos() - m_lastWidgetPos;
    m_lastWidgetPos = event->pos();
    if (ctx.panByWidget)
        ctx.panByWidget(QPointF(delta));
    event->accept();
}

void HandTool::mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    Q_UNUSED(docPos);
    Q_UNUSED(ctx);
    m_panning = false;
}

void HandTool::cancel(const ToolContext& ctx)
{
    Q_UNUSED(ctx);
    m_panning = false;
}

// --- Zoom ---

void ZoomTool::activate(const ToolContext& ctx)
{
    if (ctx.requestStatusMessage) {
        const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.zoomHelp")
                                     : QStringLiteral("Zoom: click to zoom in, Alt+click to zoom out, drag a rectangle to fit it.");
        ctx.requestStatusMessage(msg);
    }
}

void ZoomTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(docPos);
    if (!event || event->button() != Qt::LeftButton)
        return;
    m_dragging = true;
    m_startWidgetPos = event->pos();
    m_currentWidgetPos = event->pos();
    if (ctx.requestUpdate)
        ctx.requestUpdate();
    event->accept();
}

void ZoomTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(docPos);
    if (!m_dragging || !event)
        return;
    m_currentWidgetPos = event->pos();
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void ZoomTool::mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(docPos);
    if (!m_dragging || !event)
        return;
    m_dragging = false;
    const QRectF dragRect(m_startWidgetPos, m_currentWidgetPos);
    const bool zoomOut = event->modifiers().testFlag(Qt::AltModifier);
    if (dragRect.width() >= 4 && dragRect.height() >= 4 && !zoomOut) {
        if (ctx.zoomToDocRect)
            ctx.zoomToDocRect(ctx.deviceToDoc.mapRect(dragRect.normalized()));
    } else if (ctx.zoomAtWidget) {
        if (zoomOut) {
            // Alt+arrasto: quanto maior o rect, mais afasta (1.2x a 4x).
            const double diag = std::hypot(dragRect.width(), dragRect.height());
            const double factor = std::clamp(diag / 60.0, 1.2, 4.0);
            ctx.zoomAtWidget(QPointF(m_startWidgetPos), 1.0 / factor);
        } else {
            ctx.zoomAtWidget(QPointF(m_startWidgetPos), 1.5);
        }
    }
    if (ctx.requestUpdate)
        ctx.requestUpdate();
    event->accept();
}

void ZoomTool::drawOverlay(QPainter* painter, const ToolContext& ctx)
{
    Q_UNUSED(ctx);
    if (!m_dragging || !painter)
        return;
    const QRect rect(m_startWidgetPos, m_currentWidgetPos);
    if (rect.width() < 2 || rect.height() < 2)
        return;
    painter->save();
    painter->setPen(QPen(QColor(255, 255, 255, 220), 1.0, Qt::DashLine));
    painter->setBrush(QColor(255, 255, 255, 25));
    painter->drawRect(rect.normalized());
    painter->restore();
}

void ZoomTool::mouseLeave(const ToolContext& ctx)
{
    m_dragging = false;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void ZoomTool::cancel(const ToolContext& ctx)
{
    m_dragging = false;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

} // namespace cc
