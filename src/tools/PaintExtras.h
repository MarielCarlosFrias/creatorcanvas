#pragma once

#include "CanvasTool.h"
#include "core/image/ImageProcessing.h"
#include <QColor>
#include <QElapsedTimer>
#include <QImage>
#include <QPointF>

namespace cc {

/// Ferramenta de gradiente (Linear/Radial). Arraste no canvas para definir
/// o eixo; Shift mantém o ângulo em 45°. Aplica na camada de imagem ativa,
/// respeitando a seleção de pixel ativa quando existir.
class GradientTool final : public ICanvasTool
{
public:
    GradientTool() = default;
    ~GradientTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::Gradient; }

    void activate(const ToolContext& ctx) override;
    void deactivate(const ToolContext& ctx) override;
    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void keyPress(QKeyEvent* event, const ToolContext& ctx) override;
    void drawOverlay(QPainter* painter, const ToolContext& ctx) override;
    void cancel(const ToolContext& ctx) override;

    void setRadial(bool radial) { m_mode = radial ? 1 : 0; }
    bool isRadial() const { return m_mode == 1; }
    void setMode(int mode) { m_mode = qBound(0, mode, 4); }
    int mode() const { return m_mode; }
    void setStartColor(const QColor& color) { m_startColor = color; }
    QColor startColor() const { return m_startColor; }
    void setEndColor(const QColor& color) { m_endColor = color; }
    QColor endColor() const { return m_endColor; }
    void setOpacity(qreal opacity) { m_opacity = qBound(0.05, opacity, 1.0); }
    qreal opacity() const { return m_opacity; }

private:
    int m_mode = 0; // GradientMode: 0 linear, 1 radial, 2 angular, 3 reflected, 4 diamond
    QColor m_startColor = QColor(61, 126, 255);
    QColor m_endColor = QColor(0, 0, 0, 0);
    qreal m_opacity = 1.0;

    bool m_dragging = false;
    QPointF m_startDoc;
    QPointF m_endDoc;
    QPointF m_lastDoc;
    LayerId m_layerId;
    LayerId m_origAssetId;
    int m_origWidth = 0;
    int m_origHeight = 0;
    AffineTransform m_origTransform;
    QImage m_origBitmap; // bitmap original para prévia em tempo real
    // Throttle da prévia: a deformação full-bitmap a cada mouse-move
    // travava a UI. Recalcula a ~30 Hz; o valor final sempre é computado
    // no release.
    QElapsedTimer m_previewClock;
    qint64 m_lastPreviewMs = -1;
};

/// Ferramenta de retoque por pincel: Blur, Sharpen, Smudge, Dodge, Burn, Sponge.
class RetouchTool final : public ICanvasTool
{
public:
    RetouchTool() = default;
    ~RetouchTool() override = default;

    CanvasToolType type() const override { return CanvasToolType::Retouch; }

    void activate(const ToolContext& ctx) override;
    void deactivate(const ToolContext& ctx) override;
    void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) override;
    void drawOverlay(QPainter* painter, const ToolContext& ctx) override;
    void cancel(const ToolContext& ctx) override;
    void mouseLeave(const ToolContext& ctx) override;

    void setMode(int mode) { m_mode = static_cast<ImageProcessing::RetouchMode>(mode); }
    int mode() const { return static_cast<int>(m_mode); }
    void setSize(int size) { m_size = qBound(2, size, 400); }
    int size() const { return m_size; }
    void setStrength(qreal strength) { m_strength = qBound(0.05, strength, 1.0); }
    qreal strength() const { return m_strength; }

private:
    void applyAt(const QPointF& fromLocal, const QPointF& toLocal, const ToolContext& ctx);

    ImageProcessing::RetouchMode m_mode = ImageProcessing::RetouchMode::Blur;
    int m_size = 40;
    qreal m_strength = 0.4;

    bool m_active = false;
    bool m_hoverValid = false;
    QPointF m_prevLocal;
    bool m_hasLineAnchor = false;
    QPointF m_lineAnchorLocal;
    LayerId m_lineAnchorLayerId;
    QPointF m_currentDoc;
    QImage m_workingImage;
    QImage m_strokeSnapshot;
    QImage::Format m_strokeFormat = QImage::Format_Invalid;
    LayerId m_layerId;
    LayerId m_origAssetId;
    int m_origWidth = 0;
    int m_origHeight = 0;
    AffineTransform m_origTransform;
};

} // namespace cc
