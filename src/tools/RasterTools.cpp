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

void MagicWandTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    if (!ctx.document)
        return;
    Layer* layer = nullptr;
    if (!ctx.selectedLayerId.isNull())
        layer = ctx.document->findLayer(ctx.selectedLayerId);
    if (!layer || layer->type() != LayerType::Image)
        layer = topmostImageLayerAt(ctx, docPos);
    if (!layer || layer->type() != LayerType::Image) {
        if (!m_previewTint.isNull()) { m_previewTint = QImage(); if (ctx.requestUpdate) ctx.requestUpdate(); }
        return;
    }
    auto* imgLayer = static_cast<ImageLayer*>(layer);
    if (m_previewAssetId != imgLayer->assetId || m_previewSource.isNull()) {
        m_previewSource = ctx.document->assets().decodedImage(imgLayer->assetId);
        m_previewAssetId = imgLayer->assetId;
        m_previewPos = QPoint(-1, -1);
    }
    if (m_previewSource.isNull())
        return;
    const QPoint imgPos = documentToLayerPoint(*ctx.document, *imgLayer, docPos).toPoint();
    if (imgPos.x() < 0 || imgPos.y() < 0 || imgPos.x() >= m_previewSource.width()
        || imgPos.y() >= m_previewSource.height()) {
        if (!m_previewTint.isNull()) { m_previewTint = QImage(); if (ctx.requestUpdate) ctx.requestUpdate(); }
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    const bool sameKey = imgPos == m_previewPos && m_tolerance == m_previewTolerance
                         && m_contiguous == m_previewContiguous && m_previewLayerId == imgLayer->id();
    if (sameKey || now - m_lastPreview < std::chrono::milliseconds(50))
        return;
    m_lastPreview = now;
    QImage mask;
    try {
        mask = SelectionEngine::magicWand(m_previewSource, m_previewSource.rect(),
                                          imgPos.x(), imgPos.y(),
                                          static_cast<float>(m_tolerance), m_contiguous,
                                          /*antiAlias=*/true)
                   .convertToFormat(QImage::Format_Alpha8);
    } catch (...) {
        return;
    }
    if (mask.isNull())
        return;
    QImage tint(mask.size(), QImage::Format_ARGB32_Premultiplied);
    tint.fill(Qt::transparent);
    for (int y = 0; y < mask.height(); ++y) {
        const uchar* mRow = mask.constScanLine(y);
        QRgb* tRow = reinterpret_cast<QRgb*>(tint.scanLine(y));
        for (int x = 0; x < mask.width(); ++x) {
            const int a = mRow[x] * 97 / 255; // ~38% de vermelho
            tRow[x] = qRgba(a, a * 40 / 255, a * 40 / 255, a);
        }
    }
    m_previewTint = std::move(tint);
    m_previewLayerId = imgLayer->id();
    m_previewPos = imgPos;
    m_previewTolerance = m_tolerance;
    m_previewContiguous = m_contiguous;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void MagicWandTool::mouseLeave(const ToolContext& ctx)
{
    if (!m_previewTint.isNull()) {
        m_previewTint = QImage();
        if (ctx.requestUpdate)
            ctx.requestUpdate();
    }
}

void MagicWandTool::drawOverlay(QPainter* painter, const ToolContext& ctx)
{
    if (m_previewTint.isNull() || !ctx.document || !painter)
        return;
    Layer* layer = ctx.document->findLayer(m_previewLayerId);
    if (!layer)
        return;
    const QTransform m = layerToDocumentTransform(*ctx.document, *layer) * ctx.docToDevice;
    painter->save();
    painter->setTransform(m);
    painter->drawImage(0, 0, m_previewTint);
    painter->restore();
}

void MagicWandTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!ctx.document || event->button() != Qt::LeftButton) return;
    m_previewTint = QImage();
    m_previewPos = QPoint(-1, -1);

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
                    if (m_feather > 0 && !incomingLayer.isNull())
                        incomingLayer = SelectionEngine::feather(
                            incomingLayer, static_cast<float>(m_feather));
                } catch (const std::bad_alloc&) {
                    incomingLayer = QImage();
                } catch (...) {
                    incomingLayer = QImage();
                }

                const bool adding = event->modifiers().testFlag(Qt::ShiftModifier)
                                      || m_combineMode == 1 || m_combineMode == 3;
                const bool subtracting = event->modifiers().testFlag(Qt::AltModifier)
                                         || m_combineMode == 2 || m_combineMode == 3;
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
        // Fonte já definida (mira visível) ≠ "define a origem" outra vez.
        const QString msg = m_hasSource
            ? (ctx.i18n ? ctx.i18n->t("editor", "canvas.status.cloneOriginActive")
                        : QStringLiteral("✓ Origin set! Click and drag to clone (Right-Click resets)"))
            : (ctx.i18n ? ctx.i18n->t("editor", "canvas.status.cloneHelp")
                        : QStringLiteral("Clone Stamp: Right-Click, Alt or Shift+Click to set origin, then drag to paint."));
        ctx.requestStatusMessage(msg);
    }
}

