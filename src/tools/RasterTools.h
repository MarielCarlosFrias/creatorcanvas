#pragma once

#include "CanvasTool.h"
#include <QColor>
#include <QImage>
#include <chrono>

namespace cc {

/// Modular Tool for Magic Wand selection and color tolerance removal
class MagicWandTool final : public ICanvasTool
{
public:
    MagicWandTool() = default;
    ~MagicWandTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::MagicWand; }

    void activate(const ToolContext& ctx) override;
    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseLeave(const ToolContext& ctx) override;
    void drawOverlay(QPainter* painter, const ToolContext& ctx) override;

    void setTolerance(int tol) { m_tolerance = tol; }
    int tolerance() const { return m_tolerance; }
    void setContiguous(bool contiguous) { m_contiguous = contiguous; }
    bool contiguous() const { return m_contiguous; }
    /// Modo combinável fixado (0=novo,1=adicionar,2=subtrair,3=intersetar):
    /// alternativa sem teclado ao Shift/Alt (Alt pode estar ocupado pelo SO).
    void setCombineMode(int mode) { m_combineMode = qBound(0, mode, 3); }
    int combineMode() const { return m_combineMode; }
    void setFeather(int feather) { m_feather = qBound(0, feather, 100); }
    int feather() const { return m_feather; }

private:
    int m_tolerance = 25;
    bool m_contiguous = true;
    int m_combineMode = 0;
    int m_feather = 0;
    // Prévia de hover (tintada), com cache por (asset,pos,tolerância) e throttle.
    QImage m_previewSource;
    QImage m_previewTint;
    LayerId m_previewAssetId;
    LayerId m_previewLayerId;
    QPoint m_previewPos = QPoint(-1, -1);
    int m_previewTolerance = -1;
    bool m_previewContiguous = false;
    std::chrono::steady_clock::time_point m_lastPreview{};
};

/// Modular Tool for Clone Stamp sampling
class CloneStampTool final : public ICanvasTool
{
public:
    CloneStampTool() = default;
    ~CloneStampTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::CloneStamp; }

    void activate(const ToolContext& ctx) override;
    void deactivate(const ToolContext& ctx) override;
    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void drawOverlay(QPainter* painter, const ToolContext& ctx) override;
    void cancel(const ToolContext& ctx) override;
    void mouseLeave(const ToolContext& ctx) override;

    void setRadius(int radius) { m_radius = radius; }
    int radius() const { return m_radius; }
    void setHardness(qreal hardness) { m_hardness = hardness; }
    qreal hardness() const { return m_hardness; }
    void setOpacity(qreal opacity) { m_opacity = opacity; }
    void setAligned(bool aligned) { m_aligned = aligned; }
    bool aligned() const { return m_aligned; }
    qreal opacity() const { return m_opacity; }

private:
    int m_radius = 20;
    qreal m_hardness = 0.8;
    qreal m_opacity = 1.0;

    bool m_hasSource = false;
    bool m_aligned = false;
    // Alinhado: mantém o offset do traço anterior entre traços (a fonte
    // continua de onde parou). Sem isto cada traço reinicia na fonte original.
    bool m_hasCloneOffset = false;
    QPoint m_srcPointLocal;
    QPoint m_currentSrcLocal;
    QPoint m_cloneOffset;
    LayerId m_srcLayerId;
    QImage m_srcSnapshot;

    bool m_isCloning = false;
    QPointF m_hoverDocPos;
    bool m_hoverValid = false;
    QImage m_workingImage;
    QImage m_originalImage;

    LayerId m_origAssetId;
    int m_origWidth = 0;
    int m_origHeight = 0;
    AffineTransform m_origTransform;
};

/// Type Mask: click asks (via MainWindow) for text and turns it into a
/// pixel selection in the shape of the glyphs.
class TypeMaskTool final : public ICanvasTool
{
public:
    TypeMaskTool() = default;
    ~TypeMaskTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::TypeMask; }

    void activate(const ToolContext& ctx) override;
    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
};

/// Modular Tool for Flood Fill bucket
class FloodFillTool final : public ICanvasTool
{
public:
    FloodFillTool() = default;
    ~FloodFillTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::FloodFill; }

    void activate(const ToolContext& ctx) override;
    void deactivate(const ToolContext& ctx) override;
    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseLeave(const ToolContext& ctx) override;

    void setColor(const QColor& color) { m_color = color; }
    QColor color() const { return m_color; }
    void setTolerance(int tol) { m_tolerance = tol; }
    int tolerance() const { return m_tolerance; }
    void setOpacity(qreal opacity) { m_opacity = qBound(0.0, opacity, 1.0); }
    qreal opacity() const { return m_opacity; }

private:
    QColor m_color = QColor(47, 111, 237);
    qreal m_opacity = 1.0;
    int m_tolerance = 20;
    // Prévia de hover via setLayerPreview (como o Gradiente), com cache+throttle.
    QImage m_previewSource;
    LayerId m_previewAssetId;
    LayerId m_previewLayerId;
    QPoint m_previewPos = QPoint(-1, -1);
    int m_previewTolerance = -1;
    QColor m_previewColor;
    std::chrono::steady_clock::time_point m_lastPreview{};
    void clearPreview(const ToolContext& ctx);
};

} // namespace cc
