#include "ProjectFile.h"

#include "core/Document.h"
#include "core/image/ImageLimits.h"
#include "core/layers/Layer.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QBuffer>
#include <QImage>
#include <QLoggingCategory>
#include <QCryptographicHash>

#include <miniz.h>

#include <cstring>
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace {

// Limite "sanity" para parâmetros numéricos lidos de um projeto (input não
// fiável): valores enormes causavam loops com milhares de milhões de
// iterações no renderer (outline.width=1e9) ou UB em conversões double→int.
double clampEffect(double v, double lo, double hi)
{
    if (!std::isfinite(v))
        return lo;
    return std::clamp(v, lo, hi);
}

// Profundidade máxima de aninhamento do JSON cru, medida antes de chamar o
// parser do Qt (que é recursivo — um ficheiro com milhões de '[' derrubava a
// stack com stack-overflow no load). Ignora chavetas dentro de strings.
int jsonNestingDepth(const QByteArray& bytes, bool* ok)
{
    int depth = 0, maxDepth = 0;
    bool inString = false, escape = false;
    *ok = true;
    for (const char c : bytes) {
        if (inString) {
            if (escape) escape = false;
            else if (c == '\\') escape = true;
            else if (c == '"') inString = false;
            continue;
        }
        if (c == '"') { inString = true; continue; }
        if (c == '{' || c == '[') {
            ++depth;
            maxDepth = std::max(maxDepth, depth);
        } else if (c == '}' || c == ']') {
            if (--depth < 0) { *ok = false; return 0; }
        }
    }
    if (inString)
        *ok = false;
    return maxDepth;
}

constexpr int kMaxJsonNesting = 512;

} // namespace

