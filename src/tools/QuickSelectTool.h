#pragma once

#include "CanvasTool.h"
#include <QImage>
#include <QPoint>
#include <QPointF>

namespace cc {

/// Quick Selection: painting with a brush grows an edge-aware selection
/// (like Photoshop's Quick Selection tool). Each stamp runs the magic-wand
/// engine inside the brush area and unions/subtracts the result into the
/// accumulated layer-space selection, committed as ONE undo step on release.
/// Combine mode: 0 = Add (Photoshop default), 1 = Subtract, 2 = Intersect,
/// 3 = New; Shift/Alt/Shift+Alt at gesture time override the latched mode.
class QuickSelectTool final : public ICanvasTool
{
public:
    QuickSelectTool() = default;
    ~QuickSelectTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::QuickSelection; }

    void activate(const ToolContext& ctx) override;
    void deactivate(const ToolContext& ctx) override;
    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void drawOverlay(QPainter* painter, const ToolContext& ctx) override;
    void mouseLeave(const ToolContext& ctx) override;
    void cancel(const ToolContext& ctx) override;

    void setTolerance(int tol) { m_tolerance = qBound(0, tol, 255); }
    int tolerance() const { return m_tolerance; }
    void setBrushSize(int size) { m_brushSize = qBound(2, size, 300); }
    int brushSize() const { return m_brushSize; }
    void setCombineMode(int mode) { m_combineMode = qBound(0, mode, 3); }
    void setFeather(int feather) { m_feather = qBound(0, feather, 100); }
    int feather() const { return m_feather; }
    int combineMode() const { return m_combineMode; }

private:
    ImageLayer* resolveTarget(const ToolContext& ctx, const QPointF& docPos);
    void stampAt(const QPointF& localPos, Qt::KeyboardModifiers mods);
    void rebuildTint();
    void clearGesture();

    int m_tolerance = 32;
    int m_brushSize = 24;
    int m_combineMode = 0; // 0 add, 1 subtract, 2 intersect, 3 new
    int m_feather = 0;

    bool m_painting = false;
    bool m_hoverValid = false;
    QPointF m_hoverLocal;
    QPointF m_lastLocal;
    LayerId m_layerId;
    QImage m_source;      // decoded bitmap (cached per asset)
    LayerId m_sourceAsset;
    QImage m_accum;       // accumulated selection, layer space Alpha8
    QImage m_base;        // selection at gesture start (cancel/change check)
    QImage m_tint;        // red tint of m_accum for drawOverlay
    bool m_tintDirty = true;
};

} // namespace cc
