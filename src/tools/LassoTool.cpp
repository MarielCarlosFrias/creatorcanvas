#include "LassoTool.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

#include "localization/i18nservice.h"
#include "core/Document.h"
#include "core/image/ImageProcessing.h"
#include "core/history/DocumentCommands.h"
#include "core/selection/SelectionEngine.h"
#include "core/selection/SelectionOperations.h"
#include "core/layers/Layer.h"
#include "rendering/CanvasRenderer.h"

namespace cc {

namespace {
constexpr double kCloseRadiusPx = 8.0;
constexpr double kMagneticMinStepPx = 4.0;
constexpr int kMagneticMaxWindow = 384; // cap window side for Dijkstra
} // namespace

// ===================== Magnetic helpers =====================

std::vector<float> LassoTool::computeEdgeMap(const QImage& rgb)
{
    const int w = rgb.width();
    const int h = rgb.height();
    std::vector<float> edges(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0.0f);
    if (w < 3 || h < 3)
        return edges;

    const QImage grayImg = rgb.convertToFormat(QImage::Format_Grayscale8);
    auto gray = [&grayImg](int x, int y) -> float {
        return static_cast<float>(grayImg.constScanLine(y)[x]);
    };

    float maxMag = 1.0f;
    for (int y = 1; y < h - 1; ++y) {
        for (int x = 1; x < w - 1; ++x) {
            const float gx = -gray(x - 1, y - 1) - 2.0f * gray(x, y - 1) - gray(x + 1, y - 1)
                             + gray(x - 1, y + 1) + 2.0f * gray(x, y + 1) + gray(x + 1, y + 1);
            const float gy = -gray(x - 1, y - 1) - 2.0f * gray(x - 1, y) - gray(x - 1, y + 1)
                             + gray(x + 1, y - 1) + 2.0f * gray(x + 1, y) + gray(x + 1, y + 1);
            const float mag = std::fabs(gx) + std::fabs(gy);
            edges[static_cast<std::size_t>(y) * w + x] = mag;
            if (mag > maxMag)
                maxMag = mag;
        }
    }
    for (float& v : edges)
        v = 255.0f * v / maxMag; // normalize to 0..255
    return edges;
}

QPointF LassoTool::snapToEdge(const std::vector<float>& edges, const QSize& size,
                              const QPointF& point, int radius)
{
    if (size.isEmpty() || edges.size() != static_cast<std::size_t>(size.width()) * static_cast<std::size_t>(size.height()))
        return point;
    const int cx = qBound(0, static_cast<int>(std::lround(point.x())), size.width() - 1);
    const int cy = qBound(0, static_cast<int>(std::lround(point.y())), size.height() - 1);
    const int r = qBound(1, radius, 64);
    const int minX = qMax(0, cx - r), maxX = qMin(size.width() - 1, cx + r);
    const int minY = qMax(0, cy - r), maxY = qMin(size.height() - 1, cy + r);

    // Escolhe por força PONDERADA pela distância (gaussiana, sigma = r/2):
    // antes vencia simplesmente a maior magnitude no raio, por isso textura
    // forte a 10 px ganhava à aresta real junto ao cursor e o snap saltava
    // para longe, destruindo a precisão do traçado.
    const float sigma = std::max(1.0f, 0.5f * static_cast<float>(r));
    const float gaussDenom = 2.0f * sigma * sigma;
    float bestScore = -1.0f;
    float bestEdge = 0.0f;
    float bestDist = std::numeric_limits<float>::max();
    int bx = cx, by = cy;
    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            const float e = edges[static_cast<std::size_t>(y) * size.width() + x];
            if (e <= 0.0f)
                continue;
            const float dx = static_cast<float>(x) - static_cast<float>(point.x());
            const float dy = static_cast<float>(y) - static_cast<float>(point.y());
            const float d = dx * dx + dy * dy;
            const float score = e * std::exp(-d / gaussDenom);
            if (score > bestScore || (score == bestScore && d < bestDist)) {
                bestScore = score;
                bestEdge = e;
                bestDist = d;
                bx = x;
                by = y;
            }
        }
    }
    if (bestEdge <= 0.0f)
        return point; // flat image: no edge to snap to
    return QPointF(bx, by);
}

