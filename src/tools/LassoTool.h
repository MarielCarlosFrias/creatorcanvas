#pragma once

#include "CanvasTool.h"
#include <QPolygonF>

namespace cc {

/// Lasso selection: Freehand (drag) + Polygonal (click vertices; click near
/// first / Enter / double-click to close; Esc cancels). Renders an
/// anti-aliased polygon into a Document-space pixel selection with optional
/// feather. Shift=add, Alt=subtract, Shift+Alt=intersect.
class LassoTool final : public ICanvasTool
{
public:
    LassoTool() = default;
    ~LassoTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::Lasso; }

    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void keyPress(QKeyEvent* event, const ToolContext& ctx) override;
    void drawOverlay(QPainter* painter, const ToolContext& ctx) override;
    void cancel(const ToolContext& ctx) override;

    void setPolygonal(bool polygonal) { m_polygonal = polygonal; }
    bool isPolygonal() const { return m_polygonal; }
    void setFeather(int feather) { m_feather = qBound(0, feather, 50); }
    int feather() const { return m_feather; }

private:
    void commit(const Qt::KeyboardModifiers mods, const ToolContext& ctx);

    bool m_polygonal = false;
    bool m_dragging = false;      // freehand dragging in progress
    int m_feather = 0;
    QPolygonF m_points;           // document-space vertices
    QPointF m_currentDoc;         // live pointer (overlay rubber band)
    bool m_hoverValid = false;
};

} // namespace cc
