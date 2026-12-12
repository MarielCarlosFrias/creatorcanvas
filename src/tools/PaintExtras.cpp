#include "PaintExtras.h"

#include <algorithm>
#include <cmath>

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

#include "ToolCommit.h"
#include "core/selection/SelectionOperations.h"
#include "core/image/ImageProcessing.h"
#include "localization/i18nservice.h"

namespace cc {

namespace {

QString trOr(const ToolContext& ctx, const char* key, const QString& fallback)
{
    if (!ctx.i18n)
        return fallback;
    const QString keyName = QString::fromLatin1(key);
    const QString text = ctx.i18n->t("editor", keyName);
    const QString missMarker = QStringLiteral("editor.") + keyName;
    return (text.isEmpty() || text == missMarker) ? fallback : text;
}

/// Localiza a camada de imagem ativa (somente selecionada — previsível).
ImageLayer* activeImageLayer(const ToolContext& ctx)
{
    if (!ctx.document || ctx.selectedLayerId.isNull())
        return nullptr;
    Layer* layer = ctx.document->findLayer(ctx.selectedLayerId);
    if (!layer || layer->type() != LayerType::Image)
        return nullptr;
    return static_cast<ImageLayer*>(layer);
}

/// Localiza a camada de imagem pelo id (sem depender da seleção atual,
/// que pode mudar durante o gesto).
ImageLayer* imageLayerById(const ToolContext& ctx, const LayerId& id)
{
    if (!ctx.document || id.isNull())
        return nullptr;
    Layer* layer = ctx.document->findLayer(id);
    if (!layer || layer->type() != LayerType::Image)
        return nullptr;
    return static_cast<ImageLayer*>(layer);
}

QPointF toLocal(const ToolContext& ctx, const ImageLayer* img, const QPointF& docPos)
{
    if (!ctx.document || img->contentBounds().isEmpty())
        return docPos;
    return documentToLayerPoint(*ctx.document, *img, docPos);
}

} // namespace

// ============================================================================
// GradientTool
// ============================================================================

void GradientTool::activate(const ToolContext& ctx)
{
    m_dragging = false;
    if (ctx.requestStatusMessage) {
        ctx.requestStatusMessage(trOr(ctx, "canvas.status.gradientHelp",
            QStringLiteral("Gradient: drag on the canvas to set direction. Shift snaps to 45°. Works on the active image layer.")));
    }
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void GradientTool::deactivate(const ToolContext& ctx)
{
    cancel(ctx);
}

namespace {
QPointF snapAngle45(const QPointF& origin, const QPointF& target, const QMouseEvent* event)
{
    if (!event || !event->modifiers().testFlag(Qt::ShiftModifier))
        return target;
    const QPointF delta = target - origin;
    const double length = std::hypot(delta.x(), delta.y());
    double angle = std::atan2(delta.y(), delta.x());
    constexpr double step = 3.14159265358979323846 / 4.0;
    angle = std::round(angle / step) * step;
    return origin + QPointF(std::cos(angle) * length, std::sin(angle) * length);
}
} // namespace

void GradientTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (event->button() != Qt::LeftButton || !ctx.document)
        return;

    // Photocraft: locks granulares — pixels trancados bloqueiam a edição.
    ImageLayer* img = activeImageLayer(ctx);
    if (!img) {
        if (ctx.requestStatusMessage) {
            ctx.requestStatusMessage(trOr(ctx, "canvas.status.gradientNoLayer",
                QStringLiteral("Gradient: select an image layer first (it fills the layer bitmap).")));
        }
        event->accept();
        return;
    }
    if (!SelectionOperations::canEditPixels(*ctx.document, img->id())) {
        reportPixelsLocked(ctx);
        event->accept();
        return;
    }

    if (ctx.document->assets().decodedImage(img->assetId).isNull()) {
        if (ctx.requestStatusMessage)
            ctx.requestStatusMessage(trOr(ctx, "canvas.status.gradientNoBitmap",
                QStringLiteral("Gradient: this layer has no bitmap to fill.")));
        event->accept();
        return;
    }

    m_layerId = img->id();
    m_origAssetId = img->assetId;
    m_origWidth = img->naturalWidth;
    m_origHeight = img->naturalHeight;
    m_origTransform = img->transform;
    m_dragging = true;
    m_startDoc = docPos;
    m_endDoc = docPos;
    m_lastDoc = docPos;
    m_previewClock.start();
    m_lastPreviewMs = -1;

    // Armazena o bitmap original para aplicar o gradiente em tempo real
    m_origBitmap = ctx.document->assets().decodedImage(m_origAssetId);
    if (m_origBitmap.isNull()) {
        m_dragging = false;
        cancel(ctx);
        return;
    }

    if (ctx.requestUpdate)
        ctx.requestUpdate();
    event->accept();
}

void GradientTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    m_lastDoc = docPos;
    if (!m_dragging)
        return;