void CloneStampTool::mouseLeave(const ToolContext& ctx)
{
    m_hoverValid = false;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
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
            m_hasCloneOffset = false;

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

    if (event->button() == Qt::LeftButton && !m_hasSource) {
        // Sem origem o arrasto não fazia nada em silêncio: dizer o que falta.
        if (ctx.requestStatusMessage) {
            const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.cloneNoOrigin")
                                         : QStringLiteral("Origin not set! Right-click, Alt or Shift+Click on the image to set the origin before cloning.");
            ctx.requestStatusMessage(msg);
        }
        event->accept();
        return;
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
                if (!(m_aligned && m_hasCloneOffset)) {
                    m_cloneOffset = dstLocal - m_srcPointLocal;
                    m_hasCloneOffset = true;
                }
                m_currentSrcLocal = dstLocal - m_cloneOffset;

                m_workingImage = ImageProcessing::cloneStamp(m_workingImage, m_srcSnapshot, m_currentSrcLocal, dstLocal, m_radius, m_opacity, m_hardness);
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

            const double srcRadius = layerBrushScreenRadius(ctx, *srcLayer, m_radius);
            QPen srcPen(QColor(255, 60, 60), 2.0);
            srcPen.setCosmetic(true);
            painter->setPen(srcPen);
            painter->setBrush(Qt::NoBrush);
            painter->drawEllipse(srcScreen, srcRadius, srcRadius);
            painter->drawLine(srcScreen.x() - srcRadius - 4, srcScreen.y(), srcScreen.x() + srcRadius + 4, srcScreen.y());
            painter->drawLine(srcScreen.x(), srcScreen.y() - srcRadius - 4, srcScreen.x(), srcScreen.y() + srcRadius + 4);
            if (m_hoverValid && !m_isCloning) {
                QPen linkPen(QColor(255, 60, 60, 140), 1.0, Qt::DashLine);
                linkPen.setCosmetic(true);
                painter->setPen(linkPen);
                painter->drawLine(srcScreen, ctx.docToDevice.map(m_hoverDocPos));
            }
        }
    }

    // Draw cursor circle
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
// --- Type Mask Tool ---
// ============================================================================

void TypeMaskTool::activate(const ToolContext& ctx)
{
    if (ctx.requestStatusMessage) {
        const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.typeMaskHelp")
                                     : QStringLiteral("Type Mask: click where the text selection should start.");
        ctx.requestStatusMessage(msg);
    }
}

void TypeMaskTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!ctx.document || !event || event->button() != Qt::LeftButton)
        return;
    if (ctx.requestTypeMask)
        ctx.requestTypeMask(docPos);
    event->accept();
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

void FloodFillTool::clearPreview(const ToolContext& ctx)
{
    if (ctx.clearLayerPreview && !m_previewLayerId.isNull())
        ctx.clearLayerPreview();
    m_previewLayerId = LayerId();
    m_previewPos = QPoint(-1, -1);
    m_previewTolerance = -1;
}

