#include "MarqueeTool.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

#include "core/geometry/LayerTransform.h"
#include "core/history/DocumentCommands.h"
#include "core/image/ImageProcessing.h"
#include "core/selection/SelectionEngine.h"
#include "core/selection/SelectionOperations.h"
#include "localization/i18nservice.h"

namespace cc {

void MarqueeTool::activate(const ToolContext& ctx)
{
    m_dragging = false;
    if (ctx.requestStatusMessage) {
        const QString msg = ctx.i18n
            ? ctx.i18n->t("editor", "canvas.status.marqueeHelp")
            : QStringLiteral("Marquee: drag to select. Shift adds to the selection, Alt subtracts. Esc clears.");
        ctx.requestStatusMessage(msg);
    }
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void MarqueeTool::deactivate(const ToolContext& ctx)
{
    cancel(ctx);
}

void MarqueeTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (event->button() != Qt::LeftButton || !ctx.document)
        return;

    m_dragging = true;
    m_altAtPress = event->modifiers().testFlag(Qt::AltModifier);
    m_centerDrag = false;
    m_adding = event->modifiers().testFlag(Qt::ShiftModifier) || m_combineMode == 1 || m_combineMode == 3;
    m_subtracting = event->modifiers().testFlag(Qt::AltModifier) || m_combineMode == 2 || m_combineMode == 3;
    m_startDoc = docPos;
    m_endDoc = docPos;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
    event->accept();
}

QPointF MarqueeTool::constrainedEnd(const QPointF& docPos, Qt::KeyboardModifiers mods) const
{
    // Com o modo centrado (Alt a meio do arrasto), o tamanho fixo é
    // metade para cada lado — currentRect() espelha o resto.
    if (m_centerDrag && m_fixedWidth > 0.0 && m_fixedHeight > 0.0)
        return QPointF(m_startDoc.x() + m_fixedWidth / 2.0,
                       m_startDoc.y() + m_fixedHeight / 2.0);
    // Fonte única do ponto final (prévia do arrasto E commit idênticos):
    // tamanho fixo > proporção fixa > Shift=quadrado > livre.
    if (m_fixedWidth > 0.0 && m_fixedHeight > 0.0)
        return QPointF(m_startDoc.x() + m_fixedWidth, m_startDoc.y() + m_fixedHeight);
    if (m_fixedRatio > 0.0) {
        const double dx = docPos.x() - m_startDoc.x();
        const double dy = docPos.y() - m_startDoc.y();
        double ax = std::abs(dx);
        double ay = std::abs(dy);
        if (ax / m_fixedRatio > ay)
            ay = ax / m_fixedRatio;
        else
            ax = ay * m_fixedRatio;
        return QPointF(m_startDoc.x() + (dx >= 0 ? ax : -ax),
                       m_startDoc.y() + (dy >= 0 ? ay : -ay));
    }
    if (mods.testFlag(Qt::ShiftModifier)) {
        const double dx = docPos.x() - m_startDoc.x();
        const double dy = docPos.y() - m_startDoc.y();
        const double side = std::max(std::abs(dx), std::abs(dy));
        return QPointF(m_startDoc.x() + (dx >= 0 ? side : -side),
                       m_startDoc.y() + (dy >= 0 ? side : -side));
    }
    return docPos;
}

QRectF MarqueeTool::currentRect() const
{
    if (m_centerDrag) {
        const QPointF opposite(2.0 * m_startDoc.x() - m_endDoc.x(),
                               2.0 * m_startDoc.y() - m_endDoc.y());
        return QRectF(opposite, m_endDoc).normalized();
    }
    return QRectF(m_startDoc, m_endDoc).normalized();
}

void MarqueeTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    m_hoverDoc = docPos;
    m_hoverValid = true;
    if (!m_dragging) {
        if ((m_fixedWidth > 0.0 && m_fixedHeight > 0.0) || m_fixedRatio > 0.0) {
            if (ctx.requestUpdate)
                ctx.requestUpdate(); // fantasma de geometria fixa
        }
        return;
    }
    const Qt::KeyboardModifiers mods = event ? event->modifiers() : Qt::NoModifier;
    m_centerDrag = !m_altAtPress && mods.testFlag(Qt::AltModifier);
    m_endDoc = constrainedEnd(docPos, mods);
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void MarqueeTool::mouseLeave(const ToolContext& ctx)
{
    m_hoverValid = false;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void MarqueeTool::mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!m_dragging || !ctx.document)
        return;

