#include "CanvasRenderer.h"
#include "BlendModes.h"
#include "IRenderer.h"
#include <QRectF>

#include "core/Document.h"
#include "core/image/ImageLimits.h"
#include "core/layers/Layer.h"
#include "core/layers/ToneAdjustments.h"
#include "core/image/AdjustmentEngine.h"
#include "core/selection/SelectionOperations.h"

#include <QBrush>
#include <QFont>
#include <QGuiApplication>
#include <QHash>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <cstring>
#include "core/image/ImageProcessing.h"

namespace cc {

namespace {

/// Converte o Gradient do documento em QBrush sobre a area dada.
QBrush gradientBrush(const Gradient& g, const QRectF& rect)
{
    if (g.stops.isEmpty())
        return QBrush(Qt::black);
    QVector<GradientStop> stops = g.stops;
    std::sort(stops.begin(), stops.end(),
              [](const GradientStop& a, const GradientStop& b) {
                  return a.position < b.position;
              });
    if (g.kind == GradientKind::Conical) {
        // Cónico: centro do rect + ângulo inicial; as voltas são as stops.
        const QPointF c(rect.left() + rect.width() * g.center.x(),
                        rect.top() + rect.height() * g.center.y());
        QConicalGradient qg(c, g.angleDeg);
        for (const auto& s : stops)
            qg.setColorAt(qBound(0.0, double(s.position), 1.0), s.color);
        return QBrush(qg);
    }
    if (g.kind == GradientKind::Radial) {
        const QPointF c(rect.left() + rect.width() * g.center.x(),
                        rect.top() + rect.height() * g.center.y());
        const double r = qMax(1.0, qMax(rect.width(), rect.height()) * g.radius);
        QRadialGradient qg(c, r);
        for (const auto& s : stops)
            qg.setColorAt(qBound(0.0, double(s.position), 1.0), s.color);
        return QBrush(qg);
    }
    const QPointF c = rect.center();
    const double rad = qDegreesToRadians(g.angleDeg);
    const QPointF dir(std::cos(rad), std::sin(rad));
    const double half = (rect.width() * std::abs(std::cos(rad))
                         + rect.height() * std::abs(std::sin(rad))) / 2.0;
    QLinearGradient qg(c - dir * half, c + dir * half);
    for (const auto& s : stops)
        qg.setColorAt(qBound(0.0, double(s.position), 1.0), s.color);
    return QBrush(qg);
}

} // namespace

namespace {

QPainter::CompositionMode compositionMode(BlendMode mode)
{
    switch (mode) {
    case BlendMode::Normal:     return QPainter::CompositionMode_SourceOver;
    case BlendMode::Multiply:   return QPainter::CompositionMode_Multiply;
    case BlendMode::Screen:     return QPainter::CompositionMode_Screen;
    case BlendMode::Overlay:    return QPainter::CompositionMode_Overlay;
    case BlendMode::Darken:     return QPainter::CompositionMode_Darken;
    case BlendMode::Lighten:    return QPainter::CompositionMode_Lighten;
    case BlendMode::Add:        return QPainter::CompositionMode_Plus;
    case BlendMode::ColorDodge: return QPainter::CompositionMode_ColorDodge;
    case BlendMode::ColorBurn:  return QPainter::CompositionMode_ColorBurn;
    case BlendMode::HardLight:  return QPainter::CompositionMode_HardLight;
    case BlendMode::SoftLight:  return QPainter::CompositionMode_SoftLight;
    case BlendMode::Difference: return QPainter::CompositionMode_Difference;
    case BlendMode::Exclusion:  return QPainter::CompositionMode_Exclusion;
    // Extended custom blends: per-pixel against accumulated backdrop in
    // composeLayers; never reached through Qt QPainter composition modes.
    case BlendMode::Hue:
    case BlendMode::Saturation:
    case BlendMode::Color:
    case BlendMode::Luminosity:
    case BlendMode::LinearBurn:
    case BlendMode::LinearDodge:
    case BlendMode::VividLight:
    case BlendMode::PinLight:
    case BlendMode::HardMix:
    case BlendMode::DarkerColor:
    case BlendMode::LighterColor:
        return QPainter::CompositionMode_SourceOver;
    }
    return QPainter::CompositionMode_SourceOver;
}

QImage applyBlendIf(const QImage& source, const BlendIf& blendIf)
{
    if (source.isNull() || blendIf.isDefault())
        return source;

    const BlendRange grayRange = blendIf.get(0)[0]; // This layer Gray
    QImage result = source.convertToFormat(QImage::Format_ARGB32);
    const int w = result.width();
    const int h = result.height();

    for (int y = 0; y < h; ++y) {
        QRgb* scan = reinterpret_cast<QRgb*>(result.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb pixel = scan[x];
            const int a = qAlpha(pixel);
            if (a == 0)
                continue;

            // Perceived luminance (Rec. 601)
            const float lum = 0.299f * qRed(pixel) + 0.587f * qGreen(pixel) + 0.114f * qBlue(pixel);
            const float wFactor = grayRange.weight(lum);

            if (wFactor <= 0.0f) {
                scan[x] = 0;
            } else if (wFactor < 1.0f) {
                const int newAlpha = static_cast<int>(std::round(a * wFactor));
                scan[x] = qRgba(qRed(pixel), qGreen(pixel), qBlue(pixel), newAlpha);
            }
        }
    }
    return result;
}

namespace {

struct CheckerboardKey {
    int size = 8;
    QRgb light = 0;
    QRgb dark = 0;

