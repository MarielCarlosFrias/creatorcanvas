#include "HealingTool.h"

#include <QMouseEvent>
#include <QPainter>
#include "core/layers/Layer.h"
#include "core/history/DocumentCommands.h"
#include "core/history/CommandStack.h"
#include "core/image/ImageProcessing.h"
#include "ToolCommit.h"
#include "localization/i18nservice.h"
#include "core/selection/SelectionOperations.h"

namespace cc {

// ============================================================================
// --- Healing Tool (Spot Healing com fonte manual) ---
// ============================================================================

void HealingTool::activate(const ToolContext& ctx)
{
    m_isHealing = false;
    m_hoverValid = false;
    if (ctx.requestStatusMessage) {
        QString msg;
        if (m_mode == Mode::RedEye) {
            msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.redEyeHelp")
                           : QStringLiteral("Red Eye: click the red pupil to neutralize it.");
        } else if (m_hasSource && ctx.document) {
            // Fonte já definida: dizer isso em vez de repetir "define a fonte".
            QPointF docPos(m_srcPointLocal);
            if (Layer* srcLayer = ctx.document->findLayer(m_srcLayerId))
                docPos = layerToDocumentTransform(*ctx.document, *srcLayer).map(QPointF(m_srcPointLocal));
            msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.healSourceSet")
                                 .arg(qRound(docPos.x())).arg(qRound(docPos.y()))
                           : QStringLiteral("Healing source set at (%1, %2). Click to heal.")
                                 .arg(qRound(docPos.x())).arg(qRound(docPos.y()));
        } else {
            msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.healHelp")
                           : QStringLiteral("Spot Healing: Right-Click, Alt or Shift+Click to set source, then click to heal.");
        }
        ctx.requestStatusMessage(msg);
    }
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void HealingTool::mouseLeave(const ToolContext& ctx)
{
    m_hoverValid = false;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void HealingTool::deactivate(const ToolContext& ctx)
{
    cancel(ctx);
}

void HealingTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!ctx.document) return;

    // Photocraft: pixels trancados bloqueiam o healing.
    Layer* targetLayer = nullptr;
    if (!ctx.selectedLayerId.isNull())
        targetLayer = ctx.document->findLayer(ctx.selectedLayerId);
    if (!targetLayer || targetLayer->type() != LayerType::Image) {
        targetLayer = topmostImageLayerAt(ctx, docPos);
    }
    if (!targetLayer || !SelectionOperations::canEditPixels(*ctx.document, targetLayer->id())) {
        reportPixelsLocked(ctx);
        event->accept();
        return;
    }

    // Modo Olho Vermelho: clique único neutraliza a pupila vermelha.
    // Não precisa de fonte — a correção é local ao pixel clicado.
    if (m_mode == Mode::RedEye && event->button() == Qt::LeftButton) {
        Layer* layer = ctx.document->findLayer(targetLayer->id());
        if (layer && layer->type() == LayerType::Image) {
            auto* img = static_cast<ImageLayer*>(layer);
            m_origAssetId = img->assetId;
            m_origWidth = img->naturalWidth;
            m_origHeight = img->naturalHeight;
            m_origTransform = layer->transform;

            const QPoint dstLocal = documentToLayerPoint(*ctx.document, *layer, docPos).toPoint();

            m_workingImage = ctx.document->assets().decodedImage(img->assetId);
            if (!m_workingImage.isNull())
                m_workingImage = m_workingImage.copy(); // detached: não corrompe o cache
            if (!m_workingImage.isNull()) {
                m_originalImage = m_workingImage.copy();
                m_isHealing = true;
                m_workingImage = ImageProcessing::removeRedEye(
                    m_workingImage, dstLocal, m_radius);

                if (ctx.setLayerPreview)
                    ctx.setLayerPreview(img->id(), m_workingImage);
                if (ctx.requestUpdate)
                    ctx.requestUpdate();
            }
            event->accept();
            return;
        }
    }

    // Definir fonte (origem) com Botão Direito ou Alt/Shift/Ctrl + Clique
    const bool isSourceSet = (event->button() == Qt::RightButton)
                          || (event->button() == Qt::LeftButton && (event->modifiers() & (Qt::AltModifier | Qt::ShiftModifier | Qt::ControlModifier)));

    if (isSourceSet) {
        Layer* layer = nullptr;
        if (!ctx.selectedLayerId.isNull())
            layer = ctx.document->findLayer(ctx.selectedLayerId);
        if (!layer || layer->type() != LayerType::Image) {
            layer = topmostImageLayerAt(ctx, docPos);
            if (layer && ctx.selectLayer)
                ctx.selectLayer(layer->id());
        }

        if (layer && layer->type() == LayerType::Image) {
            m_srcPointLocal = documentToLayerPoint(*ctx.document, *layer, docPos).toPoint();
            m_srcLayerId = layer->id();
            m_hasSource = true;

            // Captura snapshot da origem para referência
            auto* img = static_cast<ImageLayer*>(layer);
            m_srcSnapshot = ctx.document->assets().decodedImage(img->assetId);

            if (ctx.requestStatusMessage) {
                const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.healSourceSet").arg(m_srcPointLocal.x()).arg(m_srcPointLocal.y())
                                             : QStringLiteral("Healing source set at (%1, %2). Click to heal.")
                                                   .arg(m_srcPointLocal.x()).arg(m_srcPointLocal.y());
                ctx.requestStatusMessage(msg);
            }

            if (ctx.requestUpdate)
                ctx.requestUpdate();
            event->accept();
            return;
        }
    }

    // Clique esquerdo: aplicar healing se há fonte definida
    if (event->button() == Qt::LeftButton && m_hasSource) {
        Layer* layer = ctx.document->findLayer(m_srcLayerId);
        if (!layer && !ctx.selectedLayerId.isNull())
            layer = ctx.document->findLayer(ctx.selectedLayerId);

        if (layer && layer->type() == LayerType::Image) {
            auto* img = static_cast<ImageLayer*>(layer);
            m_origAssetId = img->assetId;
            m_origWidth = img->naturalWidth;
            m_origHeight = img->naturalHeight;
            m_origTransform = layer->transform;

            m_workingImage = ctx.document->assets().decodedImage(img->assetId);
            if (!m_workingImage.isNull()) {
                m_workingImage = m_workingImage.copy(); // detached once per stroke
                m_originalImage = m_workingImage.copy();
                m_strokeFormat = m_workingImage.format();
                if (m_workingImage.format() != QImage::Format_ARGB32_Premultiplied)
                    m_workingImage = m_workingImage.convertToFormat(QImage::Format_ARGB32_Premultiplied);
                m_strokeSnapshot = m_workingImage;
                m_lastHealRect = QRect();
            }
            if (!m_workingImage.isNull()) {
                m_isHealing = true;
                const QPoint dstLocal = documentToLayerPoint(*ctx.document, *layer, docPos).toPoint();

                m_lastHealRect = ImageProcessing::spotHealInPlace(
                    m_workingImage, m_strokeSnapshot, dstLocal, m_srcPointLocal,
                    m_radius, m_strength, m_hardness);

                if (ctx.setLayerPreview)
                    ctx.setLayerPreview(img->id(), m_workingImage);

                if (ctx.requestUpdate)
                    ctx.requestUpdate();
                event->accept();
            }
        }
    }
}

void HealingTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    m_hoverDocPos = docPos;
    m_hoverValid = true;

