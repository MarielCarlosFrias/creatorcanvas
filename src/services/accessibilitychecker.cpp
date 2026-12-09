#include "accessibilitychecker.h"

#include "core/Document.h"
#include "core/geometry/LayerTransform.h"

#include <QRectF>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace cc {
namespace {

double channelLuminance(int channel)
{
    const double value = channel / 255.0;
    return value <= 0.03928 ? value / 12.92
                            : std::pow((value + 0.055) / 1.055, 2.4);
}

double relativeLuminance(const QColor& color)
{
    return 0.2126 * channelLuminance(color.red())
         + 0.7152 * channelLuminance(color.green())
         + 0.0722 * channelLuminance(color.blue());
}

QColor solidBackground(const Document& document)
{
    if (!document.rootGroup())
        return Qt::white;
    for (const auto& child : document.rootGroup()->children) {
        if (!child || !child->visible || child->type() != LayerType::Background)
            continue;
        const auto& background = static_cast<const BackgroundLayer&>(*child);
        if (!background.gradient.enabled)
            return background.fill;
    }
    return Qt::white;
}

bool hasSolidBackground(const Document& document)
{
    if (!document.rootGroup()) return false;
    for (const auto& child : document.rootGroup()->children) {
        if (child && child->visible && child->type() == LayerType::Background) {
            const auto& background = static_cast<const BackgroundLayer&>(*child);
            if (!background.gradient.enabled)
                return true;
        }
    }
    return false;
}

QString displayName(const Layer& layer)
{
    return layer.name.trimmed().isEmpty() ? QStringLiteral("(unnamed)") : layer.name;
}

void addFinding(QVector<AccessibilityFinding>& out, const Layer& layer,
                QString id, QString messageKey, QString detail = QString())
{
    out.push_back({std::move(id), displayName(layer), std::move(messageKey),
                   std::move(detail), layer.id()});
}

} // namespace

double colorContrastRatio(const QColor& first, const QColor& second)
{
    const double a = relativeLuminance(first);
    const double b = relativeLuminance(second);
    const double lighter = qMax(a, b);
    const double darker = qMin(a, b);
    return (lighter + 0.05) / (darker + 0.05);
}

QVector<AccessibilityFinding> checkAccessibility(const Document& document)
{
    QVector<AccessibilityFinding> findings;
    if (!document.rootGroup()) return findings;

    const QRectF canvasRect(0.0, 0.0, document.width(), document.height());
    const QColor background = solidBackground(document);
    const bool contrastCheckApplicable = hasSolidBackground(document);

    std::function<void(const Layer&)> visit = [&](const Layer& layer) {
        if (layer.transient || !layer.visible)
            return;

        if (layer.name.trimmed().isEmpty())
            addFinding(findings, layer, QStringLiteral("unnamedLayer"),
                       QStringLiteral("accessibility.unnamedLayer"));
        if (layer.opacity() < 0.1f)
            addFinding(findings, layer, QStringLiteral("lowOpacity"),
                       QStringLiteral("accessibility.lowOpacity"));

        const QRectF localBounds = layer.contentBounds();
        if (!localBounds.isEmpty()) {
            const QRectF docBounds = layerToDocumentMatrix(document, layer).mapRect(localBounds);
            if (!canvasRect.intersects(docBounds))
                addFinding(findings, layer, QStringLiteral("offCanvas"),
                           QStringLiteral("accessibility.offCanvas"));
        }

        if (layer.type() == LayerType::Image) {
            const auto& image = static_cast<const ImageLayer&>(layer);
            if (image.assetId.isNull() || !document.assets().find(image.assetId))
                addFinding(findings, layer, QStringLiteral("missingImage"),
                           QStringLiteral("accessibility.missingImage"));
        } else if (layer.type() == LayerType::Text) {
            const auto& text = static_cast<const TextLayer&>(layer);
            if (text.content.trimmed().isEmpty())
                addFinding(findings, layer, QStringLiteral("emptyText"),
                           QStringLiteral("accessibility.emptyText"));
            if (text.sizePt < 14.0)
                addFinding(findings, layer, QStringLiteral("smallText"),
                           QStringLiteral("accessibility.smallText"),
                           QString::number(text.sizePt, 'f', 1));
            if (text.color.alpha() < 128)
                addFinding(findings, layer, QStringLiteral("faintText"),
                           QStringLiteral("accessibility.faintText"));
            if (contrastCheckApplicable
                && colorContrastRatio(text.color, background) < 4.5)
                addFinding(findings, layer, QStringLiteral("lowContrast"),
                           QStringLiteral("accessibility.lowContrast"));
        } else if (layer.type() == LayerType::Group) {
            const auto& group = static_cast<const GroupLayer&>(layer);
            for (const auto& child : group.children) {
                if (child) visit(*child);
            }
        }
    };

    for (const auto& child : document.rootGroup()->children) {
        if (child) visit(*child);
    }
    return findings;
}

} // namespace cc