std::vector<QPointF> LassoTool::magneticPath(const std::vector<float>& edges, const QSize& size,
                                             const QPointF& from, const QPointF& to, int radius)
{
    std::vector<QPointF> out;
    if (size.isEmpty()
        || edges.size() != static_cast<std::size_t>(size.width()) * static_cast<std::size_t>(size.height()))
        return out;

    const QPointF start = snapToEdge(edges, size, from, radius);
    const QPointF target = snapToEdge(edges, size, to, radius);
    out.push_back(start);
    if (start == target)
        return out;

    // Segmentos longos: caminha a partir do ponto actual (já colado à aresta)
    // com probes intermédios na direcção do alvo, cada probe "snapped" à
    // aresta próxima, e corre Dijkstra por troço curto. A janela única com
    // cap de 384 px recortava os extremos para o centro do segmento e os
    // troços fora da janela viravam cordas rectas a cortar o contorno
    // (desvio de dezenas de px); âncoras sobre a corda recta também falham
    // quando a corda se afasta da curva mais que o raio de snap.
    constexpr double kDirectMaxPx = 96.0;
    // Passo curto: a curvatura local pode afastar a aresta da direcção ao
    // alvo em ~15 px por cada 48 px; probes a cada 16 px ficam dentro do
    // raio de snap e a caminhada cola à curva.
    constexpr double kWalkStepPx = 16.0;
    const double segmentLen = QLineF(start, target).length();
    if (segmentLen > kDirectMaxPx) {
        std::vector<QPointF> joined;
        joined.push_back(start);
        QPointF current = start;
        double remaining = segmentLen;
        for (int guard = 0; guard < 10000 && remaining > kDirectMaxPx; ++guard) {
            const QPointF dir = (target - current) / remaining;
            const QPointF probe = current + dir * kWalkStepPx;
            QPointF anchor = snapToEdge(edges, size, probe, radius);
            // Sem aresta perto do probe (snap devolve o probe) ou snap que
            // não avança para o alvo: usar o probe cru para não estagnar.
            if (anchor == current
                || QLineF(anchor, target).length() >= remaining)
                anchor = probe;
            const std::vector<QPointF> sub = magneticPath(edges, size, current, anchor, radius);
            for (const QPointF& pt : sub) {
                if (joined.empty() || joined.back() != pt)
                    joined.push_back(pt);
            }
            current = joined.back();
            const double newRemaining = QLineF(current, target).length();
            if (newRemaining >= remaining) // sem progresso: recta final
                break;
            remaining = newRemaining;
        }
        if (QLineF(current, target).length() > 0.0) {
            const std::vector<QPointF> tail = magneticPath(edges, size, current, target, radius);
            for (const QPointF& pt : tail) {
                if (joined.empty() || joined.back() != pt)
                    joined.push_back(pt);
            }
        }
        if (joined.back() != target)
            joined.push_back(target);
        return joined;
    }

    int minX = qMax(0, static_cast<int>(std::floor(std::min(start.x(), target.x()))) - radius);
    int maxX = qMin(size.width() - 1, static_cast<int>(std::ceil(std::max(start.x(), target.x()))) + radius);
    int minY = qMax(0, static_cast<int>(std::floor(std::min(start.y(), target.y()))) - radius);
    int maxY = qMin(size.height() - 1, static_cast<int>(std::ceil(std::max(start.y(), target.y()))) + radius);
    // Cap the window around the segment midpoint so long jumps stay bounded.
    const int midX = (minX + maxX) / 2;
    const int midY = (minY + maxY) / 2;
    if (maxX - minX + 1 > kMagneticMaxWindow) {
        minX = qMax(0, midX - kMagneticMaxWindow / 2);
        maxX = qMin(size.width() - 1, midX + kMagneticMaxWindow / 2);
    }
    if (maxY - minY + 1 > kMagneticMaxWindow) {
        minY = qMax(0, midY - kMagneticMaxWindow / 2);
        maxY = qMin(size.height() - 1, midY + kMagneticMaxWindow / 2);
    }
    if (maxX < minX || maxY < minY) {
        out.push_back(target);
        return out;
    }

    const int W = maxX - minX + 1;
    const int H = maxY - minY + 1;
    auto idx = [&](int x, int y) { return (y - minY) * W + (x - minX); };

    const int sx = qBound(minX, static_cast<int>(std::lround(start.x())), maxX);
    const int sy = qBound(minY, static_cast<int>(std::lround(start.y())), maxY);
    const int tx = qBound(minX, static_cast<int>(std::lround(target.x())), maxX);
    const int ty = qBound(minY, static_cast<int>(std::lround(target.y())), maxY);
    const int startIdx = idx(sx, sy);
    const int targetIdx = idx(tx, ty);

    constexpr float kInf = std::numeric_limits<float>::infinity();
    std::vector<float> dist(static_cast<std::size_t>(W) * H, kInf);
    std::vector<int> prev(static_cast<std::size_t>(W) * H, -1);
    using QN = std::pair<float, int>; // (distance, node)
    std::priority_queue<QN, std::vector<QN>, std::greater<QN>> pq;
    dist[startIdx] = 0.0f;
    pq.push({0.0f, startIdx});

    static const int kDx[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
    static const int kDy[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
    static const float kDc[8] = { 1, 1, 1, 1, 1.41421356f, 1.41421356f, 1.41421356f, 1.41421356f };

    while (!pq.empty()) {
        const auto [d, u] = pq.top();
        pq.pop();
        if (d > dist[u])
            continue;
        if (u == targetIdx)
            break;
        const int ux = minX + u % W;
        const int uy = minY + u / W;
        for (int k = 0; k < 8; ++k) {
            const int vx = ux + kDx[k];
            const int vy = uy + kDy[k];
            if (vx < minX || vx > maxX || vy < minY || vy > maxY)
                continue;
            const int v = idx(vx, vy);
            // Prefer strong edges: entering a high-edge pixel is cheap.
            const float cost = (255.0f - edges[v]) + 0.5f;
            const float nd = d + cost * kDc[k];
            if (nd < dist[v]) {
                dist[v] = nd;
                prev[v] = u;
                pq.push({nd, v});
            }
        }
    }

    if (prev[targetIdx] == -1 && targetIdx != startIdx) {
        out.push_back(target); // unreachable inside window: straight jump
        return out;
    }
    std::vector<QPointF> rev;
    for (int u = targetIdx; u != -1; u = prev[u]) {
        rev.push_back(QPointF(minX + u % W, minY + u / W));
        if (u == startIdx)
            break;
    }
    std::reverse(rev.begin(), rev.end());
    out.insert(out.end(), rev.begin() + 1, rev.end()); // skip duplicated start
    return out;
}

void LassoTool::ensureEdgeMap(const ToolContext& ctx)
{
    if (!ctx.document)
        return;
    const quint64 rev = ctx.document->revision();
    const QSize size(ctx.document->width(), ctx.document->height());
    if (rev == m_edgeRevision && size == m_edgeSize && !m_edges.empty())
        return;
    m_edges.clear();
    m_edgeRevision = rev;
    m_edgeSize = size;
    if (size.isEmpty())
        return;
    QImage flat(size, QImage::Format_ARGB32);
    flat.fill(Qt::black);
    {
        QPainter p(&flat);
        RenderOptions options;
        options.drawCheckerboard = false;
        renderDocument(*ctx.document, &p, QTransform(), options);
    }
    m_edges = computeEdgeMap(flat);
}

void LassoTool::appendMagneticTo(const QPointF& docPos, const ToolContext& ctx)
{
    if (m_edges.empty() || !ctx.document)
        return;
    const QSize size(ctx.document->width(), ctx.document->height());
    const QPointF snapped = snapToEdge(m_edges, size, docPos, m_magneticRadius);
    if (QLineF(m_lastSnapped, snapped).length() < kMagneticMinStepPx)
        return;
    const std::vector<QPointF> path = magneticPath(m_edges, size, m_lastSnapped, snapped, m_magneticRadius);
    for (std::size_t i = 1; i < path.size(); ++i) // skip duplicated start
        m_points << path[i];
    m_lastSnapped = snapped;
}

// ===================== Event handling =====================

void LassoTool::mousePress(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    if (!ctx.document)
        return;
    if (event && event->button() != Qt::LeftButton)
        return;
    m_currentDoc = docPos;
    m_hoverValid = true;

    QPointF p = docPos;
    if (m_magnetic) {
        ensureEdgeMap(ctx);
        if (!m_edges.empty())
            p = snapToEdge(m_edges, QSize(ctx.document->width(), ctx.document->height()),
                           docPos, m_magneticRadius);
    }

    if (!m_polygonal) {
        // Freehand: drag accumulates vertices; release commits.
        m_points.clear();
        m_points << p;
        m_lastSnapped = p;
        m_dragging = true;
        if (ctx.requestUpdate) ctx.requestUpdate();
        event->accept();
        return;
    }

    // Polygonal: click adds vertex; click near first closes.
    // Testa a posição REAL do clique, não a depois-de-snapped: no modo
    // magnético o snap pode afastar p do primeiro vértice e o fecho falhava.
    // Fecha também a ≤12 px de dispositivo (a 25% de zoom os 8 px de
    // documento eram um alvo de 2 px no ecrã).
    const bool nearFirstDevice = !m_points.isEmpty()
        && QLineF(ctx.docToDevice.map(m_points.first()),
                  ctx.docToDevice.map(docPos)).length() <= 12.0;
    if (!m_points.isEmpty()
        && ((m_points.first() - docPos).manhattanLength() < kCloseRadiusPx || nearFirstDevice)) {
        commit(event ? event->modifiers() : Qt::NoModifier, ctx);
        event->accept();
        return;
    }
    // Magnetic polygonal: follow the edge between the last vertex and this click.
    if (m_magnetic && !m_edges.empty() && !m_points.isEmpty()) {
        const QSize size(ctx.document->width(), ctx.document->height());
        const std::vector<QPointF> path = magneticPath(m_edges, size, m_lastSnapped, p, m_magneticRadius);
        for (std::size_t i = 1; i < path.size(); ++i)
            m_points << path[i];
    }
    // magneticPath já termina no alvo; não duplicar o vértice consecutivo.
    if (m_points.isEmpty() || m_points.last() != p)
        m_points << p;
    m_lastSnapped = p;
    m_previewValid = false; // prévia em cache refere-se ao vértice anterior
    if (ctx.requestUpdate) ctx.requestUpdate();
    event->accept();
}

void LassoTool::mouseMove(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(event);
    m_currentDoc = docPos;
    m_hoverValid = true;
    bool clearPreview = true; // só recalcular/limpar quando o conteúdo muda
    if (m_magnetic) {
        ensureEdgeMap(ctx);
        if (!m_edges.empty() && ctx.document) {
            const QSize size(ctx.document->width(), ctx.document->height());
            if (!m_polygonal && m_dragging) {
                appendMagneticTo(docPos, ctx); // freehand drag follows edges
            } else if (m_polygonal && !m_points.isEmpty()) {
                // hover preview: path from last vertex to the snapped cursor.
                // Cache: recomputar Dijkstra a cada mouse-move tornava o laço
                // magnético lento; só recomputa quando o alvo snapped muda.
                const QPointF snapped = snapToEdge(m_edges, size, docPos, m_magneticRadius);
                const bool upToDate = m_previewValid
                    && snapped == m_previewTarget
                    && m_lastSnapped == m_previewFrom
                    && m_magneticRadius == m_previewRadius;
                if (!upToDate) {
                    const std::vector<QPointF> path =
                        magneticPath(m_edges, size, m_lastSnapped, snapped, m_magneticRadius);
                    QPolygonF fresh;
                    for (const QPointF& q : path)
                        fresh << q;
                    m_previewPath.swap(fresh);
                    m_previewTarget = snapped;
                    m_previewFrom = m_lastSnapped;
                    m_previewRadius = m_magneticRadius;
                    m_previewValid = true;
                }
                clearPreview = false;
            }
        }
    } else if (!m_polygonal && m_dragging) {
        m_points << docPos;
    }
    if (clearPreview) {
        m_previewPath.clear();
        m_previewValid = false;
    }
    if (ctx.requestUpdate) ctx.requestUpdate();
}

void LassoTool::mouseRelease(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(docPos);
    if (m_polygonal)
        return; // waits for Enter / click-near-first / double-click
    if (!m_dragging)
        return;
    m_dragging = false;
    m_previewPath.clear();
    m_previewValid = false;
    commit(event ? event->modifiers() : Qt::NoModifier, ctx);
}

void LassoTool::mouseDoubleClick(QMouseEvent* event, const QPointF& docPos, const ToolContext& ctx)
{
    Q_UNUSED(docPos);
    if (!m_polygonal)
        return; // não sequestrar duplo-clique nos modos livre/magnético
    if (event && event->button() != Qt::LeftButton)
        return;
    // Fechar o polígono com duplo-clique. O primeiro clique do duplo-clique
    // pode já ter fechado (click-near-first) ou adicionado um vértice.
    if (m_points.isEmpty()) {
        if (event) event->accept(); // aceitar evita fallback (ex.: edição de texto)
        return;
    }
    commit(event ? event->modifiers() : Qt::NoModifier, ctx);
    if (event) event->accept();
}

void LassoTool::keyPress(QKeyEvent* event, const ToolContext& ctx)
{
    if (!event) return;
    if (event->key() == Qt::Key_Escape) {
        cancel(ctx);
        event->accept();
        return;
    }
    if (m_polygonal && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
        commit(event->modifiers(), ctx);
        event->accept();
        return;
    }
    if ((event->key() == Qt::Key_Backspace || event->key() == Qt::Key_Delete)
        && !m_points.isEmpty()) {
        // Desfaz o último vértice (como Tesoura/Caneta), sem fechar.
        m_points.removeLast();
        m_previewValid = false;
        m_previewPath.clear();
        if (ctx.requestUpdate) ctx.requestUpdate();
        event->accept();
    }
}

void LassoTool::commit(Qt::KeyboardModifiers mods, const ToolContext& ctx)
{
    if (!ctx.document)
        return;
    const bool adding = mods.testFlag(Qt::ShiftModifier) || m_combineMode == 1 || m_combineMode == 3;
    const bool subtracting = mods.testFlag(Qt::AltModifier) || m_combineMode == 2 || m_combineMode == 3;

    // Build closed polygon. Need at least 3 vertices + non-trivial area.
    QPolygonF polygon = m_points;
    if (polygon.size() < 3) { m_points.clear(); m_dragging=false; if (ctx.requestUpdate) ctx.requestUpdate(); return; }
    // Close ring if not already.
    if (polygon.first() != polygon.last())
        polygon << polygon.first();

    const int docW = ctx.document->width();
    const int docH = ctx.document->height();
    const QSize docSize(docW, docH);
    if (docW < 1 || docH < 1) { m_points.clear(); return; }

    // Convert QPolygonF -> vector<QPointF> (drop duplicated closing point;
    // SelectionEngine::polygon closes itself).
    std::vector<QPointF> pts;
    pts.reserve(static_cast<std::size_t>(polygon.size()));
    for (const QPointF& p : polygon)
        pts.push_back(p);
    if (!pts.empty() && pts.front() == pts.back())
        pts.pop_back();
    if (pts.size() < 3) { m_points.clear(); if (ctx.requestUpdate) ctx.requestUpdate(); return; }

    QImage incomingDoc = SelectionEngine::polygon(pts, QRect(0, 0, docW, docH), /*antiAlias=*/true);
    if (!incomingDoc.isNull())
        incomingDoc = incomingDoc.convertToFormat(QImage::Format_Alpha8);
    if (!incomingDoc.isNull() && incomingDoc.size() != docSize)
        incomingDoc = QImage(); // safety
    if (!incomingDoc.isNull() && m_feather > 0)
        incomingDoc = SelectionEngine::feather(incomingDoc, static_cast<float>(m_feather));

    if (incomingDoc.isNull()) { m_points.clear(); if (ctx.requestUpdate) ctx.requestUpdate(); return; }

    if (adding || subtracting) {
        const QImage current = ctx.document->pixelSelection();
        QImage currentDoc;
        if (!current.isNull()) {
            if (ctx.document->pixelSelectionSpace() == SelectionSpace::Document) {
                currentDoc = current;
            } else {
                Layer* layer = ctx.selectedLayerId.isNull() ? nullptr : ctx.document->findLayer(ctx.selectedLayerId);
                if (layer && layer->type() == LayerType::Image) {
                    currentDoc = SelectionOperations::maskInDocumentSpace(
                        *ctx.document, *static_cast<ImageLayer*>(layer), current, SelectionSpace::Layer);
                }
            }
        }
        QImage combined;
        if (current.isNull()) {
            combined = incomingDoc;
        } else if (!currentDoc.isNull() && currentDoc.size() == docSize) {
            if (adding && subtracting) {
                combined = SelectionEngine::combine(currentDoc, incomingDoc, QRect(0, 0, docW, docH), SelectionMode::Intersect);
            } else if (subtracting) {
                combined = ImageProcessing::combineSelections(currentDoc, incomingDoc, true);
            } else {
                combined = ImageProcessing::combineSelections(currentDoc, incomingDoc, false);
            }
        } else {
            combined = incomingDoc; // can't map current; replace
        }
        executeSetPixelSelection(*ctx.document, ctx.history, combined,
                                 QStringLiteral("selection.lasso"), SelectionSpace::Document);
    } else {
        executeSetPixelSelection(*ctx.document, ctx.history, incomingDoc,
                                 QStringLiteral("selection.lasso"), SelectionSpace::Document);
    }

    m_points.clear();
    m_dragging = false;
    m_previewPath.clear();
    if (ctx.requestStatusMessage) {
        ctx.requestStatusMessage(
            ctx.i18n ? ctx.i18n->t("editor", "canvas.status.marqueeDone")
                     : QStringLiteral("Selection created."));
    }
    if (ctx.requestUpdate) ctx.requestUpdate();
}

void LassoTool::mouseLeave(const ToolContext& ctx)
{
    m_hoverValid = false;
    m_previewPath.clear();
    m_previewValid = false;
    if (ctx.requestUpdate)
        ctx.requestUpdate();
}

void LassoTool::cancel(const ToolContext& ctx)
{
    m_points.clear();
    m_previewPath.clear();
    m_dragging = false;
    m_hoverValid = false;
    m_previewValid = false;
    if (ctx.requestUpdate) ctx.requestUpdate();
}

void LassoTool::deactivate(const ToolContext& ctx)
{
    // Trocar de ferramenta no meio do lasso: o estado (m_dragging/m_points)
    // não pode sobreviver — senão ao voltar a ferramenta o mouseMove
    // continuava a appendar vértices sem botão premido.
    cancel(ctx);
}

void LassoTool::drawOverlay(QPainter* painter, const ToolContext& ctx)
{
    if (m_points.isEmpty() || !painter) return;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    // transform doc->device
    QTransform toDevice = ctx.docToDevice;
    painter->setPen(QPen(QColor(255,255,255,220), 1.0, Qt::SolidLine));
    painter->setBrush(Qt::NoBrush);
    QPolygonF devicePoly;
    for (const QPointF& p : m_points) devicePoly << toDevice.map(p);
    painter->drawPolyline(devicePoly);
    // magnetic hover preview (polygonal): edge-following path to cursor
    if (!m_previewPath.isEmpty()) {
        QPolygonF devPreview;
        for (const QPointF& p : m_previewPath) devPreview << toDevice.map(p);
        painter->setPen(QPen(QColor(255, 220, 0, 220), 1.0, Qt::DashLine));
        painter->drawPolyline(devPreview);
    }
    if (m_hoverValid) {
        const QPointF hover = toDevice.map(m_currentDoc);
        if (!m_points.isEmpty()) painter->drawLine(devicePoly.last(), hover);  // rubber band
        // inner contrast
        painter->setPen(QPen(QColor(0,0,0,120),1.0,Qt::DotLine));
        painter->drawPolyline(devicePoly);
    }
    // mark first point + close proximity (12 px de DISPOSITIVO: a 25% de zoom
    // os 8 px de documento equivaliam a 2 px no ecrã e o fecho era invisível)
    if (m_polygonal && !m_points.isEmpty()) {
        const QPointF firstDev = toDevice.map(m_points.first());
        const bool nearClose = m_hoverValid
            && QLineF(firstDev, toDevice.map(m_currentDoc)).length() <= 12.0
            && m_points.size() >= 3;
        if (nearClose) {
            painter->setPen(QPen(QColor(255,255,255,230),1.5));
            painter->setBrush(QColor(60, 235, 120, 220));
            painter->drawEllipse(firstDev, 6.5, 6.5);
        } else {
            painter->setPen(QPen(QColor(255,255,255,200),1.0));
            painter->setBrush(Qt::NoBrush);
            painter->drawEllipse(firstDev, 3.0, 3.0);
        }
    }
    painter->restore();
}

} // namespace cc
