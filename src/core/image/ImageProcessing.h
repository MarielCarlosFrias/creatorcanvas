#pragma once

#include <QColor>
#include <QImage>
#include <QPoint>
#include <QPolygonF>
#include <QRect>
#include <QSize>
#include "../layers/ToneAdjustments.h"

namespace cc {

struct MockupWarpResult {
    QImage image;
    QPointF topLeft;
};

struct ScissorsCutResult {
    QImage image;
    QPoint offset;
};

class ImageProcessing {
public:
    static QImage cropImage(const QImage& source, const QRect& cropRect);
    /// Menor retângulo que contém todos os píxeis com alfa > 0; inválido se
    /// a imagem for nula ou totalmente transparente.
    static QRect findAlphaContentBounds(const QImage& source);
    static QRect calculateAspectCropRect(const QSize& sourceSize, double aspectRatio);
    static QImage removeBackground(const QImage& source, const QPoint& seedPoint,
                                   int tolerance = 20, bool contiguous = true);
    static QImage prepareMockupLogo(const QImage& logo, bool removeBg, int tolerance = 18);
    static ScissorsCutResult scissorsCut(const QImage& source, const QPolygonF& polygon,
                                         bool keepInside = true, bool cropToBoundingRect = false);
    static QImage cloneStamp(const QImage& target, const QImage& source,
                             const QPoint& srcPoint, const QPoint& dstPoint,
                             int radius, qreal opacity = 1.0, qreal hardness = 0.8);

    enum class BrushType {
        Brush, Pencil, Highlighter, Airbrush, Eraser,
        Texture, Scatter, Rotation,
        ColorReplacement, PatternStamp, MixerBrush
    };

    struct BrushParams {
        BrushType type = BrushType::Brush;
        QColor color;
        int size = 12;
        qreal opacity = 1.0;
        qreal pressure = 1.0;
        qreal spacing = 10.0;
        qreal jitter = 0.0;
        qreal rotation = 0.0;
        qreal rotationJitter = 0.0;
        qreal hardness = 1.0; // 1 = borda sólida, 0 = mancha totalmente suave
        QImage texture;
        qreal textureScale = 1.0;
        /// ColorReplacement: 0=Hue, 1=Saturation, 2=Color, 3=Luminosity.
        int replacementMode = 2;
        /// MixerBrush wetness (0..1): quão depressa o reservatório de tinta
        /// se mistura com a cor amostrada do canvas (usado pela ferramenta).
        qreal mixWetness = 0.25;
    };

    static QImage paintStroke(const QImage& target, const QPointF& prevPoint, const QPointF& curPoint,
                             BrushType brush, const QColor& color, int size, qreal opacity = 1.0);
    static QImage paintStroke(const QImage& target, const QPointF& prevPoint, const QPointF& curPoint,
                             const BrushParams& params);
    static void paintStrokeInPlace(QImage& target, const QPointF& prevPoint, const QPointF& curPoint,
                                   BrushType brush, const QColor& color, int size, qreal opacity = 1.0,
                                   qreal hardness = 1.0);
    static void paintStrokeInPlace(QImage& target, const QPointF& prevPoint, const QPointF& curPoint,
                                   const BrushParams& params);
    static QImage floodFill(const QImage& source, const QPoint& seedPoint,
                            const QColor& fillColor, int tolerance = 20);

    /// Content-Aware Scale: seam carving resize. Removes/inserts the
    /// lowest-energy seams first, preserving high-energy (important)
    /// content. Falls back to smooth scaling for very large deltas.
    static QImage contentAwareScale(const QImage& source, int newWidth, int newHeight);

    enum class RetouchMode {
        Blur, Sharpen, Smudge, Dodge, Burn, Sponge
    };
    static QImage retouchStroke(const QImage& target, const QPointF& prevPoint,
                                const QPointF& curPoint, RetouchMode mode,
                                int size, qreal strength = 0.4);
    /// In-place hot path: |target| is already premultiplied, |snapshot| is
    /// the stable original for reads. No full-image detach occurs per event.
    static void retouchStrokeInPlace(QImage& target, const QImage& snapshot,
                                     const QPointF& prevPoint, const QPointF& curPoint,
                                     RetouchMode mode, int size, qreal strength);
    static QImage makeShapeSelection(const QSize& size, const QRectF& rect,
                                     bool ellipse, int feather = 0);
    /// Rasterizes a document-space shape into a transformed layer's bitmap
    /// space (rotation/shear included), rather than collapsing mapRect to a bbox.
    static QImage makeTransformedShapeSelection(const QSize& size,
                                                const QTransform& layerToDocument,
                                                const QRectF& documentRect,
                                                bool ellipse, int feather = 0);
    /// Contrato: `base` e `overlay` DEVEM ter o mesmo tamanho (Alpha8) —
    /// Tamanhos diferentes devolvem `base` sem alterações (no-op seguro),
    /// nunca um resultado parcial. Os callers devem verificar o tamanho
    /// antes de chamar; em caso de incompatibilidade preferem substituir.
    static QImage combineSelections(const QImage& base, const QImage& overlay,
                                    bool subtract);
    enum class GradientMode { Linear, Radial, Angular, Reflected, Diamond };
    static QImage paintGradient(const QImage& target, const QPointF& start,
                                const QPointF& end, const QColor& startColor,
                                const QColor& endColor, GradientMode mode = GradientMode::Linear,
                                qreal opacity = 1.0, const QImage& mask = {});

