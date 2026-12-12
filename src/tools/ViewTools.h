#pragma once

#include "CanvasTool.h"
#include <QPoint>
#include <QPointF>

namespace cc {

/// Hand: drag pans the viewport (same gesture as Space+drag, discoverable
/// as a tool). Alt+drag is the OS window-move gesture on some platforms,
/// so no modifiers are claimed here.
class HandTool final : public ICanvasTool
{
public:
    HandTool() = default;
    ~HandTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::Hand; }

    void activate(const ToolContext& ctx) override;
    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void cancel(const ToolContext& ctx) override;

private:
    bool m_panning = false;
    QPoint m_lastWidgetPos;
};

/// Zoom: click zooms in at the point (Alt+click zooms out); drag a rubber
/// band to fit that rectangle in the viewport.
class ZoomTool final : public ICanvasTool
{
public:
    ZoomTool() = default;
    ~ZoomTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::Zoom; }

    void activate(const ToolContext& ctx) override;
    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void drawOverlay(QPainter* painter, const ToolContext& ctx) override;
    void mouseLeave(const ToolContext& ctx) override;
    void cancel(const ToolContext& ctx) override;

private:
    bool m_dragging = false;
    QPoint m_startWidgetPos;
    QPoint m_currentWidgetPos;
};

} // namespace cc
