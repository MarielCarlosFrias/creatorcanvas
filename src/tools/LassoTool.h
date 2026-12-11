#pragma once

#include "CanvasTool.h"
#include <QPolygonF>
#include <QSize>
#include <vector>

namespace cc {

/// Lasso selection: Freehand (drag) + Polygonal (click vertices; click near
/// first / Enter / double-click to close; Esc cancels) + Magnetic (vertices
/// snap to strong image edges via a Sobel edge map + windowed Dijkstra path).
/// Renders an anti-aliased polygon into a Document-space pixel selection
/// with optional feather. Shift=add, Alt=subtract, Shift+Alt=intersect.
class LassoTool final : public ICanvasTool
{
public:
    LassoTool() = default;
    ~LassoTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::Lasso; }

    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseDoubleClick(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void deactivate(const ToolContext& ctx) override;
    void keyPress(QKeyEvent* event, const ToolContext& ctx) override;
    void drawOverlay(QPainter* painter, const ToolContext& ctx) override;
    void cancel(const ToolContext& ctx) override;
    void mouseLeave(const ToolContext& ctx) override;

    void setPolygonal(bool polygonal) { m_polygonal = polygonal; }
    bool isPolygonal() const { return m_polygonal; }
    void setFeather(int feather) { m_feather = qBound(0, feather, 50); }
    int feather() const { return m_feather; }

    /// Modo combinável fixado (0=novo,1=adicionar,2=subtrair,3=intersetar).
    void setCombineMode(int mode) { m_combineMode = qBound(0, mode, 3); }
    int combineMode() const { return m_combineMode; }

    void setMagnetic(bool magnetic) { m_magnetic = magnetic; }
    bool isMagnetic() const { return m_magnetic; }
    void setMagneticRadius(int radius) { m_magneticRadius = qBound(2, radius, 64); }
    int magneticRadius() const { return m_magneticRadius; }

    // ---- Magnetic helpers (static, unit-testable) ----
    /// Sobel gradient magnitude of |rgb| normalized to 0..255 (borders get
    /// high values, flat areas ~0). Returns w*h floats.
    static std::vector<float> computeEdgeMap(const QImage& rgb);
    /// Point of strongest edge within `radius` of |point| (pixel coords).
    static QPointF snapToEdge(const std::vector<float>& edges, const QSize& size,
                              const QPointF& point, int radius);
    /// Cheapest path from |from| to the snapped |to| over the edge map,
    /// computed with Dijkstra inside the bounding window expanded by
    /// `radius` (window sides capped at 384 px). Follows strong edges.
    static std::vector<QPointF> magneticPath(const std::vector<float>& edges, const QSize& size,
                                             const QPointF& from, const QPointF& to, int radius);

private:
    void commit(const Qt::KeyboardModifiers mods, const ToolContext& ctx);
    void ensureEdgeMap(const ToolContext& ctx);
    void appendMagneticTo(const QPointF& docPos, const ToolContext& ctx);

    bool m_polygonal = false;
    int m_combineMode = 0;
    bool m_magnetic = false;
    bool m_dragging = false;      // freehand dragging in progress
    int m_feather = 0;
    int m_magneticRadius = 12;
    QPolygonF m_points;           // document-space vertices
    QPolygonF m_previewPath;      // live magnetic path (polygonal hover)
    QPointF m_currentDoc;         // live pointer (overlay rubber band)
    QPointF m_lastSnapped;        // last committed magnetic vertex
    bool m_hoverValid = false;
    // cache da prévia magnética (recomputar Dijkstra por mouse-move pesava)
    QPointF m_previewFrom;
    QPointF m_previewTarget;
    int m_previewRadius = -1;
    bool m_previewValid = false;

    // cached edge map of the flattened document (invalidated by revision)
    quint64 m_edgeRevision = 0;
    QSize m_edgeSize;
    std::vector<float> m_edges;
};

} // namespace cc