    m_endDoc = snapAngle45(m_startDoc, docPos, event);

    // Throttle: a prévia full-bitmap roda a ~30 Hz (não por mouse-move);
    // sem isso o paintGradient a cada evento congelava a UI em 1080p+.
    if (m_lastPreviewMs >= 0
        && m_previewClock.elapsed() - m_lastPreviewMs < 30) {
        if (ctx.requestUpdate)
            ctx.requestUpdate(); // linha-guia continua acompanhando
        return;
    }
    m_lastPreviewMs = m_previewClock.elapsed();

    // Aplica o gradiente em tempo real para prévia durante o arrasto
    if (!m_origBitmap.isNull() && ctx.setLayerPreview) {
        // Usa a MESMA conversão de coordenadas do commit final, senão a
        // prévia aparece deslocada do resultado definitivo.
        const ImageLayer* img = imageLayerById(ctx, m_layerId);
        if (!img)
            return;

        QImage previewMask;
        const QImage mask = ctx.document->pixelSelection();
        if (!mask.isNull() && mask.size() == m_origBitmap.size())
            previewMask = mask.convertToFormat(QImage::Format_Alpha8);

        const QPointF localStart = toLocal(ctx, img, m_startDoc);
        const QPointF localEnd = toLocal(ctx, img, m_endDoc);

        const QImage result = ImageProcessing::paintGradient(
            m_origBitmap, localStart, localEnd, m_startColor, m_endColor,
            static_cast<ImageProcessing::GradientMode>(m_mode),
            m_opacity, previewMask);
        if (!result.isNull()) {
            ctx.setLayerPreview(m_layerId, result);
        }
    }

    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void GradientTool::mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!m_dragging || !ctx.document)
        return;
    m_dragging = false;
    m_endDoc = snapAngle45(m_startDoc, docPos, event);

    // Limpa a prévia do overlay antes de commitar
    if (ctx.clearLayerPreview)
        ctx.clearLayerPreview();

    Layer* layer = ctx.document->findLayer(m_layerId);
    if (!layer || layer->type() != LayerType::Image) {
        m_origBitmap = QImage();
        cancel(ctx);
        return;
    }
    auto* img = static_cast<ImageLayer*>(layer);

    // Usa o bitmap original já armazenado (evita reler do asset) e a MESMA
    // conversão de coordenadas usada na prévia.
    const QImage bitmap = m_origBitmap.isNull()
        ? ctx.document->assets().decodedImage(m_origAssetId)
        : m_origBitmap;
    if (bitmap.isNull()) {
        m_origBitmap = QImage();
        cancel(ctx);
        return;
    }

    QImage mask = ctx.document->pixelSelection();
    if (!mask.isNull() && mask.size() != bitmap.size())
        mask = QImage(); // seleção em espaço divergente: ignora em vez de errar
    if (!mask.isNull())
        mask = mask.convertToFormat(QImage::Format_Alpha8);

    const QPointF localStart = toLocal(ctx, img, m_startDoc);
    const QPointF localEnd = toLocal(ctx, img, m_endDoc);

    const QImage result = ImageProcessing::paintGradient(
        bitmap, localStart, localEnd, m_startColor, m_endColor,
        static_cast<ImageProcessing::GradientMode>(m_mode),
        m_opacity, mask);
    if (!result.isNull() && result != bitmap) {
        commitImageBitmap(ctx, m_layerId, m_origAssetId, m_origWidth, m_origHeight,
                          m_origTransform, result,
                          trOr(ctx, "canvas.command.gradient", QStringLiteral("Gradient")));
    }

    m_origBitmap = QImage();

    if (ctx.requestStatusMessage) {
        ctx.requestStatusMessage(trOr(ctx, "canvas.status.gradientDone",
            QStringLiteral("Gradient applied.")));
    }
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void GradientTool::keyPress(QKeyEvent* event, const ToolContext& ctx)
{
    if (event->key() == Qt::Key_Escape && m_dragging) {
        cancel(ctx);
        event->accept();
    }
}