namespace cc {

/// Nomes estáveis do tipo de gradiente (serializados no manifest).
inline QString gradientKindName(GradientKind kind)
{
    switch (kind) {
    case GradientKind::Radial:   return QStringLiteral("radial");
    case GradientKind::Conical:  return QStringLiteral("conical");
    case GradientKind::Linear:   break;
    }
    return QStringLiteral("linear");
}

/// Leitura tolerante: kind desconhecido cai no linear (projectos antigos).
inline GradientKind gradientKindFromName(const QString& name)
{
    if (name == QLatin1String("radial"))   return GradientKind::Radial;
    if (name == QLatin1String("conical"))  return GradientKind::Conical;
    return GradientKind::Linear;
}

/// Codifica uma máscara Alpha8 como PNG RGBA (branco + alfa) — alguns plugins
/// PNG tratam Alpha8 como imagem indexada e perdem os valores.
inline bool encodeAlphaMaskPng(const QImage& alpha8, QByteArray* outBytes)
{
    if (alpha8.isNull() || !outBytes)
        return false;
    const QImage source = alpha8.convertToFormat(QImage::Format_Alpha8);
    QImage encoded(source.size(), QImage::Format_ARGB32);
    for (int y = 0; y < source.height(); ++y) {
        const uchar* src = source.constScanLine(y);
        QRgb* dst = reinterpret_cast<QRgb*>(encoded.scanLine(y));
        for (int x = 0; x < source.width(); ++x)
            dst[x] = qRgba(255, 255, 255, src[x]);
    }
    QBuffer buffer(outBytes);
    buffer.open(QIODevice::WriteOnly);
    const bool ok = encoded.save(&buffer, "PNG");
    buffer.close();
    return ok && !outBytes->isEmpty();
}

/// Decodifica um PNG de máscara (branco+alfa) de volta para Alpha8.
/// Devolve QImage nula em dados inválidos.
inline QImage decodeAlphaMaskPng(const QByteArray& bytes)
{
    QImage img;
    if (bytes.isEmpty() || !img.loadFromData(bytes, "PNG"))
        return {};
    QImage restored(img.size(), QImage::Format_Alpha8);
    for (int y = 0; y < img.height(); ++y) {
        uchar* dst = restored.scanLine(y);
        for (int x = 0; x < img.width(); ++x)
            dst[x] = qAlpha(img.pixel(x, y));
    }
    return restored;
}


namespace {

Q_LOGGING_CATEGORY(lcSerialization, "cc.serialization")

constexpr auto kEntryName   = "project.json";
constexpr auto kFormatKey   = "formatVersion";
constexpr auto kAppKey      = "app";
constexpr auto kDocumentKey = "document";
constexpr auto kLayersKey   = "layers";
constexpr auto kAssetsKey   = "assets";

constexpr mz_uint kMaxProjectEntries           = 2000;
constexpr mz_uint64 kMaxSingleAssetSize        = 128ULL * 1024ULL * 1024ULL;  // 128 MB
constexpr mz_uint64 kMaxTotalUncompressedBytes = 1024ULL * 1024ULL * 1024ULL; // 1024 MB (1 GB)

QString blendModeToString(BlendMode mode)
{
    switch (mode) {
    case BlendMode::Normal:     return QStringLiteral("normal");
    case BlendMode::Multiply:   return QStringLiteral("multiply");
    case BlendMode::Screen:     return QStringLiteral("screen");
    case BlendMode::Overlay:    return QStringLiteral("overlay");
    case BlendMode::Darken:     return QStringLiteral("darken");
    case BlendMode::Lighten:    return QStringLiteral("lighten");
    case BlendMode::Add:        return QStringLiteral("add");
    case BlendMode::ColorDodge: return QStringLiteral("colorDodge");
    case BlendMode::ColorBurn:  return QStringLiteral("colorBurn");
    case BlendMode::HardLight:  return QStringLiteral("hardLight");
    case BlendMode::SoftLight:  return QStringLiteral("softLight");
    case BlendMode::Difference: return QStringLiteral("difference");
    case BlendMode::Exclusion:  return QStringLiteral("exclusion");
    case BlendMode::Hue:        return QStringLiteral("hue");
    case BlendMode::Saturation: return QStringLiteral("saturation");
    case BlendMode::Color:      return QStringLiteral("color");
    case BlendMode::Luminosity: return QStringLiteral("luminosity");
    case BlendMode::LinearBurn: return QStringLiteral("linearBurn");
    case BlendMode::LinearDodge:return QStringLiteral("linearDodge");
    case BlendMode::VividLight: return QStringLiteral("vividLight");
    case BlendMode::PinLight:   return QStringLiteral("pinLight");
    case BlendMode::HardMix:    return QStringLiteral("hardMix");
    case BlendMode::DarkerColor:return QStringLiteral("darkerColor");
    case BlendMode::LighterColor:return QStringLiteral("lighterColor");
    }
    return QStringLiteral("normal");
}

std::optional<BlendMode> blendModeFromString(const QString& value)
{
    if (value == QLatin1String("normal"))     return BlendMode::Normal;
    if (value == QLatin1String("multiply"))   return BlendMode::Multiply;
    if (value == QLatin1String("screen"))     return BlendMode::Screen;
    if (value == QLatin1String("overlay"))    return BlendMode::Overlay;
    if (value == QLatin1String("darken"))     return BlendMode::Darken;
    if (value == QLatin1String("lighten"))    return BlendMode::Lighten;
    if (value == QLatin1String("add"))        return BlendMode::Add;
    if (value == QLatin1String("colorDodge")) return BlendMode::ColorDodge;
    if (value == QLatin1String("colorBurn"))  return BlendMode::ColorBurn;
    if (value == QLatin1String("hardLight"))  return BlendMode::HardLight;
    if (value == QLatin1String("softLight"))  return BlendMode::SoftLight;
    if (value == QLatin1String("difference")) return BlendMode::Difference;
    if (value == QLatin1String("exclusion"))  return BlendMode::Exclusion;
    if (value == QLatin1String("hue"))        return BlendMode::Hue;
    if (value == QLatin1String("saturation")) return BlendMode::Saturation;
    if (value == QLatin1String("color"))      return BlendMode::Color;
    if (value == QLatin1String("luminosity")) return BlendMode::Luminosity;
    if (value == QLatin1String("linearBurn")) return BlendMode::LinearBurn;
    if (value == QLatin1String("linearDodge"))return BlendMode::LinearDodge;
    if (value == QLatin1String("vividLight")) return BlendMode::VividLight;
    if (value == QLatin1String("pinLight"))   return BlendMode::PinLight;
    if (value == QLatin1String("hardMix"))    return BlendMode::HardMix;
    if (value == QLatin1String("darkerColor"))return BlendMode::DarkerColor;
    if (value == QLatin1String("lighterColor"))return BlendMode::LighterColor;
    return std::nullopt;
}

QString shapeKindToString(ShapeKind kind)
{
    switch (kind) {
    case ShapeKind::Rectangle:   return QStringLiteral("rectangle");
    case ShapeKind::RoundedRect: return QStringLiteral("roundedRect");
    case ShapeKind::Ellipse:     return QStringLiteral("ellipse");
    case ShapeKind::Line:        return QStringLiteral("line");
    case ShapeKind::Polygon:     return QStringLiteral("polygon");
    case ShapeKind::ArrowRight:  return QStringLiteral("arrowRight");
    case ShapeKind::ArrowCurved: return QStringLiteral("arrowCurved");
    case ShapeKind::Star:        return QStringLiteral("star");
    case ShapeKind::Badge:       return QStringLiteral("badge");
    case ShapeKind::SpeechBubble: return QStringLiteral("speechBubble");
    case ShapeKind::Heart:       return QStringLiteral("heart");
    case ShapeKind::Triangle:    return QStringLiteral("triangle");
    case ShapeKind::Diamond:     return QStringLiteral("diamond");
    case ShapeKind::Pentagon:    return QStringLiteral("pentagon");
    case ShapeKind::Hexagon:     return QStringLiteral("hexagon");
    case ShapeKind::Cross:       return QStringLiteral("cross");
    case ShapeKind::Checkmark:   return QStringLiteral("checkmark");
    case ShapeKind::Cloud:       return QStringLiteral("cloud");
    case ShapeKind::Explosion:   return QStringLiteral("explosion");
    }
    return QStringLiteral("rectangle");
}

std::optional<ShapeKind> shapeKindFromString(const QString& value)
{
    if (value == QLatin1String("rectangle"))    return ShapeKind::Rectangle;
    if (value == QLatin1String("roundedRect"))  return ShapeKind::RoundedRect;
    if (value == QLatin1String("ellipse"))      return ShapeKind::Ellipse;
    if (value == QLatin1String("line"))         return ShapeKind::Line;
    if (value == QLatin1String("polygon"))      return ShapeKind::Polygon;
    if (value == QLatin1String("arrowRight"))   return ShapeKind::ArrowRight;
    if (value == QLatin1String("arrowCurved"))  return ShapeKind::ArrowCurved;
    if (value == QLatin1String("star"))         return ShapeKind::Star;
    if (value == QLatin1String("badge"))        return ShapeKind::Badge;
    if (value == QLatin1String("speechBubble")) return ShapeKind::SpeechBubble;
    if (value == QLatin1String("heart"))        return ShapeKind::Heart;
    if (value == QLatin1String("triangle"))     return ShapeKind::Triangle;
    if (value == QLatin1String("diamond"))      return ShapeKind::Diamond;
    if (value == QLatin1String("pentagon"))     return ShapeKind::Pentagon;
    if (value == QLatin1String("hexagon"))      return ShapeKind::Hexagon;
    if (value == QLatin1String("cross"))        return ShapeKind::Cross;
    if (value == QLatin1String("checkmark"))    return ShapeKind::Checkmark;
    if (value == QLatin1String("cloud"))        return ShapeKind::Cloud;
    if (value == QLatin1String("explosion"))    return ShapeKind::Explosion;
    return std::nullopt;
}

QString textAlignToString(TextAlignment align)
{
    switch (align) {
    case TextAlignment::Left:   return QStringLiteral("left");
    case TextAlignment::Center: return QStringLiteral("center");
    case TextAlignment::Right:  return QStringLiteral("right");
    }
    return QStringLiteral("center");
}

QString layerColorTagToString(LayerColorTag tag)
{
    switch (tag) {
    case LayerColorTag::None:   return QStringLiteral("none");
    case LayerColorTag::Red:    return QStringLiteral("red");
    case LayerColorTag::Orange: return QStringLiteral("orange");
    case LayerColorTag::Yellow: return QStringLiteral("yellow");
    case LayerColorTag::Green:  return QStringLiteral("green");
    case LayerColorTag::Blue:   return QStringLiteral("blue");
    case LayerColorTag::Purple: return QStringLiteral("purple");
    case LayerColorTag::Gray:   return QStringLiteral("gray");
    }
    return QStringLiteral("none");
}

std::optional<LayerColorTag> layerColorTagFromString(const QString& value)
{
    if (value == QLatin1String("red"))    return LayerColorTag::Red;
    if (value == QLatin1String("orange")) return LayerColorTag::Orange;
    if (value == QLatin1String("yellow")) return LayerColorTag::Yellow;
    if (value == QLatin1String("green"))  return LayerColorTag::Green;
    if (value == QLatin1String("blue"))   return LayerColorTag::Blue;
    if (value == QLatin1String("purple")) return LayerColorTag::Purple;
    if (value == QLatin1String("gray"))   return LayerColorTag::Gray;
    return LayerColorTag::None;
}

std::optional<TextAlignment> textAlignFromString(const QString& value)
{
    if (value == QLatin1String("left"))   return TextAlignment::Left;
    if (value == QLatin1String("center")) return TextAlignment::Center;
    if (value == QLatin1String("right"))  return TextAlignment::Right;
    return std::nullopt;
}

QString colorToString(const QColor& color)
{
    return color.alpha() == 255 ? color.name(QColor::HexRgb)
                                : color.name(QColor::HexArgb);
}

QColor colorFromString(const QString& value)
{
    const QColor color(value);
    return color.isValid() ? color : QColor(0, 0, 0, 0);
}

bool requireFinite(double value, const QString& field, QString* error)
{
    if (std::isfinite(value))
        return true;
    if (error)
        *error = QStringLiteral("Cannot save non-finite number in %1.").arg(field);
    return false;
}

bool requireFinitePoint(const QPointF& point, const QString& field, QString* error)
{
    return requireFinite(point.x(), field + QStringLiteral(".x"), error)
        && requireFinite(point.y(), field + QStringLiteral(".y"), error);
}

bool requireFiniteTransform(const AffineTransform& transform, const QString& field, QString* error)
{
    return requireFinitePoint(transform.position, field + QStringLiteral(".position"), error)
        && requireFinite(transform.rotationDeg, field + QStringLiteral(".rotation"), error)
        && requireFinite(transform.scaleX, field + QStringLiteral(".scaleX"), error)
        && requireFinite(transform.scaleY, field + QStringLiteral(".scaleY"), error)
        && requireFinite(transform.shearX, field + QStringLiteral(".shearX"), error)
        && requireFinite(transform.shearY, field + QStringLiteral(".shearY"), error);
}

bool requireFiniteGradient(const Gradient& gradient, const QString& field, QString* error)
{
    if (!requireFinite(gradient.angleDeg, field + QStringLiteral(".angle"), error)
        || !requireFinitePoint(gradient.center, field + QStringLiteral(".center"), error)
        || !requireFinite(gradient.radius, field + QStringLiteral(".radius"), error))
        return false;
    for (int i = 0; i < gradient.stops.size(); ++i) {
        if (!requireFinite(gradient.stops.at(i).position,
                           field + QStringLiteral(".stops[%1].position").arg(i), error))
            return false;
    }
    return true;
}

bool validateLayerFinite(const Layer& layer, const QString& field, QString* error)
{
    if (!requireFiniteTransform(layer.transform, field + QStringLiteral(".transform"), error)
        || !requireFinite(layer.opacity(), field + QStringLiteral(".opacity"), error)
        || !requireFinite(layer.fillOpacity(), field + QStringLiteral(".fillOpacity"), error))
        return false;

    switch (layer.type()) {
    case LayerType::Image: {
        const auto& image = static_cast<const ImageLayer&>(layer);
        const auto& e = image.effects;
        const QString f = field + QStringLiteral(".effects");
        return requireFinite(e.outline.width, f + QStringLiteral(".outline.width"), error)
            && requireFinite(e.outline.blur, f + QStringLiteral(".outline.blur"), error)
            && requireFinite(e.outline.opacity, f + QStringLiteral(".outline.opacity"), error)
            && requireFinite(e.dropShadow.distance, f + QStringLiteral(".dropShadow.distance"), error)
            && requireFinite(e.dropShadow.angleDeg, f + QStringLiteral(".dropShadow.angleDeg"), error)
            && requireFinite(e.dropShadow.blur, f + QStringLiteral(".dropShadow.blur"), error)
            && requireFinite(e.dropShadow.opacity, f + QStringLiteral(".dropShadow.opacity"), error)
            && requireFinite(e.innerShadow.distance, f + QStringLiteral(".innerShadow.distance"), error)
            && requireFinite(e.innerShadow.angleDeg, f + QStringLiteral(".innerShadow.angleDeg"), error)
            && requireFinite(e.innerShadow.blur, f + QStringLiteral(".innerShadow.blur"), error)
            && requireFinite(e.innerShadow.opacity, f + QStringLiteral(".innerShadow.opacity"), error)
            && requireFinite(e.colorOverlay.opacity, f + QStringLiteral(".colorOverlay.opacity"), error);
    }
    case LayerType::Text: {
        const auto& text = static_cast<const TextLayer&>(layer);
        const auto& e = text.effects;
        const QString f = field + QStringLiteral(".effects");
        return requireFinite(text.sizePt, field + QStringLiteral(".sizePt"), error)
            && requireFinite(text.letterSpacingPx, field + QStringLiteral(".letterSpacingPx"), error)
            && requireFinite(text.lineHeightMult, field + QStringLiteral(".lineHeightMult"), error)
            && requireFinite(text.box.width(), field + QStringLiteral(".boxW"), error)
            && requireFinite(text.box.height(), field + QStringLiteral(".boxH"), error)
            && requireFinite(text.pathOffsetPct, field + QStringLiteral(".pathOffsetPct"), error)
            && requireFinite(e.outline.width, f + QStringLiteral(".outline.width"), error)
            && requireFinite(e.shadow.offsetX, f + QStringLiteral(".shadow.offsetX"), error)
            && requireFinite(e.shadow.offsetY, f + QStringLiteral(".shadow.offsetY"), error)
            && requireFinite(e.shadow.blur, f + QStringLiteral(".shadow.blur"), error)
            && requireFinite(e.gradient.angleDeg, f + QStringLiteral(".gradient.angleDeg"), error)
            && requireFinite(e.texture.opacity, f + QStringLiteral(".texture.opacity"), error)
            && requireFinite(e.badge.paddingX, f + QStringLiteral(".badge.paddingX"), error)
            && requireFinite(e.badge.paddingY, f + QStringLiteral(".badge.paddingY"), error)
            && requireFinite(e.badge.cornerRadius, f + QStringLiteral(".badge.cornerRadius"), error);
    }
    case LayerType::Shape: {
        const auto& shape = static_cast<const ShapeLayer&>(layer);
        if (!requireFinite(shape.strokeWidth, field + QStringLiteral(".strokeWidth"), error)
            || !requireFinite(shape.cornerRadius, field + QStringLiteral(".cornerRadius"), error)
            || !requireFinite(shape.starInnerRatio, field + QStringLiteral(".starInnerRatio"), error)
            || !requireFinite(shape.strokeDashRatio, field + QStringLiteral(".strokeDashRatio"), error))
            return false;
        for (int i = 0; i < shape.points.size(); ++i) {
            if (!requireFinitePoint(shape.points.at(i), field + QStringLiteral(".points[%1]").arg(i), error))
                return false;
        }
        if (shape.gradient.enabled
            && !requireFiniteGradient(shape.gradient, field + QStringLiteral(".gradient"), error))
            return false;
        if (shape.shadow.enabled
            && (!requireFinite(shape.shadow.offsetX, field + QStringLiteral(".shadow.offsetX"), error)
                || !requireFinite(shape.shadow.offsetY, field + QStringLiteral(".shadow.offsetY"), error)
                || !requireFinite(shape.shadow.blur, field + QStringLiteral(".shadow.blur"), error)))
            return false;
        return true;
    }
    case LayerType::Background: {
        const auto& background = static_cast<const BackgroundLayer&>(layer);
        return !background.gradient.enabled
            || requireFiniteGradient(background.gradient, field + QStringLiteral(".gradient"), error);
    }
    case LayerType::Adjustment: {
        const auto& adjustment = static_cast<const AdjustmentLayer&>(layer);
        for (auto it = adjustment.parameters.begin(); it != adjustment.parameters.end(); ++it) {
            if (!requireFinite(it->second, field + QStringLiteral(".parameters.%1").arg(it->first), error))
                return false;
        }
        return true;
    }
    case LayerType::Fill: {
        const auto& fill = static_cast<const FillLayer&>(layer);
        if (fill.gradient.enabled
            && !requireFiniteGradient(fill.gradient, field + QStringLiteral(".gradient"), error))
            return false;
        return requireFinitePoint(fill.patternOffset, field + QStringLiteral(".patternOffset"), error);
    }
    case LayerType::Vector: {
        const auto& vector = static_cast<const VectorLayer&>(layer);
        if (!requireFinite(vector.strokeWidth, field + QStringLiteral(".strokeWidth"), error))
            return false;
        for (qsizetype i = 0; i < static_cast<qsizetype>(vector.nodes.size()); ++i) {
            const VectorNode& node = vector.nodes.at(static_cast<size_t>(i));
            if (!requireFinitePoint(node.position, field + QStringLiteral(".nodes[%1].position").arg(i), error)
                || !requireFinitePoint(node.handleIn, field + QStringLiteral(".nodes[%1].handleIn").arg(i), error)
                || !requireFinitePoint(node.handleOut, field + QStringLiteral(".nodes[%1].handleOut").arg(i), error))
                return false;
        }
        return true;
    }
    case LayerType::Group:
        break;
    }

    if (layer.type() == LayerType::Group) {
        const auto& group = static_cast<const GroupLayer&>(layer);
        int i = 0;
        for (const auto& child : group.children) {
            if (!child || child->transient)
                continue;
            if (!validateLayerFinite(*child, field + QStringLiteral(".children[%1]").arg(i++), error))
                return false;
        }
    }
    return true;
}
bool validateDocumentFinite(const Document& doc, QString* error)
{
    if (doc.width() < 1 || doc.height() < 1
        || static_cast<qint64>(doc.width()) * doc.height() <= 0) {
        if (error) *error = QStringLiteral("Invalid canvas dimensions.");
        return false;
    }
    // ImageLimits é verificado separadamente; aqui só rejeitamos valores
    // não-finitos antes de QJsonDocument os converter silenciosamente em null.
    for (const auto& child : doc.rootGroup()->children) {
        if (!child || child->transient)
            continue;
        if (!validateLayerFinite(*child, QStringLiteral("layers"), error))
            return false;
    }
    for (const Guide& guide : doc.guides()) {
        if (!requireFinite(guide.position, QStringLiteral("guides.position"), error))
            return false;
    }
    for (const LayerComp& comp : doc.layerComps()) {
        for (const CompLayerState& state : comp.states) {
            if (state.position
                && !requireFinitePoint(*state.position, QStringLiteral("layerComps.position"), error))
                return false;
            if (state.opacity
                && !requireFinite(*state.opacity, QStringLiteral("layerComps.opacity"), error))
                return false;
        }
    }
    for (const WebSlice& slice : doc.webSlices()) {
        if (!requireFinite(slice.rect.x(), QStringLiteral("webSlices.x"), error)
            || !requireFinite(slice.rect.y(), QStringLiteral("webSlices.y"), error)
            || !requireFinite(slice.rect.width(), QStringLiteral("webSlices.width"), error)
            || !requireFinite(slice.rect.height(), QStringLiteral("webSlices.height"), error))
            return false;
    }
    return true;
}


QJsonObject gradientToJson(const Gradient& g)
{
    QJsonObject o;
    o.insert(QStringLiteral("enabled"), g.enabled);
    o.insert(QStringLiteral("kind"), gradientKindName(g.kind));
    o.insert(QStringLiteral("angle"), g.angleDeg);
    o.insert(QStringLiteral("centerX"), g.center.x());
    o.insert(QStringLiteral("centerY"), g.center.y());
    o.insert(QStringLiteral("radius"), g.radius);
    QJsonArray stops;
    for (const GradientStop& s : g.stops) {
        QJsonArray pair;
        pair.append(double(s.position));
        pair.append(colorToString(s.color));
        stops.append(pair);
    }
    o.insert(QStringLiteral("stops"), stops);
    return o;
}

Gradient gradientFromJson(const QJsonObject& o)
{
    Gradient g;
    g.enabled = o.value(QStringLiteral("enabled")).toBool(false);
    g.kind = gradientKindFromName(o.value(QStringLiteral("kind")).toString());
    g.angleDeg = o.value(QStringLiteral("angle")).toDouble(90.0);
    g.center = QPointF(o.value(QStringLiteral("centerX")).toDouble(0.5),
                       o.value(QStringLiteral("centerY")).toDouble(0.5));
    g.radius = o.value(QStringLiteral("radius")).toDouble(0.75);
    const QJsonArray stops = o.value(QStringLiteral("stops")).toArray();
    for (const QJsonValue& stop : stops) {
        const QJsonArray pair = stop.toArray();
        if (pair.size() == 2) {
            GradientStop stop;
            stop.position = static_cast<float>(pair.at(0).toDouble());
            stop.color = colorFromString(pair.at(1).toString());
            g.stops.append(stop);
        }
    }
    return g;
}


QJsonObject writeLayer(const Layer& layer)
{
    QJsonObject o;
    o.insert(QStringLiteral("id"), layer.id().toString(QUuid::WithoutBraces));
    o.insert(QStringLiteral("name"), layer.name);
    o.insert(QStringLiteral("visible"), layer.visible);
    o.insert(QStringLiteral("locked"), layer.locked);
    o.insert(QStringLiteral("colorTag"), layerColorTagToString(layer.colorTag));
    o.insert(QStringLiteral("opacity"), double(layer.opacity()));
    o.insert(QStringLiteral("blendMode"), blendModeToString(layer.blendMode));
    o.insert(QStringLiteral("transformX"), layer.transform.position.x());
    o.insert(QStringLiteral("transformY"), layer.transform.position.y());
    o.insert(QStringLiteral("rotation"), layer.transform.rotationDeg);
    o.insert(QStringLiteral("scaleX"), layer.transform.scaleX);
    o.insert(QStringLiteral("scaleY"), layer.transform.scaleY);
    o.insert(QStringLiteral("shearX"), layer.transform.shearX);
    o.insert(QStringLiteral("shearY"), layer.transform.shearY);

    if (!layer.blendIf.isDefault()) {
        QJsonArray rangesArr;
        for (const auto& pair : layer.blendIf.ranges) {
            QJsonObject rangeObj;
            rangeObj.insert(QStringLiteral("thisBlackLo"), pair[0].black[0]);
            rangeObj.insert(QStringLiteral("thisBlackHi"), pair[0].black[1]);
            rangeObj.insert(QStringLiteral("thisWhiteLo"), pair[0].white[0]);
            rangeObj.insert(QStringLiteral("thisWhiteHi"), pair[0].white[1]);
            rangeObj.insert(QStringLiteral("underBlackLo"), pair[1].black[0]);
            rangeObj.insert(QStringLiteral("underBlackHi"), pair[1].black[1]);
            rangeObj.insert(QStringLiteral("underWhiteLo"), pair[1].white[0]);
            rangeObj.insert(QStringLiteral("underWhiteHi"), pair[1].white[1]);
            rangesArr.append(rangeObj);
        }
        o.insert(QStringLiteral("blendIf"), rangesArr);
    }

    QJsonObject locksObj;
    locksObj.insert(QStringLiteral("transparency"), layer.locks.transparency);
    locksObj.insert(QStringLiteral("pixels"), layer.locks.pixels);
    locksObj.insert(QStringLiteral("position"), layer.locks.position);
    locksObj.insert(QStringLiteral("all"), layer.locks.all);
    o.insert(QStringLiteral("locks"), locksObj);

    if (!qFuzzyCompare(layer.fillOpacity(), 1.0f))
        o.insert(QStringLiteral("fillOpacity"), double(layer.fillOpacity()));

    if (layer.clipped)
        o.insert(QStringLiteral("clipped"), layer.clipped);

    if (!layer.notes.isEmpty())
        o.insert(QStringLiteral("notes"), layer.notes);

    if (!layer.maskEnabled)
        o.insert(QStringLiteral("maskEnabled"), false);

    if (layer.linkGroup.has_value())
        o.insert(QStringLiteral("linkGroup"), static_cast<double>(*layer.linkGroup));

    if (!layer.vectorMask.isNull()) {
        const QString entry = QStringLiteral("masks/vector_%1.png")
            .arg(layer.id().toString(QUuid::WithoutBraces));
        o.insert(QStringLiteral("vectorMask"), entry);
    }

    switch (layer.type()) {
    case LayerType::Group: {
        o.insert(QStringLiteral("type"), QStringLiteral("group"));
        const auto& group = static_cast<const GroupLayer&>(layer);
        o.insert(QStringLiteral("isExpanded"), group.isExpanded);
        QJsonArray children;
        for (const auto& child : group.children) {
            if (!child || child->transient)
                continue;
            children.append(writeLayer(*child));
        }
        o.insert(QStringLiteral("children"), children);
        break;
    }
    case LayerType::Image: {
        o.insert(QStringLiteral("type"), QStringLiteral("image"));
        const auto& image = static_cast<const ImageLayer&>(layer);
        o.insert(QStringLiteral("assetId"),
                 image.assetId.toString(QUuid::WithoutBraces));
        o.insert(QStringLiteral("naturalWidth"), image.naturalWidth);
        o.insert(QStringLiteral("naturalHeight"), image.naturalHeight);
        o.insert(QStringLiteral("colorSpace"), static_cast<int>(image.colorSpace));
        if (image.adjustmentLayerId)
            o.insert(QStringLiteral("adjustmentLayerId"),
                     image.adjustmentLayerId->toString(QUuid::WithoutBraces));
        if (image.smartSourceAssetId)
            o.insert(QStringLiteral("smartSourceAssetId"),
                     image.smartSourceAssetId->toString(QUuid::WithoutBraces));
        if (image.smartEditLayerId)
            o.insert(QStringLiteral("smartEditLayerId"),
                     image.smartEditLayerId->toString(QUuid::WithoutBraces));
        if (image.smartOwnerId)
            o.insert(QStringLiteral("smartOwnerId"),
                     image.smartOwnerId->toString(QUuid::WithoutBraces));
        if (!image.alphaMask.isNull()) {
            o.insert(QStringLiteral("alphaMask"),
                     QStringLiteral("masks/%1.png")
                         .arg(image.id().toString(QUuid::WithoutBraces)));
        }

        QJsonObject effects;
        QJsonObject outline;
        outline.insert(QStringLiteral("enabled"), image.effects.outline.enabled);
        outline.insert(QStringLiteral("color"), colorToString(image.effects.outline.color));
        outline.insert(QStringLiteral("width"), image.effects.outline.width);
        outline.insert(QStringLiteral("blur"), image.effects.outline.blur);
        outline.insert(QStringLiteral("opacity"), image.effects.outline.opacity);
        effects.insert(QStringLiteral("outline"), outline);

        QJsonObject dropShadow;
        dropShadow.insert(QStringLiteral("enabled"), image.effects.dropShadow.enabled);
        dropShadow.insert(QStringLiteral("color"), colorToString(image.effects.dropShadow.color));
        dropShadow.insert(QStringLiteral("distance"), image.effects.dropShadow.distance);
        dropShadow.insert(QStringLiteral("angleDeg"), image.effects.dropShadow.angleDeg);
        dropShadow.insert(QStringLiteral("blur"), image.effects.dropShadow.blur);
        dropShadow.insert(QStringLiteral("opacity"), image.effects.dropShadow.opacity);
        effects.insert(QStringLiteral("dropShadow"), dropShadow);

        QJsonObject innerShadow;
        innerShadow.insert(QStringLiteral("enabled"), image.effects.innerShadow.enabled);
        innerShadow.insert(QStringLiteral("color"), colorToString(image.effects.innerShadow.color));
        innerShadow.insert(QStringLiteral("distance"), image.effects.innerShadow.distance);
        innerShadow.insert(QStringLiteral("angleDeg"), image.effects.innerShadow.angleDeg);
        innerShadow.insert(QStringLiteral("blur"), image.effects.innerShadow.blur);
        innerShadow.insert(QStringLiteral("opacity"), image.effects.innerShadow.opacity);
        effects.insert(QStringLiteral("innerShadow"), innerShadow);

        QJsonObject colorOverlay;
        colorOverlay.insert(QStringLiteral("enabled"), image.effects.colorOverlay.enabled);
        colorOverlay.insert(QStringLiteral("color"), colorToString(image.effects.colorOverlay.color));
        colorOverlay.insert(QStringLiteral("opacity"), image.effects.colorOverlay.opacity);
        effects.insert(QStringLiteral("colorOverlay"), colorOverlay);

        o.insert(QStringLiteral("effects"), effects);
        break;
    }
    case LayerType::Frame: {
        o.insert(QStringLiteral("type"), QStringLiteral("frame"));
        const auto& frame = static_cast<const FrameLayer&>(layer);
        o.insert(QStringLiteral("frameW"), frame.frameRect.width());
        o.insert(QStringLiteral("frameH"), frame.frameRect.height());
        o.insert(QStringLiteral("frameFitMode"), frame.fitMode);
        if (!frame.imageAssetId.isNull())
            o.insert(QStringLiteral("imageAssetId"),
                     frame.imageAssetId.toString(QUuid::WithoutBraces));
        break;
    }
    case LayerType::Text: {
        o.insert(QStringLiteral("type"), QStringLiteral("text"));
        const auto& text = static_cast<const TextLayer&>(layer);
        o.insert(QStringLiteral("content"), text.content);
        o.insert(QStringLiteral("fontFamily"), text.fontFamily);
        o.insert(QStringLiteral("sizePt"), text.sizePt);
        o.insert(QStringLiteral("bold"), text.bold);
        o.insert(QStringLiteral("italic"), text.italic);
        o.insert(QStringLiteral("underline"), text.underline);
        o.insert(QStringLiteral("color"), colorToString(text.color));
        o.insert(QStringLiteral("letterSpacingPx"), text.letterSpacingPx);
        o.insert(QStringLiteral("vertical"), text.vertical);
        o.insert(QStringLiteral("lineHeightMult"), text.lineHeightMult);
        o.insert(QStringLiteral("align"), textAlignToString(text.align));
        o.insert(QStringLiteral("boxW"), text.box.width());
        o.insert(QStringLiteral("boxH"), text.box.height());
        // Texto em caminho (avançado): id do VectorLayer + offset.
        if (text.pathLayerId)
            o.insert(QStringLiteral("pathLayerId"), text.pathLayerId->toString(QUuid::WithoutBraces));
        o.insert(QStringLiteral("pathOffsetPct"), text.pathOffsetPct);

        QJsonObject effects;
        QJsonObject outline;
        outline.insert(QStringLiteral("enabled"), text.effects.outline.enabled);
        outline.insert(QStringLiteral("color"), colorToString(text.effects.outline.color));
        outline.insert(QStringLiteral("width"), text.effects.outline.width);
        effects.insert(QStringLiteral("outline"), outline);

        QJsonObject shadow;
        shadow.insert(QStringLiteral("enabled"), text.effects.shadow.enabled);
        shadow.insert(QStringLiteral("color"), colorToString(text.effects.shadow.color));
        shadow.insert(QStringLiteral("offsetX"), text.effects.shadow.offsetX);
        shadow.insert(QStringLiteral("offsetY"), text.effects.shadow.offsetY);
        shadow.insert(QStringLiteral("blur"), text.effects.shadow.blur);
        effects.insert(QStringLiteral("shadow"), shadow);

        QJsonObject gradient;
        gradient.insert(QStringLiteral("enabled"), text.effects.gradient.enabled);
        gradient.insert(QStringLiteral("type"), text.effects.gradient.type);
        gradient.insert(QStringLiteral("startColor"), colorToString(text.effects.gradient.startColor));
        gradient.insert(QStringLiteral("endColor"), colorToString(text.effects.gradient.endColor));
        gradient.insert(QStringLiteral("angleDeg"), text.effects.gradient.angleDeg);
        effects.insert(QStringLiteral("gradient"), gradient);

        QJsonObject texture;
        texture.insert(QStringLiteral("enabled"), text.effects.texture.enabled);
        texture.insert(QStringLiteral("assetId"), text.effects.texture.assetId.toString(QUuid::WithoutBraces));
        texture.insert(QStringLiteral("opacity"), text.effects.texture.opacity);
        effects.insert(QStringLiteral("texture"), texture);

        QJsonObject badge;
        badge.insert(QStringLiteral("enabled"), text.effects.badge.enabled);
        badge.insert(QStringLiteral("color"), colorToString(text.effects.badge.color));
        badge.insert(QStringLiteral("paddingX"), text.effects.badge.paddingX);
        badge.insert(QStringLiteral("paddingY"), text.effects.badge.paddingY);
        badge.insert(QStringLiteral("cornerRadius"), text.effects.badge.cornerRadius);
        effects.insert(QStringLiteral("badge"), badge);

        effects.insert(QStringLiteral("hollow"), text.effects.hollow);
        effects.insert(QStringLiteral("knockout"), text.effects.knockout);

        o.insert(QStringLiteral("effects"), effects);
        break;
    }
    case LayerType::Shape: {
        o.insert(QStringLiteral("type"), QStringLiteral("shape"));
        const auto& shape = static_cast<const ShapeLayer&>(layer);
        o.insert(QStringLiteral("kind"), shapeKindToString(shape.kind));
        o.insert(QStringLiteral("fill"), colorToString(shape.fill));
        o.insert(QStringLiteral("stroke"), colorToString(shape.stroke));
        o.insert(QStringLiteral("strokeWidth"), shape.strokeWidth);
        o.insert(QStringLiteral("cornerRadius"), shape.cornerRadius);
        if (shape.gradient.enabled)
            o.insert(QStringLiteral("gradient"), gradientToJson(shape.gradient));
        o.insert(QStringLiteral("starPoints"), shape.starPoints);
        o.insert(QStringLiteral("starInnerRatio"), shape.starInnerRatio);
        o.insert(QStringLiteral("strokeDashRatio"), shape.strokeDashRatio);
        if (shape.shadow.enabled) {
            QJsonObject sh;
            sh.insert(QStringLiteral("color"), colorToString(shape.shadow.color));
            sh.insert(QStringLiteral("offsetX"), shape.shadow.offsetX);
            sh.insert(QStringLiteral("offsetY"), shape.shadow.offsetY);
            sh.insert(QStringLiteral("blur"), shape.shadow.blur);
            o.insert(QStringLiteral("shadow"), sh);
        }
        QJsonArray points;
        for (const QPointF& point : shape.points)
            points.append(QJsonArray{point.x(), point.y()});
        o.insert(QStringLiteral("points"), points);
        break;
    }
    case LayerType::Background: {
        o.insert(QStringLiteral("type"), QStringLiteral("background"));
        const auto& background = static_cast<const BackgroundLayer&>(layer);
        o.insert(QStringLiteral("fill"), colorToString(background.fill));
        if (background.gradient.enabled)
            o.insert(QStringLiteral("gradient"),
                      gradientToJson(background.gradient));
        break;
    }
    case LayerType::Adjustment: {
        o.insert(QStringLiteral("type"), QStringLiteral("adjustment"));
        const auto& adj = static_cast<const AdjustmentLayer&>(layer);
        o.insert(QStringLiteral("kind"), static_cast<int>(adj.kind));
        if (adj.sourceLayerId)
            o.insert(QStringLiteral("sourceLayerId"),
                     adj.sourceLayerId->toString(QUuid::WithoutBraces));
        QJsonArray params;
        for (const auto& [key, value] : adj.parameters) {
            QJsonObject p;
            p.insert(QStringLiteral("key"), key);
            p.insert(QStringLiteral("value"), value);
            params.append(p);
        }
        o.insert(QStringLiteral("parameters"), params);
        o.insert(QStringLiteral("useLegacy"), adj.useLegacy);
        o.insert(QStringLiteral("preserveLuminosity"), adj.preserveLuminosity);
        break;
    }
    case LayerType::Fill: {
        o.insert(QStringLiteral("type"), QStringLiteral("fill"));
        const auto& fill = static_cast<const FillLayer&>(layer);
        o.insert(QStringLiteral("kind"), static_cast<int>(fill.kind));
        o.insert(QStringLiteral("color"), colorToString(fill.color));
        if (fill.gradient.enabled)
            o.insert(QStringLiteral("gradient"), gradientToJson(fill.gradient));
        o.insert(QStringLiteral("dither"), fill.dither);
        o.insert(QStringLiteral("alignWithLayer"), fill.alignWithLayer);
        o.insert(QStringLiteral("patternOffsetX"), fill.patternOffset.x());
        o.insert(QStringLiteral("patternOffsetY"), fill.patternOffset.y());
        break;
    }

    case LayerType::Vector: {
        o.insert(QStringLiteral("type"), QStringLiteral("vector"));
        const auto& vec = static_cast<const VectorLayer&>(layer);
        o.insert(QStringLiteral("fill"), colorToString(vec.fill));
        o.insert(QStringLiteral("stroke"), colorToString(vec.stroke));
        o.insert(QStringLiteral("strokeWidth"), vec.strokeWidth);
        o.insert(QStringLiteral("fillEnabled"), vec.fillEnabled);
        o.insert(QStringLiteral("strokeEnabled"), vec.strokeEnabled);
        o.insert(QStringLiteral("closed"), vec.closed);
        QJsonArray nodesArray;
        for (const auto& node : vec.nodes) {
            QJsonObject n;
            n.insert(QStringLiteral("x"), node.position.x());
            n.insert(QStringLiteral("y"), node.position.y());
            n.insert(QStringLiteral("handleInX"), node.handleIn.x());
            n.insert(QStringLiteral("handleInY"), node.handleIn.y());
            n.insert(QStringLiteral("handleOutX"), node.handleOut.x());
            n.insert(QStringLiteral("handleOutY"), node.handleOut.y());
            n.insert(QStringLiteral("smooth"), node.smooth);
            nodesArray.append(n);
        }
        o.insert(QStringLiteral("nodes"), nodesArray);
        break;
    }
    }
    return o;
}

QString alphaMaskEntry(const Layer& layer)
{
    return QStringLiteral("masks/%1.png")
        .arg(layer.id().toString(QUuid::WithoutBraces));
}

bool writeLayerMasks(mz_zip_archive* zip, const Layer& layer)
{
    if (layer.transient)
        return true;
    if (layer.type() == LayerType::Group) {
        const auto& group = static_cast<const GroupLayer&>(layer);
        for (const auto& child : group.children) {
            if (!writeLayerMasks(zip, *child))
                return false;
        }
        return true;
    }

    if (layer.type() != LayerType::Image && layer.vectorMask.isNull())
        return true;

    if (layer.type() == LayerType::Image) {
        const auto& image = static_cast<const ImageLayer&>(layer);
        if (!image.alphaMask.isNull()) {
            QByteArray pngBytes;
            QBuffer buffer(&pngBytes);
            if (!buffer.open(QIODevice::WriteOnly)
                || !image.alphaMask.convertToFormat(QImage::Format_Alpha8).save(&buffer, "PNG")) {
                return false;
            }

            const QByteArray entry = alphaMaskEntry(layer).toUtf8();
            if (!mz_zip_writer_add_mem(zip, entry.constData(), pngBytes.constData(),
                                       static_cast<size_t>(pngBytes.size()),
                                       MZ_DEFAULT_LEVEL)) {
                return false;
            }
        }
    }

    if (!layer.vectorMask.isNull()) {
        QByteArray pngBytes;
        QBuffer buffer(&pngBytes);
        if (!buffer.open(QIODevice::WriteOnly)
            || !layer.vectorMask.convertToFormat(QImage::Format_Alpha8).save(&buffer, "PNG")) {
            return false;
        }

        const QByteArray entry = QStringLiteral("masks/vector_%1.png")
            .arg(layer.id().toString(QUuid::WithoutBraces)).toUtf8();
        if (!mz_zip_writer_add_mem(zip, entry.constData(), pngBytes.constData(),
                                   static_cast<size_t>(pngBytes.size()),
                                   MZ_DEFAULT_LEVEL)) {
            return false;
        }
    }

    return true;
}

QString selectionSpaceName(SelectionSpace space)
{
    return space == SelectionSpace::Layer ? QStringLiteral("layer")
                                          : QStringLiteral("document");
}

std::optional<SelectionSpace> selectionSpaceFromName(const QString& name)
{
    if (name == QLatin1String("document"))
        return SelectionSpace::Document;
    if (name == QLatin1String("layer"))
        return SelectionSpace::Layer;
    return std::nullopt;
}

SelectionSpace inferSelectionSpace(const QImage& mask, const QSize& documentSize)
{
    // Projetos legacy não tinham metadados: este é o mesmo critério usado
    // pelas ferramentas/UI para distinguir uma máscara local do canvas.
    return !mask.isNull() && mask.size() != documentSize
        ? SelectionSpace::Layer
        : SelectionSpace::Document;
}

QJsonObject buildProjectJson(const Document& doc)
{
    QJsonObject root;
    root.insert(QLatin1String(kFormatKey), kProjectFormatVersion);

    QJsonObject app;
    app.insert(QStringLiteral("name"), QStringLiteral("CreatorCanvas"));
#ifdef CC_PROJECT_VERSION
    app.insert(QStringLiteral("version"), QStringLiteral(CC_PROJECT_VERSION));
#endif
    root.insert(QLatin1String(kAppKey), app);

    QJsonObject document;
    document.insert(QStringLiteral("width"), doc.width());
    document.insert(QStringLiteral("height"), doc.height());
    document.insert(QStringLiteral("dpi"), doc.dpi());
    document.insert(QStringLiteral("colorSpace"), static_cast<int>(doc.colorSpace()));
    if (!doc.iccProfile().isEmpty())
        document.insert(QStringLiteral("iccProfile"),
                        QString::fromLatin1(doc.iccProfile().toBase64()));
    root.insert(QLatin1String(kDocumentKey), document);

    QJsonArray assets;
    // Grava apenas os assets que camadas do documento referenciam. O
    // store também guarda bitmaps que só a PILHA de undo sustenta (e a
    // prévia transitória do mockup) — nenhum deles sobrevive a um
    // reload, então serializá-los era só peso morto no arquivo.
    const QSet<LayerId> persistedAssets = doc.referencedAssetIds(false);
    for (const Asset& asset : doc.assets().assets()) {
        if (!persistedAssets.contains(asset.id))
            continue;
        // Garante o SHA-256: assets com codificação preguiçosa ainda não
        // foram codificados neste ponto.
        const QByteArray& bytes = doc.assets().encodedBytes(asset.id);
        if (bytes.isEmpty())
            continue;
        QJsonObject o;
        o.insert(QStringLiteral("id"),
                 asset.id.toString(QUuid::WithoutBraces));
        o.insert(QStringLiteral("file"),
                 QStringLiteral("media/%1.%2")
                     .arg(asset.id.toString(QUuid::WithoutBraces),
                          asset.format));
        o.insert(QStringLiteral("format"), asset.format);
        o.insert(QStringLiteral("width"), asset.width);
        o.insert(QStringLiteral("height"), asset.height);
        o.insert(QStringLiteral("sha256"), asset.sha256);
        assets.append(o);
    }
    root.insert(QStringLiteral("assets"), assets);

    QJsonArray layers;
    for (const auto& child : doc.rootGroup()->children) {
        // B5: camadas transientes (prévia do mockup em diálogo modal) não
        // pertencem ao documento persistido — um autosave no meio do
        // diálogo gravaria uma camada que o usuário ainda nem confirmou.
        if (child->transient)
            continue;
        layers.append(writeLayer(*child));
    }
    root.insert(QLatin1String(kLayersKey), layers);

    // Keep the active pixel selection in the native project as well. This is
    // intentionally separate from layer alpha masks: a selection is editor
    // state and must be restored without changing the image pixels.
    if (!doc.pixelSelection().isNull()) {
        root.insert(QStringLiteral("pixelSelection"), QStringLiteral("selection.png"));
        root.insert(QStringLiteral("pixelSelectionSpace"),
                    selectionSpaceName(doc.pixelSelectionSpace()));
    }

    // Seleções guardadas (canais) — chave opcional: leitores antigos ignoram.
    if (!doc.savedSelections().empty()) {
        QJsonArray savedArr;
        for (const auto& s : doc.savedSelections()) {
            if (s.mask.isNull())
                continue;
            QJsonObject o;
            o.insert(QStringLiteral("id"), s.id.toString(QUuid::WithoutBraces));
            o.insert(QStringLiteral("name"), s.name);
            o.insert(QStringLiteral("space"), selectionSpaceName(s.space));
            o.insert(QStringLiteral("file"),
                     QStringLiteral("selections/%1.png")
                         .arg(s.id.toString(QUuid::WithoutBraces)));
            savedArr.append(o);
        }
        if (!savedArr.isEmpty())
            root.insert(QStringLiteral("savedSelections"), savedArr);
    }

    // Guias do canvas — chave opcional, números simples.
    if (!doc.guides().empty()) {
        QJsonArray guidesArr;
        for (const auto& g : doc.guides()) {
            QJsonObject o;
            o.insert(QStringLiteral("horizontal"), g.horizontal);
            o.insert(QStringLiteral("position"), g.position);
            guidesArr.append(o);
        }
        root.insert(QStringLiteral("guides"), guidesArr);
    }

    if (!doc.layerComps().empty()) {
        QJsonArray compsArr;
        for (const auto& comp : doc.layerComps()) {
            QJsonObject compObj;
            compObj.insert(QStringLiteral("id"), comp.id);
            compObj.insert(QStringLiteral("name"), comp.name);
            compObj.insert(QStringLiteral("comment"), comp.comment);
            compObj.insert(QStringLiteral("applyVisibility"), comp.applyVisibility);
            compObj.insert(QStringLiteral("applyPosition"), comp.applyPosition);
            compObj.insert(QStringLiteral("applyAppearance"), comp.applyAppearance);
            QJsonArray statesArr;
            for (const auto& s : comp.states) {
                QJsonObject stateObj;
                stateObj.insert(QStringLiteral("layerId"), s.layerId.toString(QUuid::WithoutBraces));
                if (s.visible.has_value())
                    stateObj.insert(QStringLiteral("visible"), *s.visible);
                if (s.position.has_value()) {
                    stateObj.insert(QStringLiteral("posX"), s.position->x());
                    stateObj.insert(QStringLiteral("posY"), s.position->y());
                }
                if (s.opacity.has_value())
                    stateObj.insert(QStringLiteral("opacity"), static_cast<double>(*s.opacity));
                if (s.blendMode.has_value())
                    stateObj.insert(QStringLiteral("blendMode"), blendModeToString(*s.blendMode));
                statesArr.append(stateObj);
            }
            compObj.insert(QStringLiteral("states"), statesArr);
            compsArr.append(compObj);
        }
        root.insert(QStringLiteral("layerComps"), compsArr);
    }

    // Checkpoints persistentes: snapshot `.creatorcanvas` canónico em base64.
    // Não serializamos QDataStream legacy nem shared_ptr rootSnapshot.
    if (!doc.documentVersions().empty()) {
        QJsonArray checkpointArr;
        for (const DocumentVersion& version : doc.documentVersions()) {
            if (version.snapshot.isEmpty()) continue;
            QJsonObject checkpoint;
            checkpoint.insert(QStringLiteral("id"), version.id.toString(QUuid::WithoutBraces));
            checkpoint.insert(QStringLiteral("name"), version.name);
            checkpoint.insert(QStringLiteral("description"), version.description);
            checkpoint.insert(QStringLiteral("createdAt"),
                              version.createdAt.toString(Qt::ISODateWithMs));
            checkpoint.insert(QStringLiteral("revision"), static_cast<double>(version.revision));
            checkpoint.insert(QStringLiteral("snapshot"),
                              QString::fromLatin1(version.snapshot.toBase64()));
            checkpointArr.append(checkpoint);
        }
        if (!checkpointArr.isEmpty())
            root.insert(QStringLiteral("documentCheckpoints"), checkpointArr);
    }

    if (!doc.webSlices().empty()) {
        QJsonArray slicesArr;
        for (const auto& slice : doc.webSlices()) {
            QJsonObject sliceObj;
            sliceObj.insert(QStringLiteral("id"), slice.id);
            sliceObj.insert(QStringLiteral("name"), slice.name);
            sliceObj.insert(QStringLiteral("x"), slice.rect.x());
            sliceObj.insert(QStringLiteral("y"), slice.rect.y());
            sliceObj.insert(QStringLiteral("w"), slice.rect.width());
            sliceObj.insert(QStringLiteral("h"), slice.rect.height());
            sliceObj.insert(QStringLiteral("kind"), slice.kind == SliceKind::Image ? QStringLiteral("image") : QStringLiteral("noImage"));
            sliceObj.insert(QStringLiteral("format"), slice.exportFormat);
            slicesArr.append(sliceObj);
        }
        root.insert(QStringLiteral("webSlices"), slicesArr);
    }

    return root;
}

bool writeArchive(const QString& filePath, const QByteArray& jsonBytes,
                  const Document& doc, QString* error,
                  const QImage* thumbnail = nullptr)
{
    const QFileInfo info(filePath);
    const QDir targetDir = info.dir();
    if (!targetDir.mkpath(QStringLiteral("."))) {
        *error = QStringLiteral("Could not create the destination folder.");
        return false;
    }

    // Gravação atômica: cria um arquivo temporário no mesmo diretório
    const QString tempFileName = QStringLiteral(".%1.tmp.%2")
                                     .arg(info.fileName(),
                                          QUuid::createUuid().toString(QUuid::WithoutBraces));
    const QString tempFilePath = targetDir.filePath(tempFileName);

    mz_zip_archive zip;
    std::memset(&zip, 0, sizeof(zip));

    if (!mz_zip_writer_init_file(&zip, QFile::encodeName(tempFilePath).constData(), 0)) {
        *error = QStringLiteral("Could not create the temporary project file.");
        return false;
    }

    const bool jsonOk =
        mz_zip_writer_add_mem(&zip, kEntryName, jsonBytes.constData(),
                              static_cast<size_t>(jsonBytes.size()),
                              MZ_DEFAULT_LEVEL);

    bool assetsOk = jsonOk;
    if (jsonOk) {
        // Mesmo filtro do JSON de assets: só o que as camadas referenciam.
        const QSet<LayerId> persistedAssets = doc.referencedAssetIds(false);
        for (const Asset& asset : doc.assets().assets()) {
            if (!persistedAssets.contains(asset.id))
                continue;
            // Codificação sob demanda: assets criados por pincel/gradiente
            // só são codificados para PNG no momento de salvar.
            const QByteArray& bytes = doc.assets().encodedBytes(asset.id);
            if (bytes.isEmpty()) {
                assetsOk = false;
                break;
            }
            const QString entry = QStringLiteral("media/%1.%2")
                                      .arg(asset.id.toString(QUuid::WithoutBraces),
                                           asset.format);
            if (!mz_zip_writer_add_mem(&zip, entry.toUtf8().constData(),
                                       bytes.constData(),
                                       static_cast<size_t>(bytes.size()),
                                       MZ_DEFAULT_LEVEL)) {
                assetsOk = false;
                break;
            }
        }
    }

    if (assetsOk) {
        for (const auto& child : doc.rootGroup()->children) {
            if (child->transient)
                continue; // B5: máscaras de prévia não entram no arquivo
            if (!writeLayerMasks(&zip, *child)) {
                assetsOk = false;
                break;
            }
        }
    }

    if (assetsOk && !doc.pixelSelection().isNull()) {
        QByteArray selectionBytes;
        if (!encodeAlphaMaskPng(doc.pixelSelection(), &selectionBytes)
            || !mz_zip_writer_add_mem(&zip, "selection.png",
                                      selectionBytes.constData(),
                                      static_cast<size_t>(selectionBytes.size()),
                                      MZ_DEFAULT_LEVEL)) {
            assetsOk = false;
        }
    }

    // Seleções guardadas: uma entrada PNG por canal em selections/<id>.png.
    if (assetsOk) {
        for (const auto& s : doc.savedSelections()) {
            if (s.mask.isNull())
                continue;
            const QString entry = QStringLiteral("selections/%1.png")
                                      .arg(s.id.toString(QUuid::WithoutBraces));
            QByteArray maskBytes;
            if (!encodeAlphaMaskPng(s.mask, &maskBytes)
                || !mz_zip_writer_add_mem(&zip, entry.toUtf8().constData(),
                                          maskBytes.constData(),
                                          static_cast<size_t>(maskBytes.size()),
                                          MZ_DEFAULT_LEVEL)) {
                assetsOk = false;
                break;
            }
        }
    }

    if (assetsOk && thumbnail && !thumbnail->isNull()) {
        QByteArray thumbBytes;
        QBuffer buffer(&thumbBytes);
        buffer.open(QIODevice::WriteOnly);
        thumbnail->save(&buffer, "PNG");
        buffer.close();

        if (!thumbBytes.isEmpty()) {
            mz_zip_writer_add_mem(&zip, "thumbnail.png", thumbBytes.constData(),
                                  static_cast<size_t>(thumbBytes.size()),
                                  MZ_DEFAULT_LEVEL);
        }
    }

    if (!assetsOk || !mz_zip_writer_finalize_archive(&zip)) {
        mz_zip_writer_end(&zip);
        QFile::remove(tempFilePath);
        *error = QStringLiteral("Could not write the project contents.");
        return false;
    }

    mz_zip_writer_end(&zip);

    // Substituição segura: NUNCA deixar o usuário sem nenhuma cópia do
    // projeto. Em POSIX, QFile::rename sobre arquivo existente substitui
    // atomicamente (remove+rename deixava uma janela em que um crash ou
    // falha de rename apagava TODAS as cópias).
    if (!QFile::rename(tempFilePath, filePath)) {
        // Rename pode falhar se o destino estiver aberto/travado (Windows).
        // Estratégia de backup: move o antigo para .bak, promove o temp e
        // só então remove o .bak — em qualquer falha, restaura o .bak.
        const QString bakPath = filePath + QStringLiteral(".bak");
        const bool hadExisting = QFile::exists(filePath);
        if (!hadExisting) {
            QFile::remove(tempFilePath);
            *error = QStringLiteral("Could not finalize the project file rename.");
            return false;
        }
        QFile::remove(bakPath);
        if (!QFile::rename(filePath, bakPath)) {
            QFile::remove(tempFilePath);
            *error = QStringLiteral("Could not overwrite the existing project file.");
            return false;
        }
        if (!QFile::rename(tempFilePath, filePath)) {
            // Fim do mundo: temp não virou destino. Restaura o .bak.
            QFile::rename(bakPath, filePath);
            QFile::remove(tempFilePath);
            *error = QStringLiteral("Could not finalize the project file rename.");
            return false;
        }
        QFile::remove(bakPath);
    }

    return true;
}


bool isSafeArchiveEntryName(const QString& name)
{
    if (name.isEmpty() || name.contains(QChar::Null) || name.contains(QLatin1Char('\\')))
        return false;
    if (name.startsWith(QLatin1Char('/')) || name.startsWith(QStringLiteral("//"))
        || QFileInfo(name).isAbsolute())
        return false;
    if (name.size() >= 2 && name.at(1) == QLatin1Char(':')
        && name.at(0).isLetter())
        return false;
    const QStringList components = name.split(QLatin1Char('/'));
    for (const QString& component : components) {
        if (component == QLatin1String(".."))
            return false;
    }
    return true;
}

bool isWantedArchiveEntry(const QString& name)
{
    return name == QLatin1String(kEntryName)
        || name == QLatin1String("selection.png")
        || name.startsWith(QLatin1String("media/"))
        || name.startsWith(QLatin1String("masks/"))
        || name.startsWith(QLatin1String("selections/"));
}

std::unique_ptr<Document> loadFail(QString* out, const QString& message,
                                   const QString& detail = {})
{
    qCWarning(lcSerialization) << "loadDocument failed:" << message << detail;
    if (out)
        *out = message;
    return nullptr;
}

bool migrateProjectJson(QJsonObject& root, int fromVersion, int targetVersion, QString* error)
{
    Q_UNUSED(error);
    for (int v = fromVersion; v < targetVersion; ++v) {
        switch (v) {
        case 0:
            if (!root.contains(QLatin1String(kDocumentKey))) {
                QJsonObject docObj;
                docObj.insert(QStringLiteral("width"), 1920);
                docObj.insert(QStringLiteral("height"), 1080);
                docObj.insert(QStringLiteral("dpi"), 96);
                root.insert(QLatin1String(kDocumentKey), docObj);
            }
            if (!root.contains(QLatin1String(kLayersKey))) {
                root.insert(QLatin1String(kLayersKey), QJsonArray());
            }
            break;
        default:
            break;
        }
    }
    root.insert(QLatin1String(kFormatKey), targetVersion);
    return true;
}

} // namespace

// Defined at cc scope (NOT the anonymous namespace): Layer declares this
// class as a friend so ids can be restored exactly as saved.
class ProjectReader
{
public:
    ProjectReader(const QJsonObject& root, const QHash<QString, QByteArray>& media)
        : m_root(root)
        , m_media(media)
    {
    }

