#pragma once

#include <QPointF>
#include <QImage>
#include <QList>
#include <functional>
#include "core/Document.h"

class QMouseEvent;
class QKeyEvent;
class QPainter;
class QTransform;

namespace cc {

class CanvasView;
class SnapEngine;
class CommandStack;
class I18nService;

enum class CanvasTool {
    Select,
    Crop,
    Scissors,
    MagicWand,
    CloneStamp,
    Paint,
    FloodFill,
    Eyedropper,
    // Ferramentas PhotosCraft/Photoshop-like adicionadas
    Marquee,   // seleção retangular/elíptica
    Lasso,     // seleção livre + poligonal
    Gradient,  // preenchimento com gradiente
    Retouch,   // blur/sharpen/smudge/dodge/burn/sponge
    Healing,
    Vector,    // caneta / curvas Bezier
    VectorNodes, // edição de nós do caminho (avançado)
    QuickSelection, // seleção rápida por pincel edge-aware
    Hand,      // deslocar a vista (pan)
    Zoom,      // zoom por clique/arrasto
    HistoryBrush, // pinta a partir de um estado anterior do histórico
    Liquify,    // deformação livre (forward warp/twirl/pucker/bloat)
    TypeMask,   // texto como seleção de píxeis
    Frame       // quadro placeholder de imagem
};

/// Individual color-channel painting target (Channels panel).
enum class PaintChannel { None, Red, Green, Blue, Alpha };

using CanvasToolType = CanvasTool;

/// Context provided to tools on each event or draw cycle
struct ToolContext {
    Document* document = nullptr;
    CommandStack* history = nullptr;
    SnapEngine* snapEngine = nullptr;
    I18nService* i18n = nullptr;
    CanvasView* view = nullptr;

    double zoom = 1.0;
    QPointF panOffset;
    QTransform docToDevice;
    QTransform deviceToDoc;

    bool showGrid = false;
    bool snapToGrid = false;
    bool paintIntoMask = false; // brush paints into selected layer's alphaMask
    qreal eventPressure = 1.0; // pressão da caneta do evento actual (tablet); 1 = rato
    bool brushTipCursor = false; // cursor com a forma real da ponta (Caps Lock)
    PaintChannel paintIntoChannel = PaintChannel::None; // paint one color channel
    int gridSpacing = 20;
    int safeZoneMode = 0;

    LayerId selectedLayerId;
    QList<LayerId> selectedLayerIds;

    std::function<void()> requestUpdate;
    std::function<void(const QString&)> requestStatusMessage;
    std::function<void(const LayerId&)> selectLayer;
    std::function<void(CanvasTool)> switchTool;
    /// Prévia não-destrutiva de bitmap durante gestos (pincel/clone):
    /// renderiza por cima da camada sem criar assets no documento.
    std::function<void(const LayerId&, const QImage&)> setLayerPreview;
    std::function<void()> clearLayerPreview;
    /// Pedido de preenchimento de quadro (MainWindow abre o diálogo de ficheiro).
    std::function<void(const LayerId&)> requestFrameFill;
    /// Pedido de máscara de tipo (MainWindow abre o diálogo de texto).
    std::function<void(const QPointF&)> requestTypeMask;
    /// Navegação da vista (ferramentas Mão/Zoom), via CanvasView.
    std::function<void(const QPointF&)> panByWidget;
    std::function<void(const QPointF&, qreal)> zoomAtWidget;
    std::function<void(const QRectF&)> zoomToDocRect;
};

/// Abstract base class for all canvas interaction tools
class ICanvasTool
{
public:
    virtual ~ICanvasTool() = default;

    virtual CanvasTool type() const = 0;

    virtual void activate(const ToolContext& ctx) { Q_UNUSED(ctx); }
    virtual void deactivate(const ToolContext& ctx) { Q_UNUSED(ctx); }

    virtual void mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) {
        Q_UNUSED(event); Q_UNUSED(docPos); Q_UNUSED(ctx);
    }
    virtual void mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) {
        Q_UNUSED(event); Q_UNUSED(docPos); Q_UNUSED(ctx);
    }
    virtual void mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) {
        Q_UNUSED(event); Q_UNUSED(docPos); Q_UNUSED(ctx);
    }
    virtual void mouseDoubleClick(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx) {
        Q_UNUSED(event); Q_UNUSED(docPos); Q_UNUSED(ctx);
    }
    /// O ponteiro saiu do canvas: limpar estados de hover (anéis fantasmas).
    virtual void mouseLeave(const ToolContext& ctx) {
        Q_UNUSED(ctx);
    }

    virtual void keyPress(QKeyEvent* event, const ToolContext& ctx) {
        Q_UNUSED(event); Q_UNUSED(ctx);
    }
    virtual void keyRelease(QKeyEvent* event, const ToolContext& ctx) {
        Q_UNUSED(event); Q_UNUSED(ctx);
    }

    virtual void drawOverlay(QPainter* painter, const ToolContext& ctx) {
        Q_UNUSED(painter); Q_UNUSED(ctx);
    }

    virtual void cancel(const ToolContext& ctx) { Q_UNUSED(ctx); }
};

} // namespace cc