    const Qt::KeyboardModifiers relMods = event ? event->modifiers() : Qt::NoModifier;
    m_centerDrag = !m_altAtPress && relMods.testFlag(Qt::AltModifier);
    m_endDoc = constrainedEnd(docPos, relMods);
    m_dragging = false;

    const QRectF rect = currentRect();
    if (rect.width() < 2.0 || rect.height() < 2.0) {
        if (ctx.requestUpdate)
            ctx.requestUpdate();
        return;
    }

    // Convenção do app: a seleção de pixel vive no espaço do bitmap da
    // camada ativa (o mesmo da varinha/tesoura); sem camada de imagem,
    // cai para o espaço do documento.
    Layer* selected = ctx.selectedLayerId.isNull()
                          ? nullptr
                          : ctx.document->findLayer(ctx.selectedLayerId);

    QImage selection;
    if (selected && selected->type() == LayerType::Image) {
        auto* img = static_cast<ImageLayer*>(selected);
        const QRectF bounds = img->contentBounds();
        const QImage bitmap = ctx.document->assets().decodedImage(img->assetId);
        if (bitmap.isNull() || bounds.isEmpty())
            return;
        selection = ImageProcessing::makeTransformedShapeSelection(
            bitmap.size(), layerToDocumentMatrix(*ctx.document, *img), rect,
            m_ellipse, m_feather);
    } else {
        selection = ImageProcessing::makeShapeSelection(
            QSize(ctx.document->width(), ctx.document->height()), rect,
            m_ellipse, m_feather);
    }

    if (selection.isNull()) {
        if (ctx.requestUpdate)
            ctx.requestUpdate();
        return;
    }

    const QImage current = ctx.document->pixelSelection();
    if ((m_adding || m_subtracting) && !current.isNull()) {
        // Add/subtract (+ Shift+Alt = intersect): convert both to Document
        // space instead of silently dropping combination on
        // Document/Layer space or size mismatch.
        QImage incoming = selection;
        const int docW = ctx.document->width();
        const int docH = ctx.document->height();
        const QSize docSize(docW, docH);
        ImageLayer* imgLayer = nullptr;
        if (selected && selected->type() == LayerType::Image)
            imgLayer = static_cast<ImageLayer*>(selected);

        // `selection` was rendered in imgLayer space when imgLayer is set,
        // otherwise in Document space.
        QImage incomingDoc;
        if (imgLayer) {
            incomingDoc = SelectionOperations::maskInDocumentSpace(
                *ctx.document, *imgLayer, incoming, SelectionSpace::Layer);
        } else {
            incomingDoc = incoming;
        }

        QImage currentDoc;
        if (ctx.document->pixelSelectionSpace() == SelectionSpace::Document) {
            currentDoc = current;
        } else if (imgLayer) {
            currentDoc = SelectionOperations::maskInDocumentSpace(
                *ctx.document, *imgLayer, current, SelectionSpace::Layer);
        }

        if (!currentDoc.isNull() && currentDoc.size() == docSize
            && !incomingDoc.isNull() && incomingDoc.size() == docSize) {
            QImage combinedSel;
            if (m_adding && m_subtracting) { // Intersect
                combinedSel = SelectionEngine::combine(
                    currentDoc, incomingDoc,
                    QRect(0, 0, docW, docH), SelectionMode::Intersect);
            } else if (m_subtracting) {
                combinedSel = ImageProcessing::combineSelections(currentDoc, incomingDoc, true);
            } else {
                combinedSel = ImageProcessing::combineSelections(currentDoc, incomingDoc, false);
            }
            executeSetPixelSelection(*ctx.document, ctx.history, combinedSel,
                                     QStringLiteral("selection.marquee"),
                                     SelectionSpace::Document);
        } else if (current.size() == incoming.size()) {
            // Same space + size (e.g. layer-space selection on this layer).
            const QImage combinedSel = ImageProcessing::combineSelections(
                current, incoming, m_subtracting);
            executeSetPixelSelection(*ctx.document, ctx.history, combinedSel,
                                     QStringLiteral("selection.marquee")); // space inferred
        } else if (ctx.requestStatusMessage) {
            // Not silently ignored: tell the user why nothing was combined.
            ctx.requestStatusMessage(
                ctx.i18n
                    ? ctx.i18n->t("editor", "canvas.status.marqueeCombineMismatch")
                    : QStringLiteral("Can't combine: selection size/space mismatch."));
            // Fall back to replace so a drag still produces a selection.
            executeSetPixelSelection(*ctx.document, ctx.history, selection,
                                     QStringLiteral("selection.marquee"));
        } else {
            executeSetPixelSelection(*ctx.document, ctx.history, selection,
                                     QStringLiteral("selection.marquee")); // replace
        }
    } else {
        executeSetPixelSelection(*ctx.document, ctx.history, selection,
                                 QStringLiteral("selection.marquee")); // replace
    }

