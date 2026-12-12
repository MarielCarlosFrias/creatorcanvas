#pragma once

#include "CanvasTool.h"
#include <QPointF>
#include <QRectF>

namespace cc {

/// Frame tool: drag creates an empty Frame layer sized to the drag;
/// click inside an existing frame to fill it with a chosen image.
class FrameTool final : public ICanvasTool
{
public:
    FrameTool() = default;
    ~FrameTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::Frame; }

    void activate(const ToolContext& ctx) override;
    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void drawOverlay(QPainter* painter, const ToolContext& ctx) override;
    void mouseLeave(const ToolContext& ctx) override;
    void keyPress(QKeyEvent* event, const ToolContext& ctx) override;
    void cancel(const ToolContext& ctx) override;

private:
    FrameLayer* frameAt(const ToolContext& ctx, const QPointF& docPos);

    bool m_dragging = false;
    QPointF m_startDoc;
    QPointF m_currentDoc;
};

} // namespace cc