    static QImage adjustColors(const QImage& source, double brightness, double contrast,
                              double saturation, double temperature, double hue = 0.0,
                              double shadows = 0.0, double highlights = 0.0,
                              double vignette = 0.0);
    static QImage applyBlur(const QImage& source, double radius);
    static QImage applySharpen(const QImage& source, double amount);

    /// Motion blur direcional (média ao longo de uma linha). |lengthPx| é o
    /// comprimento do rasto em píxeis; o número de amostras é limitado.
    static QImage applyMotionBlur(const QImage& source, double angleDeg,
                                  double lengthPx);

    /// Ruído uniforme aditivo. |amountPercent| 0..100 (fração de 255).
    /// Se monochrome, o mesmo delta aplica-se a R=G=B. O alfa é preservado.
    static QImage applyNoise(const QImage& source, double amountPercent,
                             bool monochrome = false);

    enum class DistortMode { Twirl, Pinch, Ripple };
    /// Warp por mapeamento inverso (o píxel de destino lê a fonte na posição
    /// deformada). amount: Twirl 0..1 (até 360° no centro), Pinch -0.9..0.9,
    /// Ripple 0..1. |wavelengthPx| só vale para Ripple (0 = automático).
    static QImage applyDistort(const QImage& source, DistortMode mode,
                               double amount, double wavelengthPx = 0.0);
    static QImage applyLevels(const QImage& source, const LevelsChannel& master,
                             const LevelsChannel& red = {}, const LevelsChannel& green = {},
                             const LevelsChannel& blue = {});
    static QImage applyCurves(const QImage& source, const std::vector<CurvePoint>& master,
                             const std::vector<CurvePoint>& red = {},
                             const std::vector<CurvePoint>& green = {},
                             const std::vector<CurvePoint>& blue = {});

    enum class PresetFilter { Grayscale, Sepia, Vintage, HighContrast, Invert, Posterize, Threshold };
    static QImage applyPresetFilter(const QImage& source, PresetFilter preset);
    static QImage applyGradientMap(const QImage& source, const QColor& color1,
                                   const QColor& color2, bool reverse = false);

    /// Content-aware inpainting local: reconstrói píxeis marcados pela máscara
    /// a partir da estrutura circundante, preservando píxeis conhecidos.
    /// |mask| Alpha8, mesmo tamanho; valores >0 marcam região a reconstruir.
    static QImage contentAwareFill(const QImage& source, const QImage& mask);

    /// Channel Mixer simplificado: ganho por canal de saída
    /// (saída = clamp(canal × ganho)). O mixer completo do Photoshop soma
    /// contribuições de todos os canais de entrada em cada saída; este cobre
    /// o caso de uso dominante (correcção de ganho por canal).
    static QImage applyChannelMixer(const QImage& source, double redGain,
                                    double greenGain, double blueGain);

    static QImage chromaKey(const QImage& source, const QColor& keyColor,
                            int tolerance = 40, double transparency = 0.0);
    static QImage colorToAlpha(const QImage& source, const QColor& keyColor,
                               double transparency = 0.0, double opacityThreshold = 1.0,
                               double tolerance = 0.0);
    static QImage removeRedEye(const QImage& source, const QPoint& center, int radius);
    static QImage spotHeal(const QImage& target, const QPoint& targetPoint,
                           const QPoint& sourcePoint, int radius,
                           qreal strength = 0.85, qreal hardness = 1.0);
    /// In-place variant returning the affected rectangle for cheap preview
    /// restoration. |target| and |snapshot| are premultiplied.
    static QRect spotHealInPlace(QImage& target, const QImage& snapshot,
                                 const QPoint& targetPoint, const QPoint& sourcePoint,
                                 int radius, qreal strength = 0.85, qreal hardness = 1.0);
    static MockupWarpResult mockupWarp(const QImage& source, const QPolygonF& destinationPoints,
                                       bool freeShape = false);
};

} // namespace cc
