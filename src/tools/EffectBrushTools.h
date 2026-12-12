#pragma once

#include "CanvasTool.h"
#include <QImage>
#include <QPointF>
#include <QVector>

namespace cc {

/// History Brush: paints pixels from a previous document state (snapshot of
/// the layer bitmap recorded whenever the history index changes). The
/// snapshot list is fed by MainWindow/CanvasView; painting stamps copy from
/// the chosen snapshot inside the brush ellipse.
class HistoryBrushTool final : public ICanvasTool
{
public:
    HistoryBrushTool() = default;
    ~HistoryBrushTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::HistoryBrush; }

    void activate(const ToolContext& ctx) override;
    void deactivate(const ToolContext& ctx) override;
    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void drawOverlay(QPainter* painter, const ToolContext& ctx) override;
    void mouseLeave(const ToolContext& ctx) override;
    void cancel(const ToolContext& ctx) override;

    void setBrushSize(int size) { m_size = qBound(2, size, 400); }
    int brushSize() const { return m_size; }
    void setOpacity(qreal opacity) { m_opacity = qBound(0.0, opacity, 1.0); }
    void setSnapshots(const QVector<LayerId>& assetIds)
    {
        m_snapshots = assetIds;
        if (m_snapshotIndex < 0 || m_snapshotIndex >= m_snapshots.size())
            m_snapshotIndex = m_snapshots.size() - 1; // estado anterior mais recente
    }
    int snapshotCount() const { return m_snapshots.size(); }
    void setSnapshotIndex(int index)
    {
        m_snapshotIndex = qBound(0, index, std::max(0, static_cast<int>(m_snapshots.size()) - 1));
        m_sourceAsset = LayerId();
        m_sourceBitmap = QImage();
    }
    int snapshotIndex() const { return m_snapshotIndex; }

private:
    ImageLayer* resolveTarget(const ToolContext& ctx, const QPointF& docPos);
    bool loadSource(const ToolContext& ctx);
    void stampSegment(const QPointF& prevLocal, const QPointF& curLocal);
    void clearGesture();

    int m_size = 40;
    qreal m_opacity = 1.0;
    QVector<LayerId> m_snapshots;
    int m_snapshotIndex = -1;
    QImage m_sourceBitmap;
    LayerId m_sourceAsset;

    bool m_isPainting = false;
    bool m_hoverValid = false;
    QPointF m_hoverLocal;
    QPointF m_prevLocal;
    LayerId m_layerId;
    bool m_hasLineAnchor = false;
    QPointF m_lineAnchorLocal;
    LayerId m_lineAnchorLayerId;
    QImage m_workingImage;
    QImage m_originalImage;
    LayerId m_origAssetId;
    int m_origWidth = 0;
    int m_origHeight = 0;
    AffineTransform m_origTransform;
};

/// Liquify (subset): Forward Warp, Twirl CW/CCW, Pucker and Bloat brushes
/// applied incrementally to a working copy, committed as one undo step.
class LiquifyTool final : public ICanvasTool
{
public:
    LiquifyTool() = default;
    ~LiquifyTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::Liquify; }

    void activate(const ToolContext& ctx) override;
    void deactivate(const ToolContext& ctx) override;
    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void drawOverlay(QPainter* painter, const ToolContext& ctx) override;
    void mouseLeave(const ToolContext& ctx) override;
    void cancel(const ToolContext& ctx) override;

    void setMode(int mode) { m_mode = qBound(0, mode, 4); } // 0 fwd,1 twirlCW,2 twirlCCW,3 pucker,4 bloat
    int mode() const { return m_mode; }
    void setBrushSize(int size) { m_size = qBound(4, size, 600); }
    int brushSize() const { return m_size; }
    void setStrength(qreal strength) { m_strength = qBound(0.0, strength, 1.0); }
    qreal strength() const { return m_strength; }

private:
    ImageLayer* resolveTarget(const ToolContext& ctx, const QPointF& docPos);
    void warpStamp(const QPointF& centerLocal, const QPointF& dir);
    void clearGesture();

    int m_mode = 0;
    int m_size = 100;
    qreal m_strength = 0.5;

    bool m_isPainting = false;
    bool m_hoverValid = false;
    QPointF m_hoverLocal;
    QPointF m_prevLocal;
    LayerId m_layerId;
    bool m_hasLineAnchor = false;
    QPointF m_lineAnchorLocal;
    LayerId m_lineAnchorLayerId;
    QImage m_workingImage;
    QImage m_originalImage;
    LayerId m_origAssetId;
    int m_origWidth = 0;
    int m_origHeight = 0;
    AffineTransform m_origTransform;
};

} // namespace cc
