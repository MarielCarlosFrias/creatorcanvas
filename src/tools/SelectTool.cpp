#include "SelectTool.h"
#include <QMouseEvent>
#include <QPainter>
#include <cmath>
#include "core/layers/Layer.h"
#include "core/geometry/LayerTransform.h"
#include "core/history/DocumentCommands.h"
#include "core/history/CommandStack.h"
#include "core/snap/SnapEngine.h"

namespace cc {

namespace {
constexpr double HANDLE_SIZE = 8.0;
constexpr double ROTATE_HANDLE_OFFSET = 24.0;

double distance(const QPointF& a, const QPointF& b) {
    const double dx = a.x() - b.x();
    const double dy = a.y() - b.y();
    return std::sqrt(dx * dx + dy * dy);
}

Layer* hitTestGroup(const Document& doc, const GroupLayer* group, const QPointF& docPos)
{
    if (!group) return nullptr;
    for (auto it = group->children.rbegin(); it != group->children.rend(); ++it) {
        Layer* layer = it->get();
        if (!layer->visible || layer->locked) continue;
        if (layer->type() == LayerType::Background) continue;
        if (layer->type() == LayerType::Group) {
            if (Layer* childHit = hitTestGroup(doc, static_cast<const GroupLayer*>(layer), docPos))
                return childHit;
            continue;
        }
        const QRectF cb = layer->contentBounds();
        if (cb.isEmpty()) continue;
        const QPointF local = layerToDocumentMatrix(doc, *layer).inverted().map(docPos);
        if (cb.contains(local))
            return layer;
    }
    return nullptr;
}

void collectRubberBandHits(const Document& doc, const GroupLayer* group,
                           const QRectF& rubberBandRect, QList<LayerId>& out)
{
    if (!group) return;
    for (const auto& child : group->children) {
        Layer* l = child.get();
        if (!l->visible || l->locked || l->type() == LayerType::Background) continue;
        if (l->type() == LayerType::Group) {
            collectRubberBandHits(doc, static_cast<const GroupLayer*>(l), rubberBandRect, out);
            continue;
        }
        const QRectF cb = l->contentBounds();
        if (cb.isEmpty()) continue;
        const QRectF tb = layerToDocumentMatrix(doc, *l).mapRect(cb);
        if (rubberBandRect.intersects(tb) && !out.contains(l->id()))
            out.append(l->id());
    }
}
} // namespace

void SelectTool::setSelectedLayers(const QList<LayerId>& ids)
{
    m_selectedLayers = ids;
}

LayerId SelectTool::primarySelectedId() const
{
    return m_selectedLayers.isEmpty() ? LayerId() : m_selectedLayers.last();
}

void SelectTool::clearSelection()
{
    m_selectedLayers.clear();
    m_gesture = Gesture::None;
}

QRectF SelectTool::computeSelectionBounds(const ToolContext& ctx) const
{
    if (!ctx.document || m_selectedLayers.isEmpty())
        return {};

    QRectF combined;
    for (const auto& id : m_selectedLayers) {
        Layer* layer = ctx.document->findLayer(id);
        if (!layer) continue;
        const QRectF cb = layer->contentBounds();
        if (cb.isEmpty()) continue;
        const QRectF tb = layerToDocumentMatrix(*ctx.document, *layer).mapRect(cb);
        if (combined.isEmpty())
            combined = tb;
        else
            combined = combined.united(tb);
    }
    return combined;
}

SelectTool::HandleSet SelectTool::computeHandleSet(const ToolContext& ctx) const
{
    HandleSet hs;
    if (m_selectedLayers.isEmpty() || !ctx.document)
        return hs;

    if (m_selectedLayers.size() == 1) {
        Layer* layer = ctx.document->findLayer(m_selectedLayers.first());
        if (!layer) return hs;
        const QRectF cb = layer->contentBounds();
        if (cb.isEmpty()) return hs;
        const QTransform mat = layerToDocumentMatrix(*ctx.document, *layer);

        hs.points[0] = mat.map(cb.topLeft());
        hs.points[1] = mat.map(QPointF((cb.left() + cb.right()) * 0.5, cb.top()));
        hs.points[2] = mat.map(cb.topRight());
        hs.points[3] = mat.map(QPointF(cb.right(), (cb.top() + cb.bottom()) * 0.5));
        hs.points[4] = mat.map(cb.bottomRight());
        hs.points[5] = mat.map(QPointF((cb.left() + cb.right()) * 0.5, cb.bottom()));
        hs.points[6] = mat.map(cb.bottomLeft());
        hs.points[7] = mat.map(QPointF(cb.left(), (cb.top() + cb.bottom()) * 0.5));

        const QPointF topMid = hs.points[1];
        const QPointF centerDoc = mat.map(cb.center());
        QPointF upVec = topMid - centerDoc;
        const double upLen = std::hypot(upVec.x(), upVec.y());
        const QPointF upDir = upLen > 1e-6 ? (upVec / upLen) : QPointF(0.0, -1.0);
        const double zoomScale = ctx.zoom > 0.0 ? (ROTATE_HANDLE_OFFSET / ctx.zoom) : ROTATE_HANDLE_OFFSET;
        hs.points[8] = topMid + upDir * zoomScale;
        hs.valid = true;
    } else {
        const QRectF bounds = computeSelectionBounds(ctx);
        if (bounds.isEmpty()) return hs;

        hs.points[0] = bounds.topLeft();
        hs.points[1] = QPointF(bounds.center().x(), bounds.top());
        hs.points[2] = bounds.topRight();
        hs.points[3] = QPointF(bounds.right(), bounds.center().y());
        hs.points[4] = bounds.bottomRight();
        hs.points[5] = QPointF(bounds.center().x(), bounds.bottom());
        hs.points[6] = bounds.bottomLeft();
        hs.points[7] = QPointF(bounds.left(), bounds.center().y());
        hs.points[8] = QPointF(bounds.center().x(), bounds.top() - (ROTATE_HANDLE_OFFSET / (ctx.zoom > 0.0 ? ctx.zoom : 1.0)));
        hs.valid = true;
    }
    return hs;
}

int SelectTool::hitTestHandle(const QPointF& docPos, const HandleSet& handles, double zoom) const
{
    if (!handles.valid) return -1;
    const double radius = (HANDLE_SIZE / (zoom > 0.0 ? zoom : 1.0)) * 1.5;
    for (int i = 0; i < 9; ++i) {
        if (distance(docPos, handles.points[i]) <= radius)
            return i;
    }
    return -1;
}

void SelectTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!ctx.document || event->button() != Qt::LeftButton)
        return;

    const HandleSet handles = computeHandleSet(ctx);
    const int hit = hitTestHandle(docPos, handles, ctx.zoom);

    if (hit >= 0) {
        QMap<LayerId, AffineTransform> initial;
        for (const auto& id : m_selectedLayers) {
            if (Layer* l = ctx.document->findLayer(id)) {
                if (!l->locked)
                    initial[id] = l->transform;
            }
        }
        if (initial.isEmpty())
            return;
        m_activeHandle = hit;
        m_gesture = (hit == 8) ? Gesture::Rotate : Gesture::Scale;
        m_dragStartDocPos = docPos;
        m_initialTransforms = std::move(initial);
        return;
    }

    // Hit test layers (including inside GroupLayers)
    Layer* hitLayer = hitTestGroup(*ctx.document, ctx.document->rootGroup(), docPos);

    if (hitLayer) {
        if (event->modifiers() & Qt::ShiftModifier) {
            if (m_selectedLayers.contains(hitLayer->id()))
                m_selectedLayers.removeOne(hitLayer->id());
            else
                m_selectedLayers.append(hitLayer->id());
        } else if (!m_selectedLayers.contains(hitLayer->id())) {
            m_selectedLayers = { hitLayer->id() };
        }

        m_gesture = Gesture::Move;
        m_dragStartDocPos = docPos;
        m_initialTransforms.clear();
        for (const auto& id : m_selectedLayers) {
            if (Layer* l = ctx.document->findLayer(id))
                m_initialTransforms[id] = l->transform;
        }
    } else {
        if (!(event->modifiers() & Qt::ShiftModifier))
            m_selectedLayers.clear();
        m_gesture = Gesture::RubberBand;
        m_rubberBandStart = docPos;
        m_rubberBandRect = QRectF(docPos, QSizeF(0, 0));
    }
}

