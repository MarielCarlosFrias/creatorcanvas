#include "SvgExporter.h"

#include "core/Document.h"
#include "core/layers/Layer.h"
#include "rendering/CanvasRenderer.h"

#include <QBuffer>
#include <QFile>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QXmlStreamWriter>

#include <cmath>
#include <vector>

namespace cc {
namespace {

QString num(double v)
{
    if (!std::isfinite(v))
        return QStringLiteral("0");   // in-memory corrupt values never emit invalid SVG
    return QString::number(v, 'f', 3);
}

QString colorValue(const QColor& c)
{
    return c.name(QColor::HexRgb); // #rrggbb
}

QString opacityValue(float opacity)
{
    return opacity >= 1.0f ? QString() : num(opacity);
}

QString matrixValue(const AffineTransform& t, const QRectF& bounds)
{
    const QTransform m = t.matrix(bounds);
    return QStringLiteral("matrix(%1,%2,%3,%4,%5,%6)")
        .arg(num(m.m11())).arg(num(m.m12())).arg(num(m.m21()))
        .arg(num(m.m22())).arg(num(m.dx())).arg(num(m.dy()));
}

QString blendModeValue(BlendMode mode)
{
    const char* css = nullptr;
    switch (mode) {
    case BlendMode::Normal: return {};
    case BlendMode::Multiply: css = "multiply"; break;
    case BlendMode::Screen: css = "screen"; break;
    case BlendMode::Overlay: css = "overlay"; break;
    case BlendMode::Darken: css = "darken"; break;
    case BlendMode::Lighten: css = "lighten"; break;
    case BlendMode::Add: css = "plus-lighter"; break;
    case BlendMode::ColorDodge: css = "color-dodge"; break;
    case BlendMode::ColorBurn: css = "color-burn"; break;
    case BlendMode::HardLight: css = "hard-light"; break;
    case BlendMode::SoftLight: css = "soft-light"; break;
    case BlendMode::Difference: css = "difference"; break;
    case BlendMode::Exclusion: css = "exclusion"; break;
    }
    return QStringLiteral("mix-blend-mode:%1").arg(QLatin1String(css));
}

/// Converte um QPainterPath em dados "d" de SVG (M/L/C/Z).
QString pathToSvgData(const QPainterPath& path)
{
    QString d;
    bool hasSubpath = false;
    QPointF subpathStart;
    QPointF lastPoint;
    int subpathSegments = 0;

    auto closeIfClosed = [&]() {
        if (hasSubpath && subpathSegments > 0
            && qFuzzyCompare(subpathStart.x() + 1.0, lastPoint.x() + 1.0)
            && qFuzzyCompare(subpathStart.y() + 1.0, lastPoint.y() + 1.0)) {
            d += QStringLiteral("Z ");
        }
    };

    for (int i = 0; i < path.elementCount(); ++i) {
        const QPainterPath::Element e = path.elementAt(i);
        switch (e.type) {
        case QPainterPath::MoveToElement:
            closeIfClosed();
            subpathStart = QPointF(e.x, e.y);
            lastPoint = subpathStart;
            hasSubpath = true;
            subpathSegments = 0;
            d += QStringLiteral("M %1 %2 ").arg(num(e.x)).arg(num(e.y));
            break;
        case QPainterPath::LineToElement:
            lastPoint = QPointF(e.x, e.y);
            ++subpathSegments;
            d += QStringLiteral("L %1 %2 ").arg(num(e.x)).arg(num(e.y));
            break;
        case QPainterPath::CurveToElement: {
            if (i + 2 >= path.elementCount())
                break;
            const QPainterPath::Element e1 = path.elementAt(i + 1);
            const QPainterPath::Element e2 = path.elementAt(i + 2);
            lastPoint = QPointF(e2.x, e2.y);
            ++subpathSegments;
            d += QStringLiteral("C %1 %2 %3 %4 %5 %6 ")
                     .arg(num(e.x)).arg(num(e.y))
                     .arg(num(e1.x)).arg(num(e1.y))
                     .arg(num(e2.x)).arg(num(e2.y));
            i += 2;
            break;
        }
        case QPainterPath::CurveToDataElement:
            break; // consumido pelo CurveTo
        }
    }
    closeIfClosed();
    return d;
}

/// Caminho vetorial só para as formas básicas; vazio = usar fallback raster.
QPainterPath basicShapePath(const ShapeLayer& s)
{
    QPainterPath p;
    const QRectF r = s.points.boundingRect();
    switch (s.kind) {
    case ShapeKind::Rectangle:
        p.addRect(r);
        return p;
    case ShapeKind::RoundedRect:
        p.addRoundedRect(r, s.cornerRadius, s.cornerRadius);
        return p;
    case ShapeKind::Ellipse:
        p.addEllipse(r);
        return p;
    case ShapeKind::Line:
        if (s.points.size() >= 2) {
            p.moveTo(s.points.at(0));
            p.lineTo(s.points.at(1));
        }
        return p;
    case ShapeKind::Polygon:
        if (!s.points.isEmpty()) {
            p.addPolygon(s.points);
            p.closeSubpath();
        }
        return p;
    default:
        return {};
    }
}

QByteArray rasterLayerPng(const Document& doc, const LayerId& id)
{
    QImage img(doc.width(), doc.height(), QImage::Format_ARGB32_Premultiplied);
    if (img.isNull())
        return {};
    img.fill(Qt::transparent);
    {
        QPainter painter(&img);
        if (!painter.isActive())
            return {};
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);
        RenderOptions options;
        options.drawCheckerboard = false;
        options.canvasBorder = Qt::transparent;
        renderSiblingLayers(doc, {id}, &painter, options);
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    if (!buffer.open(QIODevice::WriteOnly))
        return {};
    if (!img.save(&buffer, "PNG"))
        return {};
    buffer.close();
    return bytes;
}

struct SvgGradientDef {
    QString id;
    const Gradient* gradient = nullptr;
    QRectF bounds;
};

struct SvgDefsContext {
    std::vector<SvgGradientDef> defs;
    QHash<const Gradient*, QString> ids;
};

void registerGradient(const Gradient& g, const QRectF& bounds, SvgDefsContext& ctx)
{
    if (!g.enabled || g.stops.isEmpty() || g.kind == GradientKind::Conical)
        return;
    if (ctx.ids.contains(&g))
        return;
    const QString id = QStringLiteral("g%1").arg(static_cast<int>(ctx.defs.size()) + 1);
    ctx.ids.insert(&g, id);
    ctx.defs.push_back({id, &g, bounds});
}

void collectLayerGradients(const Document& doc, const Layer& layer, SvgDefsContext& ctx)
{
    if (!layer.visible)
        return;
    const QRectF docRect(0, 0, doc.width(), doc.height());
    switch (layer.type()) {
    case LayerType::Group:
        for (const auto& child : static_cast<const GroupLayer&>(layer).children)
            collectLayerGradients(doc, *child, ctx);
        break;
    case LayerType::Background:
        registerGradient(static_cast<const BackgroundLayer&>(layer).gradient, docRect, ctx);
        break;
    case LayerType::Fill: {
        const auto& fl = static_cast<const FillLayer&>(layer);
        if (fl.kind == FillType::Gradient)
            registerGradient(fl.gradient, docRect, ctx);
        break;
    }
    case LayerType::Shape: {
        const auto& s = static_cast<const ShapeLayer&>(layer);
        if (s.gradient.enabled && s.kind != ShapeKind::Line && !basicShapePath(s).isEmpty())
            registerGradient(s.gradient, layer.contentBounds(), ctx);
        break;
    }
    default:
        break;
    }
}

void writeDefsBlock(QXmlStreamWriter& w, const SvgDefsContext& ctx)
{
    if (ctx.defs.empty())
        return;
    w.writeStartElement(QStringLiteral("defs"));
    for (const auto& def : ctx.defs) {
        const Gradient& g = *def.gradient;
        const QRectF& bounds = def.bounds;
        if (g.kind == GradientKind::Linear) {
            const double rad = qDegreesToRadians(g.angleDeg);
            const double cx = bounds.center().x();
            const double cy = bounds.center().y();
            const double len = qMax(bounds.width(), bounds.height()) / 2.0;
            w.writeStartElement(QStringLiteral("linearGradient"));
            w.writeAttribute(QStringLiteral("id"), def.id);
            w.writeAttribute(QStringLiteral("gradientUnits"), QStringLiteral("userSpaceOnUse"));
            w.writeAttribute(QStringLiteral("x1"), num(cx - std::cos(rad) * len));
            w.writeAttribute(QStringLiteral("y1"), num(cy - std::sin(rad) * len));
            w.writeAttribute(QStringLiteral("x2"), num(cx + std::cos(rad) * len));
            w.writeAttribute(QStringLiteral("y2"), num(cy + std::sin(rad) * len));
        } else { // Radial
            w.writeStartElement(QStringLiteral("radialGradient"));
            w.writeAttribute(QStringLiteral("id"), def.id);
            w.writeAttribute(QStringLiteral("gradientUnits"), QStringLiteral("userSpaceOnUse"));
            w.writeAttribute(QStringLiteral("cx"), num(bounds.left() + g.center.x() * bounds.width()));
            w.writeAttribute(QStringLiteral("cy"), num(bounds.top() + g.center.y() * bounds.height()));
            w.writeAttribute(QStringLiteral("r"),
                             num(qMax(bounds.width(), bounds.height()) * g.radius));
        }
        for (const auto& stop : g.stops) {
            w.writeStartElement(QStringLiteral("stop"));
            w.writeAttribute(QStringLiteral("offset"), num(stop.position));
            w.writeAttribute(QStringLiteral("stop-color"), colorValue(stop.color));
            if (stop.color.alpha() < 255)
                w.writeAttribute(QStringLiteral("stop-opacity"), num(stop.color.alpha() / 255.0));
            w.writeEndElement(); // stop
        }
        w.writeEndElement(); // gradient
    }
    w.writeEndElement(); // defs
}

struct CommonAttrs {
    float opacity = 1.0f;
    AffineTransform transform;
    QRectF bounds;
    BlendMode blendMode = BlendMode::Normal;
};

void writeCommon(QXmlStreamWriter& w, const CommonAttrs& c)
{
    const QString op = opacityValue(c.opacity);
    if (!op.isEmpty())
        w.writeAttribute(QStringLiteral("opacity"), op);
    const QString m = matrixValue(c.transform, c.bounds);
    if (!m.isEmpty() && m != QLatin1String("matrix(1.000,0.000,0.000,1.000,0.000,0.000)"))
        w.writeAttribute(QStringLiteral("transform"), m);
    const QString bm = blendModeValue(c.blendMode);
    if (!bm.isEmpty())
        w.writeAttribute(QStringLiteral("style"), bm);
}

void writeFillStroke(QXmlStreamWriter& w, const QColor& fill, float fillOpacity,
                     const Gradient* grad, const SvgDefsContext& defsCtx)
{
    if (grad && grad->enabled && !grad->stops.isEmpty()) {
        if (grad->kind == GradientKind::Conical) {
            const QColor& c = grad->stops.first().color;
            w.writeAttribute(QStringLiteral("fill"), colorValue(c));
            const double alpha = (c.alpha() / 255.0) * fillOpacity;
            if (alpha < 1.0 - 1e-4)
                w.writeAttribute(QStringLiteral("fill-opacity"), num(alpha));
            return;
        }
        const auto it = defsCtx.ids.constFind(grad);
        if (it != defsCtx.ids.constEnd()) {
            w.writeAttribute(QStringLiteral("fill"), QStringLiteral("url(#%1)").arg(it.value()));
            if (fillOpacity < 1.0f)
                w.writeAttribute(QStringLiteral("fill-opacity"), num(fillOpacity));
            return;
        }
    }
    w.writeAttribute(QStringLiteral("fill"), colorValue(fill));
    const double alpha = (fill.alpha() / 255.0) * fillOpacity;
    if (alpha < 1.0 - 1e-4)
        w.writeAttribute(QStringLiteral("fill-opacity"), num(alpha));
}

void writeLayer(QXmlStreamWriter& w, const Document& doc, const Layer& layer,
                const SvgDefsContext& defsCtx, bool* ok);

void writeRasterFallback(QXmlStreamWriter& w, const Document& doc, const Layer& layer, bool* ok)
{
    const QByteArray png = rasterLayerPng(doc, layer.id());
    if (png.isEmpty()) {
        if (ok) *ok = false;
        return;
    }
    // rasterLayerPng() já desenha a camada em coordenadas do documento,
    // incluindo transform e opacidade. Reaplicar qualquer um dos dois no
    // <image> deslocaria/redimensionaria (ou esbateria) a camada uma segunda
    // vez. O blend fica no elemento para compor com o restante SVG.
    CommonAttrs c{1.0f, AffineTransform{}, QRectF(), layer.blendMode};
    w.writeStartElement(QStringLiteral("image"));
    w.writeAttribute(QStringLiteral("x"), num(0));
    w.writeAttribute(QStringLiteral("y"), num(0));
    w.writeAttribute(QStringLiteral("width"), num(doc.width()));
    w.writeAttribute(QStringLiteral("height"), num(doc.height()));
    w.writeAttribute(QStringLiteral("preserveAspectRatio"), QStringLiteral("none"));
    w.writeAttribute(QStringLiteral("href"),
                     QStringLiteral("data:image/png;base64,")
                         + QString::fromLatin1(png.toBase64()));
    writeCommon(w, c);
    w.writeEndElement();
}

void writeLayer(QXmlStreamWriter& w, const Document& doc, const Layer& layer,
                const SvgDefsContext& defsCtx, bool* ok)
{
    if (!layer.visible)
        return;
    const QRectF bounds = layer.contentBounds();
    CommonAttrs c{layer.opacity(), layer.transform, bounds, layer.blendMode};

    switch (layer.type()) {
    case LayerType::Group: {
        w.writeStartElement(QStringLiteral("g"));
        writeCommon(w, c);
        for (const auto& child : static_cast<const GroupLayer&>(layer).children) {
            if (!child || child->transient)
                continue;
            writeLayer(w, doc, *child, defsCtx, ok);
        }
        w.writeEndElement();
        return;
    }
    case LayerType::Background: {
        const auto& bg = static_cast<const BackgroundLayer&>(layer);
        w.writeStartElement(QStringLiteral("rect"));
        w.writeAttribute(QStringLiteral("x"), num(0));
        w.writeAttribute(QStringLiteral("y"), num(0));
        w.writeAttribute(QStringLiteral("width"), num(doc.width()));
        w.writeAttribute(QStringLiteral("height"), num(doc.height()));
        writeFillStroke(w, bg.fill, layer.fillOpacity(), &bg.gradient, defsCtx);
        writeCommon(w, c);
        w.writeEndElement();
        return;
    }
    case LayerType::Fill: {
        const auto& fl = static_cast<const FillLayer&>(layer);
        w.writeStartElement(QStringLiteral("rect"));
        w.writeAttribute(QStringLiteral("x"), num(0));
        w.writeAttribute(QStringLiteral("y"), num(0));
        w.writeAttribute(QStringLiteral("width"), num(doc.width()));
        w.writeAttribute(QStringLiteral("height"), num(doc.height()));
        const QColor fill = fl.kind == FillType::Solid ? fl.color : Qt::transparent;
        writeFillStroke(w, fill, layer.fillOpacity(),
                        fl.kind == FillType::Gradient ? &fl.gradient : nullptr, defsCtx);
        writeCommon(w, c);
        w.writeEndElement();
        return;
    }
    case LayerType::Shape: {
        const auto& s = static_cast<const ShapeLayer&>(layer);
        const QPainterPath p = basicShapePath(s);
        if (p.isEmpty()) {
            writeRasterFallback(w, doc, layer, ok); // formas complexas → raster
            return;
        }
        w.writeStartElement(p.elementCount() == 2 && s.kind == ShapeKind::Line
                                ? QStringLiteral("line") : QStringLiteral("path"));
        if (s.kind == ShapeKind::Line) {
            w.writeAttribute(QStringLiteral("x1"), num(s.points.at(0).x()));
            w.writeAttribute(QStringLiteral("y1"), num(s.points.at(0).y()));
            w.writeAttribute(QStringLiteral("x2"), num(s.points.at(1).x()));
            w.writeAttribute(QStringLiteral("y2"), num(s.points.at(1).y()));
            w.writeAttribute(QStringLiteral("fill"), QStringLiteral("none"));
        } else {
            w.writeAttribute(QStringLiteral("d"), pathToSvgData(p));
            writeFillStroke(w, s.fill, layer.fillOpacity(),
                            s.gradient.enabled ? &s.gradient : nullptr, defsCtx);
        }
        if (s.stroke.alpha() > 0 && s.strokeWidth > 0) {
            w.writeAttribute(QStringLiteral("stroke"), colorValue(s.stroke));
            w.writeAttribute(QStringLiteral("stroke-width"), num(s.strokeWidth));
            if (s.stroke.alpha() < 255)
                w.writeAttribute(QStringLiteral("stroke-opacity"), num(s.stroke.alpha() / 255.0));
        } else if (s.kind != ShapeKind::Line) {
            w.writeAttribute(QStringLiteral("stroke"), QStringLiteral("none"));
        }
        writeCommon(w, c);
        w.writeEndElement();
        return;
    }
    case LayerType::Vector: {
        const auto& v = static_cast<const VectorLayer&>(layer);
        if (v.path.isEmpty()) {
            writeRasterFallback(w, doc, layer, ok);
            return;
        }
        w.writeStartElement(QStringLiteral("path"));
        w.writeAttribute(QStringLiteral("d"), pathToSvgData(v.path));
        if (v.fillEnabled) {
            w.writeAttribute(QStringLiteral("fill"), colorValue(v.fill));
            const double fillAlpha = (v.fill.alpha() / 255.0) * layer.fillOpacity();
            if (fillAlpha < 1.0 - 1e-4)
                w.writeAttribute(QStringLiteral("fill-opacity"), num(fillAlpha));
        } else {
            w.writeAttribute(QStringLiteral("fill"), QStringLiteral("none"));
        }
        if (v.strokeEnabled && v.stroke.alpha() > 0 && v.strokeWidth > 0) {
            w.writeAttribute(QStringLiteral("stroke"), colorValue(v.stroke));
            w.writeAttribute(QStringLiteral("stroke-width"), num(v.strokeWidth));
            if (v.stroke.alpha() < 255)
                w.writeAttribute(QStringLiteral("stroke-opacity"), num(v.stroke.alpha() / 255.0));
        } else {
            w.writeAttribute(QStringLiteral("stroke"), QStringLiteral("none"));
        }
        writeCommon(w, c);
        w.writeEndElement();
        return;
    }
    case LayerType::Text: {
        const auto& t = static_cast<const TextLayer&>(layer);
        w.writeStartElement(QStringLiteral("text"));
        // O texto é definido no espaço LOCAL da camada, tal como no renderer.
        // transform.position pertence apenas à matriz comum; usá-lo também em
        // x/y aplicava a translação duas vezes.
        double localX = bounds.center().x();
        if (t.align == TextAlignment::Left)
            localX = bounds.left();
        else if (t.align == TextAlignment::Right)
            localX = bounds.right();
        w.writeAttribute(QStringLiteral("x"), num(localX));
        w.writeAttribute(QStringLiteral("y"), num(bounds.center().y()));
        w.writeAttribute(QStringLiteral("font-family"), t.fontFamily);
        w.writeAttribute(QStringLiteral("font-size"), num(t.sizePt));
        if (t.bold)
            w.writeAttribute(QStringLiteral("font-weight"), QStringLiteral("bold"));
        if (t.italic)
            w.writeAttribute(QStringLiteral("font-style"), QStringLiteral("italic"));
        if (t.underline)
            w.writeAttribute(QStringLiteral("text-decoration"), QStringLiteral("underline"));
        w.writeAttribute(QStringLiteral("fill"), colorValue(t.color));
        const double textAlpha = (t.color.alpha() / 255.0) * layer.fillOpacity();
        if (textAlpha < 1.0 - 1e-4)
            w.writeAttribute(QStringLiteral("fill-opacity"), num(textAlpha));
        const char* anchor = t.align == TextAlignment::Left ? "start"
                           : t.align == TextAlignment::Right ? "end" : "middle";
        w.writeAttribute(QStringLiteral("text-anchor"), QLatin1String(anchor));
        w.writeAttribute(QStringLiteral("dominant-baseline"), QStringLiteral("central"));
        writeCommon(w, c);
        const QStringList lines = t.content.split(QLatin1Char('\n'));
        if (lines.size() <= 1) {
            w.writeCharacters(t.content);
        } else {
            const double lineHeight = t.sizePt * std::max(0.5, t.lineHeightMult);
            const double startY = bounds.center().y() - ((lines.size() - 1) * lineHeight) / 2.0;
            for (int i = 0; i < lines.size(); ++i) {
                w.writeStartElement(QStringLiteral("tspan"));
                w.writeAttribute(QStringLiteral("x"), num(localX));
                w.writeAttribute(QStringLiteral("y"), num(startY + i * lineHeight));
                w.writeCharacters(lines[i]);
                w.writeEndElement();
            }
        }
        w.writeEndElement();
        return;
    }
    case LayerType::Image:
    case LayerType::Adjustment:
    default:
        // Imagens e ajustes (e qualquer outro tipo) vão como raster embebido.
        writeRasterFallback(w, doc, layer, ok);
        return;
    }
}

} // namespace

bool exportDocumentToSvg(const Document& doc, const QString& filePath,
                         double scale, QString* errorMessage)
{
    const double outputScale = std::isfinite(scale) && scale > 0.0 ? scale : 1.0;
    QSaveFile output(filePath);
    if (!output.open(QIODevice::WriteOnly)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Could not open the SVG file for writing.");
        return false;
    }

    QXmlStreamWriter w(&output);
    w.setAutoFormatting(true);
    w.writeStartDocument(QStringLiteral("1.0"));
    w.writeStartElement(QStringLiteral("svg"));
    w.writeAttribute(QStringLiteral("xmlns"), QStringLiteral("http://www.w3.org/2000/svg"));
    // O viewBox conserva as coordenadas originais; width/height aplicam a
    // mesma escala apresentada no diálogo sem transformar os vectores em raster.
    w.writeAttribute(QStringLiteral("width"), num(doc.width() * outputScale));
    w.writeAttribute(QStringLiteral("height"), num(doc.height() * outputScale));
    w.writeAttribute(QStringLiteral("viewBox"),
                     QStringLiteral("0 0 %1 %2").arg(num(doc.width())).arg(num(doc.height())));

    SvgDefsContext defsCtx;
    for (const auto& child : doc.rootGroup()->children)
        collectLayerGradients(doc, *child, defsCtx);
    writeDefsBlock(w, defsCtx);

    bool renderingOk = true;
    for (const auto& child : doc.rootGroup()->children) {
        if (!child || child->transient)
            continue;
        writeLayer(w, doc, *child, defsCtx, &renderingOk);
    }

    w.writeEndElement(); // svg
    w.writeEndDocument();

    if (!renderingOk || output.error() != QFile::NoError || w.hasError()) {
        output.cancelWriting();
        if (errorMessage)
            *errorMessage = renderingOk
                ? QStringLiteral("Failed while writing the SVG document.")
                : QStringLiteral("Could not render every SVG layer.");
        return false;
    }
    if (!output.commit()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Could not finish writing the SVG document.");
        return false;
    }
    return true;
}

bool exportDocumentToSvg(const Document& doc, const QString& filePath,
                         QString* errorMessage)
{
    return exportDocumentToSvg(doc, filePath, 1.0, errorMessage);
}

} // namespace cc
