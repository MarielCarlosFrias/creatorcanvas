#include "Layer.h"

#include <QFontMetrics>
#include <QGuiApplication>

#include <algorithm>

namespace cc {

Layer::Layer(LayerType type)
    : m_type(type), m_id(newLayerId()) {}

Layer::~Layer() = default;

void Layer::setOpacity(float value)
{
    m_opacity = std::clamp(value, 0.0f, 1.0f);
}

void Layer::setFillOpacity(float value)
{
    m_fillOpacity = std::clamp(value, 0.0f, 1.0f);
}

QRectF Layer::contentBounds() const
{
    return QRectF(); // no intrinsic geometry by default
}

void Layer::copyCommonFrom(const Layer& other)
{
    m_id = newLayerId(); // duplicates always get a fresh identity
    name = other.name;
    visible = other.visible;
    locked = other.locked;
    locks = other.locks;
    blendMode = other.blendMode;
    blendIf = other.blendIf;
    transform = other.transform;
    m_opacity = other.m_opacity;
    m_fillOpacity = other.m_fillOpacity;
    clipped = other.clipped;
    linkGroup = other.linkGroup;
    colorTag = other.colorTag;
    vectorMask = other.vectorMask;
}

GroupLayer::GroupLayer()
    : Layer(LayerType::Group) {}

std::unique_ptr<Layer> GroupLayer::deepCopy() const
{
    auto copy = std::make_unique<GroupLayer>();
    copy->copyCommonFrom(*this);
    copy->isExpanded = isExpanded;
    copy->children.reserve(children.size());
    for (const auto& child : children)
        copy->children.push_back(child->deepCopy());
    return copy;
}

QRectF GroupLayer::contentBounds() const
{
    QRectF united;
    for (const auto& child : children) {
        const QRectF bounds = child->contentBounds();
        if (bounds.isEmpty())
            continue;
        const QRectF mapped = child->transform.matrix(bounds).mapRect(bounds);
        united = united.isNull() ? mapped : united.united(mapped);
    }
    return united;
}

ImageLayer::ImageLayer()
    : Layer(LayerType::Image) {}

std::unique_ptr<Layer> ImageLayer::deepCopy() const
{
    auto copy = std::make_unique<ImageLayer>();
    copy->copyCommonFrom(*this);
    copy->assetId = assetId;
    copy->naturalWidth = naturalWidth;
    copy->naturalHeight = naturalHeight;
    copy->alphaMask = alphaMask.copy();
    copy->vectorMask = vectorMask.copy();
    copy->effects = effects;
    copy->adjustmentLayerId = adjustmentLayerId;
    copy->smartSourceAssetId = smartSourceAssetId;
    copy->smartEditLayerId = smartEditLayerId;
    copy->smartOwnerId = smartOwnerId;
    copy->colorSpace = colorSpace;
    return copy;
}

QRectF ImageLayer::contentBounds() const
{
    return QRectF(0, 0, naturalWidth, naturalHeight);
}

TextLayer::TextLayer()
    : Layer(LayerType::Text) {}

std::unique_ptr<Layer> TextLayer::deepCopy() const
{
    auto copy = std::make_unique<TextLayer>();
    copy->copyCommonFrom(*this);
    copy->content = content;
    copy->fontFamily = fontFamily;
    copy->sizePt = sizePt;
    copy->bold = bold;
    copy->italic = italic;
    copy->underline = underline;
    copy->color = color;
    copy->letterSpacingPx = letterSpacingPx;
    copy->vertical = vertical;
    copy->lineHeightMult = lineHeightMult;
    copy->box = box;
    copy->align = align;
    copy->effects = effects;
    copy->pathLayerId = pathLayerId;
    copy->pathOffsetPct = pathOffsetPct;
    return copy;
}

QRectF TextLayer::contentBounds() const
{
    QRectF base;
    if (!box.isEmpty()) {
        base = QRectF(QPointF(0, 0), box); // fixed wrap box (resizable via handles)
    } else if (!qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        // Auto-size: font metrics need the GUI toolkit; headless gets an estimate.
        base = QRectF(0, 0, 100, 50);
    } else {
        QFont font(fontFamily);
        font.setBold(bold);
        font.setItalic(italic);
        font.setUnderline(underline);
        font.setPointSizeF(sizePt > 0 ? sizePt : 1.0);
        if (letterSpacingPx != 0.0) {
            font.setLetterSpacing(QFont::AbsoluteSpacing, letterSpacingPx);
        }
        const QFontMetrics metrics(font);
        const QStringList lines = content.split(QLatin1Char('\n'));
        const double lineSpacing = metrics.lineSpacing() * (lineHeightMult > 0.0 ? lineHeightMult : 1.0);
        if (vertical) {
            double cellW = 0.0;
            double longest = 0.0;
            for (const QString& col : lines) {
                longest = qMax(longest, double(col.size()));
                for (const QChar ch : col)
                    cellW = qMax(cellW, double(metrics.horizontalAdvance(QString(ch))));
            }
            const double w = qMax(20.0, cellW * lines.size());
            const double h = qMax(20.0, longest * lineSpacing);
            base = QRectF(0, 0, w, h);
        } else {
            double maxWidth = 0.0;
            for (const QString& line : lines) {
                maxWidth = qMax(maxWidth, double(metrics.horizontalAdvance(line)));
            }
            const double totalHeight = qMax(double(metrics.height()), double(lines.size()) * lineSpacing);
            base = QRectF(0, 0, maxWidth > 0 ? maxWidth : 20.0, totalHeight > 0 ? totalHeight : 20.0);
        }
    }

    if (effects.badge.enabled && box.isEmpty()) {
        base.adjust(-effects.badge.paddingX, -effects.badge.paddingY,
                     effects.badge.paddingX,  effects.badge.paddingY);
        base.moveTopLeft(QPointF(0, 0));
    }

    return base;
}

ShapeLayer::ShapeLayer()
    : Layer(LayerType::Shape) {}

std::unique_ptr<Layer> ShapeLayer::deepCopy() const
{
    auto copy = std::make_unique<ShapeLayer>();
    copy->copyCommonFrom(*this);
    copy->kind = kind;
    copy->fill = fill;
    copy->gradient = gradient;
    copy->stroke = stroke;
    copy->strokeWidth = strokeWidth;
    copy->cornerRadius = cornerRadius;
    copy->strokeDashRatio = strokeDashRatio;
    copy->points = points;
    copy->starPoints = starPoints;
    copy->starInnerRatio = starInnerRatio;
    copy->shadow = shadow;
    return copy;
}

QRectF ShapeLayer::contentBounds() const
{
    return points.size() >= 2 ? points.boundingRect() : QRectF();
}

BackgroundLayer::BackgroundLayer()
    : Layer(LayerType::Background) {}

std::unique_ptr<Layer> BackgroundLayer::deepCopy() const
{
    auto copy = std::make_unique<BackgroundLayer>();
    copy->copyCommonFrom(*this);
    copy->fill = fill;
    copy->gradient = gradient;
    return copy;
}

FillLayer::FillLayer()
    : Layer(LayerType::Fill) {}

std::unique_ptr<Layer> FillLayer::deepCopy() const
{
    auto copy = std::make_unique<FillLayer>();
    copy->copyCommonFrom(*this);
    copy->kind = kind;
    copy->color = color;
    copy->gradient = gradient;
    copy->dither = dither;
    copy->alignWithLayer = alignWithLayer;
    copy->patternOffset = patternOffset;
    return copy;
}

QRectF FillLayer::contentBounds() const
{
    return QRectF(); // preenchimento procedural cobre a camada inteira
}

AdjustmentLayer::AdjustmentLayer()
    : Layer(LayerType::Adjustment) {}

std::unique_ptr<Layer> AdjustmentLayer::deepCopy() const
{
    auto copy = std::make_unique<AdjustmentLayer>();
    copy->copyCommonFrom(*this);
    copy->kind = kind;
    copy->parameters = parameters;
    copy->useLegacy = useLegacy;
    copy->preserveLuminosity = preserveLuminosity;
    copy->sourceLayerId = sourceLayerId;
    return copy;
}

QRectF AdjustmentLayer::contentBounds() const
{
    return QRectF(); // ajuste procedural não tem geometria própria
}

FrameLayer::FrameLayer()
    : Layer(LayerType::Frame) {}

std::unique_ptr<Layer> FrameLayer::deepCopy() const
{
    auto copy = std::make_unique<FrameLayer>();
    copy->copyCommonFrom(*this);
    copy->frameRect = frameRect;
    copy->fitMode = fitMode;
    copy->imageAssetId = imageAssetId;
    return copy;
}

QRectF FrameLayer::contentBounds() const
{
    return frameRect;
}

std::unique_ptr<Layer> makeLayer(LayerType type)
{
    switch (type) {
    case LayerType::Group:      return std::make_unique<GroupLayer>();
    case LayerType::Image:      return std::make_unique<ImageLayer>();
    case LayerType::Text:       return std::make_unique<TextLayer>();
    case LayerType::Shape:      return std::make_unique<ShapeLayer>();
    case LayerType::Background: return std::make_unique<BackgroundLayer>();
    case LayerType::Adjustment: return std::make_unique<AdjustmentLayer>();
    case LayerType::Fill:       return std::make_unique<FillLayer>();
    case LayerType::Vector:     return std::make_unique<VectorLayer>();
    case LayerType::Frame:      return std::make_unique<FrameLayer>();
    }
    return nullptr;
}

VectorLayer::VectorLayer()
    : Layer(LayerType::Vector) {}

std::unique_ptr<Layer> VectorLayer::deepCopy() const
{
    auto copy = std::make_unique<VectorLayer>();
    copy->copyCommonFrom(*this);
    copy->path = path;
    copy->nodes = nodes;
    copy->closed = closed;
    copy->fill = fill;
    copy->stroke = stroke;
    copy->strokeWidth = strokeWidth;
    copy->fillEnabled = fillEnabled;
    copy->strokeEnabled = strokeEnabled;
    return copy;
}

void VectorLayer::rebuildPath()
{
    if (nodes.size() < 2)
        return;   // sem nós suficientes o caminho existente manda

    QPainterPath rebuilt;
    rebuilt.moveTo(nodes.front().position);
    for (size_t i = 0; i < nodes.size(); ++i) {
        const VectorNode& n = nodes[i];
        const VectorNode& next = nodes[(i + 1) % nodes.size()];
        if (!closed && i + 1 >= nodes.size())
            break;
        rebuilt.cubicTo(n.position + n.handleOut, next.position + next.handleIn,
                        next.position);
    }
    if (closed)
        rebuilt.closeSubpath();
    path = rebuilt;
}

QRectF VectorLayer::contentBounds() const
{
    if (!nodes.empty()) {
        QRectF bounds = path.boundingRect();
        for (const VectorNode& n : nodes)
            bounds |= QRectF(n.position, n.position);
        return bounds;
    }
    return path.boundingRect();
}

} // namespace cc