    bool operator==(const CheckerboardKey& other) const {
        return size == other.size && light == other.light && dark == other.dark;
    }
};

inline size_t qHash(const CheckerboardKey& key, size_t seed = 0) noexcept {
    return qHashMulti(seed, key.size, key.light, key.dark);
}

static QHash<CheckerboardKey, QBrush> s_checkerboardCache;

} // namespace

void drawCheckerboard(QPainter* painter, const QRectF& canvasOnDevice,
                      const RenderOptions& options)
{
    painter->save();
    painter->resetTransform();
    painter->setClipRect(canvasOnDevice);

    const CheckerboardKey key{options.checkerSize, options.checkerLight.rgba(), options.checkerDark.rgba()};
    auto it = s_checkerboardCache.find(key);
    if (it == s_checkerboardCache.end()) {
        // QImage (not QPixmap): the renderer must work headless - the export
        // path renders on worker threads without a GUI application.
        QImage tile(options.checkerSize * 2, options.checkerSize * 2,
                    QImage::Format_ARGB32_Premultiplied);
        tile.fill(options.checkerLight);
        {
            QPainter tilePainter(&tile);
            tilePainter.fillRect(0, 0, options.checkerSize, options.checkerSize,
                                 options.checkerDark);
            tilePainter.fillRect(options.checkerSize, options.checkerSize,
                                 options.checkerSize, options.checkerSize,
                                 options.checkerDark);
        }
        if (s_checkerboardCache.size() > 8)
            s_checkerboardCache.clear();
        it = s_checkerboardCache.insert(key, QBrush(tile));
    }

    // Padrão ancorado à ORIGEM do canvas (não ao ecrã): ao fazer pan/zoom
    // os quadrados movem-se com o documento em vez de nadarem no lugar.
    painter->setBrushOrigin(canvasOnDevice.topLeft());
    painter->fillRect(canvasOnDevice, it.value());
    painter->restore();
}

namespace {

// Desenha o conteudo da forma em coordenadas LOCAIS (o painter ja tem a
// transformacao da camada aplicada). Exercicio de cuidado: este e o mesmo
// codigo que existia no drawShape — preservado caso a caso para nao alterar
// a silhueta de shapes existentes.
void paintShapeContents(QPainter* painter, const ShapeLayer& shape,
                        const QBrush& fillBrush)
{
    switch (shape.kind) {
    case ShapeKind::Line: {
        painter->setBrush(Qt::NoBrush);
        if (shape.points.size() == 2)
            painter->drawLine(shape.points[0], shape.points[1]);
        else
            painter->drawPolyline(shape.points);
        break;
    }
    case ShapeKind::Polygon: {
        painter->setBrush(fillBrush);
        painter->drawPolygon(shape.points);
        break;
    }
    case ShapeKind::Rectangle:
    case ShapeKind::RoundedRect:
    case ShapeKind::Ellipse: {
        const QRectF rect = shape.points.boundingRect();
        painter->setBrush(fillBrush);
        if (shape.kind == ShapeKind::Ellipse)
            painter->drawEllipse(rect);
        else if (shape.kind == ShapeKind::RoundedRect)
            painter->drawRoundedRect(rect, shape.cornerRadius,
                                     shape.cornerRadius);
        else
            painter->drawRect(rect);
        break;
    }
    case ShapeKind::ArrowRight: {
        const QRectF rect = shape.points.boundingRect();
        const double x = rect.left();
        const double y = rect.top();
        const double w = rect.width();
        const double h = rect.height();
        const double shaftTop = y + h * 0.28;
        const double shaftBottom = y + h * 0.72;
        const double headStart = x + w * 0.58;

        QPainterPath path;
        path.moveTo(x, shaftTop);
        path.lineTo(headStart, shaftTop);
        path.lineTo(headStart, y);
        path.lineTo(x + w, y + h * 0.5);
        path.lineTo(headStart, y + h);
        path.lineTo(headStart, shaftBottom);
        path.lineTo(x, shaftBottom);
        path.closeSubpath();

        painter->setBrush(fillBrush);
        painter->drawPath(path);
        break;
    }
    case ShapeKind::ArrowCurved: {
        const QRectF rect = shape.points.boundingRect();
        const double x = rect.left();
        const double y = rect.top();
        const double w = rect.width();
        const double h = rect.height();

        QPainterPath path;
        path.moveTo(x, y + h * 0.9);
        path.cubicTo(x + w * 0.1, y + h * 0.35,
                    x + w * 0.45, y + h * 0.15,
                    x + w * 0.75, y + h * 0.25);
        path.lineTo(x + w * 0.70, y);
        path.lineTo(x + w, y + h * 0.35);
        path.lineTo(x + w * 0.65, y + h * 0.65);
        path.lineTo(x + w * 0.70, y + h * 0.42);
        path.cubicTo(x + w * 0.45, y + h * 0.35,
                    x + w * 0.25, y + h * 0.55,
                    x + w * 0.15, y + h);
        path.closeSubpath();

        painter->setBrush(fillBrush);
        painter->drawPath(path);
        break;
    }
    case ShapeKind::Star: {
        const QRectF rect = shape.points.boundingRect();
        const double cx = rect.center().x();
        const double cy = rect.center().y();
        const double rOuter = std::min(rect.width(), rect.height()) / 2.0;
        const int numPoints = qBound(3, shape.starPoints, 16);
        const double rInner = rOuter * qBound(0.1, shape.starInnerRatio, 0.9);

        QPainterPath path;
        constexpr double kPi = 3.14159265358979323846;
        const double angleStep = kPi / numPoints;
        double currentAngle = -kPi / 2.0; // Comeca no topo

        for (int i = 0; i < numPoints * 2; ++i) {
            const double r = (i % 2 == 0) ? rOuter : rInner;
            const double px = cx + r * std::cos(currentAngle);
            const double py = cy + r * std::sin(currentAngle);
            if (i == 0)
                path.moveTo(px, py);
            else
                path.lineTo(px, py);
            currentAngle += angleStep;
        }
        path.closeSubpath();

        painter->setBrush(fillBrush);
        painter->drawPath(path);
        break;
    }
    case ShapeKind::Badge: {
        const QRectF rect = shape.points.boundingRect();
        const double cx = rect.center().x();
        const double cy = rect.center().y();
        const double rx = rect.width() / 2.0;
        const double ry = rect.height() / 2.0;

        QPainterPath path;
        constexpr int points = 12;
        constexpr double angleStep = 3.14159265358979323846 / points;
        double currentAngle = 0.0;

        for (int i = 0; i < points * 2; ++i) {
            const double rFactor = (i % 2 == 0) ? 1.0 : 0.82;
            const double px = cx + (rx * rFactor) * std::cos(currentAngle);
            const double py = cy + (ry * rFactor) * std::sin(currentAngle);
            if (i == 0)
                path.moveTo(px, py);
            else
                path.lineTo(px, py);
            currentAngle += angleStep;
        }
        path.closeSubpath();

        painter->setBrush(fillBrush);
        painter->drawPath(path);
        break;
    }
    case ShapeKind::SpeechBubble: {
        const QRectF rect = shape.points.boundingRect();
        const double x = rect.left();
        const double y = rect.top();
        const double w = rect.width();
        const double h = rect.height();

        const double bodyH = h * 0.8;
        const double cr = (shape.cornerRadius > 0)
            ? std::min({shape.cornerRadius, w / 2.0, bodyH / 2.0})
            : std::min(w, bodyH) * 0.18;

        QPainterPath path;
        path.moveTo(x + cr, y);
        path.lineTo(x + w - cr, y);
        path.arcTo(x + w - 2 * cr, y, 2 * cr, 2 * cr, 90, -90);
        path.lineTo(x + w, y + bodyH - cr);
        path.arcTo(x + w - 2 * cr, y + bodyH - 2 * cr, 2 * cr, 2 * cr, 0, -90);
        path.lineTo(x + w * 0.45, y + bodyH);
        path.lineTo(x + w * 0.20, y + h);
        path.lineTo(x + w * 0.25, y + bodyH);
        path.lineTo(x + cr, y + bodyH);
        path.arcTo(x, y + bodyH - 2 * cr, 2 * cr, 2 * cr, 270, -90);
        path.lineTo(x, y + cr);
        path.arcTo(x, y, 2 * cr, 2 * cr, 180, -90);
        path.closeSubpath();

        painter->setBrush(fillBrush);
        painter->drawPath(path);
        break;
    }
    case ShapeKind::Heart: {
        const QRectF rect = shape.points.boundingRect();
        const double x = rect.left();
        const double y = rect.top();
        const double w = rect.width();
        const double h = rect.height();

        const double midX = x + w * 0.5;
        const double topY = y + h * 0.25;
        const double botY = y + h;

        QPainterPath path;
        path.moveTo(midX, topY);
        path.cubicTo(midX - w * 0.05, y,
                     x, y,
                     x, y + h * 0.35);
        path.cubicTo(x, y + h * 0.65,
                     midX - w * 0.2, y + h * 0.85,
                     midX, botY);
        path.cubicTo(midX + w * 0.2, y + h * 0.85,
                     x + w, y + h * 0.65,
                     x + w, y + h * 0.35);
        path.cubicTo(x + w, y,
                     midX + w * 0.05, y,
                     midX, topY);
        path.closeSubpath();

        painter->setBrush(fillBrush);
        painter->drawPath(path);
        break;
    }
    case ShapeKind::Triangle: {
        const QRectF rect = shape.points.boundingRect();
        QPainterPath path;
        path.moveTo(rect.center().x(), rect.top());
        path.lineTo(rect.right(), rect.bottom());
        path.lineTo(rect.left(), rect.bottom());
        path.closeSubpath();
        painter->setBrush(fillBrush);
        painter->drawPath(path);
        break;
    }
    case ShapeKind::Diamond: {
        const QRectF rect = shape.points.boundingRect();
        const double cx = rect.center().x();
        const double cy = rect.center().y();
        QPainterPath path;
        path.moveTo(cx, rect.top());
        path.lineTo(rect.right(), cy);
        path.lineTo(cx, rect.bottom());
        path.lineTo(rect.left(), cy);
        path.closeSubpath();
        painter->setBrush(fillBrush);
        painter->drawPath(path);
        break;
    }
    case ShapeKind::Pentagon:
    case ShapeKind::Hexagon: {
        const QRectF rect = shape.points.boundingRect();
        const double cx = rect.center().x();
        const double cy = rect.center().y();
        const double rx = rect.width() / 2.0;
        const double ry = rect.height() / 2.0;
        const int sides = (shape.kind == ShapeKind::Pentagon) ? 5 : 6;
        constexpr double kPi = 3.14159265358979323846;
        QPainterPath path;
        for (int i = 0; i < sides; ++i) {
            const double a = -kPi / 2.0 + i * (2.0 * kPi / sides);
            const QPointF p(cx + rx * std::cos(a), cy + ry * std::sin(a));
            if (i == 0)
                path.moveTo(p);
            else
                path.lineTo(p);
        }
        path.closeSubpath();
        painter->setBrush(fillBrush);
        painter->drawPath(path);
        break;
    }
    case ShapeKind::Cross: {
        const QRectF rect = shape.points.boundingRect();
        const double x = rect.left();
        const double y = rect.top();
        const double w = rect.width();
        const double h = rect.height();
        const double t = std::min(w, h) * 0.36;
        const double mx = x + (w - t) / 2.0;
        const double my = y + (h - t) / 2.0;
        QPainterPath path;
        path.moveTo(mx, y);
        path.lineTo(mx + t, y);
        path.lineTo(mx + t, my);
        path.lineTo(x + w, my);
        path.lineTo(x + w, my + t);
        path.lineTo(mx + t, my + t);
        path.lineTo(mx + t, y + h);
        path.lineTo(mx, y + h);
        path.lineTo(mx, my + t);
        path.lineTo(x, my + t);
        path.lineTo(x, my);
        path.lineTo(mx, my);
        path.closeSubpath();
        painter->setBrush(fillBrush);
        painter->drawPath(path);
        break;
    }
    case ShapeKind::Checkmark: {
        const QRectF rect = shape.points.boundingRect();
        const double x = rect.left();
        const double y = rect.top();
        const double w = rect.width();
        const double h = rect.height();
        QPainterPath path;
        path.moveTo(x + w * 0.08, y + h * 0.52);
        path.lineTo(x + w * 0.38, y + h * 0.84);
        path.lineTo(x + w * 0.94, y + h * 0.14);
        const QColor ink = shape.gradient.isValid()
            ? shape.gradient.stops.value(0).color
            : shape.fill;
        painter->save();
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(ink, std::min(w, h) * 0.16,
                             Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->drawPath(path);
        painter->restore();
        break;
    }
    case ShapeKind::Cloud: {
        const QRectF rect = shape.points.boundingRect();
        const double cx = rect.center().x();
        const double cy = rect.top() + rect.height() * 0.55;
        QPainterPath path;
        path.addEllipse(QRectF(rect.left(), cy - rect.height() * 0.22,
                                rect.width() * 0.42, rect.height() * 0.44));
        path.addEllipse(QRectF(cx - rect.width() * 0.30,
                               rect.top() + rect.height() * 0.12,
                               rect.width() * 0.52, rect.height() * 0.56));
        path.addEllipse(QRectF(cx + rect.width() * 0.02, cy - rect.height() * 0.26,
                               rect.width() * 0.46, rect.height() * 0.52));
        path.addEllipse(QRectF(rect.left() + rect.width() * 0.12,
                               rect.top() + rect.height() * 0.42,
                               rect.width() * 0.76, rect.height() * 0.45));
        painter->setBrush(fillBrush);
        painter->drawPath(path);
        break;
    }
    case ShapeKind::Explosion: {
        // Explosao (burst) com pontas organicamente irregulares
        const QRectF rect = shape.points.boundingRect();
        const double cx = rect.center().x();
        const double cy = rect.center().y();
        const double rx = rect.width() / 2.0;
        const double ry = rect.height() / 2.0;
        static const double factors[12] = {1.0, 0.42, 0.95, 0.50, 1.0, 0.38,
                                           0.90, 0.52, 1.0, 0.44, 0.96, 0.55};
        constexpr double kPi = 3.14159265358979323846;
        QPainterPath path;
        for (int i = 0; i < 12; ++i) {
            const double a = -kPi / 2.0 + i * (2.0 * kPi / 12.0);
            const double r = factors[i];
            const QPointF p(cx + rx * r * std::cos(a),
                            cy + ry * r * std::sin(a));
            if (i == 0)
                path.moveTo(p);
            else
                path.lineTo(p);
        }
        path.closeSubpath();
        painter->setBrush(fillBrush);
        painter->drawPath(path);
        break;
    }
    }
}

// Sombra da forma: extrai o alfa do buffer, desfoca (downscale/upscale como
// a sombra de texto) e tinge com a cor da sombra, desenhando com offset.
void paintShapeShadow(QPainter* painter, const ShapeLayer& shape,
                      const QImage& contents, const QRectF& rect, double margin)
{
    const auto& sh = shape.shadow;
    const QImage alpha = contents.convertToFormat(QImage::Format_Alpha8);

    QImage soft = alpha;
    if (sh.blur > 0.5) {
        const int k = qMax(2, static_cast<int>(sh.blur));
        const QImage small = soft.scaled(qMax(1, soft.width() / k),
                                         qMax(1, soft.height() / k),
                                         Qt::IgnoreAspectRatio,
                                         Qt::SmoothTransformation);
        soft = small.scaled(alpha.size(), Qt::IgnoreAspectRatio,
                            Qt::SmoothTransformation);
    }

    const int sa = sh.color.alpha();
    QImage tinted(soft.width(), soft.height(), QImage::Format_ARGB32_Premultiplied);
    tinted.fill(Qt::transparent);
    for (int y = 0; y < soft.height(); ++y) {
        const quint8* srcRow = soft.constScanLine(y);
        QRgb* dstRow = reinterpret_cast<QRgb*>(tinted.scanLine(y));
        for (int x = 0; x < soft.width(); ++x) {
            const int a = srcRow[x] * sa / 255;
            if (a <= 0)
                continue;
            dstRow[x] = qRgba(sh.color.red() * a / 255,
                              sh.color.green() * a / 255,
                              sh.color.blue() * a / 255, a);
        }
    }

    painter->drawImage(
        QPointF(rect.left() - margin + sh.offsetX,
                rect.top() - margin + sh.offsetY),
        tinted);
}

} // namespace

void drawShape(QPainter* painter, const ShapeLayer& shape)
{
    if (shape.points.size() < 2)
        return; // no geometry yet (the shape tool arrives in M9)

    QPen pen(shape.stroke, shape.strokeWidth);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    // Traco tracejado: padrao em multiplos da espessura (0 = solido, padrao)
    if (shape.strokeDashRatio > 0.0 && shape.strokeWidth > 0.0) {
        const double u = qMax(0.25, shape.strokeDashRatio);
        pen.setStyle(Qt::CustomDashLine);
        pen.setDashPattern({4.0 * u, 2.0 * u});
    }
    painter->setPen(pen);

    // Preenchimento: gradiente quando ativo, cor solida caso contrario.
    const QBrush fillBrush = shape.gradient.isValid()
        ? gradientBrush(shape.gradient, shape.points.boundingRect())
        : QBrush(shape.fill);

    // SEM sombra: caminho rapido identico ao historico (zero regressao)
    if (!shape.shadow.enabled) {
        paintShapeContents(painter, shape, fillBrush);
        return;
    }

    // COM sombra: renderiza a forma num buffer, extrai a silhueta e compoe
    const QRectF rect = shape.points.boundingRect();
    const auto& sh = shape.shadow;
    const double margin = qMax(16.0, sh.blur * 3.0)
        + std::max({std::abs(sh.offsetX), std::abs(sh.offsetY),
                    shape.strokeWidth * 2.0}) + 2.0;
    const QSize bufSize(qMax(1, int(rect.width() + 2 * margin)),
                        qMax(1, int(rect.height() + 2 * margin)));
    QImage contents(bufSize, QImage::Format_ARGB32_Premultiplied);
    contents.fill(Qt::transparent);
    {
        QPainter bp(&contents);
        bp.setRenderHint(QPainter::Antialiasing);
        bp.setPen(pen);
        bp.translate(-rect.left() + margin, -rect.top() + margin);
        paintShapeContents(&bp, shape, fillBrush);
    }
    paintShapeShadow(painter, shape, contents, rect, margin);
    painter->drawImage(QPointF(rect.left() - margin, rect.top() - margin),
                       contents);
}

struct OutlineCacheKey {
    LayerId assetId;
    qint64 pixelsKey = 0;
    QSize sourceSize;
    QRgb color = 0;
    int width10 = 0;
    int blur10 = 0;
    int opacity100 = 0;
    int naturalW = 0;
    int naturalH = 0;