namespace {

// Aplica um gesto de escala a uma única camada. O ponto oposto ao handle
// arrastado permanece fixo no documento; scaleX/scaleY são derivados da
// variação proporcional do tamanho dos bounds a partir da transformação inicial.
void applyScale(Layer* layer, const Document& doc, const AffineTransform& initialTransform,
                AffineTransform& t, const QPointF& delta,
                int activeHandle, const QPointF& anchorDocPos, bool proportional = false,
                bool fromCenter = false)
{
    if (!layer) return;
    const QRectF cb = layer->contentBounds();
    if (cb.isEmpty() || cb.width() <= 0 || cb.height() <= 0) return;

    const QTransform mat = layerToDocumentMatrix(doc, *layer, initialTransform);
    const QRectF docBounds = mat.mapRect(cb);
    if (docBounds.isEmpty() || docBounds.width() <= 0 || docBounds.height() <= 0)
        return;

    QRectF r = docBounds;
    // Escalar a partir do centro: o lado arrastado move o dobro.
    const double dx = fromCenter ? delta.x() * 2.0 : delta.x();
    const double dy = fromCenter ? delta.y() * 2.0 : delta.y();

    // Cada handle move lados específicos do rect.
    switch (activeHandle) {
    case 0: // TL
        r.setLeft(r.left() + dx);
        r.setTop(r.top() + dy);
        break;
    case 1: // T
        r.setTop(r.top() + dy);
        break;
    case 2: // TR
        r.setRight(r.right() + dx);
        r.setTop(r.top() + dy);
        break;
    case 3: // R
        r.setRight(r.right() + dx);
        break;
    case 4: // BR
        r.setRight(r.right() + dx);
        r.setBottom(r.bottom() + dy);
        break;
    case 5: // B
        r.setBottom(r.bottom() + dy);
        break;
    case 6: // BL
        r.setLeft(r.left() + dx);
        r.setBottom(r.bottom() + dy);
        break;
    case 7: // L
        r.setLeft(r.left() + dx);
        break;
    default:
        return;
    }

    if (r.width() <= 0 || r.height() <= 0)
        return;

    double factorX = r.width() / docBounds.width();
    double factorY = r.height() / docBounds.height();
    if (proportional) {
        // Shift: escala uniforme. Arestas usam o factor do próprio eixo;
        // cantos usam o eixo dominante do arrasto.
        double f = factorX;
        if (activeHandle == 1 || activeHandle == 5)
            f = factorY;
        else if (activeHandle != 3 && activeHandle != 7)
            f = qAbs(delta.x()) >= qAbs(delta.y()) ? factorX : factorY;
        factorX = factorY = f;
    }

    // Expressa o ponto de ancoragem em coordenadas locais da camada (a partir da
    // transformação inicial), para poder reposicionar mantendo-o fixo após a escala.
    const QPointF anchorLocal = mat.inverted().map(anchorDocPos);

    t.scaleX = std::max(0.01, initialTransform.scaleX * factorX);
    t.scaleY = std::max(0.01, initialTransform.scaleY * factorY);

    // A nova position é aquela que coloca anchorLocal em anchorDocPos no espaço do documento.
    const QTransform parentToDoc = layerParentToDocumentMatrix(doc, *layer);
    const QPointF anchorParentPos = parentToDoc.inverted().map(anchorDocPos);
    AffineTransform tZero = t;
    tZero.position = QPointF(0.0, 0.0);
    t.position = anchorParentPos - tZero.matrix(cb).map(anchorLocal);
}

// Aplica um gesto de rotação a uma única camada. O ângulo é medido entre o
// vetor centro->pontoInicial e o vetor centro->pontoAtual, orbitando em torno de centerDocPos.
void applyRotate(Layer* layer, const Document& doc, const AffineTransform& initialTransform,
                 AffineTransform& t, const QPointF& docPos,
                 const QPointF& dragStartDocPos, const QPointF& centerDocPos, bool snap15 = false)
{
    const double initialAngle = std::atan2(dragStartDocPos.y() - centerDocPos.y(),
                                           dragStartDocPos.x() - centerDocPos.x());
    const double currentAngle = std::atan2(docPos.y() - centerDocPos.y(),
                                           docPos.x() - centerDocPos.x());
    double deltaDeg = (currentAngle - initialAngle) * 180.0 / M_PI;

    // Normaliza delta para [-180, 180] para evitar saltos.
    while (deltaDeg > 180.0) deltaDeg -= 360.0;
    while (deltaDeg < -180.0) deltaDeg += 360.0;

    if (snap15)
        deltaDeg = std::round(deltaDeg / 15.0) * 15.0;
    t.rotationDeg = initialTransform.rotationDeg + deltaDeg;

    if (layer) {
        const QTransform parentToDoc = layerParentToDocumentMatrix(doc, *layer);
        const QPointF layerCenterDoc = parentToDoc.map(initialTransform.position);
        QTransform orbit;
        orbit.translate(centerDocPos.x(), centerDocPos.y());
        orbit.rotate(deltaDeg);
        orbit.translate(-centerDocPos.x(), -centerDocPos.y());
        const QPointF newCenterDoc = orbit.map(layerCenterDoc);
        t.position = parentToDoc.inverted().map(newCenterDoc);
    }
}

} // namespace

void SelectTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    const bool shiftHeld = event && event->modifiers().testFlag(Qt::ShiftModifier);
    const bool altHeld = event && event->modifiers().testFlag(Qt::AltModifier);
    if (!ctx.document || m_gesture == Gesture::None)
        return;

    if (m_gesture == Gesture::RubberBand) {
        m_rubberBandRect = QRectF(m_rubberBandStart, docPos).normalized();
        return;
    }

    const QPointF delta = docPos - m_dragStartDocPos;
    QRectF initialSelectionBounds;
    for (const auto& id : m_selectedLayers) {
        Layer* l = ctx.document->findLayer(id);
        if (!l || !m_initialTransforms.contains(id)) continue;
        const QRectF cb = l->contentBounds();
        if (cb.isEmpty()) continue;
        const QRectF tb = layerToDocumentMatrix(*ctx.document, *l, m_initialTransforms[id]).mapRect(cb);
        initialSelectionBounds = initialSelectionBounds.isEmpty() ? tb : initialSelectionBounds.united(tb);
    }
    const QPointF selectionCenter = initialSelectionBounds.isEmpty()
        ? QPointF()
        : initialSelectionBounds.center();

    for (const auto& id : m_selectedLayers) {
        Layer* layer = ctx.document->findLayer(id);
        if (!layer || layer->locked || !m_initialTransforms.contains(id)) continue;

        const AffineTransform& initialT = m_initialTransforms[id];
        AffineTransform t = initialT;

        if (m_gesture == Gesture::Move) {
            const QTransform parentToDoc = layerParentToDocumentMatrix(*ctx.document, *layer);
            const QPointF initialPosDoc = parentToDoc.map(initialT.position);
            t.position = parentToDoc.inverted().map(initialPosDoc + delta);
            // Pela API do Document: clamp + bumpRevision + sinal, em vez de
            // mutar o membro direto (que não notificava nada).
            ctx.document->setLayerTransform(id, t);
        } else if (m_gesture == Gesture::Scale) {
            // Ponto de ancoragem: oposto ao handle arrastado (ou o centro
            // da seleção com Alt durante a escala).
            QPointF anchor = selectionCenter;
            if (m_selectedLayers.size() == 1) {
                const QRectF cb = layer->contentBounds();
                if (!cb.isEmpty()) {
                    const QTransform mat = layerToDocumentMatrix(*ctx.document, *layer, initialT);
                    const QRectF docBounds = mat.mapRect(cb);
                    if (!docBounds.isEmpty()) {
                        // O ponto fixo é o canto/lado oposto ao handle ativo
                        // (ou o centro dos bounds com Alt).
                        if (altHeld) {
                            anchor = docBounds.center();
                        } else switch (m_activeHandle) {
                        case 0: anchor = docBounds.bottomRight(); break; // TL <-> BR
                        case 1: anchor = QPointF(docBounds.center().x(), docBounds.bottom()); break; // T <-> base
                        case 2: anchor = docBounds.bottomLeft(); break; // TR <-> BL
                        case 3: anchor = QPointF(docBounds.left(), docBounds.center().y()); break; // R <-> centro esquerdo
                        case 4: anchor = docBounds.topLeft(); break; // BR <-> TL
                        case 5: anchor = QPointF(docBounds.center().x(), docBounds.top()); break; // B <-> topo
                        case 6: anchor = docBounds.topRight(); break; // BL <-> TR
                        case 7: anchor = QPointF(docBounds.right(), docBounds.center().y()); break; // L <-> centro direito
                        default: anchor = docBounds.center(); break;
                        }
                    }
                }
            }
            applyScale(layer, *ctx.document, initialT, t, delta, m_activeHandle, anchor, shiftHeld, altHeld);
            ctx.document->setLayerTransform(id, t);
        } else if (m_gesture == Gesture::Rotate) {
            applyRotate(layer, *ctx.document, initialT, t, docPos, m_dragStartDocPos, selectionCenter, shiftHeld);
            ctx.document->setLayerTransform(id, t);
        }
    }
}

