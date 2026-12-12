#include "FrameTool.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

#include "ToolCommit.h"
#include "core/Document.h"
#include "core/history/DocumentCommands.h"
#include "core/layers/Layer.h"
#include "localization/i18nservice.h"

namespace cc {

void FrameTool::activate(const ToolContext& ctx)
{
    if (ctx.requestStatusMessage) {
        const QString msg = ctx.i18n ? ctx.i18n->t("editor", "canvas.status.frameHelp")
                                     : QStringLiteral("Frame: drag to create a frame, click inside one to fill it with an image.");
        ctx.requestStatusMessage(msg);
    }
}

FrameLayer* FrameTool::frameAt(const ToolContext& ctx, const QPointF& docPos)
{
    if (!ctx.document || !ctx.document->rootGroup())
        return nullptr;
    FrameLayer* found = nullptr;
    const std::function<void(GroupLayer*)> visit = [&](GroupLayer* group) {
        for (auto it = group->children.rbegin(); it != group->children.rend() && !found; ++it) {
            Layer* candidate = it->get();
            if (!candidate || !candidate->visible || candidate->locked)
                continue;
            if (candidate->type() == LayerType::Group) {
                visit(static_cast<GroupLayer*>(candidate));
                continue;
            }
            if (candidate->type() != LayerType::Frame)
                continue;
            const QPointF local = documentToLayerPoint(*ctx.document, *candidate, docPos);
            if (candidate->contentBounds().contains(local))
                found = static_cast<FrameLayer*>(candidate);
        }
    };
    visit(ctx.document->rootGroup());
    return found;
}

void FrameTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!ctx.document || !event || event->button() != Qt::LeftButton)
        return;

    // Shift+arrasto cria um quadro novo mesmo por cima de um existente;
    // sem Shift, clicar dentro de um quadro preenche-o com imagem.
    const bool createNew = event->modifiers().testFlag(Qt::ShiftModifier);
    if (!createNew) {
        if (FrameLayer* frame = frameAt(ctx, docPos)) {
            if (ctx.selectLayer)
                ctx.selectLayer(frame->id());
            if (ctx.requestFrameFill)
                ctx.requestFrameFill(frame->id());
            event->accept();
            return;
        }
    }

    m_dragging = true;
    m_startDoc = docPos;
    m_currentDoc = docPos;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
    event->accept();
}

void FrameTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    if (!m_dragging)
        return;
    m_currentDoc = docPos;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void FrameTool::mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    if (!m_dragging || !ctx.document)
        return;
    m_dragging = false;
    m_currentDoc = docPos;
    const QRectF docRect = QRectF(m_startDoc, m_currentDoc).normalized();
    const QRectF devRect = ctx.docToDevice.mapRect(docRect);
    if (docRect.width() < 4.0 || docRect.height() < 4.0
        || devRect.width() < 8.0 || devRect.height() < 8.0) {
        if (ctx.requestUpdate)
            ctx.requestUpdate();
        return;
    }
    auto frame = std::make_unique<FrameLayer>();
    frame->frameRect = QRectF(0, 0, docRect.width(), docRect.height());
    frame->transform.position = docRect.center();
    frame->name = ctx.i18n ? ctx.i18n->t("editor", "layer.frame")
                           : QStringLiteral("Frame");
    const LayerId frameId = frame->id();
    if (ctx.history) {
        ctx.history->execute(std::make_unique<AddLayerCommand>(*ctx.document, std::move(frame)));
    } else {
        ctx.document->addLayer(std::move(frame));
    }
    if (ctx.selectLayer)
        ctx.selectLayer(frameId);
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void FrameTool::drawOverlay(QPainter* painter, const ToolContext& ctx)
{
    if (!m_dragging || !painter)
        return;
    const QRectF devRect = ctx.docToDevice.mapRect(QRectF(m_startDoc, m_currentDoc).normalized());
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(QPen(QColor(255, 255, 255, 220), 1.0, Qt::DashLine));
    painter->setBrush(QColor(255, 255, 255, 25));
    painter->drawRect(devRect);
    painter->restore();
}

void FrameTool::keyPress(QKeyEvent* event, const ToolContext& ctx)
{
    if (event && event->key() == Qt::Key_Escape && m_dragging) {
        cancel(ctx);
        event->accept();
    }
}

void FrameTool::mouseLeave(const ToolContext& ctx)
{
    m_dragging = false;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void FrameTool::cancel(const ToolContext& ctx)
{
    m_dragging = false;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

} // namespace cc