    std::unique_ptr<Document> run(QString* error)
    {
        const QJsonValue format = m_root.value(QLatin1String(kFormatKey));
        if (!format.isDouble()) {
            *error = QStringLiteral(
                "This file is not a CreatorCanvas project "
                "(missing format version).");
            return nullptr;
        }

        const int version = format.toInt();
        if (version < 1) {
            *error = QStringLiteral(
                "This file has an invalid project format version.");
            return nullptr;
        }
        if (version > kProjectFormatVersion) {
            *error = QStringLiteral(
                "This project was saved by a newer version of CreatorCanvas "
                "and cannot be opened with this version.");
            return nullptr;
        }
        if (version < kProjectFormatVersion) {
            if (!migrateProjectJson(m_root, version, kProjectFormatVersion, error)) {
                return nullptr;
            }
        }

        const QJsonObject document =
            m_root.value(QLatin1String(kDocumentKey)).toObject();
        const int width = document.value(QStringLiteral("width")).toInt(-1);
        const int height = document.value(QStringLiteral("height")).toInt(-1);
        const int dpi = document.value(QStringLiteral("dpi")).toInt(96);
        if (width < 1 || height < 1) {
            *error = QStringLiteral(
                "The project file contains invalid canvas dimensions.");
            return nullptr;
        }
        if (!ImageLimits::isSupportedSize(QSize(width, height))) {
            *error = QStringLiteral(
                "The project canvas exceeds the 256 MP safety limit.");
            return nullptr;
        }

        auto doc = std::make_unique<Document>(width, height, dpi);
        const int colorSpace = document.value(QStringLiteral("colorSpace"))
                                   .toInt(static_cast<int>(ColorSpace::sRGB));
        if (colorSpace >= static_cast<int>(ColorSpace::sRGB) &&
            colorSpace <= static_cast<int>(ColorSpace::Lab))
            doc->setColorSpace(static_cast<ColorSpace>(colorSpace));
        if (document.contains(QStringLiteral("iccProfile")))
            doc->setIccProfile(QByteArray::fromBase64(
                document.value(QStringLiteral("iccProfile")).toString().toLatin1()));

        const QJsonArray assets = m_root.value(QLatin1String(kAssetsKey)).toArray();
        for (const QJsonValue& value : assets) {
            const QJsonObject o = value.toObject();
            Asset asset;
            asset.id = LayerId(o.value(QStringLiteral("id")).toString());
            const QString file = o.value(QStringLiteral("file")).toString();
            asset.format = o.value(QStringLiteral("format")).toString().toLower();
            asset.width = o.value(QStringLiteral("width")).toInt();
            asset.height = o.value(QStringLiteral("height")).toInt();
            asset.sha256 = o.value(QStringLiteral("sha256")).toString();

            // Whitelist: só formatos raster que o importador pode ter gravado
            // (svg/psd são re-codificados para PNG no import). Assim um projeto
            // malicioso não consegue declarar "svg" e fazer o QtSVG renderizar
            // o conteúdo, contornando o isSafeSvg do caminho de importação.
            static const QSet<QString> kAssetFormats = {
                QStringLiteral("png"), QStringLiteral("jpeg"), QStringLiteral("jpg"),
                QStringLiteral("webp"), QStringLiteral("bmp"),
            };
            if (!kAssetFormats.contains(asset.format)) {
                *error = QStringLiteral(
                    "The project contains an embedded asset with an unsupported format.");
                return nullptr;
            }
            if (asset.width <= 0 || asset.height <= 0
                || !ImageLimits::isSupportedSize(QSize(asset.width, asset.height))) {
                *error = QStringLiteral(
                    "The project contains an embedded asset with invalid dimensions.");
                return nullptr;
            }

            if (asset.id.isNull() || file.isEmpty() || asset.sha256.isEmpty()) {
                *error = QStringLiteral(
                    "The project file contains an invalid embedded asset.");
                return nullptr;
            }

            asset.encoded = m_media.value(file);
            if (asset.encoded.isEmpty()) {
                *error = QStringLiteral(
                    "An embedded image is missing from the project archive.");
                return nullptr;
            }

            const QString actualHash = QString::fromLatin1(
                QCryptographicHash::hash(asset.encoded,
                                         QCryptographicHash::Sha256).toHex());
            if (actualHash != asset.sha256) {
                *error = QStringLiteral(
                    "An embedded image failed the integrity check (SHA-256).");
                return nullptr;
            }

            doc->assets().restore(asset);
        }

        const QJsonArray layers = m_root.value(QLatin1String(kLayersKey)).toArray();
        for (const QJsonValue& value : layers) {
            std::unique_ptr<Layer> layer;
            if (!readLayer(value.toObject(), error, &layer))
                return nullptr;
            // Asset pendurado (arquivo editado/corrompido) viraria uma
            // camada invisível e silenciosa — falha com erro claro.
            std::function<bool(const Layer*)> validateAssets =
                [&](const Layer* l) -> bool {
                if (l->type() == LayerType::Image) {
                    const auto* img = static_cast<const ImageLayer*>(l);
                    // assetId nulo é legítimo (camada de imagem sem bitmap);
                    // id apontando para um asset que NÃO está no arquivo é
                    // corrupção — a camada ficaria invisível e silenciosa.
                    if (!img->assetId.isNull()
                        && !doc->assets().find(img->assetId)) {
                        *error = QStringLiteral(
                            "The project references an image that is not "
                            "embedded in the archive.");
                        return false;
                    }
                }
                if (l->type() == LayerType::Group) {
                    for (const auto& child :
                         static_cast<const GroupLayer*>(l)->children)
                        if (!validateAssets(child.get()))
                            return false;
                }
                return true;
            };
            if (!validateAssets(layer.get()))
                return nullptr;
            doc->addLayer(std::move(layer));
        }

        // Migração: projetos gravados antes da correção de grupos tenían
        // group.transform.position = (0,0) com rotação/escala/shear default, o
        // que fazia a matriz do grupo (T(pos)·T(-centro)) deslocar o conteúdo
        // para o canto superior esquerdo. Com a convenção atual, esses grupos
        // devem ter position = centro do contentBounds. Só tocamos em grupos
        // com a assinatura exata do bug (pos 0,0 e sem rotação/escala/shear) —
        // grupos movidos pelo utilizador têm position != (0,0) e não são
        // alterados.
        {
            std::function<void(GroupLayer*)> fixLegacyGroups = [&](GroupLayer* g) {
                for (auto& child : g->children) {
                    if (child->type() != LayerType::Group)
                        continue;
                    auto* sub = static_cast<GroupLayer*>(child.get());
                    fixLegacyGroups(sub);
                    const AffineTransform& t = sub->transform;
                    if (t.rotationDeg == 0.0 && t.scaleX == 1.0 && t.scaleY == 1.0
                        && t.shearX == 0.0 && t.shearY == 0.0
                        && t.position == QPointF(0, 0)) {
                        const QRectF b = sub->contentBounds();
                        if (!b.isEmpty())
                            sub->transform.position = b.center();
                    }
                }
            };
            fixLegacyGroups(doc->rootGroup());
        }

        const QString selectionFile = m_root.value(QStringLiteral("pixelSelection")).toString();
        if (!selectionFile.isEmpty()) {
            const QByteArray selectionBytes = m_media.value(selectionFile);
            const QImage restored = decodeAlphaMaskPng(selectionBytes);
            if (restored.isNull()) {
                *error = QStringLiteral("The project contains an unreadable pixel selection.");
                return nullptr;
            }
            const QString spaceName =
                m_root.value(QStringLiteral("pixelSelectionSpace")).toString();
            SelectionSpace space = inferSelectionSpace(restored, QSize(width, height));
            if (!spaceName.isEmpty()) {
                const auto declaredSpace = selectionSpaceFromName(spaceName);
                if (declaredSpace) {
                    space = *declaredSpace;
                } else {
                    qCWarning(lcSerialization)
                        << "Unknown pixel selection space; inferring from dimensions"
                        << spaceName;
                }
            }
            if (space == SelectionSpace::Document
                && restored.size() != QSize(width, height)) {
                *error = QStringLiteral("The project contains a document-space pixel selection with invalid dimensions.");
                return nullptr;
            }
            doc->setPixelSelection(std::move(restored), space);
        }

        // Seleções guardadas (canais). Lenient por compatibilidade: uma
        // entrada inválida é ignorada com warning, não invalida o projeto.
        const QJsonArray savedArr = m_root.value(QStringLiteral("savedSelections")).toArray();
        for (const auto& v : savedArr) {
            const QJsonObject o = v.toObject();
            const QUuid id = QUuid::fromString(o.value(QStringLiteral("id")).toString());
            const QString name = o.value(QStringLiteral("name")).toString();
            const QString file = o.value(QStringLiteral("file")).toString();
            if (id.isNull() || file.isEmpty())
                continue;
            const QImage mask = decodeAlphaMaskPng(m_media.value(file));
            if (mask.isNull()) {
                qCWarning(lcSerialization)
                    << "Ignoring unreadable saved selection entry" << id;
                continue;
            }
            SelectionSpace space = inferSelectionSpace(mask, QSize(width, height));
            const QString spaceName = o.value(QStringLiteral("space")).toString();
            if (!spaceName.isEmpty()) {
                const auto declaredSpace = selectionSpaceFromName(spaceName);
                if (declaredSpace)
                    space = *declaredSpace;
                else
                    qCWarning(lcSerialization)
                        << "Unknown saved selection space; inferring from dimensions"
                        << id << spaceName;
            }
            if (space == SelectionSpace::Document
                && mask.size() != QSize(width, height)) {
                qCWarning(lcSerialization)
                    << "Ignoring document-space saved selection with invalid dimensions"
                    << id;
                continue;
            }
            doc->restoreSavedSelection(id, name, mask, space);
        }

        // Guias (lenient: entradas inválidas são ignoradas).
        const QJsonArray guidesArr = m_root.value(QStringLiteral("guides")).toArray();
        if (!guidesArr.isEmpty()) {
            std::vector<Guide> guides;
            for (const auto& v : guidesArr) {
                const QJsonObject o = v.toObject();
                Guide g;
                g.horizontal = o.value(QStringLiteral("horizontal")).toBool(true);
                g.position = o.value(QStringLiteral("position")).toDouble();
                // Canvas Size/Rotate podem deixar uma guia fora dos limites
                // visíveis. Isso é uma coordenada de documento válida e deve
                // sobreviver ao round-trip; apenas NaN/inf são inválidos.
                if (std::isfinite(g.position))
                    guides.push_back(g);
            }
            if (!guides.empty())
                doc->setGuides(std::move(guides));
        }

        if (m_root.contains(QStringLiteral("layerComps"))) {
            const QJsonArray compsArr = m_root.value(QStringLiteral("layerComps")).toArray();
            for (const QJsonValue& val : compsArr) {
                const QJsonObject compObj = val.toObject();
                LayerComp comp;
                comp.id = compObj.value(QStringLiteral("id")).toString();
                comp.name = compObj.value(QStringLiteral("name")).toString();
                comp.comment = compObj.value(QStringLiteral("comment")).toString();
                comp.applyVisibility = compObj.value(QStringLiteral("applyVisibility")).toBool(true);
                comp.applyPosition = compObj.value(QStringLiteral("applyPosition")).toBool(true);
                comp.applyAppearance = compObj.value(QStringLiteral("applyAppearance")).toBool(true);
                const QJsonArray statesArr = compObj.value(QStringLiteral("states")).toArray();
                for (const QJsonValue& sVal : statesArr) {
                    const QJsonObject sObj = sVal.toObject();
                    CompLayerState state;
                    state.layerId = LayerId(sObj.value(QStringLiteral("layerId")).toString());
                    if (sObj.contains(QStringLiteral("visible")))
                        state.visible = sObj.value(QStringLiteral("visible")).toBool();
                    if (sObj.contains(QStringLiteral("posX")) && sObj.contains(QStringLiteral("posY"))) {
                        state.position = QPointF(sObj.value(QStringLiteral("posX")).toDouble(),
                                                 sObj.value(QStringLiteral("posY")).toDouble());
                    }
                    if (sObj.contains(QStringLiteral("opacity")))
                        state.opacity = static_cast<float>(sObj.value(QStringLiteral("opacity")).toDouble());
                    if (sObj.contains(QStringLiteral("blendMode")))
                        state.blendMode = blendModeFromString(sObj.value(QStringLiteral("blendMode")).toString());
                    comp.states.push_back(std::move(state));
                }
                doc->addLayerComp(std::move(comp));
            }
        }

        if (m_root.contains(QStringLiteral("webSlices"))) {
            const QJsonArray slicesArr = m_root.value(QStringLiteral("webSlices")).toArray();
            static const QSet<QString> kSliceFormats = {
                QStringLiteral("png"), QStringLiteral("jpeg"), QStringLiteral("jpg"),
                QStringLiteral("webp"), QStringLiteral("bmp"),
            };
            for (const QJsonValue& val : slicesArr) {
                const QJsonObject sliceObj = val.toObject();
                WebSlice slice;
                slice.id = sliceObj.value(QStringLiteral("id")).toString();
                if (slice.id.isEmpty())
                    slice.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
                slice.name = sliceObj.value(QStringLiteral("name")).toString();
                const QRectF rect(sliceObj.value(QStringLiteral("x")).toDouble(),
                                  sliceObj.value(QStringLiteral("y")).toDouble(),
                                  sliceObj.value(QStringLiteral("w")).toDouble(),
                                  sliceObj.value(QStringLiteral("h")).toDouble());
                // Fatia inválida (não-finita ou sem área) é ignorada em vez de
                // abortar o projeto inteiro.
                if (!std::isfinite(rect.x()) || !std::isfinite(rect.y())
                    || !std::isfinite(rect.width()) || !std::isfinite(rect.height())
                    || rect.width() <= 0.0 || rect.height() <= 0.0)
                    continue;
                slice.rect = rect;
                slice.kind = sliceObj.value(QStringLiteral("kind")).toString() == QLatin1String("noImage") ? SliceKind::NoImage : SliceKind::Image;
                const QString fmt = sliceObj.value(QStringLiteral("format")).toString(QStringLiteral("png")).toLower();
                slice.exportFormat = kSliceFormats.contains(fmt) ? fmt : QStringLiteral("png");
                doc->addWebSlice(std::move(slice));
            }
        }

        if (m_root.contains(QStringLiteral("documentCheckpoints"))) {
            const QJsonArray checkpointArr =
                m_root.value(QStringLiteral("documentCheckpoints")).toArray();
            std::vector<DocumentVersion> versions;
            versions.reserve(static_cast<size_t>(checkpointArr.size()));
            for (const QJsonValue& val : checkpointArr) {
                const QJsonObject checkpointObj = val.toObject();
                DocumentVersion version;
                version.id = QUuid::fromString(checkpointObj.value(QStringLiteral("id")).toString());
                if (version.id.isNull()) {
                    *error = QStringLiteral("The project contains an invalid checkpoint id.");
                    return nullptr;
                }
                version.name = checkpointObj.value(QStringLiteral("name")).toString();
                version.description = checkpointObj.value(QStringLiteral("description")).toString();
                version.createdAt = QDateTime::fromString(
                    checkpointObj.value(QStringLiteral("createdAt")).toString(), Qt::ISODateWithMs);
                if (!version.createdAt.isValid())
                    version.createdAt = QDateTime::currentDateTime();
                version.revision = checkpointObj.value(QStringLiteral("revision"))
                                      .toVariant().toULongLong();
                const QString snapshotB64 = checkpointObj.value(QStringLiteral("snapshot")).toString();
                version.snapshot = QByteArray::fromBase64(snapshotB64.toLatin1());
                if (version.snapshot.isEmpty()) {
                    *error = QStringLiteral("The project contains an empty checkpoint snapshot.");
                    return nullptr;
                }
                if (static_cast<mz_uint64>(version.snapshot.size()) > kMaxTotalUncompressedBytes) {
                    *error = QStringLiteral("Checkpoint snapshot exceeds safety size limits.");
                    return nullptr;
                }
                versions.push_back(std::move(version));
            }
            doc->replaceDocumentVersions(std::move(versions));
        }

        return doc;
    }

private:
    bool readLayer(const QJsonObject& o, QString* error,
                   std::unique_ptr<Layer>* out)
    {
        const QString type = o.value(QStringLiteral("type")).toString();
        const LayerId id(o.value(QStringLiteral("id")).toString());
        if (type.isEmpty() || id.isNull()) {
            *error = QStringLiteral(
                "A layer in the project file is missing its type or "
                "identifier.");
            return false;
        }

        if (type == QLatin1String("group"))
            return readGroup(o, id, error, out);
        if (type == QLatin1String("image"))
            return readImage(o, id, error, out);
        if (type == QLatin1String("frame")) {
            auto frame = std::make_unique<FrameLayer>();
            const double fw = clampEffect(o.value(QStringLiteral("frameW")).toDouble(0.0), 0.0, 1000000.0);
            const double fh = clampEffect(o.value(QStringLiteral("frameH")).toDouble(0.0), 0.0, 1000000.0);
            frame->frameRect = QRectF(0, 0, fw, fh);
            frame->fitMode = qBound(0, o.value(QStringLiteral("frameFitMode")).toInt(0), 2);
            const QString assetStr = o.value(QStringLiteral("imageAssetId")).toString();
            if (!assetStr.isEmpty()) {
                const QUuid parsed = QUuid::fromString(assetStr);
                if (!parsed.isNull())
                    frame->imageAssetId = parsed;
            }
            finishLayer(*frame, o, id);
            *out = std::move(frame);
            return true;
        }
        if (type == QLatin1String("text"))
            return readText(o, id, out);
        if (type == QLatin1String("shape"))
            return readShape(o, id, out);
        if (type == QLatin1String("vector"))
            return readVector(o, id, out);
        if (type == QLatin1String("background"))
            return readBackground(o, id, out);
        if (type == QLatin1String("adjustment"))
            return readAdjustment(o, id, out);
        if (type == QLatin1String("fill"))
            return readFill(o, id, out);

        qCWarning(lcSerialization)
            << "Unknown layer type" << type
            << "- loading as a placeholder group.";
        auto placeholder = std::make_unique<GroupLayer>();
        if (!readChildren(o, placeholder->children, error))
            return false;
        finishLayer(*placeholder, o, id);
        *out = std::move(placeholder);
        return true;
    }