void FloodFillTool::deactivate(const ToolContext& ctx)
{
    clearPreview(ctx);
}

void FloodFillTool::mouseLeave(const ToolContext& ctx)
{
    clearPreview(ctx);
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void FloodFillTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    if (!ctx.document || !ctx.setLayerPreview)
        return;
    Layer* layer = nullptr;
    if (!ctx.selectedLayerId.isNull())
        layer = ctx.document->findLayer(ctx.selectedLayerId);
    if (!layer || layer->type() != LayerType::Image)
        layer = topmostImageLayerAt(ctx, docPos);
    if (!layer || layer->type() != LayerType::Image) {
        if (!m_previewLayerId.isNull())
            clearPreview(ctx);
        return;
    }
    auto* imgLayer = static_cast<ImageLayer*>(layer);
    if (!SelectionOperations::canEditPixels(*ctx.document, imgLayer->id()))
        return;
    if (m_previewAssetId != imgLayer->assetId || m_previewSource.isNull()) {
        m_previewSource = ctx.document->assets().decodedImage(imgLayer->assetId);
        m_previewAssetId = imgLayer->assetId;
        m_previewPos = QPoint(-1, -1);
    }
    if (m_previewSource.isNull())
        return;
    const QPoint imgPos = documentToLayerPoint(*ctx.document, *imgLayer, docPos).toPoint();
    if (imgPos.x() < 0 || imgPos.y() < 0 || imgPos.x() >= m_previewSource.width()
        || imgPos.y() >= m_previewSource.height()) {
        if (!m_previewLayerId.isNull())
            clearPreview(ctx);
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    const bool sameKey = imgPos == m_previewPos && m_tolerance == m_previewTolerance
                         && m_color == m_previewColor && m_previewLayerId == imgLayer->id();
    if (sameKey || now - m_lastPreview < std::chrono::milliseconds(50))
        return;
    m_lastPreview = now;
    const QImage filled = ImageProcessing::floodFill(m_previewSource, imgPos, m_color, m_tolerance);
    if (filled.isNull())
        return;
    ctx.setLayerPreview(imgLayer->id(), filled);
    m_previewLayerId = imgLayer->id();
    m_previewPos = imgPos;
    m_previewTolerance = m_tolerance;
    m_previewColor = m_color;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void FloodFillTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    // Photocraft: pixels trancados bloqueiam o balde de tinta.
    if (!ctx.document || event->button() != Qt::LeftButton) return;
    clearPreview(ctx);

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
                QImage filledRaw = ImageProcessing::floodFill(oldImg, imgPos, m_color, m_tolerance);
                if (m_opacity < 0.999 && !filledRaw.isNull() && filledRaw.size() == oldImg.size()) {
                    // Opacidade do balde: mistura o preenchimento com o original.
                    QImage blended = oldImg.convertToFormat(QImage::Format_ARGB32);
                    const QImage filled32 = filledRaw.convertToFormat(QImage::Format_ARGB32);
                    const double a = m_opacity;
                    for (int y = 0; y < blended.height(); ++y) {
                        QRgb* dRow = reinterpret_cast<QRgb*>(blended.scanLine(y));
                        const QRgb* fRow = reinterpret_cast<const QRgb*>(filled32.constScanLine(y));
                        for (int x = 0; x < blended.width(); ++x) {
                            const QRgb f = fRow[x];
                            const QRgb d = dRow[x];
                            dRow[x] = qRgba(qRound(qRed(d) + (qRed(f) - qRed(d)) * a),
                                            qRound(qGreen(d) + (qGreen(f) - qGreen(d)) * a),
                                            qRound(qBlue(d) + (qBlue(f) - qBlue(d)) * a),
                                            qRound(qAlpha(d) + (qAlpha(f) - qAlpha(d)) * a));
                        }
                    }
                    filledRaw = blended;
                }
                const QImage filledImg = constrainToPixelSelection(ctx, *imgLayer, oldImg, filledRaw);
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