void SelectTool::commitGesture(const ToolContext& ctx)
{
    if (!ctx.document || !ctx.history)
        return;
    if (m_gesture != Gesture::Move && m_gesture != Gesture::Scale && m_gesture != Gesture::Rotate)
        return;
    // Um gesto = UM passo de undo (CompoundCommand), não um por camada.
    auto compound = std::make_unique<CompoundCommand>(
        QStringLiteral("layer.transform"));
    for (const auto& id : m_selectedLayers) {
        Layer* layer = ctx.document->findLayer(id);
        if (layer && m_initialTransforms.contains(id)) {
            const AffineTransform oldT = m_initialTransforms[id];
            const AffineTransform newT = layer->transform;
            if (oldT != newT) {
                compound->addCommand(std::make_unique<SetLayerTransformCommand>(
                    *ctx.document, id, oldT, newT
                ));
            }
        }
    }
    if (!compound->isEmpty())
        ctx.history->execute(std::move(compound));
}

void SelectTool::resetGestureState()
{
    m_gesture = Gesture::None;
    m_activeHandle = -1;
    m_rubberBandRect = QRectF();
    m_initialTransforms.clear();
}

void SelectTool::mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event); Q_UNUSED(docPos);
    if (!ctx.document) return;

    if (m_gesture == Gesture::RubberBand) {
        if (!m_rubberBandRect.isEmpty()) {
            collectRubberBandHits(*ctx.document, ctx.document->rootGroup(),
                                  m_rubberBandRect, m_selectedLayers);
        }
    } else {
        // O transform já foi aplicado ao vivo (setLayerTransform) durante o
        // arraste; aqui só falta o passo de undo.
        commitGesture(ctx);
    }

    resetGestureState();
}