    bool readGroup(const QJsonObject& o, const LayerId& id, QString* error,
                   std::unique_ptr<Layer>* out)
    {
        auto group = std::make_unique<GroupLayer>();
        group->isExpanded = o.value(QStringLiteral("isExpanded")).toBool(true);
        if (!readChildren(o, group->children, error))
            return false;
        finishLayer(*group, o, id);
        *out = std::move(group);
        return true;
    }

    bool readChildren(const QJsonObject& o,
                      std::vector<std::unique_ptr<Layer>>& children,
                      QString* error)
    {
        // Anti stack-overflow: um arquivo hostil com grupos aninhados até
        // centenas de milhares de níveis estourava a pilha do C. Limite
        // generoso para projetos reais, falha com erro amigável acima dele.
        if (m_readDepth >= 64) {
            *error = QStringLiteral(
                "The project contains groups nested too deeply.");
            return false;
        }
        struct DepthRestore {
            int& d;
            ~DepthRestore() { --d; }
        } restore{++m_readDepth};
        const QJsonArray array =
            o.value(QStringLiteral("children")).toArray();
        for (const QJsonValue& value : array) {
            std::unique_ptr<Layer> child;
            if (!readLayer(value.toObject(), error, &child))
                return false;
            children.push_back(std::move(child));
        }
        return true;
    }

