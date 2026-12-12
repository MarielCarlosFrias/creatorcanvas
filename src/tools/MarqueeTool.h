#pragma once

#include "CanvasTool.h"
#include <QPointF>

namespace cc {

/// Ferramenta de seleção retangular/elíptica (Rectangular / Elliptical Marquee).
/// Shift = adicionar à seleção atual; Alt = subtrair.
class MarqueeTool final : public ICanvasTool
{
public:
    MarqueeTool() = default;
    ~MarqueeTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::Marquee; }

    void activate(const ToolContext& ctx) override;
    void deactivate(const ToolContext& ctx) override;
    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void keyPress(QKeyEvent* event, const ToolContext& ctx) override;
    void drawOverlay(QPainter* painter, const ToolContext& ctx) override;
    void cancel(const ToolContext& ctx) override;

    void setEllipse(bool ellipse) { m_ellipse = ellipse; }
    bool isEllipse() const { return m_ellipse; }
    void setFeather(int feather) { m_feather = qBound(0, feather, 50); }
    int feather() const { return m_feather; }

    /// Fixed proportions for the next drags. `ratio` = width/height
    /// (1.0 square, 4.0/3.0, 16.0/9.0...); 0 = off. Overrides shift-square.
    void setFixedRatio(double ratio) { m_fixedRatio = ratio > 0.0 ? ratio : 0.0; }
    double fixedRatio() const { return m_fixedRatio; }
    /// Fixed output size in pixels; 0/0 = off. Overrides fixed ratio.
    void setFixedSize(double width, double height)
    {
        m_fixedWidth = width > 0.0 ? width : 0.0;
        m_fixedHeight = height > 0.0 ? height : 0.0;
    }
    double fixedWidth() const { return m_fixedWidth; }
    double fixedHeight() const { return m_fixedHeight; }
    void clearFixedGeometry() { m_fixedRatio = 0.0; m_fixedWidth = 0.0; m_fixedHeight = 0.0; }

    /// Modo de combinação fixado (0=novo, 1=adicionar, 2=subtrair,
    /// 3=intersetar): alternativa sem teclado ao Shift/Alt do gesto —
    /// útil onde Alt está ocupado (mover janela no SO, etc.).
    void setCombineMode(int mode) { m_combineMode = qBound(0, mode, 3); }
    int combineMode() const { return m_combineMode; }
    void mouseLeave(const ToolContext& ctx) override;

private:
    bool m_ellipse = false;
    int m_feather = 0;
    double m_fixedRatio = 0.0;
    double m_fixedWidth = 0.0;
    double m_fixedHeight = 0.0;
    bool m_dragging = false;
    bool m_adding = false;
    bool m_subtracting = false;
    bool m_altAtPress = false; // Alt ao premir = subtrair (não centrar)
    bool m_centerDrag = false; // Alt premido a meio do arrasto: centrado
    int m_combineMode = 0;
    QPointF m_startDoc;
    QPointF m_endDoc;
    QPointF m_hoverDoc;
    bool m_hoverValid = false;
    QPointF constrainedEnd(const QPointF& docPos, Qt::KeyboardModifiers mods) const;
    QRectF currentRect() const;
};

} // namespace cc
