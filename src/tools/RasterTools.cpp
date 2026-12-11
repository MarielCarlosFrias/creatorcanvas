#include "RasterTools.h"
#include <new>
#include <QMouseEvent>
#include <QPainter>
#include "core/layers/Layer.h"
#include "core/history/DocumentCommands.h"
#include "core/history/CommandStack.h"
#include "core/image/ImageProcessing.h"
#include "ToolCommit.h"
#include "localization/i18nservice.h"
#include "core/selection/SelectionOperations.h"
#include "core/selection/SelectionEngine.h"

namespace cc {

// ============================================================================
// --- Magic Wand Tool ---
// ============================================================================

void MagicWandTool::activate(const ToolContext& ctx)
{
    if (ctx.requestStatusMessage) {
        const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.wandHelp")
                                     : QStringLiteral("Magic Wand: Click on an image area to remove matching color.");
        ctx.requestStatusMessage(msg);
    }
}

void MagicWandTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!ctx.document || event->button() != Qt::LeftButton) return;

    Layer* layer = nullptr;
    if (!ctx.selectedLayerId.isNull())
        layer = ctx.document->findLayer(ctx.selectedLayerId);

    if (!layer || layer->type() != LayerType::Image) {
        layer = topmostImageLayerAt(ctx, docPos);
        if (layer && ctx.selectLayer)
            ctx.selectLayer(layer->id());
    }

    if (layer && layer->type() == LayerType::Image) {
        auto* imgLayer = static_cast<ImageLayer*>(layer);
        const QImage oldImg = ctx.document->assets().decodedImage(imgLayer->assetId);
        if (!oldImg.isNull()) {
            const QPoint imgPos = documentToLayerPoint(*ctx.document, *imgLayer, docPos).toPoint();
            if (imgPos.x() >= 0 && imgPos.x() < oldImg.width() && imgPos.y() >= 0 && imgPos.y() < oldImg.height()) {
                // Engine-based wand: per-channel tolerance incl. alpha,
                // contiguous/global scan, anti-aliased edge softening.
                // A 256 MP a wand aloca ~4 GB (float map + stack + antialias) —
                // bad_alloc não pode chegar ao GUI thread como terminate.
                QImage incomingLayer;
                try {
                    incomingLayer = SelectionEngine::magicWand(
                        oldImg, oldImg.rect(), imgPos.x(), imgPos.y(),
                        static_cast<float>(m_tolerance), m_contiguous,
                        /*antiAlias=*/true)
                        .convertToFormat(QImage::Format_Alpha8);
                } catch (const std::bad_alloc&) {
                    incomingLayer = QImage();
                } catch (...) {
                    incomingLayer = QImage();
                }

                const bool adding = event->modifiers().testFlag(Qt::ShiftModifier);
                const bool subtracting = event->modifiers().testFlag(Qt::AltModifier);
                Document& doc = *ctx.document;

                if (adding || subtracting) {
                    // Combine in Document space, converting current + incoming
                    // instead of silently no-op on space/size mismatch.
                    const int docW = doc.width();
                    const int docH = doc.height();
                    const QSize docSize(docW, docH);
                    QImage incomingDoc = SelectionOperations::maskInDocumentSpace(
                        doc, *imgLayer, incomingLayer, SelectionSpace::Layer);
                    const QImage current = doc.pixelSelection();
                    QImage currentDoc;
                    if (!current.isNull()) {
                        if (doc.pixelSelectionSpace() == SelectionSpace::Document) {
                            currentDoc = current;
                        } else {
                            currentDoc = SelectionOperations::maskInDocumentSpace(
                                doc, *imgLayer, current, SelectionSpace::Layer);
                        }
                    }
                    QImage combined;
                    if (current.isNull()) {
                        combined = incomingDoc;
                    } else if (!incomingDoc.isNull() && incomingDoc.size() == docSize
                               && !currentDoc.isNull() && currentDoc.size() == docSize) {
                        if (adding && subtracting) {
                            combined = SelectionEngine::combine(
                                currentDoc, incomingDoc, QRect(0, 0, docW, docH),
                                SelectionMode::Intersect);
                        } else if (subtracting) {
                            combined = ImageProcessing::combineSelections(
                                currentDoc, incomingDoc, true);
                        } else {
                            combined = ImageProcessing::combineSelections(
                                currentDoc, incomingDoc, false);
                        }
                    } else {
                        combined = incomingDoc.isNull() ? currentDoc : incomingDoc;
                    }
                    executeSetPixelSelection(doc, ctx.history, combined,
                                             QStringLiteral("selection.magicWand"),
                                             SelectionSpace::Document);
                } else {
                    // Keep result as active selection (undoable); applying a
                    // mask, deleting, copying or cutting stay explicit actions.
                    executeSetPixelSelection(doc, ctx.history, incomingLayer,
                                             QStringLiteral("selection.magicWand"),
                                             SelectionSpace::Layer);
                }

                if (ctx.requestStatusMessage) {
                    const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.wandSuccess").arg(m_tolerance)
                                                 : QStringLiteral("✓ Selection created (Tolerance: %1)").arg(m_tolerance);
                    ctx.requestStatusMessage(msg);
                }

                if (ctx.requestUpdate)
                    ctx.requestUpdate();
                event->accept();
            }
        }
    }
}