    bool readImage(const QJsonObject& o, const LayerId& id, QString* error,
                   std::unique_ptr<Layer>* out)
    {
        auto image = std::make_unique<ImageLayer>();
        image->assetId = LayerId(o.value(QStringLiteral("assetId")).toString());
        image->naturalWidth = o.value(QStringLiteral("naturalWidth")).toInt();
        image->naturalHeight = o.value(QStringLiteral("naturalHeight")).toInt();
        // naturalWidth/Height alimentam buffers de render (contentBounds);
        // sem validación um projeto declarava 46341x46341 e matava a memória.
        if (image->naturalWidth <= 0 || image->naturalHeight <= 0
            || !ImageLimits::isSupportedSize(QSize(image->naturalWidth, image->naturalHeight))) {
            *error = QStringLiteral("An image layer has invalid dimensions.");
            return false;
        }
        const int colorSpace = o.value(QStringLiteral("colorSpace"))
                                   .toInt(static_cast<int>(ColorSpace::sRGB));
        if (colorSpace >= static_cast<int>(ColorSpace::sRGB) &&
            colorSpace <= static_cast<int>(ColorSpace::Lab))
            image->colorSpace = static_cast<ColorSpace>(colorSpace);
        const QString adjustmentId = o.value(QStringLiteral("adjustmentLayerId")).toString();
        if (!adjustmentId.isEmpty()) {
            const QUuid parsed = QUuid::fromString(adjustmentId);
            if (!parsed.isNull())
                image->adjustmentLayerId = parsed;
        }
        const QString smartSourceId = o.value(QStringLiteral("smartSourceAssetId")).toString();
        if (!smartSourceId.isEmpty()) {
            const QUuid parsed = QUuid::fromString(smartSourceId);
            if (!parsed.isNull())
                image->smartSourceAssetId = parsed;
        }
        const QString smartEditId = o.value(QStringLiteral("smartEditLayerId")).toString();
        if (!smartEditId.isEmpty()) {
            const QUuid parsed = QUuid::fromString(smartEditId);
            if (!parsed.isNull())
                image->smartEditLayerId = parsed;
        }
        const QString smartOwnerId = o.value(QStringLiteral("smartOwnerId")).toString();
        if (!smartOwnerId.isEmpty()) {
            const QUuid parsed = QUuid::fromString(smartOwnerId);
            if (!parsed.isNull())
                image->smartOwnerId = parsed;
        }

        const QString maskFile = o.value(QStringLiteral("alphaMask")).toString();
        if (!maskFile.isEmpty()) {
            const QByteArray maskBytes = m_media.value(maskFile);
            QImage mask;
            if (maskBytes.isEmpty() || !mask.loadFromData(maskBytes, "PNG")) {
                *error = QStringLiteral("An image layer has an unreadable alpha mask.");
                return false;
            }
            image->alphaMask = mask.convertToFormat(QImage::Format_Alpha8);
            const QSize expectedSize(image->naturalWidth, image->naturalHeight);
            if (expectedSize.isEmpty() || image->alphaMask.size() != expectedSize) {
                *error = QStringLiteral("An image layer has an alpha mask with invalid dimensions.");
                return false;
            }
        }

        const QJsonObject effects = o.value(QStringLiteral("effects")).toObject();
        const QJsonObject outline = effects.value(QStringLiteral("outline")).toObject();
        image->effects.outline.enabled = outline.value(QStringLiteral("enabled")).toBool(false);
        image->effects.outline.color = colorFromString(outline.value(QStringLiteral("color")).toString(QStringLiteral("#ffffff")));
        image->effects.outline.width = clampEffect(outline.value(QStringLiteral("width")).toDouble(8.0), 0.0, 4096.0);
        image->effects.outline.blur = clampEffect(outline.value(QStringLiteral("blur")).toDouble(0.0), 0.0, 1024.0);
        image->effects.outline.opacity = clampEffect(outline.value(QStringLiteral("opacity")).toDouble(1.0), 0.0, 1.0);

        const QJsonObject dropShadow = effects.value(QStringLiteral("dropShadow")).toObject();
        image->effects.dropShadow.enabled = dropShadow.value(QStringLiteral("enabled")).toBool(false);
        image->effects.dropShadow.color = colorFromString(dropShadow.value(QStringLiteral("color")).toString(QStringLiteral("#000000")));
        image->effects.dropShadow.distance = clampEffect(dropShadow.value(QStringLiteral("distance")).toDouble(10.0), -100000.0, 100000.0);
        image->effects.dropShadow.angleDeg = dropShadow.value(QStringLiteral("angleDeg")).toDouble(120.0);
        image->effects.dropShadow.blur = clampEffect(dropShadow.value(QStringLiteral("blur")).toDouble(15.0), 0.0, 1024.0);
        image->effects.dropShadow.opacity = clampEffect(dropShadow.value(QStringLiteral("opacity")).toDouble(0.75), 0.0, 1.0);

        const QJsonObject innerShadow = effects.value(QStringLiteral("innerShadow")).toObject();
        image->effects.innerShadow.enabled = innerShadow.value(QStringLiteral("enabled")).toBool(false);
        image->effects.innerShadow.color = colorFromString(innerShadow.value(QStringLiteral("color")).toString(QStringLiteral("#000000")));
        image->effects.innerShadow.distance = clampEffect(innerShadow.value(QStringLiteral("distance")).toDouble(8.0), -100000.0, 100000.0);
        image->effects.innerShadow.angleDeg = innerShadow.value(QStringLiteral("angleDeg")).toDouble(120.0);
        image->effects.innerShadow.blur = clampEffect(innerShadow.value(QStringLiteral("blur")).toDouble(10.0), 0.0, 1024.0);
        image->effects.innerShadow.opacity = clampEffect(innerShadow.value(QStringLiteral("opacity")).toDouble(0.6), 0.0, 1.0);

        const QJsonObject colorOverlay = effects.value(QStringLiteral("colorOverlay")).toObject();
        image->effects.colorOverlay.enabled = colorOverlay.value(QStringLiteral("enabled")).toBool(false);
        image->effects.colorOverlay.color = colorFromString(colorOverlay.value(QStringLiteral("color")).toString(QStringLiteral("#ff0000")));
        image->effects.colorOverlay.opacity = clampEffect(colorOverlay.value(QStringLiteral("opacity")).toDouble(0.5), 0.0, 1.0);

        finishLayer(*image, o, id);
        *out = std::move(image);
        return true;
    }