    bool operator==(const OutlineCacheKey& o) const {
        return assetId == o.assetId
            && pixelsKey == o.pixelsKey
            && sourceSize == o.sourceSize
            && color == o.color
            && width10 == o.width10
            && blur10 == o.blur10
            && opacity100 == o.opacity100
            && naturalW == o.naturalW
            && naturalH == o.naturalH;
    }
};

inline size_t qHash(const OutlineCacheKey& k, size_t seed = 0) {
    return qHashMulti(seed, k.assetId, k.pixelsKey, k.sourceSize, k.color,
                      k.width10, k.blur10, k.opacity100, k.naturalW, k.naturalH);
}

struct CachedOutline {
    QImage silhouette;
    double pad = 0.0;
};

static QHash<OutlineCacheKey, CachedOutline> s_outlineCache;

namespace {

// Cap de píxeis para buffers de render derivados de contentBounds (que vêm de
// naturalWidth/Height + escala do transform — ambos carregáveis de um projeto
// não-fiável). Sem este cap, um projeto declarava 46341x46341 e alocava ~8.6 GB.
QSize clampBufferSize(const QSize& size)
{
    if (size.isEmpty())
        return size;
    const qint64 pixels = static_cast<qint64>(size.width()) * size.height();
    if (pixels <= ImageLimits::kMaxPixels)
        return size;
    const double scale = std::sqrt(static_cast<double>(ImageLimits::kMaxPixels)
                                   / static_cast<double>(pixels));
    return QSize(qMax(1, static_cast<int>(size.width() * scale)),
                 qMax(1, static_cast<int>(size.height() * scale)));
}

} // namespace

void renderImageOutline(QPainter* painter, const ImageLayer& image,
                        const QImage& fullImg)
{
    if (fullImg.isNull())
        return;

    const auto& outline = image.effects.outline;
    OutlineCacheKey key;
    key.assetId = image.assetId;
    key.pixelsKey = static_cast<qint64>(fullImg.cacheKey());
    key.sourceSize = fullImg.size();
    key.color = outline.color.rgba();
    key.width10 = static_cast<int>(std::round(outline.width * 10.0));
    key.blur10 = static_cast<int>(std::round(outline.blur * 10.0));
    key.opacity100 = static_cast<int>(std::round(outline.opacity * 100.0));
    key.naturalW = image.naturalWidth;
    key.naturalH = image.naturalHeight;

    auto it = s_outlineCache.find(key);
    if (it != s_outlineCache.end()) {
        const CachedOutline& cached = it.value();
        painter->drawImage(QRectF(-cached.pad, -cached.pad,
                                  image.naturalWidth + cached.pad * 2.0,
                                  image.naturalHeight + cached.pad * 2.0),
                           cached.silhouette);
        return;
    }

    // A silhueta vem dos mesmos pixels mascarados/ajustados do conteúdo.
    // Usar o asset cru aqui fazia o efeito reaparecer em áreas removidas.
    // Geração acelerada: downscale para no máximo 1280px se a textura for gigante
    const int maxDim = 1280;
    double scaleDown = 1.0;
    QImage baseImg = fullImg;
    if (fullImg.width() > maxDim || fullImg.height() > maxDim) {
        baseImg = fullImg.scaled(maxDim, maxDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        scaleDown = static_cast<double>(baseImg.width()) / static_cast<double>(fullImg.width());
    }

    // Clamp defensivo (além do clamp no load): width/blur enormes geravam
    // loops com milhares de milhões de drawImage e overflow em double→int.
    const double scaledWidth = std::clamp(std::max(1.0, outline.width * scaleDown), 1.0, 4096.0);
    const double scaledBlur = std::clamp(outline.blur * scaleDown, 0.0, 1024.0);
    const int pad = static_cast<int>(std::ceil(scaledWidth + scaledBlur * 2.0));
    const int effectW = baseImg.width() + pad * 2;
    const int effectH = baseImg.height() + pad * 2;

    QImage silhouette(effectW, effectH, QImage::Format_ARGB32_Premultiplied);
    silhouette.fill(Qt::transparent);

    QImage mask(effectW, effectH, QImage::Format_ARGB32_Premultiplied);
    mask.fill(Qt::transparent);
    if (silhouette.isNull() || mask.isNull())
        return;   // alocação falhou (efeito absurdo) — não desenha, não trava
    {
        QPainter mp(&mask);
        mp.drawImage(QPoint(pad, pad), baseImg);
    }

    const int radius = static_cast<int>(std::round(scaledWidth));
    QPainter sp(&silhouette);
    const int steps = std::clamp(radius * 3, 12, 36);
    const double angleDelta = (2.0 * 3.14159265358979323846) / steps;

    for (int r = 1; r <= radius; ++r) {
        for (int i = 0; i < steps; ++i) {
            const double ang = i * angleDelta;
            const double dx = r * std::cos(ang);
            const double dy = r * std::sin(ang);
            sp.drawImage(QPointF(dx, dy), mask);
        }
    }

    sp.setCompositionMode(QPainter::CompositionMode_SourceIn);
    QColor glowColor = outline.color;
    glowColor.setAlphaF(std::clamp(outline.opacity, 0.0, 1.0) * glowColor.alphaF());
    sp.fillRect(silhouette.rect(), glowColor);
    sp.end();

    if (scaledBlur > 0.1) {
        silhouette = ImageProcessing::applyBlur(silhouette, scaledBlur);
    }

    const double unscaledPad = pad / scaleDown;

    if (s_outlineCache.size() > 32)
        s_outlineCache.clear();

    CachedOutline entry;
    entry.silhouette = silhouette;
    entry.pad = unscaledPad;
    s_outlineCache.insert(key, entry);

    painter->drawImage(QRectF(-unscaledPad, -unscaledPad,
                              image.naturalWidth + unscaledPad * 2.0,
                              image.naturalHeight + unscaledPad * 2.0),
                       silhouette);
}

struct DropShadowCacheKey {
    LayerId assetId;
    qint64 pixelsKey = 0;
    QSize sourceSize;
    QRgb color = 0;
    int distance10 = 0;
    int angle10 = 0;
    int blur10 = 0;
    int opacity100 = 0;
    int naturalW = 0;
    int naturalH = 0;

    bool operator==(const DropShadowCacheKey& o) const {
        return assetId == o.assetId
            && pixelsKey == o.pixelsKey
            && sourceSize == o.sourceSize
            && color == o.color
            && distance10 == o.distance10
            && angle10 == o.angle10
            && blur10 == o.blur10
            && opacity100 == o.opacity100
            && naturalW == o.naturalW
            && naturalH == o.naturalH;
    }
};

inline size_t qHash(const DropShadowCacheKey& k, size_t seed = 0) {
    return qHashMulti(seed, k.assetId, k.pixelsKey, k.sourceSize, k.color,
                      k.distance10, k.angle10, k.blur10, k.opacity100,
                      k.naturalW, k.naturalH);
}

struct CachedDropShadow {
    QImage silhouette;
    double unscaledMargin = 0.0;
    double offsetX = 0.0;
    double offsetY = 0.0;
};

static QHash<DropShadowCacheKey, CachedDropShadow> s_dropShadowCache;

void renderImageDropShadow(QPainter* painter, const ImageLayer& image,
                           const QImage& fullImg)
{
    if (fullImg.isNull())
        return;

    const auto& shadow = image.effects.dropShadow;

    DropShadowCacheKey key;
    key.assetId = image.assetId;
    key.pixelsKey = static_cast<qint64>(fullImg.cacheKey());
    key.sourceSize = fullImg.size();
    key.color = shadow.color.rgba();
    key.distance10 = static_cast<int>(std::round(shadow.distance * 10.0));
    key.angle10 = static_cast<int>(std::round(shadow.angleDeg * 10.0));
    key.blur10 = static_cast<int>(std::round(shadow.blur * 10.0));
    key.opacity100 = static_cast<int>(std::round(shadow.opacity * 100.0));
    key.naturalW = image.naturalWidth;
    key.naturalH = image.naturalHeight;

    auto it = s_dropShadowCache.find(key);
    if (it != s_dropShadowCache.end()) {
        const CachedDropShadow& cached = it.value();
        const QRectF destRect(-cached.unscaledMargin + cached.offsetX,
                              -cached.unscaledMargin + cached.offsetY,
                              image.naturalWidth + cached.unscaledMargin * 2.0,
                              image.naturalHeight + cached.unscaledMargin * 2.0);
        painter->drawImage(destRect, cached.silhouette);
        return;
    }

    // Tal como o outline, a sombra usa o bitmap depois da máscara e dos
    // ajustes; a chave acima distingue também prévias e máscaras revisadas.
    const double rad = qDegreesToRadians(shadow.angleDeg);
    const double offsetX = shadow.distance * std::cos(rad);
    const double offsetY = shadow.distance * std::sin(rad);

    const int maxDim = 1000;
    double scaleDown = 1.0;
    QImage baseImg = fullImg;
    if (fullImg.width() > maxDim || fullImg.height() > maxDim) {
        baseImg = fullImg.scaled(maxDim, maxDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        scaleDown = static_cast<double>(baseImg.width()) / static_cast<double>(fullImg.width());
    }

    const double blurScaled = shadow.blur * scaleDown;
    const int margin = static_cast<int>(std::ceil(blurScaled * 2.0 + 4.0));
    QImage silhouette(baseImg.width() + margin * 2, baseImg.height() + margin * 2,
                      QImage::Format_ARGB32_Premultiplied);
    silhouette.fill(Qt::transparent);

    {
        QPainter sp(&silhouette);
        sp.drawImage(QPoint(margin, margin), baseImg);
        sp.setCompositionMode(QPainter::CompositionMode_SourceIn);
        QColor shadowColor = shadow.color;
        shadowColor.setAlphaF(std::clamp(shadow.opacity, 0.0, 1.0) * shadowColor.alphaF());
        sp.fillRect(silhouette.rect(), shadowColor);
    }

    if (blurScaled > 0.5) {
        silhouette = ImageProcessing::applyBlur(silhouette, blurScaled);
    }

    const double unscaledMargin = margin / scaleDown;

    if (s_dropShadowCache.size() > 32)
        s_dropShadowCache.clear();

    CachedDropShadow entry;
    entry.silhouette = silhouette;
    entry.unscaledMargin = unscaledMargin;
    entry.offsetX = offsetX;
    entry.offsetY = offsetY;
    s_dropShadowCache.insert(key, entry);

    const QRectF destRect(-unscaledMargin + offsetX,
                          -unscaledMargin + offsetY,
                          image.naturalWidth + unscaledMargin * 2.0,
                          image.naturalHeight + unscaledMargin * 2.0);
    painter->drawImage(destRect, silhouette);
}

void applyImageInnerShadow(QImage& target, const ImageInnerShadow& shadow)
{
    if (target.isNull() || !shadow.enabled || shadow.opacity <= 0.0)
        return;

    const double rad = qDegreesToRadians(shadow.angleDeg);
    const double offsetX = shadow.distance * std::cos(rad);
    const double offsetY = shadow.distance * std::sin(rad);

    // Passo 1: Obter a máscara alfa invertida (tudo que está FORA da forma é opaco)
    // Conforme PhotoCraft `crates/compose/src/effects.rs` shadow_map (inner: shape.map(|a| 1.0 - a)):
    const int w = target.width();
    const int h = target.height();

    const double blurRadius = shadow.blur;
    const int margin = static_cast<int>(std::ceil(blurRadius * 2.0 + 8.0));

    // Canvas estendido com a silhueta externa invertida deslocada
    QImage outsideMask(w + margin * 2, h + margin * 2, QImage::Format_ARGB32_Premultiplied);
    outsideMask.fill(QColor(0, 0, 0, 255)); // Tudo fora é 255

    {
        QPainter mp(&outsideMask);
        mp.setCompositionMode(QPainter::CompositionMode_Clear);
        mp.drawImage(QPoint(margin, margin), target);
    }

    // Deslocar a máscara conforme o ângulo/distância da luz
    QImage shifted(outsideMask.size(), outsideMask.format());
    shifted.fill(Qt::transparent);
    {
        QPainter sp(&shifted);
        sp.drawImage(QPointF(offsetX, offsetY), outsideMask);
    }

    if (blurRadius > 0.5) {
        shifted = ImageProcessing::applyBlur(shifted, blurRadius);
    }

    // Colorir a sombra com a cor e opacidade do efeito
    {
        QPainter cp(&shifted);
        cp.setCompositionMode(QPainter::CompositionMode_SourceIn);
        QColor shadowColor = shadow.color;
        shadowColor.setAlphaF(std::clamp(shadow.opacity, 0.0, 1.0) * shadowColor.alphaF());
        cp.fillRect(shifted.rect(), shadowColor);
    }

    // Recortar a sombra interna para dentro da forma da imagem e pintar por cima (Multiply / Normal)
    QPainter p(&target);
    p.setCompositionMode(QPainter::CompositionMode_SourceAtop);
    p.drawImage(QPoint(-margin, -margin), shifted);
}


/// Declaração antecipada de applyAdjustment (definida mais abaixo no arquivo).
QImage applyAdjustment(const QImage& acc, const AdjustmentLayer& adj);

/// Hash do estado da AdjustmentLayer (definido junto de applyAdjustment).
static quint64 adjustmentStateKey(const AdjustmentLayer& adj);

/// Compõe uma lista de camadas (filhos de um grupo) num buffer em espaço
/// de documento, aplicando máscaras de recorte (clipped) e camadas de
/// ajuste. `baseTransform` posiciona os filhos dentro do buffer.
QImage composeLayers(const std::vector<std::unique_ptr<Layer>>& layers,
                     const Document& doc, const QRectF& canvasRect,
                     const RenderOptions& options,
                     const QTransform& baseTransform,
                     const QSize& bufferSize);

/// Algum descendente do grupo exige o caminho de composição (máscara de
/// recorte ou camada de ajuste)? Usado para decidir entre o caminho
/// rápido (desenho direto) e o caminho com buffer.
bool subtreeNeedsCompositing(const GroupLayer* group);

/// Desenha texto ao longo de um caminho (avançado): cada glifo é colocado
/// no ponto do caminho correspondente ao seu avanço, rodado pela tangente.
/// Não aplica efeitos de texto — documento de forma explícita.
void drawTextAlongPath(QPainter* painter, const QFont& font, const QColor& color,
                       const QString& content, const QPainterPath& path,
                       double offsetPct)
{
    if (content.isEmpty() || path.isEmpty())
        return;

    const qreal pathLength = path.length();
    if (pathLength <= 0.0)
        return;

    painter->save();
    painter->setFont(font);
    painter->setPen(color);
    painter->setBrush(Qt::NoBrush);

    const QFontMetricsF metrics(font);
    qreal advance = pathLength * std::clamp(offsetPct, 0.0, 1.0);

    for (int i = 0; i < content.size(); ++i) {
        const QString ch = content.at(i);
        const qreal w = metrics.horizontalAdvance(ch);
        // Texto maior que o caminho: em vez de DESAPARECER (o resto era
        // descartado e o utilizador via o texto sumir sem explicação), os
        // glifos que passam do fim continuam na última posição/tangente —
        // sempre visíveis, como no Photoshop.
        const bool overflow = advance + w > pathLength;
        const qreal mid = overflow ? pathLength : advance + w * 0.5;
        const QPointF point = path.pointAtPercent(mid / pathLength);
        const qreal angle = path.angleAtPercent(mid / pathLength);

        painter->save();
        painter->translate(point);
        painter->rotate(-angle);
        painter->drawText(QPointF(-w * 0.5, -metrics.ascent() * 0.5), ch);
        painter->restore();

        if (overflow)
            break;
        advance += w;
    }
    painter->restore();
}

void applyVectorMaskToBuffer(QImage& buffer, const QImage& vectorMask)
{
    if (buffer.isNull() || vectorMask.isNull())
        return;
    const QImage alphaMask = (vectorMask.format() == QImage::Format_Alpha8)
        ? vectorMask
        : vectorMask.convertToFormat(QImage::Format_Alpha8);
    QPainter mp(&buffer);
    mp.setCompositionMode(QPainter::CompositionMode_DestinationIn);
    mp.drawImage(QRectF(QPointF(0, 0), QSizeF(buffer.size())), alphaMask);
    mp.end();
}

void drawLayerContent(QPainter* painter, const Layer& layer, const Document& doc,
                      const QRectF& canvasRect, const RenderOptions& options);

void drawLayer(QPainter* painter, const Layer& layer, const Document& doc,
               const QRectF& canvasRect, float parentOpacity,
               const RenderOptions& options)
{
    if (!layer.visible)
        return;

    const float effectiveOpacity = parentOpacity * layer.opacity();
    if (effectiveOpacity <= 0.0f)
        return;

    // Grupo: tratado ANTES de aplicar o transform da camada, para que a
    // composição interna use o espaço local do grupo (sem o transform do
    // grupo já embutido).
    if (layer.type() == LayerType::Group) {
        const auto& group = static_cast<const GroupLayer&>(layer);
        if (!subtreeNeedsCompositing(&group) && layer.vectorMask.isNull()) {
            // Sem máscara de recorte nem ajuste interno: caminho direto.
            painter->save();
            painter->setOpacity(effectiveOpacity);
            painter->setCompositionMode(compositionMode(layer.blendMode));
            painter->setTransform(layer.transform.matrix(layer.contentBounds()),
                                  /*combine=*/true);
            for (const auto& child : group.children)
                drawLayer(painter, *child, doc, canvasRect, effectiveOpacity, options);
            painter->restore();
            return;
        }

        // Com recorte/ajuste interno: compõe os filhos num buffer no ESPAÇO
        // LOCAL DO GRUPO (as máscaras valem entre irmãos do mesmo grupo) e
        // depois aplica o transform do grupo ao resultado — exatamente a
        // mesma matemática do caminho direto (grupo ∘ filho).
        const QRectF groupBounds = group.contentBounds();
        if (groupBounds.isEmpty()) {
            painter->save();
            painter->setOpacity(effectiveOpacity);
            painter->setCompositionMode(compositionMode(layer.blendMode));
            painter->setTransform(layer.transform.matrix(layer.contentBounds()),
                                  /*combine=*/true);
            for (const auto& child : group.children)
                drawLayer(painter, *child, doc, canvasRect, effectiveOpacity, options);
            painter->restore();
            return;
        }

        const QSizeF groupSize = groupBounds.size();
        // Origem do buffer = canto do grupo em espaço local: o pixel (0,0) do
        // buffer corresponde a groupBounds.topLeft() do grupo.
        const QTransform childBase = QTransform::fromTranslate(-groupBounds.x(),
                                                              -groupBounds.y());
        QImage composed = composeLayers(group.children, doc, canvasRect, options,
                                        childBase, groupSize.toSize());
        if (composed.isNull())
            return;
        if (layer.maskEnabled)
            applyVectorMaskToBuffer(composed, layer.vectorMask);
        painter->save();
        painter->setOpacity(effectiveOpacity);
        painter->setCompositionMode(compositionMode(layer.blendMode));
        painter->setTransform(layer.transform.matrix(layer.contentBounds()),
                              /*combine=*/true);
        painter->drawImage(groupBounds.topLeft(), composed);
        painter->restore();
        return;
    }

    painter->save();
    painter->setOpacity(effectiveOpacity);
    painter->setCompositionMode(compositionMode(layer.blendMode));
    painter->setTransform(layer.transform.matrix(layer.contentBounds()),
                          /*combine=*/true);
    if (!layer.vectorMask.isNull() && layer.type() != LayerType::Adjustment) {
        QRectF maskBounds = layer.contentBounds();
        if (maskBounds.isEmpty())
            maskBounds = canvasRect;
        const QSize bufSize = clampBufferSize(maskBounds.size().toSize().isEmpty()
            ? layer.vectorMask.size()
            : maskBounds.size().toSize());
        if (!bufSize.isEmpty()) {
            QImage layerBuf(bufSize, QImage::Format_ARGB32_Premultiplied);
            if (!layerBuf.isNull()) {
                layerBuf.fill(Qt::transparent);
                QPainter bufPainter(&layerBuf);
                bufPainter.setRenderHint(QPainter::Antialiasing, true);
                bufPainter.setRenderHint(QPainter::TextAntialiasing, true);
                if (!options.interactive)
                    bufPainter.setRenderHint(QPainter::SmoothPixmapTransform, true);
                bufPainter.translate(-maskBounds.topLeft());
                drawLayerContent(&bufPainter, layer, doc, canvasRect, options);
                bufPainter.end();
                if (layer.maskEnabled)
                    applyVectorMaskToBuffer(layerBuf, layer.vectorMask);
                painter->drawImage(maskBounds.topLeft(), layerBuf);
                painter->restore();
                return;
            }
        }
    }
    drawLayerContent(painter, layer, doc, canvasRect, options);
    painter->restore();
}

void drawLayerContent(QPainter* painter, const Layer& layer, const Document& doc,
                      const QRectF& canvasRect, const RenderOptions& options)
{
    switch (layer.type()) {
    case LayerType::Group:
        //tratado antes do switch (compose/direto) — nada a desenhar aqui.
        break;
    case LayerType::Frame: {
        const auto& frame = static_cast<const FrameLayer&>(layer);
        const QRectF rect = frame.frameRect;
        if (!rect.isEmpty()) {
            painter->save();
            QPainterPath clip;
            clip.addRect(rect);
            painter->setClipPath(clip);
            const QImage img = frame.imageAssetId.isNull()
                                   ? QImage()
                                   : doc.assets().decodedImage(frame.imageAssetId);
            if (!img.isNull()) {
                if (frame.fitMode == 2) {
                    // Stretch: preenche exatamente o rect.
                    painter->drawImage(rect, img);
                } else if (frame.fitMode == 1) {
                    // Contain: cabe inteiro, centrado (letterbox transparente).
                    const double scale = std::min(rect.width() / img.width(),
                                                  rect.height() / img.height());
                    const QSizeF scaled(img.width() * scale, img.height() * scale);
                    const QPointF topLeft = rect.center() - QPointF(scaled.width() / 2.0, scaled.height() / 2.0);
                    painter->drawImage(QRectF(topLeft, scaled), img);
                } else {
                    // Cover-fit centrado, recortado ao rect do quadro.
                    const double scale = std::max(rect.width() / img.width(),
                                                   rect.height() / img.height());
                    const QSizeF scaled(img.width() * scale, img.height() * scale);
                    const QPointF topLeft = rect.center() - QPointF(scaled.width() / 2.0, scaled.height() / 2.0);
                    painter->drawImage(QRectF(topLeft, scaled), img);
                }
            } else {
                // Placeholder: xadrez + cruz diagonal.
                const int cell = 12;
                painter->fillRect(rect, QColor(210, 210, 210));
                painter->setBrush(QColor(185, 185, 185));
                painter->setPen(Qt::NoPen);
                for (int y = 0; y < rect.height(); y += cell) {
                    for (int x = 0; x < rect.width(); x += cell) {
                        if (((x / cell) + (y / cell)) % 2 == 0)
                            continue;
                        painter->fillRect(QRectF(rect.x() + x, rect.y() + y,
                                                  std::min<double>(cell, rect.width() - x),
                                                  std::min<double>(cell, rect.height() - y)),
                                          QColor(185, 185, 185));
                    }
                }
                painter->setPen(QPen(QColor(120, 120, 120), 1.0));
                painter->drawLine(rect.topLeft(), rect.bottomRight());
                painter->drawLine(rect.topRight(), rect.bottomLeft());
            }
            painter->restore();
            painter->save();
            painter->setPen(QPen(QColor(140, 140, 140), 1.0));
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(rect);
            painter->restore();
        }
        break;
    }
    case LayerType::Background: {
        const auto& background = static_cast<const BackgroundLayer&>(layer);
        if (background.gradient.isValid())
            painter->fillRect(canvasRect,
                              gradientBrush(background.gradient, canvasRect));
        else
            painter->fillRect(canvasRect, background.fill);
        break;
    }
    case LayerType::Shape:
        drawShape(painter, static_cast<const ShapeLayer&>(layer));
        break;
    case LayerType::Fill: {
        const auto& fillLayer = static_cast<const FillLayer&>(layer);
        QRectF rect = canvasRect;
        if (fillLayer.kind == FillType::Solid) {
            painter->fillRect(rect, fillLayer.color);
        } else if (fillLayer.kind == FillType::Gradient && fillLayer.gradient.enabled) {
            painter->fillRect(rect, gradientBrush(fillLayer.gradient, rect));
        } else {
            painter->fillRect(rect, fillLayer.color);
        }
        break;
    }
    case LayerType::Adjustment: {
        // Camada de ajuste não desenha pixels próprios; afeta camadas abaixo
        // (aplicado no pipeline de composição). Aqui apenas pulamos.
        break;
    }
    case LayerType::Text: {
        const auto& text = static_cast<const TextLayer&>(layer);
        if (text.content.isEmpty())
            break;

        QFont font(text.fontFamily);
        font.setBold(text.bold);
        font.setItalic(text.italic);
        font.setUnderline(text.underline);
        font.setPointSizeF(text.sizePt > 0 ? text.sizePt : 1.0);
        if (text.letterSpacingPx != 0.0) {
            font.setLetterSpacing(QFont::AbsoluteSpacing, text.letterSpacingPx);
        }

        const bool hasOutline = text.effects.outline.enabled
                                && text.effects.outline.width > 0.0;
        const bool hasShadow = text.effects.shadow.enabled;
        const bool hasGradient = text.effects.gradient.enabled;

        const bool hasTexture = text.effects.texture.enabled
                                && !text.effects.texture.assetId.isNull();
        const bool hasBadge = text.effects.badge.enabled
                              && text.effects.badge.color.alpha() > 0;

        Qt::Alignment alignFlag = Qt::AlignLeft;
        if (text.align == TextAlignment::Center)
            alignFlag = Qt::AlignHCenter;
        else if (text.align == TextAlignment::Right)
            alignFlag = Qt::AlignRight;

        const QRectF drawRect = text.box.isEmpty()
            ? text.contentBounds()
            : QRectF(QPointF(0, 0), text.box);

        const bool isHollow = text.effects.hollow;
        const bool isKnockout = text.effects.knockout;
        const bool customLineHeight = !qFuzzyCompare(text.lineHeightMult, 1.0) && text.lineHeightMult > 0.0;

        // Texto em caminho: só no caminho simples (sem efeitos) — documentado.
        if (text.pathLayerId) {
            if (const Layer* pathSource = doc.findLayer(*text.pathLayerId)) {
                if (pathSource->type() == LayerType::Vector) {
                    const auto* vec = static_cast<const VectorLayer*>(pathSource);
                    if (!vec->nodes.empty()) {
                        QPainterPath path;
                        path.moveTo(vec->nodes.front().position);
                        for (size_t i = 0; i < vec->nodes.size(); ++i) {
                            const VectorNode& n = vec->nodes[i];
                            const VectorNode& next = vec->nodes[(i + 1) % vec->nodes.size()];
                            if (!vec->closed && i + 1 >= vec->nodes.size())
                                break;
                            path.cubicTo(n.position + n.handleOut,
                                         next.position + next.handleIn,
                                         next.position);
                        }
                        // O caminho vive no espaço LOCAL da camada VECTORIAL,
                        // mas o painter está em doc→dispositivo composto com
                        // a matriz da camada de TEXTO. Composição correcta:
                        // textMatrix⁻¹ ∘ vecMatrix traz o caminho para o
                        // espaço local do texto, onde o painter o desenha.
                        // (Sem isto o texto não aparecia: as coordenadas
                        // eram transformadas duas vezes.)
                        const QTransform toTextLocal =
                            layer.transform.matrix(layer.contentBounds()).inverted()
                            * vec->transform.matrix(vec->contentBounds());
                        const QPainterPath pathInTextSpace =
                            toTextLocal.map(path);
                        painter->save();
                        drawTextAlongPath(painter, font, text.color, text.content,
                                          pathInTextSpace, text.pathOffsetPct);
                        painter->restore();
                        break;
                    }
                }
            }
            // Vínculo inválido (caminho removido): cai no desenho normal.
        }

        if (!text.vertical && !hasBadge && !hasOutline && !hasShadow && !hasGradient && !hasTexture && !isHollow && !isKnockout && !customLineHeight) {
            painter->setFont(font);
            painter->setPen(text.color);
            painter->drawText(drawRect,
                              alignFlag | Qt::AlignTop | Qt::TextWordWrap,
                              text.content);
            break;
        }

        // Effects path: build the glyph outline(s), then draw
        // shadow (blurred silhouette) -> outline stroke -> fill/gradient.
        const QFontMetrics metrics(font);
        QStringList lines = text.content.split(QLatin1Char('\n'));
        // Envolver palavras quando houver caixa fixa — sem isso o texto com
        // efeitos ignorava a caixa e transbordava (o caminho simples usa
        // TextWordWrap via drawText). Palavra mais larga que a caixa
        // transborda, igual ao comportamento do drawText.
        if (!text.box.isEmpty() && drawRect.width() > 0.0) {
            QStringList wrapped;
            wrapped.reserve(lines.size());
            for (const QString& paragraph : lines) {
                const QStringList words =
                    paragraph.split(QLatin1Char(' '), Qt::SkipEmptyParts);
                if (words.isEmpty()) {
                    wrapped.append(QString());
                    continue;
                }
                QString current;
                for (const QString& word : words) {
                    const QString candidate =
                        current.isEmpty() ? word
                                          : current + QLatin1Char(' ') + word;
                    if (current.isEmpty()
                        || metrics.horizontalAdvance(candidate) <= drawRect.width()) {
                        current = candidate;
                    } else {
                        wrapped.append(current);
                        current = word;
                    }
                }
                wrapped.append(current);
            }
            lines = std::move(wrapped);
        }
        const double lineSpacing = metrics.lineSpacing() * (text.lineHeightMult > 0.0 ? text.lineHeightMult : 1.0);
        QPainterPath path;
        if (text.vertical) {
            // Colunas da direita para a esquerda; cada coluna empilha os
            // caracteres de cima para baixo, centrados na célula.
            const QStringList columns = text.content.split(QLatin1Char('\n'));
            double cellW = 0.0;
            for (const QString& col : columns)
                for (const QChar ch : col)
                    cellW = qMax(cellW, double(metrics.horizontalAdvance(QString(ch))));
            cellW = qMax(cellW, 1.0);
            const double blockW = cellW * columns.size();
            double blockX = 0.0;
            if (alignFlag == Qt::AlignHCenter)
                blockX = qMax(0.0, (drawRect.width() - blockW) / 2.0);
            else if (alignFlag == Qt::AlignRight)
                blockX = qMax(0.0, drawRect.width() - blockW);
            for (int ci = 0; ci < columns.size(); ++ci) {
                const QString& col = columns[ci];
                const double colX = blockX + (columns.size() - 1 - ci) * cellW;
                double charY = metrics.ascent();
                for (int i = 0; i < col.size(); ) {
                    // Agrupa surrogate pairs para não partir glifos.
                    QString glyph(col.at(i));
                    if (col.at(i).isHighSurrogate() && i + 1 < col.size()
                        && col.at(i + 1).isLowSurrogate()) {
                        glyph.append(col.at(i + 1));
                        i += 2;
                    } else {
                        ++i;
                    }
                    const double gw = metrics.horizontalAdvance(glyph);
                    path.addText(QPointF(colX + (cellW - gw) / 2.0, charY), font, glyph);
                    charY += lineSpacing;
                }
            }
        }
        double lineY = metrics.ascent();
        for (const QString& lineText : text.vertical ? QStringList() : lines) {
            double lineX = 0.0;
            const double lw = metrics.horizontalAdvance(lineText);
            if (alignFlag == Qt::AlignHCenter)
                lineX = qMax(0.0, (drawRect.width() - lw) / 2.0);
            else if (alignFlag == Qt::AlignRight)
                lineX = qMax(0.0, drawRect.width() - lw);

            path.addText(QPointF(lineX, lineY), font, lineText);
            if (font.underline() && lw > 0.0) {
                path.addRect(lineX, lineY + metrics.underlinePos(),
                             lw, std::max(1.0, static_cast<double>(metrics.lineWidth())));
            }
            lineY += lineSpacing;
        }

        if (hasBadge) {
            const auto& badge = text.effects.badge;
            const QRectF pb = path.boundingRect();
            const QRectF badgeRect = pb.adjusted(
                -badge.paddingX, -badge.paddingY,
                badge.paddingX, badge.paddingY);
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);
            painter->setPen(Qt::NoPen);
            painter->setBrush(badge.color);
            painter->drawRoundedRect(badgeRect, badge.cornerRadius, badge.cornerRadius);
            painter->restore();
        }

        if (hasShadow) {
            const auto& shadow = text.effects.shadow;
            const QRectF pb = path.boundingRect();
            const int margin = static_cast<int>(shadow.blur * 3) + 8;
            QImage silhouette(static_cast<int>(pb.width()) + 2 * margin + 2,
                              static_cast<int>(pb.height()) + 2 * margin + 2,
                              QImage::Format_ARGB32_Premultiplied);
            silhouette.fill(Qt::transparent);
            {
                QPainter sp(&silhouette);
                sp.setRenderHint(QPainter::Antialiasing);
                sp.translate(margin - pb.left(), margin - pb.top());
                sp.fillPath(path, shadow.color);
            }
            if (shadow.blur > 0.5) {
                const int k = qMax(2, static_cast<int>(shadow.blur));
                QImage small = silhouette.scaled(
                    qMax(1, silhouette.width() / k),
                    qMax(1, silhouette.height() / k),
                    Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                silhouette = small.scaled(silhouette.size(),
                                          Qt::IgnoreAspectRatio,
                                          Qt::SmoothTransformation);
            }
            painter->drawImage(
                pb.topLeft() - QPointF(margin, margin)
                    + QPointF(shadow.offsetX, shadow.offsetY),
                silhouette);
        }

        // Knockout / Chroma Cut mode: remove as camadas de trás no formato do texto
        if (isKnockout) {
            painter->setCompositionMode(QPainter::CompositionMode_Clear);
            painter->fillPath(path, Qt::transparent);
            painter->setCompositionMode(compositionMode(layer.blendMode));
        }

        if (hasGradient && !isHollow) {
            const auto& grad = text.effects.gradient;
            const QRectF b = path.boundingRect();
            if (grad.type == 1) { // Radial
                QRadialGradient rg(b.center(), qMax(b.width(), b.height()) / 2.0);
                rg.setColorAt(0.0, grad.startColor);
                rg.setColorAt(1.0, grad.endColor);
                painter->fillPath(path, rg);
            } else { // Linear
                const double rad = qDegreesToRadians(grad.angleDeg);
                const QPointF c = b.center();
                const double halfDiag = std::hypot(b.width(), b.height()) / 2.0;
                const QPointF p1 = c - QPointF(std::cos(rad) * halfDiag, std::sin(rad) * halfDiag);
                const QPointF p2 = c + QPointF(std::cos(rad) * halfDiag, std::sin(rad) * halfDiag);
                QLinearGradient lg(p1, p2);
                lg.setColorAt(0.0, grad.startColor);
                lg.setColorAt(1.0, grad.endColor);
                painter->fillPath(path, lg);
            }
        } else if (hasTexture && !isHollow) {
            const QImage texImg = options.interactive
                ? doc.assets().previewImage(text.effects.texture.assetId)
                : doc.assets().decodedImage(text.effects.texture.assetId);
            if (!texImg.isNull()) {
                const QRectF b = path.boundingRect();
                painter->save();
                painter->setClipPath(path, Qt::ReplaceClip);
                const double texOpacity = std::clamp(text.effects.texture.opacity, 0.0, 1.0);
                if (texOpacity < 1.0) {
                    painter->setOpacity(painter->opacity() * texOpacity);
                }
                painter->drawImage(b, texImg);
                painter->restore();
            } else {
                painter->fillPath(path, text.color);
            }
        } else if (!isHollow) {
            if (text.color.alpha() > 0) {
                painter->fillPath(path, text.color);
            }
        }

        // Desenha o contorno por cima da cor/transparência para acabamento perfeito
        if (hasOutline) {
            const QPen outlinePen(text.effects.outline.color,
                                  text.effects.outline.width,
                                  Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            painter->strokePath(path, outlinePen);
        }
        break;
    }
    case LayerType::Image: {
        const auto& image = static_cast<const ImageLayer&>(layer);
        QImage pixels;
        if (options.previewLayerId == image.id() && !options.previewImage.isNull()) {
            pixels = options.previewImage;
        } else if (options.interactive) {
            // Preview interactiva: cache mais barata e frames mais leves em
            // fotos pesadas, mas nunca abaixo da resolução em píxeis de
            // dispositivo a que a camada é desenhada (transform do painter já
            // inclui zoom × escala da camada) — senão ampliações ficam
            // desfocadas durante qualquer gesto.
            const QTransform pt = painter->transform();
            const double scaleX = std::hypot(pt.m11(), pt.m21());
            const double scaleY = std::hypot(pt.m12(), pt.m22());
            const int needed = static_cast<int>(std::ceil(std::max(
                image.naturalWidth * scaleX, image.naturalHeight * scaleY)));
            pixels = doc.assets().previewImage(image.assetId, std::max(1200, needed));
        } else {
            pixels = doc.assets().decodedImage(image.assetId);
        }
        if (!pixels.isNull()) {
            QImage maskedPixels = pixels;
            if (!image.alphaMask.isNull() && image.maskEnabled) {
                const qint64 sourceKey = static_cast<qint64>(pixels.cacheKey());
                const qint64 maskKey = static_cast<qint64>(image.alphaMask.cacheKey());
                if (image.alphaMask.size() == pixels.size()) {
                    // Caminho full-res: bitmap e máscara no mesmo tamanho.
                    if (image.maskedRenderCache.isNull()
                        || image.maskedRenderSourceKey != sourceKey
                        || image.maskedRenderMaskKey != maskKey
                        || image.maskedRenderCache.size() != pixels.size()) {
                        // We write straight RGBA values below. Using a premultiplied
                        // buffer here corrupts partially masked pixels (white/black
                        // halos and blocks), so keep the non-premultiplied format.
                        QImage composed = pixels.convertToFormat(QImage::Format_ARGB32);
                        const QImage mask = image.alphaMask.convertToFormat(QImage::Format_Alpha8);
                        for (int y = 0; y < composed.height(); ++y) {
                            QRgb* dst = reinterpret_cast<QRgb*>(composed.scanLine(y));
                            const uchar* src = mask.constScanLine(y);
                            for (int x = 0; x < composed.width(); ++x)
                                dst[x] = qRgba(qRed(dst[x]), qGreen(dst[x]), qBlue(dst[x]),
                                               (qAlpha(dst[x]) * src[x]) / 255);
                        }
                        image.maskedRenderCache = std::move(composed);
                        image.maskedRenderSourceKey = sourceKey;
                        image.maskedRenderMaskKey = maskKey;
                    }
                    maskedPixels = image.maskedRenderCache;
                } else {
                    // Modo interativo: `pixels` é o preview downscaled (≤2048px)
                    // e a máscara é full-res. A máscara TEM de ser reduzida e
                    // aplicada também aqui — antes era simplesmente ignorada e
                    // a imagem voltava a aparecer como era antes da edição
                    // (fundo removido / máscara / recorte por máscara) sempre
                    // que o usuário segurava o mouse.
                    if (image.maskedPreviewCache.isNull()
                        || image.maskedPreviewSourceKey != sourceKey
                        || image.maskedPreviewMaskKey != maskKey
                        || image.maskedPreviewCache.size() != pixels.size()) {
                        QImage composed = pixels.convertToFormat(QImage::Format_ARGB32);
                        QImage mask = image.alphaMask.convertToFormat(QImage::Format_Alpha8)
                                          .scaled(pixels.size(), Qt::IgnoreAspectRatio,
                                                  Qt::SmoothTransformation);
                        for (int y = 0; y < composed.height(); ++y) {
                            QRgb* dst = reinterpret_cast<QRgb*>(composed.scanLine(y));
                            const uchar* src = mask.constScanLine(y);
                            for (int x = 0; x < composed.width(); ++x)
                                dst[x] = qRgba(qRed(dst[x]), qGreen(dst[x]), qBlue(dst[x]),
                                               (qAlpha(dst[x]) * src[x]) / 255);
                        }
                        image.maskedPreviewCache = std::move(composed);
                        image.maskedPreviewSourceKey = sourceKey;
                        image.maskedPreviewMaskKey = maskKey;
                    }
                    maskedPixels = image.maskedPreviewCache;
                }
            }
            if (!image.blendIf.isDefault()) {
                maskedPixels = applyBlendIf(maskedPixels, image.blendIf);
            }

            // Conversão de espaço de cor: se a camada tem um espaço de cor
            /// diferente do documento, converte os pixels antes de aplicar
            // ajustes e efeitos visuais.
            if (image.colorSpace != doc.colorSpace() && isColorConversionSupported(image.colorSpace, doc.colorSpace())) {
                maskedPixels = convertColorSpace(maskedPixels, image.colorSpace, doc.colorSpace());
            }

            // Ajuste não destrutivo vinculado a esta camada de imagem.
            // Os parâmetros do AdjustmentLayer são aplicados sobre os pixels
            // em tempo real, sem modificar o asset subjacente. O resultado é
            // cacheado na própria camada (chave = bitmap de entrada + estado
            // do ajuste): antes, cada repaint recalculava o ajuste inteiro —
            // era a lentidão depois de aplicar um ajuste na aba Imagem.
            if (image.adjustmentLayerId) {
                // A camada de ajuste invisível não produz efeito (como no
                // Photoshop) — e a chave da cache inclui a visibilidade.
                if (const auto* adj = doc.findAdjustmentLayer(*image.adjustmentLayerId);
                    adj && adj->visible) {
                    const qint64 inKey = static_cast<qint64>(maskedPixels.cacheKey());
                    const quint64 adjKey = adjustmentStateKey(*adj);
                    if (image.adjustedRenderCache.isNull()
                        || image.adjustedRenderSourceKey != inKey
                        || image.adjustedRenderAdjKey != adjKey
                        || image.adjustedRenderCache.size() != maskedPixels.size()) {
                        image.adjustedRenderCache = applyAdjustment(maskedPixels, *adj);
                        image.adjustedRenderSourceKey = inKey;
                        image.adjustedRenderAdjKey = adjKey;
                    }
                    maskedPixels = image.adjustedRenderCache;
                }
            }

            const QRectF targetRect(0, 0, image.naturalWidth, image.naturalHeight);

            // Efeito Sombra Projetada (Drop Shadow)
            if (image.effects.dropShadow.enabled) {
                renderImageDropShadow(painter, image, maskedPixels);
            }

            // Efeito Contorno / Glow ("Sticker Effect")
            if (image.effects.outline.enabled && image.effects.outline.width > 0.0) {
                renderImageOutline(painter, image, maskedPixels);
            }

            // Efeito Sobreposição de Cor (Color Overlay - Photoshop Style)
            if (image.effects.colorOverlay.enabled && image.effects.colorOverlay.opacity > 0.0) {
                QImage tinted = maskedPixels.convertToFormat(QImage::Format_ARGB32_Premultiplied);
                QPainter tip(&tinted);
                tip.setCompositionMode(QPainter::CompositionMode_SourceIn);
                QColor overlayCol = image.effects.colorOverlay.color;
                overlayCol.setAlphaF(std::clamp(image.effects.colorOverlay.opacity, 0.0, 1.0) * overlayCol.alphaF());
                tip.fillRect(tinted.rect(), overlayCol);
                tip.end();

                QPainter blendP(&maskedPixels);
                blendP.drawImage(0, 0, tinted);
            }

            // Efeito Sombra Interna (Inner Shadow - Photoshop / PhotoCraft Style)
            if (image.effects.innerShadow.enabled && image.effects.innerShadow.opacity > 0.0) {
                applyImageInnerShadow(maskedPixels, image.effects.innerShadow);
            }

            // Fill Opacity: o conteúdo é desenhado com o fator de
            // preenchimento; os efeitos acima usaram a opacidade total.
            {
                const qreal prevOpacity = painter->opacity();
                painter->setOpacity(prevOpacity * std::clamp(image.fillOpacity(), 0.0f, 1.0f));
                painter->drawImage(targetRect, maskedPixels);
                painter->setOpacity(prevOpacity);
            }
        } else {
            // Placeholder while the asset has no decoded pixels.
            painter->fillRect(
                QRectF(0, 0, image.naturalWidth, image.naturalHeight),
                QColor(0x3a, 0x3b, 0x40));
        }
        break;
    }

    case LayerType::Vector: {
        const auto& vector = static_cast<const VectorLayer&>(layer);
        // Caminho vazio mas com nós: deriva dos nós (camadas antigas ou
        // criadas por código sem sincronizar) em vez de desenhar nada.
        if (vector.path.isEmpty() && vector.nodes.size() < 2)
            break;
        QPainterPath base = vector.path;
        if (base.isEmpty()) {
            base.moveTo(vector.nodes.front().position);
            for (size_t i = 0; i < vector.nodes.size(); ++i) {
                const VectorNode& n = vector.nodes[i];
                const VectorNode& next = vector.nodes[(i + 1) % vector.nodes.size()];
                if (!vector.closed && i + 1 >= vector.nodes.size())
                    break;
                base.cubicTo(n.position + n.handleOut, next.position + next.handleIn,
                             next.position);
            }
            if (vector.closed)
                base.closeSubpath();
        }
        QPen pen(vector.stroke, vector.strokeWidth);
        pen.setCosmetic(false);
        if (vector.strokeEnabled)
            painter->setPen(pen);
        else
            painter->setPen(Qt::NoPen);
        if (vector.fillEnabled)
            painter->setBrush(vector.fill);
        else
            painter->setBrush(Qt::NoBrush);
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->drawPath(base);
        break;
    }
    }
}

} // namespace

namespace {

/// Algum descendente do grupo exige o caminho de composição (máscara de
/// recorte ou camada de ajuste)?
bool subtreeNeedsCompositing(const GroupLayer* group)
{
    for (const auto& child : group->children) {
        if (!child->visible)
            continue;
        if (child->clipped)
            return true;
        if (blendmodes::isCustomBlend(child->blendMode))
            return true; // custom per-pixel blend needs accumulated backdrop
        if (child->type() == LayerType::Adjustment) {
            // Ajuste LINKADO a uma imagem (sourceLayerId) é aplicado no nível
            // da própria imagem (drawLayer) — não precisa do buffer acumulado
            // e não deve ser aplicado de novo no caminho de composição.
            const auto* adj = static_cast<const AdjustmentLayer*>(child.get());
            if (adj->sourceLayerId.has_value())
                continue;
            return true;
        }
        if (child->type() == LayerType::Group
            && subtreeNeedsCompositing(static_cast<const GroupLayer*>(child.get())))
            return true;
    }
    return false;
}

/// Precisa do caminho de composição com buffer? Sim quando há camada
/// recortada (clipped) OU camada de ajuste visível na raiz — ambas exigem
/// acesso ao acumulado das camadas abaixo.
bool needsCompositing(const GroupLayer* root)
{
    return subtreeNeedsCompositing(root);
}

/// Hash do estado completo de uma AdjustmentLayer (kind + opacidade +
/// parâmetros) — chave da cache do resultado ajustado no ImageLayer.
static quint64 adjustmentStateKey(const AdjustmentLayer& adj)
{
    quint64 h = 1469598103934665603ULL;
    auto mix = [&h](quint64 v) {
        h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    };
    mix(static_cast<quint64>(adj.kind));
    mix(static_cast<quint64>(adj.opacity() * 100000.0f));
    mix(adj.visible ? 1 : 0);
    mix(adj.parameters.size());
    for (const auto& [k, v] : adj.parameters) {
        mix(qHash(k));
        quint64 bits = 0;
        static_assert(sizeof(bits) == sizeof(v));
        std::memcpy(&bits, &v, sizeof(bits));
        mix(bits);
    }
    return h;
}

/// Aplica o efeito da camada de ajuste ao acumulado (Photocraft: a camada
/// de ajuste processa tudo abaixo dela na pilha). A força do efeito é a
/// opacidade da camada (Photoshop: 100% = efeito total, 0% = nada).
QImage applyAdjustment(const QImage& acc, const AdjustmentLayer& adj)
{
    const float strength = std::clamp(adj.opacity(), 0.0f, 1.0f);
    const QImage adjusted = applyAdjustmentParameters(acc, adj.kind, adj.parameters, strength);
    if (!adj.vectorMask.isNull() && adj.vectorMask.size() == acc.size())
        return SelectionOperations::applySelectionMask(acc, adjusted, adj.vectorMask);
    return adjusted;
}

/// Compõe uma lista de camadas (filhos de um grupo) num buffer, aplicando
/// o semântica de máscara de recorte do Photoshop:
///
///  * uma camada com `clipped=true` só aparece onde as camadas ABAIXO
///    dela (dentro do mesmo grupo) têm alfa — é recortada com
///    CompositionMode_DestinationIn contra o acumulado;
///  * uma camada de ajuste (Adjustment) processa o acumulado até ali;
///  * camadas normais são desenhadas direto no acumulado.
///
/// `baseTransform` posiciona as camadas dentro do buffer e `bufferSize` dá
/// as dimensões do buffer (o grupo pode ter origem negativa, por isso o
/// buffer é relativo ao bounds do grupo, não à origem do documento).
QImage composeLayers(const std::vector<std::unique_ptr<Layer>>& layers,
                     const Document& doc, const QRectF& canvasRect,
                     const RenderOptions& options,
                     const QTransform& baseTransform,
                     const QSize& bufferSize)
{
    Q_UNUSED(canvasRect); // o recorte local do buffer é localRect, abaixo
    const QSize clampedSize = clampBufferSize(bufferSize);
    if (clampedSize.isEmpty())
        return {};

    QImage acc(clampedSize, QImage::Format_ARGB32_Premultiplied);
    if (acc.isNull())
        return {};
    acc.fill(Qt::transparent);

    // O buffer vive no espaço do grupo pai (ver `baseTransform`), então o
    // "canvas" dos filhos é o retângulo do próprio buffer — não o canvas do
    // documento (que só coincide no nível raiz).
    const QRectF localRect(0, 0, clampedSize.width(), clampedSize.height());

    QImage temp;
    // Alfa da camada BASE do grupo de recorte: a última camada não-recortada
    // visível desenhada abaixo. É o que o Photoshop usa — usar o alfa de
    // TODO o acumulado daria o resultado errado (uma camada de fundo opaca
    // abaixo tornaria o recorte inútil).
    QImage baseAlpha;
    {
        QPainter accPainter(&acc);
        accPainter.setRenderHint(QPainter::Antialiasing, true);
        accPainter.setRenderHint(QPainter::TextAntialiasing, true);
        if (!options.interactive)
            accPainter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        accPainter.setClipRect(localRect);
        accPainter.setTransform(baseTransform);

        // Camadas recortadas consecutively partilham a MESMA base: a
        // primeira não-recortada visível imediatamente abaixo do grupo de
        // recorte. Mantém o índice da última camada não-recortada para
        // saber onde termina o grupo.
        int lastNonClippedIndex = -1;

        for (int index = 0; index < static_cast<int>(layers.size()); ++index) {
            const auto& child = layers[static_cast<std::size_t>(index)];
            if (!child->visible)
                continue;

            if (child->type() == LayerType::Adjustment) {
                // Ajuste linkado a uma imagem é aplicado no nível da imagem
                // (drawLayer) — aqui só valem os ajustes SOLTOS na pilha.
                // Aplicar os dois seria 2× o efeito (bug detetado por bench).
                const auto* adjLayer = static_cast<const AdjustmentLayer*>(child.get());
                if (adjLayer->sourceLayerId.has_value())
                    continue;
                // Camada de ajuste: processa o ACUMULADO (tudo abaixo
                // dela na pilha), como o engine do PhotoCraft. O
                // painter precisa ser encerrado antes de substituir o
                // buffer — QPainter segura os bits da QImage antiga.
                accPainter.end();
                acc = applyAdjustment(
                    acc, static_cast<const AdjustmentLayer&>(*child));
                accPainter.begin(&acc);
                accPainter.setRenderHint(QPainter::Antialiasing, true);
                accPainter.setRenderHint(QPainter::TextAntialiasing, true);
                if (!options.interactive)
                    accPainter.setRenderHint(QPainter::SmoothPixmapTransform, true);
                accPainter.setClipRect(localRect);
                accPainter.setTransform(baseTransform);
                continue;
            }

            if (child->clipped) {
                // Recorta pela alfa da camada BASE: a última camada
                // não-recortada visível desenhada abaixo. Sem base, a
                // camada recortada fica invisível — como no Photoshop.
                if (baseAlpha.isNull())
                    continue;

                // Renderiza a camada ISOLADA e recorta com a alfa da base.
                if (temp.size() != bufferSize
                    || temp.format() != QImage::Format_ARGB32_Premultiplied) {
                    temp = QImage(bufferSize, QImage::Format_ARGB32_Premultiplied);
                }
                if (temp.isNull())
                    continue;
                temp.fill(Qt::transparent);
                {
                    QPainter tp(&temp);
                    tp.setRenderHint(QPainter::Antialiasing, true);
                    tp.setRenderHint(QPainter::TextAntialiasing, true);
                    if (!options.interactive)
                        tp.setRenderHint(QPainter::SmoothPixmapTransform, true);
                    tp.setClipRect(localRect);
                    tp.setTransform(baseTransform);
                    drawLayer(&tp, *child, doc, localRect, 1.0f, options);
                }
                QPainter masker(&temp);
                masker.setCompositionMode(
                    QPainter::CompositionMode_DestinationIn);
                masker.drawImage(0, 0, baseAlpha);
                masker.end();
                // Clipped layers still honor their blend mode against the
                // accumulated backdrop (rendered onto transparent + clipped
                // to base alpha); previously clipped output was always
                // source-over.
                if (blendmodes::isCustomBlend(child->blendMode)) {
                    const QImage accBefore = acc.copy();
                    QImage outPm = blendmodes::blendCustomCanvas(
                        accBefore, temp, child->blendMode);
                    accPainter.save();
                    accPainter.resetTransform();
                    // O clip foi definido em espaço transformado (buffer
                    // reduzido no modo interativo): sem o repor aqui, o
                    // drawImage ficava recortado a uma fração do buffer.
                    accPainter.setClipRect(QRectF(0, 0, outPm.width(), outPm.height()));
                    accPainter.setCompositionMode(QPainter::CompositionMode_Source);
                    accPainter.drawImage(0, 0, outPm);
                    accPainter.restore();
                } else {
                    accPainter.setCompositionMode(compositionMode(child->blendMode));
                    accPainter.drawImage(0, 0, temp);
                    accPainter.setCompositionMode(QPainter::CompositionMode_SourceOver);
                }
                continue;
            }

            // Camada normal: desenha no acumulado. A rasterização isolada
            // só é precisa quando (a) a camada tem blend personalizado
            // (mistura contra o acumulado) ou (b) ela é a base de alfa de
            // um recorte seguinte. Antes TODAS as camadas eram
            // rasterizadas duas vezes (isolada + direto no acumulado).
            const bool customBlend = blendmodes::isCustomBlend(child->blendMode);
            bool neededAsBase = false;
            if (!customBlend) {
                for (int j = index + 1; j < static_cast<int>(layers.size()); ++j) {
                    const auto& next = layers[static_cast<std::size_t>(j)];
                    if (!next || !next->visible)
                        continue;
                    if (next->type() == LayerType::Adjustment)
                        continue; // ajustes não substituem a base de alfa
                    neededAsBase = next->clipped;
                    break;
                }
            }
            QImage rendered;
            if (customBlend || neededAsBase) {
                rendered = QImage(bufferSize, QImage::Format_ARGB32_Premultiplied);
                if (!rendered.isNull()) {
                    rendered.fill(Qt::transparent);
                    {
                        QPainter rp(&rendered);
                        rp.setRenderHint(QPainter::Antialiasing, true);
                        rp.setRenderHint(QPainter::TextAntialiasing, true);
                        if (!options.interactive)
                            rp.setRenderHint(QPainter::SmoothPixmapTransform, true);
                        rp.setClipRect(localRect);
                        rp.setTransform(baseTransform);
                        drawLayer(&rp, *child, doc, localRect, 1.0f, options);
                    }
                    baseAlpha = rendered;
                }
            }
            lastNonClippedIndex = index;
            if (blendmodes::isCustomBlend(child->blendMode) && !rendered.isNull()) {
                // Custom per-pixel blend against accumulated backdrop
                // (Qt QPainter has no Hue/Saturation/Color/Luminosity/
                // Linear*/Vivid/Pin/HardMix/Darker/Lighter modes).
                const QImage accBefore = acc.copy();
                QImage outPm = blendmodes::blendCustomCanvas(
                    accBefore, rendered, child->blendMode);
                accPainter.save();
                accPainter.resetTransform();
                accPainter.setClipRect(QRectF(0, 0, outPm.width(), outPm.height()));
                accPainter.setCompositionMode(QPainter::CompositionMode_Source);
                accPainter.drawImage(0, 0, outPm);
                accPainter.restore();
            } else {
                drawLayer(&accPainter, *child, doc, localRect, 1.0f, options);
            }
        }
        Q_UNUSED(lastNonClippedIndex);
    }
    return acc;
}

} // namespace

/// Entrada livre histórica: delega no renderer por omissão (com cache), para
/// que todos os chamadores actuais — canvas, exporters, smoke test —
/// beneficiem do cache sem mudar uma linha.
void renderDocument(const Document& doc, QPainter* painter,
                    const QTransform& docToDevice, const RenderOptions& options)
{
    defaultRenderer().renderDocument(doc, painter, docToDevice, options);
}

void SoftwareRenderer::renderDocument(const Document& doc, QPainter* painter,
                                     const QTransform& docToDevice,
                                     const RenderOptions& options)
{
    const QRectF canvasRect(0, 0, doc.width(), doc.height());
    const QRectF canvasOnDevice = docToDevice.mapRect(canvasRect);

    if (options.drawCheckerboard)
        drawCheckerboard(painter, canvasOnDevice, options);

    const GroupLayer* root = doc.rootGroup();

    if (!needsCompositing(root)) {
        // Caminho rápido (sem camadas recortadas): desenha direto no painter,
        // como sempre funcionou — com hipótese de cache por camada.
        painter->save();
        painter->setTransform(docToDevice);
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setRenderHint(QPainter::TextAntialiasing, true);
        if (!options.interactive)
            painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter->setClipRect(canvasRect);
        for (const auto& child : root->children) {
            // O hook devolve false quando não cacheou (ou quando a camada
            // não é cacheável) — aí o desenho normal segue.
            if (drawCachedLayer(painter, *child, doc, canvasRect, docToDevice,
                                canvasOnDevice, options))
                continue;
            drawLayer(painter, *child, doc, canvasRect, 1.0f, options);
        }
        painter->restore();
    } else {
        // Caminho de composição (Photoshop clipping mask): uma camada com
        // clipped=true só aparece onde as camadas ABAIXO dela têm alfa.
        // Acumulamos tudo num buffer em coordenadas de documento e
        // recortamos cada camada clipped com DestinationIn contra o
        // acumulado (o PhotoCraft faz o mesmo no engine).
        if (doc.width() <= 0 || doc.height() <= 0)
            return;

        const QSize docSize(doc.width(), doc.height());

        // No modo interativo (arrasto de camada/handles) o buffer de composição
        // pode ser reduzido e não entra na cache de compósito: cada frame de
        // arrasto tem revisão nova, e o ajuste píxel-a-píxel sobre o buffer em
        // tamanho cheio era o que travava a UI com ajustes na pilha.
        // A redução NUNCA fica abaixo da resolução em píxeis de dispositivo
        // do rect do documento no ecrã: com o tecto fixo de 1200 px, um
        // documento grande visualizado a 100%+ saía do buffer reduzido e era
        // esticado de volta — ecrã inteiro desfocado/distórcido durante
        // qualquer interação com ajustes na pilha.
        QSize bufferSize = docSize;
        QTransform baseTransform;
        const double docLong = qMax(docSize.width(), docSize.height());
        const double deviceLong = std::ceil(std::max(canvasOnDevice.width(),
                                                     canvasOnDevice.height()));
        const double targetLong = std::max(1200.0, deviceLong);
        const bool downscale = options.interactive && docLong > targetLong;
        if (downscale) {
            const double f = targetLong / docLong;
            bufferSize = QSize(qMax(1, int(docSize.width() * f)),
                               qMax(1, int(docSize.height() * f)));
            baseTransform.scale(f, f);
        }

        // Cache do compósito (só fora do modo interativo): documentos com
        // recortes/ajustes eram reconstruídos por inteiro em CADA pintura.
        if (!options.interactive
            && compositeFromCache(painter, doc, docToDevice, canvasOnDevice, docSize,
                                  options)) {
            painter->save();
            painter->resetTransform();
            painter->setPen(QPen(options.canvasBorder, 1.0));
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(canvasOnDevice);
            painter->restore();
            return;
        }

        const QImage acc = composeLayers(root->children, doc, canvasRect, options,
                                         baseTransform, bufferSize);
        if (acc.isNull())
            return;

        if (!options.interactive)
            storeComposite(acc, doc, docSize, docToDevice, options);

        painter->save();
        painter->setTransform(docToDevice);
        painter->setClipRect(canvasRect);
        // Sempre suavizado: quando o buffer foi reduzido, esticá-lo de volta
        // com nearest-neighbour (modo interactivo) pixelava/distórcia a tela.
        painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
        if (downscale) {
            // buffer reduzido → esticar de volta para o tamanho do documento
            painter->drawImage(QRectF(0, 0, docSize.width(), docSize.height()),
                               acc, QRectF(QPointF(0, 0), bufferSize));
        } else {
            painter->drawImage(0, 0, acc);
        }
        painter->restore();
    }

    painter->save();
    painter->resetTransform();
    painter->setPen(QPen(options.canvasBorder, 1.0));
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(canvasOnDevice);
    painter->restore();
}

void renderSiblingLayers(const Document& doc, const QList<QUuid>& layerIds,
                         QPainter* painter, const RenderOptions& options)
{
    if (!painter || layerIds.isEmpty())
        return;

    const QRectF canvasRect(0, 0, doc.width(), doc.height());
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setRenderHint(QPainter::TextAntialiasing, true);
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter->setClipRect(canvasRect);

    // Keep document paint order, rather than the row-click order.
    GroupLayer* parent = doc.parentOf(layerIds.first());
    if (!parent) {
        painter->restore();
        return;
    }

    // Alguma camada selecionada com blend personalizado: compõe os
    // irmãos num acumulador para misturar contra o backdrop real (o
    // caminho direto desenharia SourceOver, ignorando o modo).
    const bool anyCustom = std::any_of(parent->children.begin(), parent->children.end(),
        [&](const std::unique_ptr<Layer>& c) {
            return c && layerIds.contains(c->id()) && blendmodes::isCustomBlend(c->blendMode);
        });
    if (anyCustom) {
        const QSize bufSize(doc.width(), doc.height());
        QImage acc(bufSize, QImage::Format_ARGB32_Premultiplied);
        acc.fill(Qt::transparent);
        QPainter ap(&acc);
        ap.setRenderHint(QPainter::Antialiasing, true);
        ap.setRenderHint(QPainter::TextAntialiasing, true);
        ap.setRenderHint(QPainter::SmoothPixmapTransform, true);
        ap.setClipRect(canvasRect);
        for (const auto& child : parent->children) {
            if (!child || !layerIds.contains(child->id()) || !child->visible)
                continue;
            const bool custom = blendmodes::isCustomBlend(child->blendMode);
            if (!child->clipped && !custom) {
                drawLayer(&ap, *child, doc, canvasRect, 1.0f, options);
                continue;
            }
            QImage temp(bufSize, QImage::Format_ARGB32_Premultiplied);
            temp.fill(Qt::transparent);
            {
                QPainter tp(&temp);
                tp.setRenderHint(QPainter::Antialiasing, true);
                tp.setRenderHint(QPainter::TextAntialiasing, true);
                tp.setRenderHint(QPainter::SmoothPixmapTransform, true);
                tp.setClipRect(canvasRect);
                drawLayer(&tp, *child, doc, canvasRect, 1.0f, options);
            }
            if (child->clipped) {
                const Layer* base = nullptr;
                int childIdx = -1;
                for (int i = 0; i < static_cast<int>(parent->children.size()); ++i) {
                    if (parent->children[static_cast<std::size_t>(i)] == child) { childIdx = i; break; }
                }
                for (int i = childIdx - 1; i >= 0; --i) {
                    const auto* cand = parent->children[static_cast<std::size_t>(i)].get();
                    if (cand && cand->visible && !cand->clipped) { base = cand; break; }
                }
                if (!base)
                    continue;
                QImage baseAlpha(bufSize, QImage::Format_ARGB32_Premultiplied);
                baseAlpha.fill(Qt::transparent);
                {
                    QPainter bp(&baseAlpha);
                    bp.setRenderHint(QPainter::Antialiasing, true);
                    bp.setRenderHint(QPainter::TextAntialiasing, true);
                    bp.setClipRect(canvasRect);
                    drawLayer(&bp, *base, doc, canvasRect, 1.0f, options);
                }
                QPainter masker(&temp);
                masker.setCompositionMode(QPainter::CompositionMode_DestinationIn);
                masker.drawImage(0, 0, baseAlpha);
                masker.end();
            }
            if (custom) {
                const QImage out = blendmodes::blendCustomCanvas(acc.copy(), temp, child->blendMode);
                ap.save();
                ap.setCompositionMode(QPainter::CompositionMode_Source);
                ap.drawImage(0, 0, out);
                ap.restore();
            } else {
                ap.drawImage(0, 0, temp);
            }
        }
        ap.end();
        painter->drawImage(0, 0, acc);
        painter->restore();
        return;
    }

    for (const auto& child : parent->children) {
        if (!layerIds.contains(child->id()))
            continue;

        if (!child->clipped) {
            drawLayer(painter, *child, doc, canvasRect, 1.0f, options);
            continue;
        }

        // Camada recortada: o conteúdo exportado é o da própria camada,
        // mas recortado pelo ALFA da camada base (a primeira camada não
        // recortada abaixo dela no mesmo grupo) — como no Photoshop.
        const int index = [&] {
            for (int i = 0; i < static_cast<int>(parent->children.size()); ++i) {
                if (parent->children[static_cast<std::size_t>(i)]->id() == child->id())
                    return i;
            }
            return -1;
        }();
        if (index < 0)
            continue;
        const Layer* base = nullptr;
        for (int i = index - 1; i >= 0; --i) {
            const auto* candidate = parent->children[static_cast<std::size_t>(i)].get();
            if (!candidate->visible || candidate->clipped)
                continue;
            base = candidate;
            break;
        }
        if (!base)
            continue; // sem base visível: nada a recortar

        const QSize bufSize(doc.width(), doc.height());
        QImage baseAlpha(bufSize, QImage::Format_ARGB32_Premultiplied);
        baseAlpha.fill(Qt::transparent);
        {
            QPainter bp(&baseAlpha);
            bp.setRenderHint(QPainter::Antialiasing, true);
            bp.setRenderHint(QPainter::TextAntialiasing, true);
            bp.setClipRect(canvasRect);
            drawLayer(&bp, *base, doc, canvasRect, 1.0f, options);
        }

        QImage clipped(bufSize, QImage::Format_ARGB32_Premultiplied);
        clipped.fill(Qt::transparent);
        {
            QPainter cp(&clipped);
            cp.setRenderHint(QPainter::Antialiasing, true);
            cp.setRenderHint(QPainter::TextAntialiasing, true);
            cp.setClipRect(canvasRect);
            drawLayer(&cp, *child, doc, canvasRect, 1.0f, options);
        }

        QPainter masker(&clipped);
        masker.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        masker.drawImage(0, 0, baseAlpha);
        masker.end();

        painter->drawImage(0, 0, clipped);
    }
    painter->restore();
}

void clearRendererCaches()
{
    s_outlineCache.clear();
    s_dropShadowCache.clear();
    s_checkerboardCache.clear();
    defaultRenderer().clearCaches();
}

void invalidateLayerCache(const QUuid& layerId)
{
    defaultRenderer().invalidateLayer(layerId);
}

void invalidateAllLayerCaches()
{
    defaultRenderer().invalidateAllLayers();
}

bool SoftwareRenderer::drawCachedLayer(QPainter*, const Layer&, const Document&,
                                       const QRectF&, const QTransform&,
                                       const QRectF&, const RenderOptions&)
{
    return false;   // o renderer base não cacheia
}

bool SoftwareRenderer::compositeFromCache(QPainter*, const Document&,
                                          const QTransform&, const QRectF&,
                                          const QSize&, const RenderOptions&)
{
    return false;   // o renderer base não cacheia o compósito
}

void SoftwareRenderer::storeComposite(const QImage&, const Document&, const QSize&,
                                      const QTransform&, const RenderOptions&)
{
}

void SoftwareRenderer::clearCaches() {}

void SoftwareRenderer::invalidateLayer(const QUuid&) {}

void SoftwareRenderer::invalidateAllLayers() {}

// ---------------------------------------------------------------------------
// CachingRenderer
// ---------------------------------------------------------------------------

namespace {

/// Camadas cuja rasterização justifica cache: texto, formas, vectores e
/// preenchimentos procedurais. Imagens ficam de fora (têm cache próprio de
/// máscara e desenhá-las já é barato); grupos e ajustes só aparecem no
/// caminho de composição, que nunca é cacheado.
/// Impressão digital do estado visível da árvore de camadas. A revisão do
/// documento apanha mutações pela API oficial; isto apanha também as
/// mutações directas de campos (visible/opacity/transform/…), que a
/// convenção do projeto permite em código de leitura. Custo: O(camadas),
/// muito mais barato que recompor.
quint64 documentFingerprint(const Document& doc)
{
    const GroupLayer* root = doc.rootGroup();
    if (!root)
        return 0;

    quint64 seed = 0x9e3779b97f4a7c15ULL;
    auto mix = [&seed](quint64 v) {
        seed ^= v + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
    };

    std::vector<const GroupLayer*> stack{root};
    int guard = 0;
    while (!stack.empty() && guard++ < 4096) {
        const GroupLayer* group = stack.back();
        stack.pop_back();
        mix(static_cast<quint64>(group->id().data1));
        for (const auto& child : group->children) {
            if (!child)
                continue;
            mix(static_cast<quint64>(child->type()));
            mix(child->visible ? 1 : 0);
            mix(static_cast<quint64>(child->opacity() * 1000.0f));
            mix(static_cast<quint64>(child->fillOpacity() * 1000.0f));
            mix(static_cast<quint64>(child->blendMode));
            mix(child->locked ? 1 : 0);
            mix(static_cast<quint64>(child->colorTag));
            mix(child->clipped ? 1 : 0);
            mix(static_cast<quint64>(child->vectorMask.cacheKey()));
            mix(child->maskEnabled ? 1 : 0);
            // O transform muda a renderização mas há mutações diretas de
            // campos (fora da API do Document) que não fazem bumpRevision —
            // sem isto a cache servia o pixmap antigo (stale).
            {
                const AffineTransform& tr = child->transform;
                auto mixD = [&mix](double v) {
                    mix(static_cast<quint64>(static_cast<qint64>(v * 1000.0)));
                };
                mixD(tr.position.x()); mixD(tr.position.y());
                mixD(tr.rotationDeg);
                mixD(tr.scaleX); mixD(tr.scaleY);
                mixD(tr.shearX); mixD(tr.shearY);
            }
            auto mixScaled = [&mix](double v, double scale = 1000.0) {
                mix(static_cast<quint64>(static_cast<qint64>(v * scale)));
            };
            auto mixColor = [&mix](const QColor& c) { mix(c.rgba()); };
            auto mixGradient = [&mix, &mixScaled, &mixColor](const Gradient& g) {
                mix(g.enabled ? 1 : 0);
                mix(static_cast<quint64>(g.kind));
                mixScaled(g.angleDeg);
                mixScaled(g.center.x());
                mixScaled(g.center.y());
                mixScaled(g.radius);
                mix(static_cast<quint64>(g.stops.size()));
                for (const GradientStop& stop : g.stops) {
                    mixScaled(stop.position, 1000.0);
                    mixColor(stop.color);
                }
            };
            if (child->type() == LayerType::Image) {
                const auto* img = static_cast<const ImageLayer*>(child.get());
                mix(static_cast<quint64>(img->alphaMask.cacheKey()));
                mix(static_cast<quint64>(img->assetId.data1));
                mix(static_cast<quint64>(img->naturalWidth) * 31 + img->naturalHeight);
                mix(img->adjustmentLayerId ? 1 : 0);
            }
            if (child->type() == LayerType::Text) {
                const auto* txt = static_cast<const TextLayer*>(child.get());
                mix(static_cast<quint64>(qHash(txt->content)));
                mix(static_cast<quint64>(qHash(txt->fontFamily)));
                auto mixD = [&mix](double v) {
                    mix(static_cast<quint64>(static_cast<qint64>(v * 1000.0)));
                };
                mixD(txt->sizePt);
                mix(txt->bold ? 1 : 0);
                mix(txt->italic ? 1 : 0);
                mix(txt->underline ? 1 : 0);
                mix(txt->color.rgba());
                mixD(txt->letterSpacingPx);
                mixD(txt->lineHeightMult);
                mix(static_cast<quint64>(txt->align));
                mixD(txt->box.width()); mixD(txt->box.height());
                mix(txt->pathLayerId ? static_cast<quint64>(txt->pathLayerId->data1) : 0);
                mixD(txt->pathOffsetPct);
                mix(txt->effects.outline.enabled ? 1 : 0);
                mix(txt->effects.outline.color.rgba());
                mixD(txt->effects.outline.width);
                mix(txt->effects.shadow.enabled ? 1 : 0);
                mix(txt->effects.shadow.color.rgba());
                mixD(txt->effects.shadow.offsetX);
                mixD(txt->effects.shadow.offsetY);
                mixD(txt->effects.shadow.blur);
                mix(txt->effects.hollow ? 1 : 0);
                mix(txt->effects.knockout ? 1 : 0);
            }
            if (child->type() == LayerType::Vector) {
                const auto* vec = static_cast<const VectorLayer*>(child.get());
                mix(vec->nodes.size());
                mix(vec->closed ? 1 : 0);
                mix(vec->fillEnabled ? 1 : 0);
                mix(vec->strokeEnabled ? 1 : 0);
                mixColor(vec->fill);
                mixColor(vec->stroke);
                mixScaled(vec->strokeWidth);
                for (const auto& node : vec->nodes) {
                    mixScaled(node.position.x()); mixScaled(node.position.y());
                    mixScaled(node.handleIn.x()); mixScaled(node.handleIn.y());
                    mixScaled(node.handleOut.x()); mixScaled(node.handleOut.y());
                    mix(node.smooth ? 1 : 0);
                }
            }
            if (child->type() == LayerType::Background) {
                const auto* bg = static_cast<const BackgroundLayer*>(child.get());
                mixColor(bg->fill);
                mixGradient(bg->gradient);
            }
            if (child->type() == LayerType::Fill) {
                const auto* fl = static_cast<const FillLayer*>(child.get());
                mix(static_cast<quint64>(fl->kind));
                mixColor(fl->color);
                mixGradient(fl->gradient);
                mix(fl->dither ? 1 : 0);
                mix(fl->alignWithLayer ? 1 : 0);
                mixScaled(fl->patternOffset.x());
                mixScaled(fl->patternOffset.y());
            }
            if (child->type() == LayerType::Shape) {
                const auto* shape = static_cast<const ShapeLayer*>(child.get());
                mix(static_cast<quint64>(shape->kind));
                mixColor(shape->fill);
                mixGradient(shape->gradient);
                mixColor(shape->stroke);
                mixScaled(shape->strokeWidth);
                mixScaled(shape->cornerRadius);
                mixScaled(shape->strokeDashRatio);
                mix(static_cast<quint64>(shape->starPoints));
                mixScaled(shape->starInnerRatio);
                mix(static_cast<quint64>(shape->points.size()));
                for (const QPointF& pt : shape->points) { mixScaled(pt.x()); mixScaled(pt.y()); }
                mix(shape->shadow.enabled ? 1 : 0);
                mixColor(shape->shadow.color);
                mixScaled(shape->shadow.offsetX);
                mixScaled(shape->shadow.offsetY);
                mixScaled(shape->shadow.blur);
            }
            if (child->type() == LayerType::Frame) {
                const auto* fr = static_cast<const FrameLayer*>(child.get());
                mix(static_cast<quint64>(fr->imageAssetId.data1));
                mix(static_cast<quint64>(fr->fitMode));
                auto mixD = [&mix](double v) {
                    mix(static_cast<quint64>(static_cast<qint64>(v * 1000.0)));
                };
                mixD(fr->frameRect.x()); mixD(fr->frameRect.y());
                mixD(fr->frameRect.width()); mixD(fr->frameRect.height());
            }
            if (child->type() == LayerType::Adjustment) {
                const auto* adj = static_cast<const AdjustmentLayer*>(child.get());
                mix(adjustmentStateKey(*adj));
                mix(adj->sourceLayerId.has_value() ? adj->sourceLayerId->data1 : 0);
            }
            if (child->type() == LayerType::Group)
                stack.push_back(static_cast<const GroupLayer*>(child.get()));
        }
    }
    return seed;
}

/// Identidade do documento para a cache do compósito.
QUuid compositeKey(const Document& doc)
{
    return doc.rootGroup() ? doc.rootGroup()->id() : QUuid();
}

bool layerCacheable(const Layer& layer, const RenderOptions& options)
{
    if (layer.type() != LayerType::Text && layer.type() != LayerType::Shape
        && layer.type() != LayerType::Vector && layer.type() != LayerType::Fill
        && layer.type() != LayerType::Image)
        return false;
    // Nada de máscaras, efeitos ou blend-if: cada um tem semântica própria
    // e o objectivo aqui é cachear o caso comum, não todos.
    if (layer.type() == LayerType::Image) {
        const auto& img = static_cast<const ImageLayer&>(layer);
        if (!img.alphaMask.isNull() || !img.vectorMask.isNull())
            return false;               // têm cache próprio de máscara
        if (img.effects != ImageEffects{})
            return false;
        if (img.adjustmentLayerId)
            return false;
    }
    if (layer.type() == LayerType::Text) {
        const auto& txt = static_cast<const TextLayer&>(layer);
        if (txt.effects.knockout)
            return false;
    }
    if (!layer.vectorMask.isNull())
        return false;
    if (!layer.blendIf.isDefault())
        return false;
    if (layer.clipped)
        return false;
    // A prévia de uma ferramenta muda a cada evento — nunca cachear.
    if (!options.previewLayerId.isNull() && options.previewLayerId == layer.id())
        return false;
    return true;
}

// Um documento com 30 camadas visíveis gera ~30 pixmaps do tamanho da área
// visível (~3 MB cada): 64 MB faziam o cache thrashar (enchia, desalojava e
// esvaziava entre pinturas — zero acertos). 256 MB cobre o caso normal; o
// número de entradas é o limite de segurança.
constexpr qint64 kCacheBudgetBytesBig = 256 * 1024 * 1024;    // 256 MB
constexpr qint64 kCacheBudgetBytesMedium = 192 * 1024 * 1024; // 192 MB
constexpr qint64 kCacheBudgetBytesSmall = 96 * 1024 * 1024;   // 96 MB
// O número de entradas tem de cobrir documentos com muitas camadas: com 16
// um documento de 35 camadas NUNCA acertava o cache (cada insert desalojava
// uma entrada viva). Quem limita a memória é o orçamento em bytes.
constexpr int kCacheMaxEntries = 512;
// Um compósito de documento grande não deve competir com a cache de camadas:
// acima deste tamanho, não se cacheia (desenha directo).
constexpr qint64 kMaxCompositeBytesBig = 96 * 1024 * 1024;    // 96 MB
constexpr qint64 kMaxCompositeBytesSmall = 48 * 1024 * 1024;  // 48 MB

/// Memória total da máquina (Linux: /proc/meminfo). 0 = desconhecida.
qint64 systemMemoryBytes()
{
#if defined(Q_OS_LINUX)
    QFile file(QStringLiteral("/proc/meminfo"));
    if (file.open(QIODevice::ReadOnly)) {
        const QString content = QString::fromUtf8(file.readAll());
        static const QRegularExpression pattern(
            QStringLiteral("MemTotal:[[:space:]]+([0-9]+)[[:space:]]+kB"));
        const auto match = pattern.match(content);
        if (match.hasMatch())
            return match.captured(1).toLongLong() * 1024;
    }
#endif
    return 0;
}

/// Orçamento da cache de camadas: em máquinas com pouca RAM o tecto baixa,
/// porque 256 MB + 96 MB de compósito eram a maior reserva de memória do
/// programa. O valor é calculado uma única vez.
qint64 cacheBudgetBytes()
{
    static const qint64 budget = [] {
        const qint64 total = systemMemoryBytes();
        constexpr qint64 gb = 1024ll * 1024 * 1024;
        if (total <= 0)
            return kCacheBudgetBytesBig;      // desconhecido: conservador
        if (total < 6 * gb)
            return kCacheBudgetBytesSmall;     // 4 GB
        if (total < 12 * gb)
            return kCacheBudgetBytesMedium;    // 8 GB
        return kCacheBudgetBytesBig;           // 16 GB+
    }();
    return budget;
}

qint64 compositeBudgetBytes()
{
    return qMin(kMaxCompositeBytesBig, cacheBudgetBytes() / 2);
}

} // namespace

// A chave do cache precisa de qHash para viver num QHash.
inline size_t qHash(const CachingRenderer::Key& key, size_t seed = 0)
{
    return qHashMulti(seed, key.layerId, key.revision, key.fingerprint,
                      key.device, key.interactive, qRound(key.scale * 10000));
}

inline size_t qHash(const CachingRenderer::CompositeKey& key, size_t seed = 0)
{
    return qHashMulti(seed, key.docId, key.revision, key.fingerprint,
                      key.docSize, qRound(key.scale * 10000), key.interactive);
}

bool CachingRenderer::drawCachedLayer(QPainter* painter, const Layer& layer,
                                      const Document& doc, const QRectF& canvasRect,
                                      const QTransform& docToDevice,
                                      const QRectF& canvasOnDevice,
                                      const RenderOptions& options)
{
    if (!layer.visible || !layerCacheable(layer, options))
        return false;

    const QSize device = canvasOnDevice.size().toSize();
    if (device.isEmpty() || device.width() <= 0 || device.height() <= 0)
        return false;

    const Key key{layer.id(), doc.revision(),
                  m_frameFingerprint ? m_frameFingerprint : documentFingerprint(doc),
                  device, options.interactive, docToDevice.m11()};

    if (auto it = m_cache.find(key); it != m_cache.end()) {
        ++m_hits;
        m_lru.removeOne(key);
        m_lru.append(key);
        // O pixmap é renderizado SEM o pan (só escala), por isso é
        // pan-invariante: a colagem tem de usar a origem ACTUAL do canvas,
        // não a guardada na entrada (era o bug — com pan, a imagem ficava
        // deslocada pelo pan antigo).
        painter->save();
        painter->resetTransform();
        // O buffer contém apenas os pixels da camada. O blend tem de ser
        // aplicado na colagem contra o acumulado real, não apenas durante a
        // rasterização isolada (onde o destino é transparente).
        painter->setCompositionMode(compositionMode(layer.blendMode));
        if (!it->pixmap.isNull())
            painter->drawPixmap(canvasOnDevice.topLeft().toPoint(), it->pixmap);
        else
            painter->drawImage(canvasOnDevice.topLeft().toPoint(), it->image);
        painter->restore();
        return true;
    }

    ++m_misses;

    // Rasteriza a camada sozinha numa imagem do tamanho do canvas no
    // dispositivo. A transformação mantém a ESCALA mas perde a translação
    // (o pan): assim o pixmap é independente do pan e a cache continua
    // válida quando o utilizador arrasta a vista — com o pan incluído, o
    // pixmap velho era reutilizado e a imagem ficava parada enquanto os
    // handles se moviam (era o "a forma muda de sítio" relatado).
    QImage img(device, QImage::Format_ARGB32_Premultiplied);
    if (img.isNull())
        return false;
    img.fill(Qt::transparent);

    QPainter local(&img);
    QTransform localTransform = docToDevice;
    localTransform.setMatrix(localTransform.m11(), localTransform.m12(), 0.0,
                             localTransform.m21(), localTransform.m22(), 0.0,
                             0.0, 0.0, 1.0);
    local.setTransform(localTransform);
    local.setRenderHint(QPainter::Antialiasing, true);
    local.setRenderHint(QPainter::TextAntialiasing, true);
    if (!options.interactive)
        local.setRenderHint(QPainter::SmoothPixmapTransform, true);
    local.setClipRect(canvasRect);
    drawLayer(&local, layer, doc, canvasRect, 1.0f, options);
    local.end();

    Entry entry;
    const bool guiAvailable = QGuiApplication::instance() &&
        !qgetenv("QT_QPA_PLATFORM").toLower().contains("offscreen") &&
        QGuiApplication::platformName().toLower() != "offscreen" &&
        !qEnvironmentVariableIsEmpty("DISPLAY");
    if (guiAvailable) {
        entry.pixmap = QPixmap::fromImage(img);
        if (entry.pixmap.isNull())
            return false;
    } else {
        entry.image = img;
    }
    entry.bytes = static_cast<qint64>(img.sizeInBytes());
    // O ponto de blit é por ENTRADA (cada camada tem a sua área). O pixmap
    // cobre o canvas inteiro, por isso a colagem é na origem do canvas no
    // dispositivo — que é onde a transformação local o desenhou.

    dropLayer(layer.id());
    m_bytes += entry.bytes;
    m_cache.insert(key, entry);
    m_lru.append(key);
    evictToFit();


    // Colar na origem ACTUAL do canvas (o buffer é pan-invariante).
    painter->save();
    painter->resetTransform();
    painter->setCompositionMode(compositionMode(layer.blendMode));
    if (!entry.pixmap.isNull())
        painter->drawPixmap(canvasOnDevice.topLeft().toPoint(), entry.pixmap);
    else
        painter->drawImage(canvasOnDevice.topLeft().toPoint(), entry.image);
    painter->restore();
    return true;
}

void CachingRenderer::dropLayer(const QUuid& layerId)
{
    for (auto it = m_cache.begin(); it != m_cache.end();) {
        if (it.key().layerId == layerId) {
            m_bytes -= it.value().bytes;
            m_lru.removeOne(it.key());
            it = m_cache.erase(it);
        } else {
            ++it;
        }
    }
}

void CachingRenderer::evictToFit()
{
    while ((m_bytes > cacheBudgetBytes() || m_cache.size() > kCacheMaxEntries)
           && !m_lru.isEmpty()) {
        const Key oldest = m_lru.takeFirst();
        auto it = m_cache.find(oldest);
        if (it != m_cache.end()) {
            m_bytes -= it.value().bytes;
            m_cache.erase(it);
        }
    }
}

bool CachingRenderer::compositeFromCache(QPainter* painter, const Document& doc,
                                        const QTransform& docToDevice,
                                        const QRectF& canvasOnDevice,
                                        const QSize& docSize,
                                        const RenderOptions& options)
{
    Q_UNUSED(canvasOnDevice);   // o compósito é colado pela matriz do documento
    if (!painter || docSize.isEmpty())
        return false;

    const CompositeKey key{compositeKey(doc), doc.revision(),
                           m_frameFingerprint ? m_frameFingerprint : documentFingerprint(doc),
                           docSize, docToDevice.m11(), options.interactive};
    if (auto it = m_compositeCache.find(key); it != m_compositeCache.end()) {
        ++m_compositeHits;
        // O compósito está em coordenadas de documento: colar com a mesma
        // transformação usada para o construir.
        painter->save();
        painter->setTransform(docToDevice);
        painter->setClipRect(QRectF(0, 0, docSize.width(), docSize.height()));
        painter->setRenderHint(QPainter::SmoothPixmapTransform, !options.interactive);
        painter->drawImage(0, 0, it.value());
        painter->restore();
        return true;
    }
    ++m_compositeMisses;
    return false;
}

void CachingRenderer::storeComposite(const QImage& composite, const Document& doc,
                                     const QSize& docSize,
                                     const QTransform& docToDevice,
                                     const RenderOptions& options)
{
    // Documentos enormes: um compósito de 100 MB+ não cabe no orçamento sem
    // desalojar tudo o resto — nesses casos é melhor não cachear.
    if (composite.isNull() || docSize.isEmpty())
        return;
    if (composite.sizeInBytes() > compositeBudgetBytes())
        return;

    const CompositeKey key{compositeKey(doc), doc.revision(),
                           m_frameFingerprint ? m_frameFingerprint : documentFingerprint(doc),
                           docSize, docToDevice.m11(), options.interactive};
    const QImage cached = composite.copy();
    if (cached.isNull() || cached.sizeInBytes() > compositeBudgetBytes())
        return;

    // insert() substitui entradas com a mesma revisão/fingerprint. Descontar
    // primeiro o valor antigo evita contar duas vezes a mesma chave.
    if (auto it = m_compositeCache.find(key); it != m_compositeCache.end()) {
        m_compositeBytes -= it.value().sizeInBytes();
        m_compositeCache.erase(it);
    }

    m_compositeBytes += cached.sizeInBytes();
    m_compositeCache.insert(key, cached);
    evictComposites();
}

void CachingRenderer::evictComposites()
{
    while (!m_compositeCache.isEmpty()
           && m_compositeBytes > compositeBudgetBytes()) {
        const auto oldest = m_compositeCache.constBegin();
        m_compositeBytes -= oldest.value().sizeInBytes();
        m_compositeCache.erase(oldest);
    }
}

void CachingRenderer::clearCaches()
{
    m_cache.clear();
    m_lru.clear();
    m_bytes = 0;
    m_hits = 0;
    m_misses = 0;
    m_compositeCache.clear();
    m_compositeBytes = 0;
    m_compositeHits = 0;
    m_compositeMisses = 0;
}

void CachingRenderer::invalidateLayer(const QUuid& layerId)
{
    dropLayer(layerId);
}

void CachingRenderer::invalidateAllLayers()
{
    clearCaches();
}

void CachingRenderer::renderDocument(const Document& doc, QPainter* painter,
                                     const QTransform& docToDevice,
                                     const RenderOptions& options)
{
    // A árvore não muda durante uma chamada de render. Calcular a fingerprint
    // uma única vez evita o padrão O(camadas²) do caminho cacheado.
    m_frameFingerprint = documentFingerprint(doc);
    SoftwareRenderer::renderDocument(doc, painter, docToDevice, options);
    m_frameFingerprint = 0;
}

IRenderer& defaultRenderer()
{
    static CachingRenderer renderer;
    return renderer;
}

bool shapeContainsPoint(const ShapeLayer& shape, const QPointF& localPoint,
                        double tolerance)
{
    if (shape.points.size() < 2)
        return false;
    const int radius = std::clamp(static_cast<int>(std::ceil(
        std::max(1.0, tolerance + shape.strokeWidth * 0.5))), 1, 32);
    const int size = radius * 2 + 3;
    QImage probe(size, size, QImage::Format_ARGB32_Premultiplied);
    probe.fill(Qt::transparent);
    QPainter painter(&probe);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.translate(radius + 1 - localPoint.x(), radius + 1 - localPoint.y());
    drawShape(&painter, shape);
    painter.end();
    const int cx = radius + 1;
    const int cy = radius + 1;
    for (int y = std::max(0, cy - radius); y <= std::min(size - 1, cy + radius); ++y) {
        for (int x = std::max(0, cx - radius); x <= std::min(size - 1, cx + radius); ++x) {
            if (qAlpha(probe.pixel(x, y)) > 8)
                return true;
        }
    }
    return false;
}

} // namespace cc