void SelectTool::deactivate(const ToolContext& ctx)
{
    // Trocar de ferramenta no meio do gesto: o mouseRelease vai para a nova
    // ferramenta, então este gesto nunca seria commitado — commitar aqui,
    // senão o layer fica movido/escalado sem entrada no histórico.
    if (m_gesture != Gesture::None)
        commitGesture(ctx);
    resetGestureState();
}

void SelectTool::drawOverlay(QPainter* painter, const ToolContext& ctx)
{
    if (!ctx.document)
        return;

    const bool hasRubberBand = (m_gesture == Gesture::RubberBand && !m_rubberBandRect.isEmpty());
    if (m_selectedLayers.isEmpty() && !hasRubberBand)
        return;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    // 1. Draw rubberband if dragging
    if (m_gesture == Gesture::RubberBand && !m_rubberBandRect.isEmpty()) {
        const QRectF devRect = ctx.docToDevice.mapRect(m_rubberBandRect);
        painter->setPen(QPen(QColor(43, 120, 228, 220), 1, Qt::DashLine));
        painter->setBrush(QColor(43, 120, 228, 40));
        painter->drawRect(devRect);
    }

    // 2. Draw bounds & handles
    const HandleSet hs = computeHandleSet(ctx);
    if (hs.valid) {
        QPolygonF poly;
        for (int i = 0; i < 8; ++i)
            poly.append(ctx.docToDevice.map(hs.points[i]));
        
        painter->setPen(QPen(QColor(43, 120, 228), 1.5));
        painter->setBrush(Qt::NoBrush);
        painter->drawPolygon(poly);

        // Handles
        for (int i = 0; i < 9; ++i) {
            const QPointF devP = ctx.docToDevice.map(hs.points[i]);
            const double r = HANDLE_SIZE * 0.5;
            painter->setPen(QPen(QColor(43, 120, 228), 1.5));
            painter->setBrush(i == 8 ? QColor(255, 220, 0) : QColor(255, 255, 255));
            painter->drawRect(QRectF(devP.x() - r, devP.y() - r, HANDLE_SIZE, HANDLE_SIZE));
        }
    }

    painter->restore();
}

void SelectTool::cancel(const ToolContext& ctx)
{
    // Esc cancela o gesto: como o transform já foi aplicado ao vivo, restaurar
    // os transforms iniciais (sem comando — é um cancelamento, não um commit).
    if (ctx.document
        && (m_gesture == Gesture::Move || m_gesture == Gesture::Scale || m_gesture == Gesture::Rotate)) {
        for (auto it = m_initialTransforms.constBegin(); it != m_initialTransforms.constEnd(); ++it) {
            if (Layer* layer = ctx.document->findLayer(it.key()); layer && !layer->locked)
                ctx.document->setLayerTransform(it.key(), it.value());
        }
    }
    resetGestureState();
}

} // namespace cc