    bool readText(const QJsonObject& o, const LayerId& id,
                  std::unique_ptr<Layer>* out)
    {
        auto text = std::make_unique<TextLayer>();
        text->content = o.value(QStringLiteral("content")).toString();
        text->fontFamily = o.value(QStringLiteral("fontFamily"))
                               .toString(QStringLiteral("Sans Serif"));
        text->sizePt = clampEffect(o.value(QStringLiteral("sizePt")).toDouble(48.0), 1.0, 10000.0);
        text->bold = o.value(QStringLiteral("bold")).toBool(false);
        text->italic = o.value(QStringLiteral("italic")).toBool(false);
        text->underline = o.value(QStringLiteral("underline")).toBool(false);
        text->color =
            colorFromString(o.value(QStringLiteral("color")).toString());
        text->letterSpacingPx =
            clampEffect(o.value(QStringLiteral("letterSpacingPx")).toDouble(0.0), -10000.0, 10000.0);
        text->vertical = o.value(QStringLiteral("vertical")).toBool(false);
        text->lineHeightMult =
            clampEffect(o.value(QStringLiteral("lineHeightMult")).toDouble(1.0), 0.1, 100.0);
        text->align =
            textAlignFromString(o.value(QStringLiteral("align")).toString())
                .value_or(TextAlignment::Center);
        text->box = QSizeF(clampEffect(o.value(QStringLiteral("boxW")).toDouble(0.0), 0.0, 1000000.0),
                           clampEffect(o.value(QStringLiteral("boxH")).toDouble(0.0), 0.0, 1000000.0));
        // Texto em caminho (avançado): valida o id lido — caminho removido
        // ou de outro tipo equivem a "sem caminho" na renderização.
        const QString pathId = o.value(QStringLiteral("pathLayerId")).toString();
        if (!pathId.isEmpty()) {
            const QUuid parsed = QUuid::fromString(pathId);
            if (!parsed.isNull())
                text->pathLayerId = parsed;
        }
        text->pathOffsetPct = std::clamp(o.value(QStringLiteral("pathOffsetPct")).toDouble(0.0), 0.0, 1.0);

        const QJsonObject effects = o.value(QStringLiteral("effects")).toObject();
        const QJsonObject outline = effects.value(QStringLiteral("outline")).toObject();
        text->effects.outline.enabled = outline.value(QStringLiteral("enabled")).toBool(false);
        text->effects.outline.color = colorFromString(outline.value(QStringLiteral("color")).toString());
        text->effects.outline.width = clampEffect(outline.value(QStringLiteral("width")).toDouble(4.0), 0.0, 4096.0);

        const QJsonObject shadow = effects.value(QStringLiteral("shadow")).toObject();
        text->effects.shadow.enabled = shadow.value(QStringLiteral("enabled")).toBool(false);
        text->effects.shadow.color = colorFromString(shadow.value(QStringLiteral("color")).toString());
        text->effects.shadow.offsetX = clampEffect(shadow.value(QStringLiteral("offsetX")).toDouble(4.0), -100000.0, 100000.0);
        text->effects.shadow.offsetY = clampEffect(shadow.value(QStringLiteral("offsetY")).toDouble(4.0), -100000.0, 100000.0);
        text->effects.shadow.blur = clampEffect(shadow.value(QStringLiteral("blur")).toDouble(6.0), 0.0, 1024.0);

        const QJsonObject gradient = effects.value(QStringLiteral("gradient")).toObject();
        text->effects.gradient.enabled = gradient.value(QStringLiteral("enabled")).toBool(false);
        text->effects.gradient.type = gradient.value(QStringLiteral("type")).toInt(0);
        text->effects.gradient.startColor = colorFromString(gradient.value(QStringLiteral("startColor")).toString());
        text->effects.gradient.endColor = colorFromString(gradient.value(QStringLiteral("endColor")).toString());
        text->effects.gradient.angleDeg = gradient.value(QStringLiteral("angleDeg")).toDouble(0.0);

        const QJsonObject texture = effects.value(QStringLiteral("texture")).toObject();
        text->effects.texture.enabled = texture.value(QStringLiteral("enabled")).toBool(false);
        text->effects.texture.assetId = QUuid::fromString(texture.value(QStringLiteral("assetId")).toString());
        text->effects.texture.opacity = clampEffect(texture.value(QStringLiteral("opacity")).toDouble(1.0), 0.0, 1.0);

        const QJsonObject badge = effects.value(QStringLiteral("badge")).toObject();
        text->effects.badge.enabled = badge.value(QStringLiteral("enabled")).toBool(false);
        text->effects.badge.color = colorFromString(badge.value(QStringLiteral("color")).toString(QStringLiteral("#b4000000")));
        text->effects.badge.paddingX = clampEffect(badge.value(QStringLiteral("paddingX")).toDouble(14.0), 0.0, 1024.0);
        text->effects.badge.paddingY = clampEffect(badge.value(QStringLiteral("paddingY")).toDouble(8.0), 0.0, 1024.0);
        text->effects.badge.cornerRadius = clampEffect(badge.value(QStringLiteral("cornerRadius")).toDouble(8.0), 0.0, 1024.0);

        text->effects.hollow = effects.value(QStringLiteral("hollow")).toBool(false);
        text->effects.knockout = effects.value(QStringLiteral("knockout")).toBool(false);

        finishLayer(*text, o, id);
        *out = std::move(text);
        return true;
    }