    if (m_isHealing && ctx.document && !m_workingImage.isNull()) {
        Layer* layer = ctx.document->findLayer(m_srcLayerId);
        if (!layer && !ctx.selectedLayerId.isNull())
            layer = ctx.document->findLayer(ctx.selectedLayerId);
        if (!layer) {
            // RedEye não usa m_srcLayerId — recupera pela seleção.
            layer = ctx.document->findLayer(ctx.selectedLayerId);
        }

        if (layer && layer->type() == LayerType::Image) {
            auto* img = static_cast<ImageLayer*>(layer);
            const QPoint dstLocal = documentToLayerPoint(*ctx.document, *layer, docPos).toPoint();

            if (m_mode == Mode::RedEye) {
                // RedEye: um clique, uma correção — o arrasto não repete, mas mantém m_isHealing
                // para que mouseRelease faça o commit normalmente.
                if (ctx.requestUpdate)
                    ctx.requestUpdate();
                return;
            } else {
                // Restore only the previous patch, not the entire bitmap.
                if (m_lastHealRect.isValid() && !m_strokeSnapshot.isNull()) {
                    QPainter restore(&m_workingImage);
                    restore.setCompositionMode(QPainter::CompositionMode_Source);
                    restore.drawImage(m_lastHealRect, m_strokeSnapshot, m_lastHealRect);
                }
                m_lastHealRect = ImageProcessing::spotHealInPlace(
                    m_workingImage, m_strokeSnapshot, dstLocal, m_srcPointLocal,
                    m_radius, m_strength, m_hardness);
            }

            if (ctx.setLayerPreview)
                ctx.setLayerPreview(img->id(), m_workingImage);

            if (ctx.requestUpdate)
                ctx.requestUpdate();
            return;
        }
    }

    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void HealingTool::mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event); Q_UNUSED(docPos);
    if (m_isHealing && ctx.document && !m_workingImage.isNull()) {
        m_isHealing = false;
        Layer* layer = ctx.document->findLayer(m_srcLayerId);
        if (!layer && !ctx.selectedLayerId.isNull())
            layer = ctx.document->findLayer(ctx.selectedLayerId);
        if (!layer)
            layer = ctx.document->findLayer(ctx.selectedLayerId);

        if (layer && layer->type() == LayerType::Image) {
            auto* img = static_cast<ImageLayer*>(layer);
            m_workingImage = constrainToPixelSelection(ctx, *img, m_originalImage, m_workingImage);
            if (m_strokeFormat != QImage::Format_Invalid &&
                m_workingImage.format() != m_strokeFormat)
                m_workingImage = m_workingImage.convertToFormat(m_strokeFormat);
            const LayerId finalAssetId = ctx.document->assets().addImage(m_workingImage);

            if (ctx.clearLayerPreview)
                ctx.clearLayerPreview();

            const QString cmdName = (m_mode == Mode::RedEye)
                ? (ctx.i18n ? ctx.i18n->t("editor", "canvas.command.redEye")
                            : QStringLiteral("Red Eye"))
                : (ctx.i18n ? ctx.i18n->t("editor", "canvas.command.healing")
                            : QStringLiteral("Spot Healing"));

            if (ctx.history) {
                ctx.history->execute(std::make_unique<ModifyImageLayerCommand>(
                    *ctx.document, img->id(),
                    m_origAssetId, m_origWidth, m_origHeight, m_origTransform,
                    finalAssetId, img->naturalWidth, img->naturalHeight, layer->transform,
                    cmdName
                ));
            } else {
                ctx.document->setImageLayerAsset(img->id(), finalAssetId,
                                                 img->naturalWidth, img->naturalHeight);
            }
        }
    }

    m_isHealing = false;
    m_workingImage = QImage();
    m_originalImage = QImage();
    m_strokeSnapshot = QImage();
    m_strokeFormat = QImage::Format_Invalid;
    m_lastHealRect = QRect();
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void HealingTool::drawOverlay(QPainter* painter, const ToolContext& ctx)
{
    if (!ctx.document) return;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    // Se a fonte está definida, desenha crosshair vermelho na origem
    if (m_hasSource) {
        Layer* srcLayer = ctx.document->findLayer(m_srcLayerId);
        if (!srcLayer && !ctx.selectedLayerId.isNull())
            srcLayer = ctx.document->findLayer(ctx.selectedLayerId);

        if (srcLayer && srcLayer->type() == LayerType::Image) {
            const QTransform layerToDoc = layerToDocumentTransform(*ctx.document, *srcLayer);
            const QTransform layerToDevice = layerToDoc * ctx.docToDevice;
            const QPointF srcScreen = layerToDevice.map(QPointF(m_srcPointLocal));

            const double srcRadius = layerBrushScreenRadius(ctx, *srcLayer, m_radius);
            QPen srcPen(QColor(255, 60, 60), 2.0);
            srcPen.setCosmetic(true);
            painter->setPen(srcPen);
            painter->setBrush(Qt::NoBrush);
            painter->drawEllipse(srcScreen, srcRadius, srcRadius);
            painter->drawLine(srcScreen.x() - srcRadius - 4, srcScreen.y(), srcScreen.x() + srcRadius + 4, srcScreen.y());
            painter->drawLine(srcScreen.x(), srcScreen.y() - srcRadius - 4, srcScreen.x(), srcScreen.y() + srcRadius + 4);
            if (m_hoverValid && !m_isHealing) {
                QPen linkPen(QColor(255, 60, 60, 140), 1.0, Qt::DashLine);
                linkPen.setCosmetic(true);
                painter->setPen(linkPen);
                painter->drawLine(srcScreen, ctx.docToDevice.map(m_hoverDocPos));
            }
        }
    }

    // Desenha círculo do cursor
    if (m_hoverValid) {
        const QPointF hoverScreen = ctx.docToDevice.map(m_hoverDocPos);
        double screenRadius = std::max(2.0, m_radius * ctx.zoom);
        if (Layer* ringLayer = (!m_srcLayerId.isNull() ? ctx.document->findLayer(m_srcLayerId) : nullptr)) {
            screenRadius = layerBrushScreenRadius(ctx, *ringLayer, m_radius);
        } else if (!ctx.selectedLayerId.isNull()) {
            if (Layer* sel = ctx.document->findLayer(ctx.selectedLayerId); sel)
                screenRadius = layerBrushScreenRadius(ctx, *sel, m_radius);
        }

        QPen brushPen(QColor(255, 255, 255, 220), 1.5, Qt::DashLine);
        brushPen.setCosmetic(true);
        painter->setPen(brushPen);
        painter->setBrush(QColor(255, 255, 255, 25));
        painter->drawEllipse(hoverScreen, screenRadius, screenRadius);
    }

    painter->restore();
}

void HealingTool::cancel(const ToolContext& ctx)
{
    if (m_isHealing && ctx.clearLayerPreview && !m_srcLayerId.isNull())
        ctx.clearLayerPreview();
    m_isHealing = false;
    m_workingImage = QImage();
    m_originalImage = QImage();
    m_strokeSnapshot = QImage();
    m_strokeFormat = QImage::Format_Invalid;
    m_lastHealRect = QRect();
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

} // namespace cc