// ============================================================================
// --- Clone Stamp Tool ---
// ============================================================================

void CloneStampTool::activate(const ToolContext& ctx)
{
    m_isCloning = false;
    m_hoverValid = false;
    if (ctx.requestStatusMessage) {
        const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.cloneHelp")
                                     : QStringLiteral("Clone Stamp: Right-Click or Shift+Click to set origin, then drag to paint.");
        ctx.requestStatusMessage(msg);
    }
}

void CloneStampTool::deactivate(const ToolContext& ctx)
{
    cancel(ctx);
}

void CloneStampTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!ctx.document) return;

    // Photocraft: pixels trancados bloqueiam o clone stamp.
    // Verifica locks na camada alvo (hit-tested), não apenas na selecionada.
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

    // Setting origin with Right Button or Alt/Shift/Ctrl+LeftClick
    const bool isOriginSet = (event->button() == Qt::RightButton)
                          || (event->button() == Qt::LeftButton && (event->modifiers() & (Qt::AltModifier | Qt::ShiftModifier | Qt::ControlModifier)));

    if (isOriginSet) {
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
            m_currentSrcLocal = m_srcPointLocal;
            m_srcLayerId = layer->id();
            m_hasSource = true;

            if (ctx.requestStatusMessage) {
                const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.cloneOriginSet").arg(m_srcPointLocal.x()).arg(m_srcPointLocal.y())
                                             : QStringLiteral("Clone stamp origin set at (%1, %2). Now drag to paint.")
                                                   .arg(m_srcPointLocal.x()).arg(m_srcPointLocal.y());
                ctx.requestStatusMessage(msg);
            }

            if (ctx.requestUpdate)
                ctx.requestUpdate();
            event->accept();
            return;
        }
    }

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
            if (!m_workingImage.isNull())
                m_workingImage = m_workingImage.copy(); // detached: não corrompe o cache do asset
            if (!m_workingImage.isNull()) {
                m_originalImage = m_workingImage.copy();
                m_srcSnapshot = m_workingImage.copy();
                m_isCloning = true;
                const QPoint dstLocal = documentToLayerPoint(*ctx.document, *layer, docPos).toPoint();
                m_cloneOffset = dstLocal - m_srcPointLocal;
                m_currentSrcLocal = m_srcPointLocal;

                m_workingImage = ImageProcessing::cloneStamp(m_workingImage, m_srcSnapshot, m_srcPointLocal, dstLocal, m_radius, m_opacity, m_hardness);
                // A5: prévia via overlay — nenhum asset temporário por move
                if (ctx.setLayerPreview)
                    ctx.setLayerPreview(img->id(), m_workingImage);

                if (ctx.requestUpdate)
                    ctx.requestUpdate();
                event->accept();
            }
        }
    }
}

void CloneStampTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    m_hoverDocPos = docPos;
    m_hoverValid = true;

    if (m_isCloning && ctx.document) {
        Layer* layer = ctx.document->findLayer(m_srcLayerId);
        if (!layer && !ctx.selectedLayerId.isNull())
            layer = ctx.document->findLayer(ctx.selectedLayerId);

        if (layer && layer->type() == LayerType::Image && !m_workingImage.isNull()) {
            auto* img = static_cast<ImageLayer*>(layer);
            const QPoint dstLocal = documentToLayerPoint(*ctx.document, *layer, docPos).toPoint();
            m_currentSrcLocal = dstLocal - m_cloneOffset;

            const QImage& srcImg = !m_srcSnapshot.isNull() ? m_srcSnapshot : m_workingImage;
            m_workingImage = ImageProcessing::cloneStamp(m_workingImage, srcImg, m_currentSrcLocal, dstLocal, m_radius, m_opacity, m_hardness);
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

void CloneStampTool::mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event); Q_UNUSED(docPos);
    if (m_isCloning && ctx.document && !m_workingImage.isNull()) {
        m_isCloning = false;
        Layer* layer = ctx.document->findLayer(m_srcLayerId);
        if (!layer && !ctx.selectedLayerId.isNull())
            layer = ctx.document->findLayer(ctx.selectedLayerId);

        if (layer && layer->type() == LayerType::Image) {
            auto* img = static_cast<ImageLayer*>(layer);
            m_workingImage = constrainToPixelSelection(ctx, *img, m_originalImage, m_workingImage);
            const LayerId finalAssetId = ctx.document->assets().addImage(m_workingImage);

            if (ctx.clearLayerPreview)
                ctx.clearLayerPreview();

            const QString cmdName = ctx.i18n ? ctx.i18n->t("editor", "canvas.command.cloneStamp") : QStringLiteral("Clone Stamp");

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

    m_isCloning = false;
    m_workingImage = QImage();
    m_originalImage = QImage();
    m_srcSnapshot = QImage();
    m_currentSrcLocal = m_srcPointLocal;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void CloneStampTool::drawOverlay(QPainter* painter, const ToolContext& ctx)
{
    if (!ctx.document) return;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    // If source origin is set, draw red crosshair (moving with stroke during cloning)
    if (m_hasSource) {
        Layer* srcLayer = ctx.document->findLayer(m_srcLayerId);
        if (!srcLayer && !ctx.selectedLayerId.isNull())
            srcLayer = ctx.document->findLayer(ctx.selectedLayerId);

        if (srcLayer && srcLayer->type() == LayerType::Image) {
            const QTransform layerToDoc = layerToDocumentTransform(*ctx.document, *srcLayer);
            const QTransform layerToDevice = layerToDoc * ctx.docToDevice;
            const QPoint displaySrc = m_isCloning ? m_currentSrcLocal : m_srcPointLocal;
            const QPointF srcScreen = layerToDevice.map(QPointF(displaySrc));

            QPen srcPen(QColor(255, 60, 60), 2.0);
            srcPen.setCosmetic(true);
            painter->setPen(srcPen);
            painter->setBrush(Qt::NoBrush);
            painter->drawEllipse(srcScreen, 6, 6);
            painter->drawLine(srcScreen.x() - 10, srcScreen.y(), srcScreen.x() + 10, srcScreen.y());
            painter->drawLine(srcScreen.x(), srcScreen.y() - 10, srcScreen.x(), srcScreen.y() + 10);
        }
    }

    // Draw cursor circle
    if (m_hoverValid) {
        const QPointF hoverScreen = ctx.docToDevice.map(m_hoverDocPos);
        const double screenRadius = std::max(2.0, m_radius * ctx.zoom);

        QPen brushPen(QColor(255, 255, 255, 220), 1.5, Qt::DashLine);
        brushPen.setCosmetic(true);
        painter->setPen(brushPen);
        painter->setBrush(QColor(255, 255, 255, 25));
        painter->drawEllipse(hoverScreen, screenRadius, screenRadius);
    }

    painter->restore();
}

void CloneStampTool::cancel(const ToolContext& ctx)
{
    if (m_isCloning && ctx.clearLayerPreview && !m_srcLayerId.isNull())
        ctx.clearLayerPreview(); // documento nunca foi mutado
    m_isCloning = false;
    m_workingImage = QImage();
    m_originalImage = QImage();
    m_srcSnapshot = QImage();
    m_currentSrcLocal = m_srcPointLocal;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

// ============================================================================
// --- Flood Fill Tool ---
// ============================================================================

void FloodFillTool::activate(const ToolContext& ctx)
{
    if (ctx.requestStatusMessage) {
        const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.fillHelp")
                                     : QStringLiteral("Flood Fill: Click inside an image region to fill with color.");
        ctx.requestStatusMessage(msg);
    }
}

void FloodFillTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    // Photocraft: pixels trancados bloqueiam o balde de tinta.
    if (!ctx.document || event->button() != Qt::LeftButton) return;

    // Verifica locks na camada alvo (hit-tested), não apenas na selecionada.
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

    Layer* layer = nullptr;
    if (!ctx.selectedLayerId.isNull())
        layer = ctx.document->findLayer(ctx.selectedLayerId);

    if (!layer || layer->type() != LayerType::Image) {
        layer = topmostImageLayerAt(ctx, docPos);
        if (layer && ctx.selectLayer)
            ctx.selectLayer(layer->id());
    }

    if (layer && layer->type() == LayerType::Image) {
        auto* imgLayer = static_cast<ImageLayer*>(layer);
        const QImage oldImg = ctx.document->assets().decodedImage(imgLayer->assetId);
        if (!oldImg.isNull()) {
            const QPoint imgPos = documentToLayerPoint(*ctx.document, *imgLayer, docPos).toPoint();
            if (imgPos.x() >= 0 && imgPos.x() < oldImg.width() && imgPos.y() >= 0 && imgPos.y() < oldImg.height()) {
                const QImage filledImg = constrainToPixelSelection(
                    ctx, *imgLayer, oldImg,
                    ImageProcessing::floodFill(oldImg, imgPos, m_color, m_tolerance));
                if (filledImg.isNull()) {
                    event->accept();
                    return;
                }
                const LayerId newAssetId = ctx.document->assets().addImage(filledImg);
                const QString cmdName = ctx.i18n ? ctx.i18n->t("editor", "canvas.command.floodFill") : QStringLiteral("Flood Fill");

                if (ctx.history) {
                    ctx.history->execute(std::make_unique<ModifyImageLayerCommand>(
                        *ctx.document, imgLayer->id(),
                        imgLayer->assetId, oldImg.width(), oldImg.height(), imgLayer->transform,
                        newAssetId, filledImg.width(), filledImg.height(), imgLayer->transform,
                        cmdName
                    ));
                } else {
                    ctx.document->setImageLayerAsset(imgLayer->id(), newAssetId,
                                                     filledImg.width(), filledImg.height());
                    ctx.document->touchLayer(imgLayer->id());
                }

                if (ctx.requestUpdate)
                    ctx.requestUpdate();
                event->accept();
            }
        }
    }
}

} // namespace cc