    bool readShape(const QJsonObject& o, const LayerId& id,
                   std::unique_ptr<Layer>* out)
    {
        auto shape = std::make_unique<ShapeLayer>();
        shape->kind =
            shapeKindFromString(o.value(QStringLiteral("kind")).toString())
                .value_or(ShapeKind::Rectangle);
        shape->fill = colorFromString(o.value(QStringLiteral("fill")).toString());
        shape->stroke =
            colorFromString(o.value(QStringLiteral("stroke")).toString());
        shape->strokeWidth =
            clampEffect(o.value(QStringLiteral("strokeWidth")).toDouble(0.0), 0.0, 100000.0);
        shape->cornerRadius =
            clampEffect(o.value(QStringLiteral("cornerRadius")).toDouble(0.0), 0.0, 100000.0);
        if (o.contains(QStringLiteral("gradient")))
            shape->gradient =
                gradientFromJson(o.value(QStringLiteral("gradient")).toObject());
        shape->starPoints = qBound(3, o.value(QStringLiteral("starPoints")).toInt(5), 16);
        shape->starInnerRatio = qBound(0.1, o.value(QStringLiteral("starInnerRatio")).toDouble(0.42), 0.9);
        shape->strokeDashRatio = qBound(0.0, o.value(QStringLiteral("strokeDashRatio")).toDouble(0.0), 10.0);
        if (o.contains(QStringLiteral("shadow"))) {
            const QJsonObject sh = o.value(QStringLiteral("shadow")).toObject();
            shape->shadow.enabled = true;
            shape->shadow.color = colorFromString(sh.value(QStringLiteral("color")).toString());
            shape->shadow.offsetX = clampEffect(sh.value(QStringLiteral("offsetX")).toDouble(5.0), -100000.0, 100000.0);
            shape->shadow.offsetY = clampEffect(sh.value(QStringLiteral("offsetY")).toDouble(5.0), -100000.0, 100000.0);
            shape->shadow.blur = clampEffect(sh.value(QStringLiteral("blur")).toDouble(8.0), 0.0, 1024.0);
        }

        const QJsonArray points = o.value(QStringLiteral("points")).toArray();
        // Cap de vértices: um polígono com milhões de pontos congelaria o
        // renderer a cada pintura (o JSON é limitado a 128 MB).
        const int maxPoints = qMin(points.size(), 100000);
        for (int pi = 0; pi < maxPoints; ++pi) {
            const QJsonArray pair = points.at(pi).toArray();
            if (pair.size() == 2)
                shape->points.append(QPointF(pair.at(0).toDouble(),
                                             pair.at(1).toDouble()));
        }

        finishLayer(*shape, o, id);
        *out = std::move(shape);
        return true;
    }

    bool readBackground(const QJsonObject& o, const LayerId& id,
                        std::unique_ptr<Layer>* out)
    {
        auto background = std::make_unique<BackgroundLayer>();
        background->fill =
            colorFromString(o.value(QStringLiteral("fill")).toString());
        if (o.contains(QStringLiteral("gradient")))
            background->gradient =
                gradientFromJson(o.value(QStringLiteral("gradient")).toObject());
        finishLayer(*background, o, id);
        *out = std::move(background);
        return true;
    }

    bool readAdjustment(const QJsonObject& o, const LayerId& id,
                        std::unique_ptr<Layer>* out)
    {
        auto adjustment = std::make_unique<AdjustmentLayer>();
        {
            const int kindRaw = o.value(QStringLiteral("kind")).toInt(0);
            // Limite derivado do enum: um projecto gravado por uma versão
            // com mais tipos carrega, um com kind inválido é rejeitado.
            if (kindRaw < 0
                || kindRaw > static_cast<int>(AdjustmentType::Ripple)) {
                return false;
            }
            adjustment->kind = static_cast<AdjustmentType>(kindRaw);
        }
        const QString sourceId = o.value(QStringLiteral("sourceLayerId")).toString();
        if (!sourceId.isEmpty()) {
            const QUuid parsed = QUuid::fromString(sourceId);
            if (!parsed.isNull())
                adjustment->sourceLayerId = parsed;
        }
        const QJsonArray paramsArr =
            o.value(QStringLiteral("parameters")).toArray();
        for (const QJsonValue& p : paramsArr) {
            const QJsonObject pObj = p.toObject();
            adjustment->parameters.emplace_back(
                pObj.value(QStringLiteral("key")).toString(),
                pObj.value(QStringLiteral("value")).toDouble(0.0));
        }
        adjustment->useLegacy = o.value(QStringLiteral("useLegacy")).toBool(false);
        adjustment->preserveLuminosity =
            o.value(QStringLiteral("preserveLuminosity")).toBool(true);
        finishLayer(*adjustment, o, id);
        *out = std::move(adjustment);
        return true;
    }

    bool readFill(const QJsonObject& o, const LayerId& id,
                  std::unique_ptr<Layer>* out)
    {
        auto fill = std::make_unique<FillLayer>();
        {
            const int kindRaw = o.value(QStringLiteral("kind")).toInt(0);
            if (kindRaw < 0 || kindRaw > 2) { // FillType tem 3 valores (0..2)
                return false;
            }
            fill->kind = static_cast<FillType>(kindRaw);
        }
        fill->color =
            colorFromString(o.value(QStringLiteral("color")).toString());
        if (o.contains(QStringLiteral("gradient")))
            fill->gradient =
                gradientFromJson(o.value(QStringLiteral("gradient")).toObject());
        fill->dither = o.value(QStringLiteral("dither")).toBool(false);
        fill->alignWithLayer =
            o.value(QStringLiteral("alignWithLayer")).toBool(false);
        fill->patternOffset = QPointF(
            o.value(QStringLiteral("patternOffsetX")).toDouble(0.0),
            o.value(QStringLiteral("patternOffsetY")).toDouble(0.0));
        finishLayer(*fill, o, id);
        *out = std::move(fill);
        return true;
    }

    bool readVector(const QJsonObject& o, const LayerId& id,
                    std::unique_ptr<Layer>* out)
    {
        auto vec = std::make_unique<VectorLayer>();
        vec->fill = colorFromString(o.value(QStringLiteral("fill")).toString());
        vec->stroke = colorFromString(o.value(QStringLiteral("stroke")).toString());
        vec->strokeWidth = o.value(QStringLiteral("strokeWidth")).toDouble(2.0);
        vec->fillEnabled = o.value(QStringLiteral("fillEnabled")).toBool(true);
        vec->strokeEnabled = o.value(QStringLiteral("strokeEnabled")).toBool(true);
        vec->closed = o.value(QStringLiteral("closed")).toBool(false);

        const QJsonArray nodesArray = o.value(QStringLiteral("nodes")).toArray();
        for (const QJsonValue& val : nodesArray) {
            const QJsonObject n = val.toObject();
            VectorNode node;
            node.position = QPointF(n.value(QStringLiteral("x")).toDouble(),
                                    n.value(QStringLiteral("y")).toDouble());
            node.handleIn = QPointF(n.value(QStringLiteral("handleInX")).toDouble(),
                                    n.value(QStringLiteral("handleInY")).toDouble());
            node.handleOut = QPointF(n.value(QStringLiteral("handleOutX")).toDouble(),
                                     n.value(QStringLiteral("handleOutY")).toDouble());
            node.smooth = n.value(QStringLiteral("smooth")).toBool(false);
            vec->nodes.push_back(node);
        }

        vec->rebuildPath();
        finishLayer(*vec, o, id);
        *out = std::move(vec);
        return true;
    }

    void finishLayer(Layer& layer, const QJsonObject& o, const LayerId& id)
    {
        layer.m_id = id;
        layer.name = o.value(QStringLiteral("name")).toString();
        layer.visible = o.value(QStringLiteral("visible")).toBool(true);
        layer.locked = o.value(QStringLiteral("locked")).toBool(false);
        layer.colorTag =
            layerColorTagFromString(o.value(QStringLiteral("colorTag")).toString())
                .value_or(LayerColorTag::None);
        layer.setOpacity(
            float(o.value(QStringLiteral("opacity")).toDouble(1.0)));
        layer.setFillOpacity(
            float(o.value(QStringLiteral("fillOpacity")).toDouble(1.0)));
        layer.blendMode =
            blendModeFromString(o.value(QStringLiteral("blendMode")).toString())
                .value_or(BlendMode::Normal);
        layer.transform.position = QPointF(
            o.value(QStringLiteral("transformX")).toDouble(0.0),
            o.value(QStringLiteral("transformY")).toDouble(0.0));
        layer.transform.rotationDeg =
            o.value(QStringLiteral("rotation")).toDouble(0.0);
        layer.transform.scaleX =
            o.value(QStringLiteral("scaleX")).toDouble(1.0);
        layer.transform.scaleY =
            o.value(QStringLiteral("scaleY")).toDouble(1.0);
        layer.transform.shearX =
            o.value(QStringLiteral("shearX")).toDouble(0.0);
        layer.transform.shearY =
            o.value(QStringLiteral("shearY")).toDouble(0.0);

        if (o.contains(QStringLiteral("locks"))) {
            const QJsonObject locksObj = o.value(QStringLiteral("locks")).toObject();
            layer.locks.transparency = locksObj.value(QStringLiteral("transparency")).toBool(false);
            layer.locks.pixels = locksObj.value(QStringLiteral("pixels")).toBool(false);
            layer.locks.position = locksObj.value(QStringLiteral("position")).toBool(false);
            layer.locks.all = locksObj.value(QStringLiteral("all")).toBool(false);
        }

        if (o.contains(QStringLiteral("clipped")))
            layer.clipped = o.value(QStringLiteral("clipped")).toBool(false);
        if (o.contains(QStringLiteral("notes")))
            layer.notes = o.value(QStringLiteral("notes")).toString();
        if (o.contains(QStringLiteral("maskEnabled")))
            layer.maskEnabled = o.value(QStringLiteral("maskEnabled")).toBool(true);

        if (o.contains(QStringLiteral("linkGroup")))
            layer.linkGroup =
                o.value(QStringLiteral("linkGroup")).toVariant().toLongLong();

        if (o.contains(QStringLiteral("vectorMask"))) {
            const QString maskFile =
                o.value(QStringLiteral("vectorMask")).toString();
            const QByteArray maskBytes = m_media.value(maskFile);
            QImage mask;
            if (!maskBytes.isEmpty() && mask.loadFromData(maskBytes, "PNG"))
                layer.vectorMask = mask.convertToFormat(QImage::Format_Alpha8);
        }

        if (o.contains(QStringLiteral("blendIf"))) {
            const QJsonArray rangesArr = o.value(QStringLiteral("blendIf")).toArray();
            for (std::size_t i = 0; i < static_cast<std::size_t>(rangesArr.size()); ++i) {
                const QJsonObject rangeObj = rangesArr.at(static_cast<int>(i)).toObject();
                BlendRange thisRange;
                auto clampByte = [](int v) { return static_cast<quint8>(std::clamp(v, 0, 255)); };
                thisRange.black[0] = clampByte(rangeObj.value(QStringLiteral("thisBlackLo")).toInt(0));
                thisRange.black[1] = clampByte(rangeObj.value(QStringLiteral("thisBlackHi")).toInt(0));
                thisRange.white[0] = clampByte(rangeObj.value(QStringLiteral("thisWhiteLo")).toInt(255));
                thisRange.white[1] = clampByte(rangeObj.value(QStringLiteral("thisWhiteHi")).toInt(255));

                BlendRange underRange;
                underRange.black[0] = clampByte(rangeObj.value(QStringLiteral("underBlackLo")).toInt(0));
                underRange.black[1] = clampByte(rangeObj.value(QStringLiteral("underBlackHi")).toInt(0));
                underRange.white[0] = clampByte(rangeObj.value(QStringLiteral("underWhiteLo")).toInt(255));
                underRange.white[1] = clampByte(rangeObj.value(QStringLiteral("underWhiteHi")).toInt(255));

                layer.blendIf.set(i, {thisRange, underRange});
            }
        }
    }