void GradientTool::drawOverlay(QPainter* painter, const ToolContext& ctx)
{
    if (!m_dragging)
        return;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QPointF start = ctx.docToDevice.map(m_startDoc);
    const QPointF end = ctx.docToDevice.map(m_endDoc);

    QPen pen(QColor(255, 255, 255, 230), 1.5, Qt::DashLine);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    if (m_mode == 1) {
        const double r = QLineF(start, end).length();
        painter->drawEllipse(start, r, r);
    } else {
        painter->drawLine(start, end);
    }

    painter->setPen(QPen(QColor(0, 0, 0, 140), 1.0, Qt::DotLine));
    if (m_mode == 1) {
        const double r = QLineF(start, end).length();
        painter->drawEllipse(start, r + 1.0, r + 1.0);
    } else {
        painter->drawLine(start + QPointF(0, 1), end + QPointF(0, 1));
    }

    // Handles
    painter->setPen(QPen(QColor(20, 20, 20), 1.0));
    painter->setBrush(QColor(255, 255, 255));
    painter->drawEllipse(start, 4.0, 4.0);
    painter->setBrush(QColor(61, 126, 255));
    painter->drawEllipse(end, 4.0, 4.0);

    painter->restore();
}

void GradientTool::cancel(const ToolContext& ctx)
{
    m_dragging = false;
    m_origBitmap = QImage();
    m_lastPreviewMs = -1;
    if (ctx.clearLayerPreview)
        ctx.clearLayerPreview();
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

// ============================================================================
// RetouchTool
// ============================================================================

void RetouchTool::activate(const ToolContext& ctx)
{
    m_active = false;
    if (ctx.requestStatusMessage) {
        ctx.requestStatusMessage(trOr(ctx, "canvas.status.retouchHelp",
            QStringLiteral("Retouch: drag over the image. Choose the mode, size and strength in the options bar.")));
    }
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void RetouchTool::deactivate(const ToolContext& ctx)
{
    cancel(ctx);
}

void RetouchTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (event->button() != Qt::LeftButton || !ctx.document)
        return;
    // Photocraft: locks granulares — pixels trancados bloqueiam a edição.
    ImageLayer* img = activeImageLayer(ctx);
    if (!img) {
        if (ctx.requestStatusMessage) {
            ctx.requestStatusMessage(trOr(ctx, "canvas.status.retouchNoLayer",
                QStringLiteral("Retouch: select an image layer first.")));
        }
        event->accept();
        return;
    }
    if (!SelectionOperations::canEditPixels(*ctx.document, img->id())) {
        reportPixelsLocked(ctx);
        event->accept();
        return;
    }
    const QImage bitmap = ctx.document->assets().decodedImage(img->assetId);
    if (bitmap.isNull())
        return;

    m_layerId = img->id();
    m_origAssetId = img->assetId;
    m_origWidth = img->naturalWidth;
    m_origHeight = img->naturalHeight;
    m_origTransform = img->transform;
    m_workingImage = bitmap.copy();
    m_strokeFormat = m_workingImage.format();
    if (m_workingImage.format() != QImage::Format_ARGB32_Premultiplied)
        m_workingImage = m_workingImage.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    m_strokeSnapshot = m_workingImage.copy();
    m_active = true;
    m_currentDoc = docPos;

    const QPointF local = toLocal(ctx, img, docPos);
    const bool shiftLine = event->modifiers().testFlag(Qt::ShiftModifier)
        && m_hasLineAnchor && m_lineAnchorLayerId == img->id();
    const QPointF start = shiftLine ? m_lineAnchorLocal : local;
    m_prevLocal = local;
    m_lineAnchorLocal = local;
    m_lineAnchorLayerId = img->id();
    m_hasLineAnchor = true;
    applyAt(start, local, ctx);
    event->accept();
}

void RetouchTool::applyAt(const QPointF& fromLocal, const QPointF& toLocal, const ToolContext& ctx)
{
    if (!m_active || m_workingImage.isNull())
        return;
    ImageProcessing::retouchStrokeInPlace(
        m_workingImage, m_strokeSnapshot, fromLocal, toLocal, m_mode, m_size, m_strength);
    if (ctx.setLayerPreview)
        ctx.setLayerPreview(m_layerId, m_workingImage);
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void RetouchTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    m_currentDoc = docPos;
    m_hoverValid = true;
    if (!m_active || !ctx.document) {
        // Hover sem arrasto: o anel tem de aparecer (como no Paint/Clone).
        if (ctx.requestUpdate)
            ctx.requestUpdate();
        return;
    }
    Layer* layer = ctx.document->findLayer(m_layerId);
    if (!layer || layer->type() != LayerType::Image)
        return;
    const QPointF local = toLocal(ctx, static_cast<ImageLayer*>(layer), docPos);
    applyAt(m_prevLocal, local, ctx);
    m_prevLocal = local;
    m_lineAnchorLocal = local;
    m_lineAnchorLayerId = m_layerId;
    m_hasLineAnchor = true;
}

void RetouchTool::mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    Q_UNUSED(docPos);
    if (!m_active || m_workingImage.isNull()) {
        m_active = false;
        return;
    }
    m_active = false;
    // Se a camada foi apagada no meio do traço, não há espaço de camada para
    // converter a seleção — o commit abaixo também não fará nada (layer gone).
    if (const ImageLayer* img = imageLayerById(ctx, m_layerId))
        m_workingImage = constrainToPixelSelection(ctx, *img, m_strokeSnapshot, m_workingImage);
    if (m_strokeFormat != QImage::Format_Invalid &&
        m_workingImage.format() != m_strokeFormat)
        m_workingImage = m_workingImage.convertToFormat(m_strokeFormat);
    commitImageBitmap(ctx, m_layerId, m_origAssetId, m_origWidth, m_origHeight,
                      m_origTransform, m_workingImage,
                      trOr(ctx, "canvas.command.retouch", QStringLiteral("Retouch")));
    m_workingImage = QImage();
    m_strokeSnapshot = QImage();
    m_strokeFormat = QImage::Format_Invalid;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void RetouchTool::mouseLeave(const ToolContext& ctx)
{
    m_hoverValid = false;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void RetouchTool::drawOverlay(QPainter* painter, const ToolContext& ctx)
{
    if (!m_hoverValid)
        return; // sem cursor fantasma em (0,0)
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    const QPointF p = ctx.docToDevice.map(m_currentDoc);
    double radius = std::max(2.0, (m_size / 2.0) * ctx.zoom);
    if (ctx.document) {
        if (Layer* layer = ctx.document->findLayer(m_layerId); layer)
            radius = layerBrushScreenRadius(ctx, *layer, m_size * 0.5);
    }
    painter->setPen(QPen(QColor(255, 255, 255, 210), 1.0));
    painter->setBrush(Qt::NoBrush);
    painter->drawEllipse(p, radius, radius);
    painter->setPen(QPen(QColor(0, 0, 0, 120), 1.0, Qt::DotLine));
    painter->drawEllipse(p, radius + 1.0, radius + 1.0);
    painter->restore();
}

void RetouchTool::cancel(const ToolContext& ctx)
{
    m_hasLineAnchor = false;
    if (ctx.clearLayerPreview)
        ctx.clearLayerPreview();
    m_active = false;
    m_workingImage = QImage();
    m_strokeSnapshot = QImage();
    m_strokeFormat = QImage::Format_Invalid;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

// ============================================================================
// HealingTool
// A implementação vive em tools/HealingTool.cpp (fonte manual via Alt+clique
// + modo Olho Vermelho). Esta seção foi removida para eliminar a definição
// duplicada da classe cc::HealingTool (violação de ODR).
// ============================================================================

} // namespace cc
