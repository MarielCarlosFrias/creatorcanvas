#pragma once

#include "CanvasTool.h"
#include <QColor>
#include <QPointF>
#include <QImage>
#include "core/image/ImageProcessing.h"

namespace cc {

/// Modular Tool for Brush, Pencil, Highlighter, Airbrush, and Eraser raster painting
class PaintTool final : public ICanvasTool
{
public:
    PaintTool() = default;
    ~PaintTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::Paint; }

    void activate(const ToolContext& ctx) override;
    void deactivate(const ToolContext& ctx) override;

    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void drawOverlay(QPainter* painter, const ToolContext& ctx) override;
    void cancel(const ToolContext& ctx) override;
    void mouseLeave(const ToolContext& ctx) override;

    void setBrushType(int type) { m_params.type = static_cast<ImageProcessing::BrushType>(type); }
    ImageProcessing::BrushType brushType() const { return m_params.type; }
    void setColor(const QColor& color) { m_params.color = color; }
    QColor color() const { return m_params.color; }
    void setSize(int size) { m_params.size = size; }
    int size() const { return m_params.size; }
    void setOpacity(qreal opacity) { m_params.opacity = opacity; }
    qreal opacity() const { return m_params.opacity; }
    void setPressure(qreal pressure) { m_params.pressure = pressure; }
    qreal pressure() const { return m_params.pressure; }
    void setSpacing(qreal spacing) { m_params.spacing = spacing; }
    qreal spacing() const { return m_params.spacing; }
    void setJitter(qreal jitter) { m_params.jitter = jitter; }
    qreal jitter() const { return m_params.jitter; }
    void setHardness(qreal hardness) { m_params.hardness = hardness; }
    qreal hardness() const { return m_params.hardness; }
    void setRotation(qreal degrees) { m_params.rotation = degrees; }
    void setRotationJitter(qreal degrees) { m_params.rotationJitter = degrees; }
    void setTextureScale(qreal scale) { m_params.textureScale = scale; }
    void setReplacementMode(int mode) { m_params.replacementMode = qBound(0, mode, 3); }
    void setMixWetness(qreal wetness) { m_params.mixWetness = qBound(0.0, wetness, 1.0); }
    void setTexture(const QImage& texture) { m_params.texture = texture; }
    const QImage& texture() const { return m_params.texture; }

private:
    ImageProcessing::BrushParams m_params;
    // Misturador: reservatório de tinta que se mistura com o canvas.
    QColor m_mixerColor;
    bool m_mixerLoaded = false;
    qreal m_mixerLoad = 0.0; // volume de tinta no reservatório (0..1)
    void paintMixerSegment(const QPointF& prevLocal, const QPointF& curLocal);
    // Início do segmento para Shift+clique (reta desde a âncora) ou o
    // próprio ponto; atualiza a âncora para este ponto.
    QPointF shiftLineStart(QMouseEvent* event, const QPointF& localPos, const LayerId& layerId);

    bool m_isPainting = false;
    bool m_hoverValid = false;
    QPointF m_prevPointLocal;
    // Âncora da linha reta (Shift+clique): fim do último traço na mesma
    // camada; o próximo Shift+clique desenha uma reta a partir daqui.
    bool m_hasLineAnchor = false;
    QPointF m_lineAnchorLocal;
    LayerId m_lineAnchorLayerId;
    QPointF m_currentDocPos;
    QImage m_workingImage;
    QImage m_originalImage;

    // Paint-into-mask (layer alphaMask) mode
    void mousePressMask(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx);
    void mouseMoveMask(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx);
    void mouseReleaseMask(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx);
    void paintMaskSegment(const QPointF& prevLocal, const QPointF& curLocal);
    QImage m_originalMask; // alphaMask before stroke (undo snapshot)
    bool m_paintingMask = false; // true enquanto o live-preview escreveu alphaMask sem comando

    // Paint-into-channel (single color channel of layer pixels)
    void mousePressChannel(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx);
    void mouseMoveChannel(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx);
    void mouseReleaseChannel(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx);
    void paintChannelSegment(const QPointF& prevLocal, const QPointF& curLocal, PaintChannel channel);
    PaintChannel m_channel = PaintChannel::None;

    LayerId m_activeLayerId;
    LayerId m_origAssetId;
    int m_origWidth = 0;
    int m_origHeight = 0;
    AffineTransform m_origTransform;
};

} // namespace cc