    QJsonObject m_root;
    const QHash<QString, QByteArray>& m_media;
    int m_readDepth = 0;
};

bool saveDocument(const Document& doc, const QString& filePath,
                  QString* errorMessage,
                  const QImage* thumbnail)
{
    const QSize documentSize(doc.width(), doc.height());
    QString validationError;
    if (!validateDocumentFinite(doc, &validationError)) {
        if (errorMessage)
            *errorMessage = validationError;
        return false;
    }
    if (!ImageLimits::isSupportedSize(documentSize)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Canvas exceeds the 256 MP safety limit.");
        return false;
    }

    auto validateMask = [&](const QImage& mask, SelectionSpace space,
                            const QString& description) {
        if (mask.width() <= 0 || mask.height() <= 0) {
            if (errorMessage)
                *errorMessage = QStringLiteral("Cannot save %1 with invalid dimensions.")
                    .arg(description);
            return false;
        }
        if (space == SelectionSpace::Document && mask.size() != documentSize) {
            if (errorMessage)
                *errorMessage = QStringLiteral(
                    "Cannot save %1: its dimensions do not match the document.")
                    .arg(description);
            return false;
        }
        return true;
    };

    if (!doc.pixelSelection().isNull()
        && !validateMask(doc.pixelSelection(), doc.pixelSelectionSpace(),
                         QStringLiteral("the active pixel selection")))
        return false;
    for (const SavedSelection& saved : doc.savedSelections()) {
        if (!saved.mask.isNull()
            && !validateMask(saved.mask, saved.space,
                             QStringLiteral("saved selection \"%1\"").arg(saved.name)))
            return false;
    }
    for (const Guide& guide : doc.guides()) {
        if (!std::isfinite(guide.position)) {
            if (errorMessage)
                *errorMessage = QStringLiteral("Cannot save a guide with a non-finite position.");
            return false;
        }
    }

    const QByteArray bytes =
        QJsonDocument(buildProjectJson(doc)).toJson(QJsonDocument::Indented);

    QString localError;
    if (!writeArchive(filePath, bytes, doc, &localError, thumbnail)) {
        qCWarning(lcSerialization) << "saveDocument failed:" << localError
                                   << filePath;
        if (errorMessage)
            *errorMessage = localError;
        return false;
    }
    return true;
}


bool validateProjectJsonNumbers(const QJsonValue& value, QString* error,
                                const QString& path = QStringLiteral("project"),
                                int depth = 0)
{
    const auto fail = [&](const QString& message) {
        if (error) *error = message;
        return false;
    };
    if (depth > kMaxJsonNesting)
        return fail(QStringLiteral("JSON nested too deeply at %1.").arg(path));
    if (value.isDouble() && !std::isfinite(value.toDouble()))
        return fail(QStringLiteral("Non-finite number at %1.").arg(path));
    if (value.isArray()) {
        const QJsonArray array = value.toArray();
        for (int i = 0; i < array.size(); ++i) {
            if (!validateProjectJsonNumbers(array.at(i), error,
                                            QStringLiteral("%1[%2]").arg(path).arg(i),
                                            depth + 1))
                return false;
        }
        return true;
    }
    if (!value.isObject())
        return true;

    static const QSet<QString> numericKeys = {
        QStringLiteral("value"), QStringLiteral("x"), QStringLiteral("y"),
        QStringLiteral("w"), QStringLiteral("h"), QStringLiteral("posX"),
        QStringLiteral("posY"), QStringLiteral("transformX"), QStringLiteral("transformY"),
        QStringLiteral("rotation"), QStringLiteral("scaleX"), QStringLiteral("scaleY"),
        QStringLiteral("shearX"), QStringLiteral("shearY"), QStringLiteral("opacity"),
        QStringLiteral("fillOpacity"), QStringLiteral("sizePt"),
        QStringLiteral("letterSpacingPx"), QStringLiteral("lineHeightMult"),
        QStringLiteral("boxW"), QStringLiteral("boxH"), QStringLiteral("pathOffsetPct"),
        QStringLiteral("strokeWidth"), QStringLiteral("cornerRadius"),
        QStringLiteral("frameW"), QStringLiteral("frameH"), QStringLiteral("frameFitMode"),
        QStringLiteral("starInnerRatio"), QStringLiteral("strokeDashRatio"),
        QStringLiteral("patternOffsetX"), QStringLiteral("patternOffsetY"),
        QStringLiteral("angle"), QStringLiteral("centerX"), QStringLiteral("centerY"),
        QStringLiteral("radius"), QStringLiteral("offsetX"),
        QStringLiteral("offsetY"), QStringLiteral("blur"), QStringLiteral("distance"),
        QStringLiteral("angleDeg"), QStringLiteral("width"), QStringLiteral("height"),
        QStringLiteral("paddingX"), QStringLiteral("paddingY"),
        QStringLiteral("handleInX"), QStringLiteral("handleInY"),
        QStringLiteral("handleOutX"), QStringLiteral("handleOutY")
    };

    const QJsonObject object = value.toObject();
    for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
        const QString childPath = path + QLatin1Char('.') + it.key();
        if (numericKeys.contains(it.key())) {
            if (!it.value().isDouble()
                || !std::isfinite(it.value().toDouble()))
                return fail(QStringLiteral("Invalid numeric value at %1.").arg(childPath));
        }

        // Formas: pontos [x,y]; gradient stops [position,color].
        if (it.key() == QLatin1String("points") && it.value().isArray()) {
            const QJsonArray points = it.value().toArray();
            for (int i = 0; i < points.size(); ++i) {
                const QJsonArray point = points.at(i).toArray();
                if (point.size() < 2
                    || !point.at(0).isDouble() || !point.at(1).isDouble()
                    || !std::isfinite(point.at(0).toDouble())
                    || !std::isfinite(point.at(1).toDouble()))
                    return fail(QStringLiteral("Invalid point at %1[%2].").arg(childPath).arg(i));
            }
        }
        if (it.key() == QLatin1String("stops") && it.value().isArray()) {
            const QJsonArray stops = it.value().toArray();
            for (int i = 0; i < stops.size(); ++i) {
                const QJsonArray stop = stops.at(i).toArray();
                if (!stop.isEmpty()
                    && (!stop.at(0).isDouble() || !std::isfinite(stop.at(0).toDouble())))
                    return fail(QStringLiteral("Invalid gradient stop at %1[%2].").arg(childPath).arg(i));
            }
        }

        if (it.key() == QLatin1String("guides") && it.value().isArray()) {
            const QJsonArray guides = it.value().toArray();
            for (int i = 0; i < guides.size(); ++i) {
                const QJsonValue position = guides.at(i).toObject().value(QStringLiteral("position"));
                if (position.isUndefined())
                    continue;   // legacy/default
                if (!position.isDouble() || !std::isfinite(position.toDouble()))
                    return fail(QStringLiteral("Invalid guide at %1[%2].").arg(childPath).arg(i));
            }
        }
        if (!validateProjectJsonNumbers(it.value(), error, childPath, depth + 1))
            return false;
    }
    return true;
}

std::unique_ptr<Document> loadDocument(const QString& filePath,
                                       QString* errorMessage)
{
    mz_zip_archive zip;
    std::memset(&zip, 0, sizeof(zip));

    if (!mz_zip_reader_init_file(&zip, QFile::encodeName(filePath).constData(), 0)) {
        return loadFail(errorMessage, QStringLiteral(
            "The file could not be opened as a CreatorCanvas project. "
            "It may be corrupted or in a different format."), filePath);
    }

    QByteArray bytes;
    QHash<QString, QByteArray> media;
    {
        const mz_uint entryCount = mz_zip_reader_get_num_files(&zip);
        if (entryCount > kMaxProjectEntries) {
            mz_zip_reader_end(&zip);
            return loadFail(errorMessage, QStringLiteral(
                "The project archive contains too many files (possible corrupted file or zip bomb)."));
        }

        mz_uint64 totalUncompressedBytes = 0;
        QSet<QString> seenEntryNames;

        for (mz_uint i = 0; i < entryCount; ++i) {
            mz_zip_archive_file_stat stat;
            if (!mz_zip_reader_file_stat(&zip, i, &stat))
                continue;

            if (stat.m_is_directory)
                continue;

            if (stat.m_uncomp_size > kMaxSingleAssetSize) {
                mz_zip_reader_end(&zip);
                return loadFail(errorMessage, QStringLiteral(
                    "A file in the project archive exceeds safety size limits."));
            }

            totalUncompressedBytes += stat.m_uncomp_size;
            if (totalUncompressedBytes > kMaxTotalUncompressedBytes) {
                mz_zip_reader_end(&zip);
                return loadFail(errorMessage, QStringLiteral(
                    "Total uncompressed size of the project exceeds safety limits."));
            }

            const QString entryName = QString::fromUtf8(stat.m_filename);
            if (!isSafeArchiveEntryName(entryName)) {
                mz_zip_reader_end(&zip);
                return loadFail(errorMessage, QStringLiteral(
                    "The project archive contains an unsafe entry path."), entryName);
            }
            if (seenEntryNames.contains(entryName)) {
                mz_zip_reader_end(&zip);
                return loadFail(errorMessage, QStringLiteral(
                    "The project archive contains duplicate entries."), entryName);
            }
            seenEntryNames.insert(entryName);

            // Não gastar memória com entries que não fazem parte do projeto.
            if (!isWantedArchiveEntry(entryName))
                continue;

            size_t size = 0;
            if (void* data = mz_zip_reader_extract_to_heap(&zip, i, &size, 0)) {
                if (static_cast<mz_uint64>(size) > kMaxSingleAssetSize) {
                    mz_free(data);
                    mz_zip_reader_end(&zip);
                    return loadFail(errorMessage, QStringLiteral(
                        "A file in the project archive exceeds safety size limits."));
                }
                const QByteArray entryBytes(static_cast<const char*>(data),
                                            static_cast<qint64>(size));
                if (entryName == QLatin1String(kEntryName))
                    bytes = entryBytes;
                else
                    media.insert(entryName, entryBytes);
                mz_free(data);
            } else {
                mz_zip_reader_end(&zip);
                return loadFail(errorMessage, QStringLiteral(
                    "Could not extract a project archive entry."), entryName);
            }
        }
        mz_zip_reader_end(&zip);
    }

    if (bytes.isEmpty()) {
        return loadFail(errorMessage, QStringLiteral(
            "The project archive does not contain a readable project "
            "description (project.json)."));
    }

    bool scanOk = true;
    const int nesting = jsonNestingDepth(bytes, &scanOk);
    if (!scanOk || nesting > kMaxJsonNesting) {
        return loadFail(errorMessage, QStringLiteral(
            "The project description is malformed or nested too deeply."), filePath);
    }

    QJsonParseError parseError{};
    const QJsonDocument parsed = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !parsed.isObject()) {
        return loadFail(errorMessage, QStringLiteral(
            "The project description inside the file is not valid."),
            parseError.errorString());
    }

    QString numericError;
    if (!validateProjectJsonNumbers(parsed.object(), &numericError)) {
        return loadFail(errorMessage, QStringLiteral(
            "The project contains invalid or non-finite numeric values."), numericError);
    }

    QString error;
    ProjectReader reader(parsed.object(), media);
    auto document = reader.run(&error);
    if (!document) {
        qCWarning(lcSerialization) << "loadDocument failed:" << error
                                   << filePath;
        if (errorMessage)
            *errorMessage = error;
        return nullptr;
    }
    return document;
}

QImage loadProjectThumbnail(const QString& filePath)
{
    if (!QFile::exists(filePath))
        return {};

    mz_zip_archive zip;
    std::memset(&zip, 0, sizeof(zip));

    if (!mz_zip_reader_init_file(&zip, QFile::encodeName(filePath).constData(), 0))
        return {};

    int fileIndex = mz_zip_reader_locate_file(&zip, "thumbnail.png", nullptr, 0);
    if (fileIndex < 0) {
        mz_zip_reader_end(&zip);
        return {};
    }

    mz_zip_archive_file_stat stat;
    if (!mz_zip_reader_file_stat(&zip, static_cast<mz_uint>(fileIndex), &stat)) {
        mz_zip_reader_end(&zip);
        return {};
    }

    // Limite de segurança: thumbnail não deve ter mais que 8 MB
    if (stat.m_uncomp_size > 8ULL * 1024ULL * 1024ULL) {
        mz_zip_reader_end(&zip);
        return {};
    }

    size_t size = 0;
    void* data = mz_zip_reader_extract_to_heap(&zip, static_cast<mz_uint>(fileIndex), &size, 0);
    mz_zip_reader_end(&zip);

    if (!data)
        return {};

    QImage img;
    img.loadFromData(static_cast<const uchar*>(data), static_cast<int>(size), "PNG");
    mz_free(data);
    return img;
}

} // namespace cc
