#pragma once

#include "CanvasTool.h"
#include <QColor>
#include <QImage>
#include <QPainterPath>

namespace cc {

/// Ferramenta Caneta (Pen Tool) para desenhar curvas Bézier cúbicas.
/// Clique cria pontos âncora; arraste para ajustar handles; Alt+clique para
/// quebrar suavidade (corner point). Clique no primeiro ponto fecha o caminho.
class PenTool final : public ICanvasTool
{
public:
    PenTool() = default;
    ~PenTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::Vector; }

    void activate(const ToolContext& ctx) override;
    void deactivate(const ToolContext& ctx) override;
    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void keyPress(QKeyEvent* event, const ToolContext& ctx) override;
    void drawOverlay(QPainter* painter, const ToolContext& ctx) override;
    void cancel(const ToolContext& ctx) override;

    void finishPath(const ToolContext& ctx);
    void mouseDoubleClick(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseLeave(const ToolContext& ctx) override;

    /// Âncoras do caminho em construção — viram os nós da VectorLayer, para
    /// a edição de nós funcionar desde o primeiro momento.
    std::vector<QPointF> m_anchors;

    struct NodeData {
        QPointF pos;
        QPointF handleIn;   // relativo a pos
        QPointF handleOut;  // relativo a pos
        bool smooth = false;
    };

    void setStrokeColor(const QColor& c) { m_strokeColor = c; }
    QColor strokeColor() const { return m_strokeColor; }
    void setStrokeWidth(double w) { m_strokeWidth = w; }
    double strokeWidth() const { return m_strokeWidth; }
    void setFillColor(const QColor& c) { m_fillColor = c; }
    QColor fillColor() const { return m_fillColor; }

    bool hasPath() const { return !m_path.isEmpty(); }
    QPainterPath path() const { return m_path; }

private:
    void rebuildCurrentPath();
    void syncAnchors();

    std::vector<NodeData> m_nodes;
    QPainterPath m_path;
    QPointF m_lastPoint;
    QPointF m_currentHover;
    bool m_drawing = false;
    bool m_hoverValid = false;
    bool m_isDraggingHandle = false;
    bool m_closed = false;

    QColor m_strokeColor = QColor(0x43, 0x78, 0xff);
    QColor m_fillColor = Qt::transparent;
    double m_strokeWidth = 3.0;
};

} // namespace cc