    if (ctx.requestStatusMessage) {
        const QString msg = ctx.i18n
            ? ctx.i18n->t("editor", "canvas.status.marqueeDone")
            : QStringLiteral("Selection created.");
        ctx.requestStatusMessage(msg);
    }
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void MarqueeTool::keyPress(QKeyEvent* event, const ToolContext& ctx)
{
    if (event->key() == Qt::Key_Escape) {
        if (m_dragging) {
            // Esc a meio do arrasto cancela SÓ o arrasto (não apaga a seleção).
            cancel(ctx);
            event->accept();
            return;
        }
        // Esc limpa a seleção ativa (padrão Photoshop) com histórico Undo
        if (ctx.document && !ctx.document->pixelSelection().isNull()) {
            executeSetPixelSelection(*ctx.document, ctx.history, QImage(),
                                     QStringLiteral("selection.clear"));
            if (ctx.requestStatusMessage) {
                const QString msg = ctx.i18n
                    ? ctx.i18n->t("editor", "canvas.status.selectionCleared")
                    : QStringLiteral("Selection cleared.");
                ctx.requestStatusMessage(msg);
            }
            if (ctx.requestUpdate)
                ctx.requestUpdate();
        }
        event->accept();
    }
}

void MarqueeTool::drawOverlay(QPainter* painter, const ToolContext& ctx)
{
    if (!m_dragging) {
        // Fantasma pré-clique com geometria fixa (tamanho fixo ou proporção).
        if (m_hoverValid && ((m_fixedWidth > 0.0 && m_fixedHeight > 0.0) || m_fixedRatio > 0.0)) {
            QSizeF ghostSize;
            if (m_fixedWidth > 0.0 && m_fixedHeight > 0.0)
                ghostSize = QSizeF(m_fixedWidth, m_fixedHeight);
            else
                ghostSize = QSizeF(120.0, 120.0 / m_fixedRatio);
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);
            const QRectF ghost = QRectF(m_hoverDoc, m_hoverDoc + QPointF(ghostSize.width(), ghostSize.height()));
            const QRectF devGhost = ctx.docToDevice.map(ghost).boundingRect();
            painter->setPen(QPen(QColor(255, 255, 255, 150), 1.0, Qt::DashLine));
            painter->setBrush(Qt::NoBrush);
            if (m_ellipse)
                painter->drawEllipse(devGhost);
            else
                painter->drawRect(devGhost);
            painter->restore();
        }
        return;
    }
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QRectF normalized = currentRect();
    QPolygonF poly = ctx.docToDevice.map(normalized);
    const QRectF deviceRect = poly.boundingRect();

    QPen pen(QColor(255, 255, 255, 220), 1.0, Qt::DashLine);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    if (m_ellipse)
        painter->drawEllipse(deviceRect);
    else
        painter->drawRect(deviceRect);

    painter->setPen(QPen(QColor(0, 0, 0, 160), 1.0, Qt::DotLine));
    const QRectF inner = deviceRect.adjusted(1, 1, -1, -1);
    if (m_ellipse)
        painter->drawEllipse(inner);
    else
        painter->drawRect(inner);

    painter->restore();
}

void MarqueeTool::cancel(const ToolContext& ctx)
{
    m_dragging = false;
    m_centerDrag = false;
    m_startDoc = QPointF();
    m_endDoc = QPointF();
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

} // namespace cc
