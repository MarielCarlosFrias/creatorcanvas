#include "canvasview.h"

#include "aibackgrounddialog.h"
#include "core/image/BackgroundRemover.h"
#include "core/image/ImageProcessing.h"
#include "core/history/DocumentCommands.h"
#include "core/geometry/LayerTransform.h"
#include "core/selection/SelectionEngine.h"
#include "core/selection/SelectionOperations.h"
#include "core/commands/SelectionCommands.h"
#include "core/history/CommandStack.h"
#include "canvascontextmenu.h"
#include "inlinetexteditor.h"
#include "rendering/CanvasRenderer.h"
#include "tools/SelectTool.h"
#include "tools/MarqueeTool.h"
#include "tools/LassoTool.h"
#include "tools/PaintExtras.h"
#include "tools/HealingTool.h"
#include "tools/CropTool.h"
#include "tools/ScissorsTool.h"
#include "tools/PaintTool.h"
#include "tools/RasterTools.h"
#include "tools/PenTool.h"
#include "tools/VectorNodeTool.h"
#include "tools/QuickSelectTool.h"
#include "tools/ViewTools.h"
#include "tools/EffectBrushTools.h"
#include "tools/FrameTool.h"
#include "designtokens.h"
#include <QTimer>
#include <QThread>

#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLineF>
#include <QApplication>
#include <QDateTime>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QTabletEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPen>
#include <QPolygonF>
#include <QUrl>
#include <QWheelEvent>

#include "localization/i18nservice.h"

#include <algorithm>
#include <cmath>

namespace cc {
namespace {

QImage composeAlphaMask(const QImage& existing, const QImage& operation)
{
    const QImage op = operation.convertToFormat(QImage::Format_Alpha8);
    if (existing.isNull() || existing.size() != op.size())
        return op;
    QImage result = existing.convertToFormat(QImage::Format_Alpha8);
    for (int y = 0; y < result.height(); ++y) {
        uchar* dst = result.scanLine(y);
        const uchar* src = op.constScanLine(y);
        for (int x = 0; x < result.width(); ++x)
            dst[x] = static_cast<uchar>((int(dst[x]) * int(src[x])) / 255);
    }
    return result;
}

QImage alphaMaskFromImage(const QImage& image)
{
    if (image.isNull())
        return {};
    const QImage rgba = image.convertToFormat(QImage::Format_RGBA8888);
    QImage mask(rgba.size(), QImage::Format_Alpha8);
    for (int y = 0; y < rgba.height(); ++y) {
        const uchar* src = rgba.constScanLine(y);
        uchar* dst = mask.scanLine(y);
        for (int x = 0; x < rgba.width(); ++x)
            dst[x] = src[x * 4 + 3];
    }
    return mask;
}

} // namespace

CanvasView::CanvasView(QWidget* parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAcceptDrops(true);

    m_transform = new CanvasTransform(this);
    m_transform->setViewportSize(size());
    connect(m_transform, &CanvasTransform::zoomChanged,
            this, &CanvasView::zoomChanged);

    m_selectTool = std::make_unique<SelectTool>();
    m_cropTool = std::make_unique<CropTool>();
    m_scissorsTool = std::make_unique<ScissorsTool>();
    m_paintTool = std::make_unique<PaintTool>();
    m_wandTool = std::make_unique<MagicWandTool>();
    m_typeMaskTool = std::make_unique<TypeMaskTool>();
    m_frameTool = std::make_unique<FrameTool>();
    m_cloneTool = std::make_unique<CloneStampTool>();
    m_floodTool = std::make_unique<FloodFillTool>();
    m_marqueeTool = std::make_unique<MarqueeTool>();
    m_lassoTool = std::make_unique<LassoTool>();
    m_gradientTool = std::make_unique<GradientTool>();
    m_retouchTool = std::make_unique<RetouchTool>();
    m_healingTool = std::make_unique<HealingTool>();
    m_penTool = std::make_unique<PenTool>();
    m_vectorNodeTool = std::make_unique<VectorNodeTool>();
    m_quickSelectTool = std::make_unique<QuickSelectTool>();
    m_handTool = std::make_unique<HandTool>();
    m_zoomTool = std::make_unique<ZoomTool>();
    m_historyBrushTool = std::make_unique<HistoryBrushTool>();
    m_liquifyTool = std::make_unique<LiquifyTool>();
    m_activeTool = m_selectTool.get();

    // Animação das "marching ants": só corre enquanto há seleção ativa.
    m_antsTimer = new QTimer(this);
    m_antsTimer->setInterval(160);
    connect(m_antsTimer, &QTimer::timeout, this, [this] {
        m_antsPhase ^= 1;
        update();
    });

    m_nudgeTimer = new QTimer(this);
    m_nudgeTimer->setSingleShot(true);
    m_nudgeTimer->setInterval(800);
    connect(m_nudgeTimer, &QTimer::timeout, this, [this] { flushPendingNudge(); });

    m_inlineTextEditor = new InlineTextEditor(this);
    connect(m_inlineTextEditor, &InlineTextEditor::textCommitted, this,
            [this](const LayerId& id, const QString& oldContent, const QString& newContent) {
                if (m_document) {
                    m_document->setLayerTextContent(id, newContent);
                }
                emit textCommitted(id, oldContent, newContent);
            });
}

ToolContext CanvasView::makeToolContext() const
{
    ToolContext ctx;
    ctx.document = m_document.data();
    ctx.history = m_history;
    ctx.snapEngine = const_cast<SnapEngine*>(&m_snapEngine);
    ctx.i18n = m_i18n;
    ctx.view = const_cast<CanvasView*>(this);
    ctx.zoom = m_transform->zoom();
    ctx.panOffset = m_transform->panOffset();
    ctx.docToDevice = docToDevice();
    ctx.deviceToDoc = deviceToDoc();
    ctx.showGrid = m_showGrid;
    ctx.snapToGrid = m_snapToGrid;
    ctx.gridSpacing = m_gridSpacing;
    ctx.paintIntoMask = m_paintIntoMask;
    ctx.eventPressure = m_tabletPressure;
    ctx.brushTipCursor = m_brushTipCursor;
    ctx.paintIntoChannel = m_paintChannel;
    ctx.safeZoneMode = m_safeZoneMode;
    ctx.selectedLayerId = m_selectedId;
    ctx.selectedLayerIds = m_multiSelection;
    ctx.requestUpdate = [this] { const_cast<CanvasView*>(this)->update(); };
    ctx.requestStatusMessage = [this](const QString& msg) {
        emit const_cast<CanvasView*>(this)->statusMessageRequested(msg);
    };
    ctx.selectLayer = [this](const LayerId& id) {
        const_cast<CanvasView*>(this)->selectLayer(id);
    };
    ctx.switchTool = [this](CanvasTool t) {
        const_cast<CanvasView*>(this)->setTool(t);
    };
    ctx.requestFrameFill = [this](const LayerId& frameId) {
        emit const_cast<CanvasView*>(this)->frameFillRequested(frameId);
    };
    ctx.requestTypeMask = [this](const QPointF& docPos) {
        emit const_cast<CanvasView*>(this)->typeMaskRequested(docPos);
    };
    ctx.panByWidget = [this](const QPointF& delta) {
        const_cast<CanvasView*>(this)->panByWidget(delta);
    };
    ctx.zoomAtWidget = [this](const QPointF& pos, qreal factor) {
        const_cast<CanvasView*>(this)->zoomAtWidget(pos, factor);
    };
    ctx.zoomToDocRect = [this](const QRectF& rect) {
        const_cast<CanvasView*>(this)->zoomToDocRect(rect);
    };
    ctx.setLayerPreview = [this](const LayerId& id, const QImage& img) {
        const_cast<CanvasView*>(this)->setImagePreview(id, img);
    };
    ctx.clearLayerPreview = [this]() {
        const_cast<CanvasView*>(this)->clearImagePreview();
    };
    return ctx;
}

CanvasView::~CanvasView()
{
    if (m_quickAiCancelFlag) {
        m_quickAiCancelFlag->store(true);
    }
    if (m_quickAiThread && m_quickAiThread->isRunning()) {
        m_quickAiThread->wait(1000);
    }
}

void CanvasView::setDocument(Document* document)
{
    if (m_document == document)
        return;
    m_pendingNudgeOld.clear();
    if (m_nudgeTimer) m_nudgeTimer->stop();
    hideTextEdit();
    m_document = document;
    m_selectedId = LayerId();
    m_transform->setViewportSize(size());
    if (m_document)
        m_transform->setDocumentSize(QSize(m_document->width(), m_document->height()));
    m_transform->resetForDocument();
    update();
}

void CanvasView::refreshDocumentGeometry()
{
    if (m_document)
        m_transform->setDocumentSize(QSize(m_document->width(), m_document->height()));
    update();
}

void CanvasView::setI18n(I18nService* i18n)
{
    m_i18n = i18n;
}

void CanvasView::setHistory(CommandStack* history)
{
    m_history = history;
}

void CanvasView::clearSelection()
{
    if (m_inlineTextEditor && m_inlineTextEditor->isEditing())
        commitTextEdit();
    selectLayer(LayerId());
}

void CanvasView::pruneSelection()
{
    if (!m_document)
        return;
    bool changed = false;
    if (!m_selectedId.isNull() && !m_document->findLayer(m_selectedId)) {
        m_selectedId = LayerId();
        changed = true;
    }
    for (int i = m_multiSelection.size() - 1; i >= 0; --i) {
        if (!m_document->findLayer(m_multiSelection.at(i))) {
            m_multiSelection.removeAt(i);
            changed = true;
        }
    }
    if (changed)
        update();
}

void CanvasView::setPaintChannel(PaintChannel channel)
{
    if (m_paintChannel == channel) return;
    m_paintChannel = channel;
    update();
}

void CanvasView::setPaintIntoMask(bool enabled)
{
    if (m_paintIntoMask == enabled) return;
    m_paintIntoMask = enabled;
    update();
}

void CanvasView::setMaskView(bool enabled)
{
    setChannelView(enabled ? ChannelView::Mask : ChannelView::Composite);
}

void CanvasView::setChannelView(ChannelView view)
{
    if (m_channelView == view) return;
    m_channelView = view;
    update();
}

int channelVisibilityBit(ChannelView channel)
{
    switch (channel) {
    case ChannelView::Red:   return 1;
    case ChannelView::Green: return 2;
    case ChannelView::Blue:  return 4;
    case ChannelView::Alpha: return 8;
    default: return 0;
    }
}

void CanvasView::setChannelVisible(ChannelView channel, bool visible)
{
    const int bit = channelVisibilityBit(channel);
    if (bit == 0) return;
    const int updated = visible ? (m_channelVisibility | bit) : (m_channelVisibility & ~bit);
    if (m_channelVisibility == updated) return;
    m_channelVisibility = updated;
    update();
}

bool CanvasView::isChannelVisible(ChannelView channel) const
{
    const int bit = channelVisibilityBit(channel);
    if (bit == 0) return true;
    return (m_channelVisibility & bit) != 0;
}

void CanvasView::setChannelOpacity(int percent)
{
    const int clamped = qBound(0, percent, 100);
    if (m_channelOpacity == clamped) return;
    m_channelOpacity = clamped;
    update();
}

void CanvasView::setChannelVisibilityMask(int mask)
{
    const int clamped = mask & 15;
    if (m_channelVisibility == clamped) return;
    m_channelVisibility = clamped;
    update();
}

void CanvasView::setSelectedLayer(const LayerId& id)
{
    selectLayer(id);
}

void CanvasView::beginTextEdit(const LayerId& id)
{
    if (!m_document || !m_inlineTextEditor)
        return;
    Layer* layer = m_document->findLayer(id);
    if (!layer || layer->type() != LayerType::Text)
        return;

    selectLayer(id);

    const HandleSet set = handlePositions(*layer);
    if (!set.valid)
        return;
    const QRectF screenRect = QRectF(set.points[0], set.points[2])
                                  .normalized()
                                  .united(QRectF(set.points[3], set.points[1])
                                              .normalized());

    m_inlineTextEditor->startEdit(id, *static_cast<TextLayer*>(layer), screenRect, m_transform->zoom());
}

void CanvasView::commitTextEdit()
{
    if (m_inlineTextEditor)
        m_inlineTextEditor->commit();
}

void CanvasView::hideTextEdit()
{
    if (m_inlineTextEditor)
        m_inlineTextEditor->cancel();
}

void CanvasView::centerOn(const QPointF& documentPos)
{
    m_transform->centerOn(documentPos);
    update();
}


void CanvasView::selectLayer(const LayerId& id)
{
    if (m_inlineTextEditor && m_inlineTextEditor->isEditing() && id != m_inlineTextEditor->editingLayerId())
        commitTextEdit();
    const bool hadMulti = !m_multiSelection.isEmpty();
    m_multiSelection.clear();
    if (m_selectedId == id && !hadMulti)
        return;
    m_selectedId = id;

    if (m_tool == CanvasTool::Crop && m_cropTool) {
        m_cropTool->initCropRect(makeToolContext());
    }

    emit selectionChanged(m_selectedId);
    update();
}

QList<LayerId> CanvasView::selectedLayers() const
{
    if (m_multiSelection.isEmpty() && !m_selectedId.isNull())
        return {m_selectedId};
    return m_multiSelection;
}

void CanvasView::addToSelection(const LayerId& id)
{
    if (id.isNull()) return;
    if (m_multiSelection.isEmpty() && !m_selectedId.isNull())
        m_multiSelection.append(m_selectedId);
    if (!m_multiSelection.contains(id))
        m_multiSelection.append(id);
    m_selectedId = id;
    emit selectionChanged(m_selectedId);
    emit multiSelectionChanged(m_multiSelection);
    update();
}

void CanvasView::removeFromSelection(const LayerId& id)
{
    m_multiSelection.removeAll(id);
    if (m_selectedId == id) {
        m_selectedId = m_multiSelection.isEmpty() ? LayerId() : m_multiSelection.last();
        emit selectionChanged(m_selectedId);
    }
    if (m_multiSelection.size() <= 1)
        m_multiSelection.clear();
    emit multiSelectionChanged(m_multiSelection);
    update();
}

void CanvasView::setMultiSelection(const QList<LayerId>& ids)
{
    m_multiSelection = ids;
    if (!ids.isEmpty())
        m_selectedId = ids.last();
    else
        m_selectedId = LayerId();
    emit selectionChanged(m_selectedId);
    emit multiSelectionChanged(m_multiSelection);
    update();
}

namespace {
bool textContainsPoint(const TextLayer& text, const QPointF& localPoint)
{
    if (text.content.isEmpty())
        return false;
    const QRectF bounds = text.contentBounds();
    const int radius = 2;
    QImage probe(2 * radius + 3, 2 * radius + 3,
                 QImage::Format_ARGB32_Premultiplied);
    probe.fill(Qt::transparent);
    QPainter painter(&probe);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QFont font(text.fontFamily);
    font.setPointSizeF(text.sizePt > 0.0 ? text.sizePt : 1.0);
    font.setBold(text.bold);
    font.setItalic(text.italic);
    font.setUnderline(text.underline);
    if (text.letterSpacingPx != 0.0)
        font.setLetterSpacing(QFont::AbsoluteSpacing, text.letterSpacingPx);
    painter.setFont(font);
    painter.setPen(text.color);
    painter.translate(radius + 1 - localPoint.x(), radius + 1 - localPoint.y());
    const int flags = Qt::TextWordWrap
        | (text.align == TextAlignment::Center ? Qt::AlignHCenter
            : text.align == TextAlignment::Right ? Qt::AlignRight : Qt::AlignLeft);
    painter.drawText(bounds, flags, text.content);
    painter.end();
    return qAlpha(probe.pixel(radius + 1, radius + 1)) > 8;
}

bool hasLayerTransform(const Layer& layer)
{
    const auto& t = layer.transform;
    return t.position != QPointF(0, 0) || t.rotationDeg != 0.0
        || t.scaleX != 1.0 || t.scaleY != 1.0
        || t.shearX != 0.0 || t.shearY != 0.0;
}

// Coleta recursivamente as camadas folha (desce em grupos), mantendo a
// transformação acumulada. O modo containment implementa a convenção de
// editores: arrasto esquerda->direita exige inclusão total; direita->esquerda
// aceita interseção.
void collectRubberBandHits(const GroupLayer& group, const QRectF& docRect,
                           QList<Layer*>& result, bool containment,
                           const QTransform& parentToDoc = QTransform(),
                           bool isRoot = false)
{
    const QRectF groupBounds = group.contentBounds();
    const QTransform groupToDoc = (isRoot || !hasLayerTransform(group)) ? parentToDoc
        : group.transform.matrix(groupBounds) * parentToDoc;
    if (group.locked || group.locks.all)
        return;
    for (const auto& child : group.children) {
        Layer* layer = child.get();
        if (!layer->visible || layer->locked) continue;
        if (layer->type() == LayerType::Background) continue;
        if (layer->type() == LayerType::Group) {
            collectRubberBandHits(static_cast<const GroupLayer&>(*layer),
                                  docRect, result, containment, groupToDoc, false);
            continue;
        }
        const QRectF bounds = layer->contentBounds();
        if (bounds.isEmpty()) continue;
        const QRectF layerDocRect = (layer->transform.matrix(bounds)
            * groupToDoc).mapRect(bounds);
        const bool hit = containment ? docRect.contains(layerDocRect)
                                     : docRect.intersects(layerDocRect);
        if (hit)
            result.append(layer);
    }
}
} // namespace

QList<Layer*> CanvasView::hitTestRubberBand(const QRectF& docRect,
                                            bool containment) const
{
    QList<Layer*> result;
    if (!m_document) return result;
    collectRubberBandHits(*m_document->rootGroup(), docRect, result,
                          containment, QTransform(), true);
    return result;
}

void CanvasView::setShowGrid(bool show) { m_showGrid = show; update(); }
void CanvasView::setSnapToGrid(bool snap) { m_snapToGrid = snap; }
void CanvasView::setGridSpacing(int spacing) { m_gridSpacing = std::clamp(spacing, 10, 200); update(); }
void CanvasView::setSafeZoneMode(int mode) { m_safeZoneMode = std::clamp(mode, 0, 3); update(); }

void CanvasView::setShowRulers(bool on) { m_showRulers = on; update(); }

void CanvasView::setShowGuides(bool on) { m_showGuides = on; update(); }

double CanvasView::zoom() const
{
    return m_transform->zoom();
}

QPointF CanvasView::panOffset() const
{
    return m_transform->panOffset();
}

void CanvasView::zoomIn()
{
    m_transform->zoomIn();
    update();
}

void CanvasView::zoomOut()
{
    m_transform->zoomOut();
    update();
}

void CanvasView::zoomTo(double zoom)
{
    m_transform->zoomTo(zoom);
    update();
}

void CanvasView::fitToViewport()
{
    m_transform->fit();
    update();
}

QTransform CanvasView::docToDevice() const
{
    return m_transform->docToDevice();
}

QTransform CanvasView::deviceToDoc() const
{
    return m_transform->deviceToDoc();
}

QPointF CanvasView::visibleCenterDoc() const
{
    if (!m_document)
        return QPointF();
    const QPointF docCenter(m_document->width() / 2.0, m_document->height() / 2.0);
    if (size().isEmpty())
        return docCenter;
    QPointF c = deviceToDoc().map(
        QPointF(size().width() / 2.0, size().height() / 2.0));
    c.setX(qBound(0.0, c.x(), double(m_document->width())));
    c.setY(qBound(0.0, c.y(), double(m_document->height())));
    return c;
}

// Amostra o alfa efetivo (imagem * mascara alfa) nas coordenadas naturais
// da camada. Retorna true se o pixel for praticamente transparente — nesses
// pontos o clique deve ATRAVESSAR a imagem e acertar o que está por baixo.
bool CanvasView::imagePixelTransparent(const ImageLayer& image,
                                        const QPointF& local) const
{
    if (image.naturalWidth <= 0 || image.naturalHeight <= 0)
        return false;
    if (!m_document)
        return false;
    const QImage src = m_document->assets().decodedImage(image.assetId);
    if (src.isNull())
        return false; // sem bitmap: mantém o comportamento de retângulo

    // Limite contra as dimensões REAIS do bitmap decodificado, não contra
    // naturalWidth/naturalHeight salvos no projeto: um arquivo editado à mão
    // ou corrompido pode divergir, e indexar scanLine fora dos limites é OOB.
    const int maxX = src.width() - 1;
    const int maxY = src.height() - 1;
    if (maxX < 0 || maxY < 0)
        return false;
    const int ix = qBound(0, static_cast<int>(std::floor(
        local.x() * src.width() / image.naturalWidth)), maxX);
    const int iy = qBound(0, static_cast<int>(std::floor(
        local.y() * src.height() / image.naturalHeight)), maxY);

    // Fast-path 32bpp: leitura direta do pixel, sem conversão nem cópia.
    int alpha = 255;
    if (src.depth() == 32) {
        const QRgb* row = reinterpret_cast<const QRgb*>(src.constScanLine(iy));
        alpha = qAlpha(row[ix]);
    } else {
        alpha = qAlpha(src.pixelColor(ix, iy).rgba());
    }

    // Máscara alfa não-destrutiva também esconde o pixel
    if (!image.alphaMask.isNull()) {
        const QImage& mask = image.alphaMask;
        if (mask.valid(ix, iy)) {
            const int m = mask.format() == QImage::Format_Alpha8
                             ? mask.constScanLine(iy)[ix]
                             : qAlpha(mask.pixel(ix, iy));
            alpha = alpha * m / 255;
        }
    }

    // Limiar ~6%: abaixo disso consideramos "furado"
    return alpha < 16;
}

// Percorre os filhos de um grupo do TOPO para o FUNDO (o de cima ganha),
// DESCENDO dentro de subgrupos: formas dentro de grupos também recebem
// clique e menu de contexto. Grupos não interceptam cliques por si — só os
// filhos visíveis.
Layer* CanvasView::hitTestChildrenRecursive(const GroupLayer& group,
                                            const QPointF& docPos,
                                            bool includeLocked,
                                            const QTransform& parentToDoc,
                                            float parentOpacity) const
{
    const QRectF groupBounds = group.contentBounds();
    const bool isRoot = m_document && (&group == m_document->rootGroup());
    const QTransform groupToDoc = (isRoot || !hasLayerTransform(group)) ? parentToDoc
        : group.transform.matrix(groupBounds) * parentToDoc;
    if (!includeLocked && (group.locked || group.locks.all))
        return nullptr;
    const float groupOpacity = parentOpacity * group.opacity();
    if (groupOpacity <= 0.01f)
        return nullptr;
    for (auto it = group.children.rbegin(); it != group.children.rend(); ++it) {
        Layer* layer = it->get();
        if (!layer->visible)
            continue;
        if (!includeLocked && (layer->locked || layer->locks.all))
            continue;
        if (groupOpacity * layer->opacity() <= 0.01f)
            continue; // invisível de fato não captura cliques
        if (layer->type() == LayerType::Background)
            continue;
        if (layer->type() == LayerType::Group) {
            if (Layer* child = hitTestChildrenRecursive(
                    static_cast<const GroupLayer&>(*layer), docPos, includeLocked,
                    groupToDoc, groupOpacity))
                return child;
            continue; // clicou fora dos filhos: o grupo não captura
        }
        const QRectF bounds = layer->contentBounds();
        if (bounds.isEmpty())
            continue;
        const QTransform layerToDoc = layer->transform.matrix(bounds) * groupToDoc;
        const QPointF local = layerToDoc.inverted().map(docPos);
        if (!bounds.contains(local))
            continue;

        // Imagens são testadas POR PIXEL: clicar numa área transparente de
        // uma imagem (ex.: cantos do recorte da IA) seleciona a camada de
        // baixo, não a imagem inteira.
        if (layer->type() == LayerType::Image) {
            if (imagePixelTransparent(static_cast<const ImageLayer&>(*layer), local))
                continue;
        } else if (layer->type() == LayerType::Shape) {
            if (!shapeContainsPoint(static_cast<const ShapeLayer&>(*layer), local))
                continue;
        } else if (layer->type() == LayerType::Vector) {
            const auto& vector = static_cast<const VectorLayer&>(*layer);
            QPainterPath hitPath = vector.path;
            if (vector.strokeEnabled && vector.strokeWidth > 0.0) {
                QPainterPathStroker stroker;
                stroker.setWidth(vector.strokeWidth + 2.0);
                hitPath |= stroker.createStroke(vector.path);
            }
            if (hitPath.isEmpty() || !hitPath.contains(local))
                continue;
        } else if (layer->type() == LayerType::Text) {
            if (!textContainsPoint(static_cast<const TextLayer&>(*layer), local))
                continue;
        }
        return layer;
    }
    return nullptr;
}

Layer* CanvasView::hitTestLayer(const QPointF& docPos, bool includeLocked) const
{
    if (!m_document)
        return nullptr;
    return hitTestChildrenRecursive(*m_document->rootGroup(), docPos, includeLocked);
}

CanvasView::HandleSet CanvasView::handlePositions(const Layer& layer) const
{
    if (!m_document)
        return HandleSet();
    return CanvasGestureHandler::computeHandles(
        layer, layerToDocumentMatrix(*m_document, layer), docToDevice());
}

int CanvasView::handleAt(const QPointF& widgetPos) const
{
    if (m_selectedId.isNull() || !m_document)
        return -1;
    const Layer* layer = m_document->findLayer(m_selectedId);
    if (!layer)
        return -1;
    const HandleSet set = handlePositions(*layer);
    return CanvasGestureHandler::hitTestHandle(widgetPos, set);
}

void CanvasView::updateCursor(const QPointF& widgetPos)
{
    if (m_panning || m_gestureHandler.isInteracting())
        return;

    if (m_tool == CanvasTool::Crop && m_cropTool) {
        const int ch = m_cropTool->cropHandleAt(widgetPos, makeToolContext());
        setCursor(ch >= 0 ? (ch == 8 ? Qt::SizeAllCursor : CanvasGestureHandler::handleCursor(ch)) : Qt::CrossCursor);
        return;
    }

    // Alt temporário = conta-gotas (exceto onde Alt é gesto da ferramenta).
    if ((QGuiApplication::keyboardModifiers() & Qt::AltModifier)
        && m_tool != CanvasTool::Vector && m_tool != CanvasTool::VectorNodes
        && m_tool != CanvasTool::CloneStamp && m_tool != CanvasTool::Healing
        && m_tool != CanvasTool::Marquee && m_tool != CanvasTool::Lasso
        && m_tool != CanvasTool::MagicWand) {
        setCursor(Qt::CrossCursor);
        return;
    }

    if (m_tool == CanvasTool::Scissors || m_tool == CanvasTool::MagicWand
        || m_tool == CanvasTool::CloneStamp || m_tool == CanvasTool::Paint
        || m_tool == CanvasTool::FloodFill || m_tool == CanvasTool::Eyedropper
        || m_tool == CanvasTool::Lasso || m_tool == CanvasTool::Marquee
        || m_tool == CanvasTool::Gradient || m_tool == CanvasTool::Retouch
        || m_tool == CanvasTool::Healing || m_tool == CanvasTool::Vector
        || m_tool == CanvasTool::VectorNodes || m_tool == CanvasTool::QuickSelection
        || m_tool == CanvasTool::Zoom || m_tool == CanvasTool::HistoryBrush
        || m_tool == CanvasTool::Liquify || m_tool == CanvasTool::Frame) {
        setCursor(Qt::CrossCursor);
        return;
    }
    if (m_tool == CanvasTool::Hand) {
        setCursor(Qt::OpenHandCursor);
        return;
    }

    if (m_document && !m_selectedId.isNull()) {
        if (const Layer* layer = m_document->findLayer(m_selectedId)) {
            const HandleSet set = handlePositions(*layer);
            const auto locks = m_document->effectiveLocks(m_selectedId);
            const bool isLocked = (locks.position || locks.all);
            const Qt::CursorShape shape = CanvasGestureHandler::determineCursor(widgetPos, set, isLocked);
            if (shape != Qt::ArrowCursor) {
                setCursor(shape);
                return;
            }
        }
    }
    setCursor(Qt::ArrowCursor);
}

void CanvasView::paintEvent(QPaintEvent*)
{
    m_transform->fitIfNeeded();

    QPainter painter(this);
    const bool dark = palette().color(QPalette::Window).value() < 128;
    painter.fillRect(rect(), dark ? Design::DWindow() : Design::LWindow());

    if (!m_document)
        return;

    painter.save();
    painter.resetTransform();
    const QRectF canvasOnDevice = docToDevice().mapRect(
        QRectF(0, 0, m_document->width(), m_document->height()));

    // Sombra suave de prancheta cacheada POR TAMANHO do canvas (não por
    // posição): durante pan a sombra acompanha o canvas sem regenerar —
    // a chave antiga (tamanho do widget) deixava a sombra congelada na
    // posição inicial (mancha fantasma ao mover/zoom).
    {
        const QSize canvasDevSize = canvasOnDevice.size().toSize();
        const qreal dpr = devicePixelRatio();
        constexpr qreal kMargin = 16.0;
        if (m_shadowCache.isNull() || m_shadowCacheSize != canvasDevSize
            || m_shadowCacheDark != dark || !qFuzzyCompare(m_shadowCacheDpr, dpr)) {
            const QSize logicalSize(qMax(1, canvasDevSize.width() + 2 * int(kMargin)),
                                    qMax(1, canvasDevSize.height() + 2 * int(kMargin)));
            m_shadowCache = QPixmap(logicalSize * dpr);
            m_shadowCache.setDevicePixelRatio(dpr);
            m_shadowCache.fill(Qt::transparent);
            QPainter sp(&m_shadowCache);
            const QRectF base(QPointF(kMargin, kMargin), QSizeF(canvasDevSize));
            for (int spread = 16; spread >= 1; --spread) {
                const qreal factor = 1.0 - (static_cast<qreal>(spread) / 16.0);
                const int alpha = static_cast<int>(3 + factor * factor * (dark ? 36 : 22));
                const qreal yShift = spread > 3 ? 2.0 : 1.0;
                sp.fillRect(base.adjusted(-spread, -spread + yShift, spread, spread + yShift),
                            QColor(0, 0, 0, alpha));
            }
            sp.end();
            m_shadowCacheSize = canvasDevSize;
            m_shadowCacheDark = dark;
            m_shadowCacheDpr = dpr;
        }
        painter.drawPixmap(canvasOnDevice.topLeft() - QPointF(kMargin, kMargin),
                           m_shadowCache);
    }
    painter.restore();

    RenderOptions options;
    options.previewLayerId = m_previewLayerId;
    options.previewImage = m_previewImage;
    // Interativo também quando uma ferramenta tem prévia ativa (pincel,
    // gradiente, retoque): sem isso cada frame redesenha TODAS as camadas
    // em full-res e fotos pesadas travam com qualquer ferramenta.
    options.interactive = m_gestureHandler.isInteracting() || m_panning
                          || !m_previewLayerId.isNull();
    options.checkerLight = dark ? QColor(0x38, 0x3b, 0x44) : QColor(0xe5, 0xe9, 0xef);
    options.checkerDark = dark ? QColor(0x24, 0x26, 0x2c) : QColor(0xff, 0xff, 0xff);
    options.canvasBorder = dark ? Design::DBorder() : Design::LBorder();
    // View Mask: render ONLY the selected layer's mask channel (fully-visible
    // white when no mask), not the composited document.
    bool renderedMaskView = false;
    if (m_channelView == ChannelView::Rubylith && !m_selectedId.isNull()) {
        // Rubylith / quick-mask style overlay: render document + transparent
        // red where the selected layer mask CONCEALS (mask value v -> overlay
        // alpha 255-v; black mask=fully concealed=full red; white=no red).
        Layer* rubyLayer = m_document->findLayer(m_selectedId);
        renderDocument(*m_document, &painter, docToDevice(), options);
        if (rubyLayer && rubyLayer->type() == LayerType::Image) {
            auto* rubyImg = static_cast<ImageLayer*>(rubyLayer);
            QSize maskSize(qMax(1, rubyImg->naturalWidth), qMax(1, rubyImg->naturalHeight));
            const QImage pixels = m_document->assets().decodedImage(rubyImg->assetId);
            if (!pixels.isNull() && pixels.size().isValid())
                maskSize = pixels.size();
            QImage overlay(maskSize, QImage::Format_ARGB32);
            overlay.fill(Qt::transparent);
            if (!rubyImg->alphaMask.isNull()) {
                const QImage mask = rubyImg->alphaMask.convertToFormat(QImage::Format_Alpha8);
                if (mask.size() == maskSize) {
                    for (int y = 0; y < mask.height(); ++y) {
                        QRgb* dstLine = reinterpret_cast<QRgb*>(overlay.scanLine(y));
                        const uchar* srcLine = mask.constScanLine(y);
                        for (int x = 0; x < mask.width(); ++x) {
                            const int hide = 255 - srcLine[x];
                            dstLine[x] = qRgba(255, 0, 0, hide);
                        }
                    }
                } else {
                    overlay.fill(qRgba(255, 0, 0, 255)); // no matching mask = conceal-all overlay? no; full-visible
                    overlay.fill(Qt::transparent);      // no matching mask -> no restriction
                }
            }
            // no mask at all => overlay transparent (full-visible)
            painter.save();
            painter.resetTransform();
            const QTransform layerToDoc = layerToDocumentMatrix(*m_document, *rubyImg);
            painter.setTransform(docToDevice() * layerToDoc);
            painter.drawImage(QRectF(QPointF(0, 0), QSizeF(maskSize)), overlay,
                              QRectF(QPointF(0, 0), QSizeF(maskSize)));
            painter.restore();
        }
        renderedMaskView = true;
    }
    if (m_channelView == ChannelView::Mask && !m_selectedId.isNull()) {
        Layer* maskLayer = m_document->findLayer(m_selectedId);
        if (maskLayer && maskLayer->type() == LayerType::Image) {
            auto* maskImg = static_cast<ImageLayer*>(maskLayer);
            QSize maskSize(qMax(1, maskImg->naturalWidth), qMax(1, maskImg->naturalHeight));
            const QImage pixels = m_document->assets().decodedImage(maskImg->assetId);
            if (!pixels.isNull() && pixels.size().isValid())
                maskSize = pixels.size();
            QImage displayMask(maskSize, QImage::Format_ARGB32);
            displayMask.fill(Qt::white);
            if (!maskImg->alphaMask.isNull()) {
                const QImage mask = maskImg->alphaMask.convertToFormat(QImage::Format_Alpha8);
                if (mask.size() == maskSize) {
                    for (int y = 0; y < mask.height(); ++y) {
                        QRgb* dstLine = reinterpret_cast<QRgb*>(displayMask.scanLine(y));
                        const uchar* srcLine = mask.constScanLine(y);
                        for (int x = 0; x < mask.width(); ++x) {
                            const int v = srcLine[x];
                            dstLine[x] = qRgba(v, v, v, 255); // opaque gray, not alpha
                        }
                    }
                }
            }
            painter.save();
            painter.resetTransform();
            // draw mask in layer-local space scaled to bitmap pixels, under
            // the full layer->document->device transform.
            const QTransform layerToDoc = layerToDocumentMatrix(*m_document, *maskImg);
            painter.setTransform(docToDevice() * layerToDoc);
            painter.drawImage(QRectF(QPointF(0, 0), QSizeF(maskSize)), displayMask,
                              QRectF(QPointF(0, 0), QSizeF(maskSize)));
            painter.restore();
            renderedMaskView = true;
        }
    }
    if (!renderedMaskView) {
        const ChannelView channel = m_channelView;
        if (channel == ChannelView::Composite) {
            if (m_channelVisibility == 15) {
                renderDocument(*m_document, &painter, docToDevice(), options);
            } else {
                // Per-channel visibility: render + mask output channels.
                const QSize outSize = size();
                QImage offscreen(outSize, QImage::Format_ARGB32);
                offscreen.fill(Qt::transparent);
                RenderOptions filterOptions = options;
                filterOptions.drawCheckerboard = false;
                {
                    QPainter off(&offscreen);
                    renderDocument(*m_document, &off, docToDevice(), filterOptions);
                }
                const bool keepR = (m_channelVisibility & 1) != 0;
                const bool keepG = (m_channelVisibility & 2) != 0;
                const bool keepB = (m_channelVisibility & 4) != 0;
                const bool keepA = (m_channelVisibility & 8) != 0;
                const double opacityFactor = m_channelOpacity / 100.0;
                for (int y = 0; y < offscreen.height(); ++y) {
                    QRgb* line = reinterpret_cast<QRgb*>(offscreen.scanLine(y));
                    for (int x = 0; x < offscreen.width(); ++x) {
                        const QRgb px = line[x];
                        line[x] = qRgba(keepR ? qRound(qRed(px) * opacityFactor) : 0,
                                        keepG ? qRound(qGreen(px) * opacityFactor) : 0,
                                        keepB ? qRound(qBlue(px) * opacityFactor) : 0,
                                        keepA ? qAlpha(px) : 255);
                    }
                }
                painter.save();
                painter.resetTransform();
                painter.drawImage(0, 0, offscreen);
                painter.restore();
            }
        } else {
            // Render composited document to an offscreen canvas (no checker
            // underneath), then render the requested channel as opaque gray.
            const QRectF canvasRect(0, 0, m_document->width(), m_document->height());
            const QRectF canvasOnDevice = docToDevice().mapRect(canvasRect);
            const QSize outSize = size();
            QImage offscreen(outSize, QImage::Format_ARGB32);
            offscreen.fill(Qt::transparent);
            RenderOptions channelOptions = options;
            channelOptions.drawCheckerboard = false;
            {
                QPainter off(&offscreen);
                renderDocument(*m_document, &off, docToDevice(), channelOptions);
            }
            (void)canvasOnDevice;
            QImage display(outSize, QImage::Format_ARGB32);
            display.fill(Qt::transparent);
            for (int y = 0; y < offscreen.height(); ++y) {
                QRgb* dstLine = reinterpret_cast<QRgb*>(display.scanLine(y));
                const QRgb* srcLine = reinterpret_cast<const QRgb*>(offscreen.constScanLine(y));
                for (int x = 0; x < offscreen.width(); ++x) {
                    const QRgb px = srcLine[x];
                    int v = 0;
                    switch (channel) {
                    case ChannelView::Red:   v = qRed(px); break;
                    case ChannelView::Green: v = qGreen(px); break;
                    case ChannelView::Blue:  v = qBlue(px); break;
                    case ChannelView::Alpha: v = qAlpha(px); break;
                    default:                 v = qGray(px); break;
                    }
                    v = qRound(v * (m_channelOpacity / 100.0));
                    dstLine[x] = qRgba(v, v, v, 255);
                }
            }
            painter.save();
            painter.resetTransform();
            painter.drawImage(0, 0, display);
            painter.restore();
        }
    }

    // Mostra a seleção de pixels criada pela Varinha/Tesoura sem alterar a
    // camada original. A sobreposição vermelha permite confirmar a área antes
    // de aplicar uma máscara.
    const QImage& pixelSelection = m_document->pixelSelection();
    // A seleção ativa tem SEMPRE feedback visual (véu + formigas animadas),
    // mesmo sem camada de imagem selecionada ou com tamanho diferente do
    // bitmap — antes o contorno sumia nesses casos.
    if (!pixelSelection.isNull()) {
        if (m_antsTimer && !m_antsTimer->isActive())
            m_antsTimer->start();
    } else if (m_antsTimer && m_antsTimer->isActive()) {
        m_antsTimer->stop();
    }
    if (!pixelSelection.isNull()) {
        // A imagem do contorno (mesh preto/branco) é desenhada no espaço local da
        // camada e só depende da máscara de seleção e dimensões, NÃO da posição
        // ou revisão do documento (remover revision() evita reconstruir milhões
        // de pixels a cada evento de mouse move durante arraste/transform).
        const qint64 selectionKey =
            qint64(pixelSelection.cacheKey()) ^ (qint64(pixelSelection.width()) << 32)
            ^ (qint64(pixelSelection.height()) << 16) ^ qint64(qHash(m_selectedId))
            ^ qint64(m_antsPhase * 0x9e3779b9);
        if (m_selectionOverlay.isNull() || m_selectionOverlayKey != selectionKey) {
            m_selectionOverlay = QImage();   // obriga a reconstrução apenas se a seleção mudar
            m_selectionOverlayKey = selectionKey;
        }
        Layer* selectionLayer = m_selectedId.isNull() ? nullptr : m_document->findLayer(m_selectedId);
        bool drawn = false;
        if (selectionLayer && selectionLayer->type() == LayerType::Image) {
            auto* imageLayer = static_cast<ImageLayer*>(selectionLayer);
            const QImage source = m_document->assets().decodedImage(imageLayer->assetId);
            QImage mask = pixelSelection;
            if (!source.isNull() && mask.size() != source.size()) {
                // Seleção em Document-space (tamanho do canvas) numa camada
                // menor: converte para o espaço local da camada para o
                // contorno acompanhar o bitmap.
                mask = SelectionOperations::selectionMaskInLayerSpace(
                    *m_document, *imageLayer, pixelSelection, m_document->pixelSelectionSpace());
            }
            if (!mask.isNull() && !source.isNull() && mask.size() == source.size()
                && !SelectionEngine::boundingBox(mask).isEmpty()) {
                CanvasOverlayRenderer::drawPixelSelectionOutline(&painter, imageLayer,
                                                                 mask, source,
                                                                 docToDevice(),
                                                                 &m_selectionOverlay,
                                                                 m_antsPhase);
                drawn = true;
            }
        }
        if (!drawn) {
            // Sem camada de imagem selecionada (ou conversão impossível):
            // contorno direto no espaço do documento.
            CanvasOverlayRenderer::drawDocumentSelectionOutline(&painter, pixelSelection,
                                                                docToDevice(),
                                                                &m_selectionOverlay,
                                                                m_antsPhase);
        }
    }

    if (m_activeTool) {
        m_activeTool->drawOverlay(&painter, makeToolContext());
    }

    if (m_cropTool) {
        const QRectF current = m_cropTool->cropRect();
        if (!m_cropRectEmitted || current != m_lastCropRect) {
            m_cropRectEmitted = true;
            m_lastCropRect = current;
            emit cropRectChanged(current);
        }
    }

    // Lupa do conta-gotas: chip com a cor sob o cursor (ferramenta Eyedropper
    // ou Alt temporário nas ferramentas sem gesto Alt próprio).
    if (m_hoverValid && m_document) {
        const bool ownsAlt = m_tool == CanvasTool::Vector || m_tool == CanvasTool::VectorNodes
            || m_tool == CanvasTool::CloneStamp || m_tool == CanvasTool::Healing
            || m_tool == CanvasTool::Marquee || m_tool == CanvasTool::Lasso
            || m_tool == CanvasTool::MagicWand;
        const bool altTemp = (QGuiApplication::keyboardModifiers() & Qt::AltModifier) && !ownsAlt;
        if (m_tool == CanvasTool::Eyedropper || altTemp) {
            const QColor sampled = sampleColorAt(m_hoverDocPos);
            if (sampled.isValid()) {
                const QPointF dev = docToDevice().map(m_hoverDocPos);
                const QRectF chip(dev.x() + 14, dev.y() - 54, 76, 36);
                painter.save();
                painter.setRenderHint(QPainter::Antialiasing, true);
                painter.setPen(QPen(QColor(255, 255, 255, 220), 1.0));
                painter.setBrush(sampled);
                painter.drawRoundedRect(chip, 5, 5);
                const int lum = (sampled.red() * 299 + sampled.green() * 587 + sampled.blue() * 114) / 1000;
                painter.setPen(lum > 140 ? QColor(20, 20, 20) : QColor(245, 245, 245));
                QFont chipFont = painter.font();
                chipFont.setPointSize(9);
                chipFont.setBold(true);
                painter.setFont(chipFont);
                painter.drawText(chip, Qt::AlignCenter,
                                 QStringLiteral("#%1").arg(sampled.name().mid(1).toUpper()));
                painter.restore();
            }
        }
    }

    // Pins do amostrador de cor (número + cor amostrada + HEX).
    for (int i = 0; i < m_colorSamplers.size(); ++i) {
        const QPointF dev = docToDevice().map(m_colorSamplers[i]);
        const QColor sampled = sampleColorAt(m_colorSamplers[i]);
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(QPen(QColor(255, 255, 255, 230), 1.5));
        painter.setBrush(sampled.isValid() ? sampled : QColor(120, 120, 120));
        painter.drawEllipse(dev, 8, 8);
        const int lum = sampled.isValid()
            ? (sampled.red() * 299 + sampled.green() * 587 + sampled.blue() * 114) / 1000 : 128;
        painter.setPen(lum > 140 ? QColor(20, 20, 20) : QColor(245, 245, 245));
        QFont pinFont = painter.font();
        pinFont.setPointSize(8);
        pinFont.setBold(true);
        painter.setFont(pinFont);
        painter.drawText(QRectF(dev.x() - 8, dev.y() - 8, 16, 16), Qt::AlignCenter,
                         QString::number(i + 1));
        if (sampled.isValid()) {
            const QString hex = QStringLiteral("#%1").arg(sampled.name().mid(1).toUpper());
            const QRectF textRect(dev.x() + 11, dev.y() + 2,
                                  painter.fontMetrics().horizontalAdvance(hex) + 8, 15);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(0, 0, 0, 170));
            painter.drawRoundedRect(textRect, 3, 3);
            painter.setPen(QColor(245, 245, 245));
            painter.drawText(textRect, Qt::AlignCenter, hex);
        }
        painter.restore();
    }

    if (m_tool == CanvasTool::Select) {
        if (!m_selectedId.isNull()) {
            Layer* layer = m_document->findLayer(m_selectedId);
            if (layer) {
                const CanvasHandles set = handlePositions(*layer);
                const auto locks = m_document->effectiveLocks(m_selectedId);
                const bool isLocked = (locks.position || locks.all);
                CanvasOverlayRenderer::drawSelection(&painter, set, isLocked);

                // Leitura numérica ao vivo durante escala/rotação.
                const CanvasGestureType gesture = m_gestureHandler.gestureType();
                if (gesture == CanvasGestureType::Scale || gesture == CanvasGestureType::Rotate) {
                    QString label;
                    if (gesture == CanvasGestureType::Scale) {
                        const QRectF dr = layerToDocumentMatrix(*m_document, *layer)
                                              .mapRect(layer->contentBounds());
                        label = QStringLiteral("%1 × %2").arg(qRound(dr.width())).arg(qRound(dr.height()));
                    } else {
                        label = QStringLiteral("%1°").arg(qRound(layer->transform.rotationDeg));
                    }
                    QRectF bbox;
                    bool first = true;
                    for (int i = 0; i < 8; ++i) {
                        if (first) { bbox = QRectF(set.points[i], QSizeF(0, 0)); first = false; }
                        else bbox = bbox.united(QRectF(set.points[i], QSizeF(0, 0)));
                    }
                    if (!bbox.isEmpty()) {
                        QFont readFont = painter.font();
                        readFont.setPointSize(10);
                        readFont.setBold(true);
                        painter.save();
                        painter.setFont(readFont);
                        const QRectF textRect(0, 0,
                                              painter.fontMetrics().horizontalAdvance(label) + 12, 20);
                        const QPointF anchor(bbox.center().x() - textRect.width() / 2.0,
                                             bbox.top() - textRect.height() - 6);
                        const QRectF bg(anchor, textRect.size());
                        painter.setPen(Qt::NoPen);
                        painter.setBrush(QColor(0, 0, 0, 185));
                        painter.drawRoundedRect(bg, 4, 4);
                        painter.setPen(QColor(245, 245, 245));
                        painter.drawText(bg, Qt::AlignCenter, label);
                        painter.restore();
                    }
                }
            }
        }

        if (m_multiSelection.size() > 1) {
            QVector<CanvasHandles> multiHandles;
            multiHandles.reserve(m_multiSelection.size());
            for (const auto& lid : m_multiSelection) {
                if (lid == m_selectedId)
                    continue;
                Layer* layer = m_document->findLayer(lid);
                if (!layer)
                    continue;
                const CanvasHandles set = handlePositions(*layer);
                if (set.valid)
                    multiHandles.append(set);
            }
            CanvasOverlayRenderer::drawMultiSelection(&painter, multiHandles);
        }

        if (m_rubberBanding) {
            CanvasOverlayRenderer::drawRubberBand(&painter, m_rubberBandStart, m_rubberBandCurrent, docToDevice());
        }
    }

    if (m_showGrid) {
        CanvasOverlayRenderer::drawGrid(&painter, m_document->width(), m_document->height(), m_gridSpacing, docToDevice());
    } else if (m_transform->zoom() >= 8.0) {
        // Pixel Grid automático para precisão cirúrgica em zoom ultra-alto (estilo Figma / Photoshop)
        CanvasOverlayRenderer::drawPixelGrid(&painter, m_document->width(), m_document->height(), docToDevice(), dark);
    }

    if (m_safeZoneMode > 0) {
        CanvasOverlayRenderer::drawSafeZones(&painter, m_document->width(), m_document->height(), m_safeZoneMode, docToDevice());
    }

    // Fatias de exportação web: sempre visíveis quando existirem — é o que
    // dá sentido ao painel de fatias sem obrigar a adivinhar as coordenadas.
    if (!m_document->webSlices().empty()) {
        CanvasOverlayRenderer::drawWebSlices(&painter, m_document->webSlices(), docToDevice());
    }

    if (m_mockupPlacementActive) {
        CanvasOverlayRenderer::drawMockupPlacement(&painter, m_mockupCorners, docToDevice(), m_mockupPlacementLogo, m_mockupPlacementFreeShape);
    }

    CanvasOverlayRenderer::drawSnapGuides(&painter, m_document->width(), m_document->height(), m_activeGuides, m_transform->zoom(), docToDevice());

    if (m_showGuides && !m_document->guides().empty()) {
        CanvasOverlayRenderer::drawGuides(&painter, m_document->width(), m_document->height(),
                                          m_document->guides(), docToDevice());
    }
    if (m_draggingGuide) {
        const Guide preview{m_dragGuideHorizontal, m_dragGuidePosition};
        const std::vector<Guide> previewGuides{preview};
        CanvasOverlayRenderer::drawGuides(&painter, m_document->width(), m_document->height(),
                                          previewGuides, docToDevice());
    }

    if (m_showRulers) {
        CanvasOverlayRenderer::drawRulers(&painter, size(), docToDevice(), 18, dark);
    }
}

void CanvasView::setImagePreview(const LayerId& id, const QImage& image)
{
    m_previewLayerId = id;
    m_previewImage = image;
    update();
}

void CanvasView::clearImagePreview()
{
    m_previewLayerId = LayerId();
    m_previewImage = QImage();
    update();
}

void CanvasView::wheelEvent(QWheelEvent* event)
{
    const double delta = event->angleDelta().y();
    const QPointF pixels = event->pixelDelta();
    const bool shift = event->modifiers().testFlag(Qt::ShiftModifier);
    const bool ctrl = event->modifiers().testFlag(Qt::ControlModifier);
    // Trackpad (pixelDelta sem passos de 120) e Shift+roda fazem PAN;
    // a roda vertical clássica mantém o zoom habitual da aplicação.
    const bool trackpadPan = pixels.y() != 0.0 || pixels.x() != 0.0;
    if (shift || (trackpadPan && !ctrl)) {
        QPointF pan;
        if (!pixels.isNull())
            pan = pixels; // 1:1 com o gesto do trackpad
        else
            pan = QPointF(event->angleDelta().x(), delta) * 0.5; // um entalhe ~= 60 px
        if (shift)
            pan = QPointF(pan.y(), 0.0); // Shift+roda: pan horizontal
        if (pan.isNull()) {
            event->ignore();
            return;
        }
        m_transform->setAutoFit(false);
        m_transform->panBy(pan);
        update();
        event->accept();
        return;
    }
    if (delta == 0) {
        // Pinça de trackpad (Ctrl+pixelDelta, sem passos de roda): zoom suave.
        if (ctrl && pixels.y() != 0.0) {
            m_transform->zoomAt(event->position(),
                                std::exp(pixels.y() * 0.004));
            update();
            event->accept();
            return;
        }
        event->ignore();
        return;
    }
    m_transform->zoomAt(event->position(),
                        std::pow(CanvasTransform::kZoomStep, delta / 120.0));
    // O zoom pelo wheel não passa por zoomIn/zoomOut; sem invalidar a
    // viewport aqui, o valor mudava mas a imagem só era redesenhada no
    // próximo movimento do rato (por exemplo, ao fazer pan).
    update();
    event->accept();
}

void CanvasView::mousePressEvent(QMouseEvent* event)
{
    flushPendingNudge();
    if (event->button() == Qt::MiddleButton
        || (event->button() == Qt::LeftButton && m_spacePanning)) {
        m_panning = true;
        m_transform->setAutoFit(false);
        m_lastMousePos = event->pos();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }

    if (!m_document) {
        event->ignore();
        return;
    }

    const QPointF docPos = deviceToDoc().map(QPointF(event->pos()));

    // Agarrar uma guia existente (mover; largar fora da tela remove).
    if (event->button() == Qt::LeftButton && m_showGuides && m_document
        && !m_document->guides().empty()) {
        const double tolDoc = 6.0 / std::max(0.01, m_transform->zoom());
        const auto& guides = m_document->guides();
        for (int i = 0; i < static_cast<int>(guides.size()); ++i) {
            const Guide& g = guides[static_cast<size_t>(i)];
            const bool hit = g.horizontal
                ? (std::abs(docPos.y() - g.position) <= tolDoc
                   && docPos.x() >= 0.0 && docPos.x() <= m_document->width())
                : (std::abs(docPos.x() - g.position) <= tolDoc
                   && docPos.y() >= 0.0 && docPos.y() <= m_document->height());
            if (hit) {
                m_draggingGuide = true;
                m_dragGuideIndex = i;
                m_dragGuideHorizontal = g.horizontal;
                m_dragGuidePosition = g.position;
                setCursor(g.horizontal ? Qt::SplitHCursor : Qt::SplitVCursor);
                update();
                event->accept();
                return;
            }
        }
    }

    // Arrastar guias a partir das réguas (faixas de 18 px desenhadas pelo
    // CanvasOverlayRenderer). O documento só muda no release; durante o gesto
    // mostramos apenas a prévia da linha.
    if (event->button() == Qt::LeftButton && m_showRulers) {
        const bool onTopRuler = event->pos().y() <= 18 && event->pos().x() > 18;
        const bool onLeftRuler = event->pos().x() <= 18 && event->pos().y() > 18;
        if (onTopRuler || onLeftRuler) {
            m_draggingGuide = true;
            m_dragGuideIndex = -1;
            m_dragGuideHorizontal = onTopRuler;
            m_dragGuidePosition = onTopRuler ? docPos.y() : docPos.x();
            setCursor(onTopRuler ? Qt::SplitHCursor : Qt::SplitVCursor);
            update();
            event->accept();
            return;
        }
    }

    if (m_mockupPlacementActive) {
        if (event->button() == Qt::RightButton) {
            cancelMockupPlacement();
            event->accept();
            return;
        }
        if (event->button() == Qt::LeftButton) {
            // Repetição rápida (< intervalo de duplo clique) no mesmo lugar:
            // é o segundo press de um duplo clique usado para CONFIRMAR —
            // não é um ponto novo. Sem este guarda, confirmar por duplo
            // clique acrescenta pontos fantasmas e o mockup cai no caminho
            // de 5+ pontos (IDW), preenchendo o retângulo delimitador todo.
            const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
            const bool rapidRepeat = (nowMs - m_lastMockupPressMs)
                                         <= QApplication::doubleClickInterval()
                                     && QLineF(event->pos(), m_lastMockupPressPos).length() < 8.0;
            m_lastMockupPressMs = nowMs;
            m_lastMockupPressPos = event->pos();
            if (rapidRepeat) {
                update();
                event->accept();
                return;
            }
            // Shift + clique: reposiciona o ponto mais próximo (ajuste iterativo tipo Photoshop)
            if (m_mockupCorners.size() >= 4 && (event->modifiers() & Qt::ShiftModifier)) {
                qreal minDist = std::numeric_limits<qreal>::max();
                int nearestIdx = -1;
                for (int i = 0; i < m_mockupCorners.size(); ++i) {
                    qreal d = QLineF(docPos, m_mockupCorners[i]).length();
                    if (d < minDist) {
                        minDist = d;
                        nearestIdx = i;
                    }
                }
                if (nearestIdx >= 0 && minDist < 20.0 * (1.0 / m_transform->zoom())) {
                    m_mockupCorners[nearestIdx] = docPos;
                    update();
                    emit statusMessageRequested(QStringLiteral("Mockup: ponto %1 reposicionado. Marque novamente ou pressione Enter para confirmar.").arg(nearestIdx + 1));
                    event->accept();
                    return;
                }
            }
            // Permitir qualquer quantidade de pontos (mínimo 4 para deformação)
            m_mockupCorners << docPos;
            if (m_mockupCorners.size() >= 4)
                emit statusMessageRequested(QStringLiteral("Mockup: %1 pontos — os 4 CANTOS definem a perspectiva. Enter/duplo clique confirma; Shift+clique reposiciona.").arg(m_mockupCorners.size()));
            else
                emit statusMessageRequested(QStringLiteral("Mockup: %1 pontos (mínimo 4 cantos). Continue clicando nos cantos da área.").arg(m_mockupCorners.size()));
            update();
            event->accept();
            return;
        }
    }

    // Caneta, nós, carimbo, recuperação E as ferramentas de seleção usam Alt
    // nos seus próprios gestos (Alt=subtrair, Shift+Alt=intersectar no
    // Marquee/Laço/Varinha): o eyedropper temporário não rouba o evento
    // nesses modos (antes Alt+clique amos­trava cor e o gesto perdia-se).
    const bool toolOwnsAlt = m_activeTool
        && (m_tool == CanvasTool::Vector || m_tool == CanvasTool::VectorNodes
            || m_tool == CanvasTool::CloneStamp || m_tool == CanvasTool::Healing
            || m_tool == CanvasTool::Marquee || m_tool == CanvasTool::Lasso
            || m_tool == CanvasTool::MagicWand || m_tool == CanvasTool::QuickSelection);
    if (m_tool == CanvasTool::Eyedropper && event->button() == Qt::LeftButton
        && event->modifiers().testFlag(Qt::ShiftModifier)) {
        // Amostrador de cor: Shift+clique adiciona/move pin (máx. 4).
        const QPoint widgetPos = event->pos();
        int nearest = -1;
        double nearestDist = 12.0; // px de dispositivo
        for (int i = 0; i < m_colorSamplers.size(); ++i) {
            const double d = QLineF(docToDevice().map(m_colorSamplers[i]), widgetPos).length();
            if (d < nearestDist) { nearestDist = d; nearest = i; }
        }
        if (nearest >= 0)
            m_colorSamplers[nearest] = docPos;
        else if (m_colorSamplers.size() < 4)
            m_colorSamplers.append(docPos);
        else if (!m_colorSamplers.isEmpty())
            m_colorSamplers[0] = docPos; // cheio: recicla o mais antigo
        emit colorSamplersChanged();
        update();
        event->accept();
        return;
    }
    if (m_tool == CanvasTool::Eyedropper && event->button() == Qt::RightButton) {
        const QPoint widgetPos = event->pos();
        for (int i = 0; i < m_colorSamplers.size(); ++i) {
            if (QLineF(docToDevice().map(m_colorSamplers[i]), widgetPos).length() <= 12.0) {
                m_colorSamplers.removeAt(i);
                emit colorSamplersChanged();
                update();
                break;
            }
        }
        event->accept();
        return;
    }
    if (m_tool == CanvasTool::Eyedropper
        || ((event->modifiers() & Qt::AltModifier) && event->button() == Qt::LeftButton
            && !toolOwnsAlt)) {
        const QColor sampled = sampleColorAt(docPos);
        if (sampled.isValid()) {
            emit colorPicked(sampled);
            m_lastPickedColor = sampled;
        }
        m_eyedropperDragging = true;
        event->accept();
        return;
    }

    const bool tempSelect = (m_tool != CanvasTool::Select
                             && (event->modifiers() & Qt::ControlModifier)
                             && m_tool != CanvasTool::Crop);
    if (m_tool != CanvasTool::Select && !tempSelect) {
        if (m_activeTool) {
            m_activeTool->mousePress(event, docPos, makeToolContext());
        }
        return;
    }

    if (event->button() == Qt::LeftButton) {
        const int handle = handleAt(event->pos());
        if (handle >= 0) {
            if (Layer* layer = m_document->findLayer(m_selectedId)) {
                const auto locks = m_document->effectiveLocks(m_selectedId);
                if (locks.position || locks.all) {
                    const QString msg = m_i18n ? m_i18n->t("editor", "canvas.status.layerLocked")
                                               : QStringLiteral("Camada bloqueada para edição ou movimento.");
                    emit statusMessageRequested(msg);
                    setCursor(Qt::ForbiddenCursor);
                    event->accept();
                    return;
                }

                const QTransform layerToDoc = layerToDocumentMatrix(*m_document, *layer);
                if (handle == 8) {
                    m_gestureHandler.startRotate(*layer, docPos, layerToDoc);
                } else {
                    m_gestureHandler.startScale(*layer, handle, docPos, layerToDoc);
                }
                event->accept();
                return;
            }
        }

        const bool allowLocked = (event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier));
        if (Layer* layer = hitTestLayer(docPos, allowLocked)) {
            // Shift OU Ctrl adicionam/alternam a seleção (padrão de editores)
            if (event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier)) {
                if (m_multiSelection.contains(layer->id()))
                    removeFromSelection(layer->id());
                else
                    addToSelection(layer->id());
            } else {
                // Um clique normal seleciona apenas o objeto clicado. A
                // seleção múltipla só permanece quando o utilizador segura
                // Shift, evitando que camadas antigas se movam juntas.
                m_multiSelection.clear();
                selectLayer(layer->id());
            }

            const auto locks = m_document->effectiveLocks(layer->id());
            if (locks.position || locks.all) {
                const QString msg = m_i18n ? m_i18n->t("editor", "canvas.status.layerLocked")
                                           : QStringLiteral("Camada bloqueada para edição ou movimento.");
                emit statusMessageRequested(msg);
                setCursor(Qt::ForbiddenCursor);
                event->accept();
                return;
            }

            QList<Layer*> multiLayers;
            if (m_multiSelection.size() > 1) {
                for (const auto& lid : m_multiSelection) {
                    multiLayers.append(m_document->findLayer(lid));
                }
            }
            m_gestureHandler.startMove(*layer, docPos, multiLayers);
            event->accept();
            return;
        }

        if (m_tool == CanvasTool::Select) {
            m_rubberBanding = true;
            m_rubberBandStart = docPos;
            m_rubberBandCurrent = docPos;
            if (!(event->modifiers() & Qt::ShiftModifier)) {
                m_multiSelection.clear();
                selectLayer(LayerId());
            }
            event->accept();
            return;
        }
        selectLayer(LayerId());
    }
    event->ignore();
}

void CanvasView::collectSnapTargets(GroupLayer* group, const LayerId& excludeId,
                                    QList<Layer*>& out) const
{
    if (!group)
        return;

    // Percorre recursivamente todas as camadas filhas do grupo raiz
    for (const auto& child : group->children) {
        Layer* layer = child.get();
        // Ignora ponteiros nulos ou a própria camada que está sendo movida
        if (!layer || layer->id() == excludeId)
            continue;

        // O BackgroundLayer não tem dimensões intrínsecas (contentBounds vazio).
        // Os limites do documento já são providos por canvasRect, então ignoramos o fundo aqui.
        if (layer->type() == LayerType::Background)
            continue;

        // Apenas camadas visíveis e destravadas servem de alvo para snap magnético
        if (layer->visible && !layer->locked)
            out.append(layer);

        // Se for um grupo, desce recursivamente para coletar os filhos dentro dele
        if (layer->type() == LayerType::Group)
            collectSnapTargets(static_cast<GroupLayer*>(layer), excludeId, out);
    }
}

void CanvasView::mouseMoveEvent(QMouseEvent* event)
{
    if (m_eyedropperDragging && m_document) {
        // Arrastar com o conta-gotas: continua a amostrar (a lupa já mostra
        // a cor; isto confirma-a sem exigir um novo clique preciso).
        const QPointF p = deviceToDoc().map(QPointF(event->pos()));
        m_hoverDocPos = p;
        m_hoverValid = true;
        const QColor sampled = sampleColorAt(p);
        if (sampled.isValid() && sampled != m_lastPickedColor) {
            m_lastPickedColor = sampled;
            emit colorPicked(sampled);
        }
        emit cursorMoved(p);
        update();
        event->accept();
        return;
    }
    if (m_draggingGuide) {
        const QPointF docPos = deviceToDoc().map(QPointF(event->pos()));
        m_dragGuidePosition = m_dragGuideHorizontal ? docPos.y() : docPos.x();
        update();
        event->accept();
        return;
    }

    if (m_panning) {
        const QPoint delta = event->pos() - m_lastMousePos;
        m_lastMousePos = event->pos();
        m_transform->panBy(QPointF(delta));
        update();
        event->accept();
        return;
    }

    const QPointF docPos = deviceToDoc().map(QPointF(event->pos()));

    if (m_tool != CanvasTool::Select && !m_gestureHandler.isInteracting() && !m_rubberBanding) {
        m_hoverDocPos = docPos;
        m_hoverValid = true;
        if (m_activeTool) {
            m_activeTool->mouseMove(event, docPos, makeToolContext());
        }
        updateCursor(event->pos());
        emit cursorMoved(docPos);
        return;
    }
    m_hoverDocPos = docPos;
    m_hoverValid = true;

    if (m_activeTool) {
        m_activeTool->mouseMove(event, docPos, makeToolContext());
    }

    if (m_gestureHandler.isInteracting() && m_document) {
        if (m_document && !m_selectedId.isNull()) {
            Layer* layer = m_document->findLayer(m_selectedId);
            if (!layer) {
                event->accept();
                return;
            }
            const QPointF docNow = deviceToDoc().map(QPointF(event->pos()));
            AffineTransform t = m_gestureHandler.updateTransform(
                docNow, event->modifiers().testFlag(Qt::ShiftModifier),
                event->modifiers().testFlag(Qt::AltModifier),
                event->modifiers().testFlag(Qt::ShiftModifier));

            if (m_gestureHandler.gestureType() == CanvasGestureType::Move) {
                if (m_multiSelection.size() > 1) {
                    const QPointF delta = m_gestureHandler.computeMoveDelta(docNow);
                    const auto& multiStarts = m_gestureHandler.multiGestureStarts();
                    for (int i = 0; i < m_multiSelection.size(); ++i) {
                        if (m_multiSelection[i] == m_selectedId) continue;
                        if (i < multiStarts.size()) {
                            AffineTransform mt = multiStarts[i];
                            mt.position += delta;
                            m_document->setLayerTransform(m_multiSelection[i], mt);
                        }
                    }
                }

                // Se o usuário segurar Alt durante o movimento, desativa temporariamente o snap magnético
                // para permitir ajustes finos manuais sem interferência das guias.
                const bool snapDisabled = (event->modifiers() & Qt::AltModifier);

                const bool isMockup = layer->name.startsWith(QStringLiteral("Mockup"), Qt::CaseInsensitive);
                if (!snapDisabled && !isMockup) {
                    // 1. Sensibilidade dinâmica baseada no zoom da tela:
                    // Definimos um limiar confortável de cerca de 10 pixels físicos na tela.
                    // Em zoom 100% -> limiar de 10px em coordenadas do documento.
                    // Em zoom 50% -> limiar de 20px em coordenadas do documento.
                    // Isso evita que em zoom reduzido o usuário precise acertar uma faixa minúscula e perca o snap.
                    const double screenThresholdPx = 10.0;
                    m_snapEngine.setThreshold(screenThresholdPx / std::max(0.01, m_transform->zoom()));

                    // 2. Calcula a caixa delimitadora atual da camada em coordenadas do documento
                    const QRectF bounds = layer->contentBounds();
                    const QRectF currentDocRect = layerToDocumentMatrix(
                        *m_document, *layer, t).mapRect(bounds);
                    const QRectF canvasRect(0, 0, m_document->width(), m_document->height());

                    // 3. Coleta todas as outras camadas visíveis para comparar posições de bordas e centros
                    QList<Layer*> others;
                    if (GroupLayer* root = m_document->rootGroup())
                        collectSnapTargets(root, m_selectedId, others);

                    // 4. Computa se há alinhamento com o centro/bordas do documento ou com outras camadas
                    const SnapResult snap = m_snapEngine.computeSnap(
                        *m_document, *layer, currentDocRect, canvasRect, others);

                    // O delta chega em espaço de documento; position pertence ao
                    // espaço do pai. Remove rotação/escala/shear dos ancestrais
                    // antes de o aplicar, sem lhes somar a translação.
                    bool invertible = false;
                    const QTransform documentToParent = layerParentToDocumentMatrix(
                        *m_document, *layer).inverted(&invertible);
                    if (invertible) {
                        t.position += documentToParent.map(snap.delta)
                            - documentToParent.map(QPointF());
                    }

                    // 6. Salva as linhas guias calculadas para que o paintEvent as desenhe imediatamente
                    m_activeGuides = snap.guides;
                } else {
                    m_activeGuides.clear();
                }
            } else {
                m_activeGuides.clear();
            }

            m_document->setLayerTransform(m_selectedId, t);
            update();
            event->accept();
            return;
        }
    }

    if (m_rubberBanding && m_document) {
        m_rubberBandCurrent = deviceToDoc().map(QPointF(event->pos()));
        update();
        event->accept();
        return;
    }

    if (!m_gestureHandler.isInteracting())
        updateCursor(QPointF(event->pos()));

    if (m_document)
        emit cursorMoved(deviceToDoc().map(QPointF(event->pos())));
    event->ignore();
}

void CanvasView::mouseReleaseEvent(QMouseEvent* event)
{
    if (m_eyedropperDragging
        && (event->button() == Qt::LeftButton || event->button() == Qt::NoButton)) {
        m_eyedropperDragging = false;
        if (m_document && event->button() == Qt::LeftButton) {
            const QColor sampled = sampleColorAt(deviceToDoc().map(QPointF(event->pos())));
            if (sampled.isValid() && sampled != m_lastPickedColor) {
                m_lastPickedColor = sampled;
                emit colorPicked(sampled);
            }
        }
        event->accept();
        return;
    }
    if (m_draggingGuide) {
        if (m_document) {
            const double extent = m_dragGuideHorizontal
                                      ? static_cast<double>(m_document->height())
                                      : static_cast<double>(m_document->width());
            const double tolDoc = 6.0 / std::max(0.01, m_transform->zoom());
            // Encaixe magnético: bordas e centro do documento; senão inteiro.
            double pos = m_dragGuidePosition;
            for (double target : {0.0, extent / 2.0, extent}) {
                if (std::abs(pos - target) <= tolDoc) {
                    pos = target;
                    break;
                }
            }
            if (pos == m_dragGuidePosition)
                pos = std::round(pos);
            const bool valid = pos >= 0.0 && pos <= extent;
            std::vector<Guide> guides = m_document->guides();
            if (m_dragGuideIndex >= 0
                && m_dragGuideIndex < static_cast<int>(guides.size())) {
                // Mover/remove: fora da tela apaga; duplicada apaga (fica a outra).
                guides.erase(guides.begin() + m_dragGuideIndex);
                const bool dup = std::any_of(guides.begin(), guides.end(),
                    [&](const Guide& g) {
                        return g.horizontal == m_dragGuideHorizontal
                            && std::abs(g.position - pos) < 0.01;
                    });
                if (valid && !dup)
                    guides.push_back(Guide{m_dragGuideHorizontal, pos});
                m_document->setGuides(guides);
            } else if (valid) {
                const bool dup = std::any_of(guides.begin(), guides.end(),
                    [&](const Guide& g) {
                        return g.horizontal == m_dragGuideHorizontal
                            && std::abs(g.position - pos) < 0.01;
                    });
                if (!dup) {
                    guides.push_back(Guide{m_dragGuideHorizontal, pos});
                    m_document->setGuides(guides);
                }
                m_showGuides = true;
            }
        }
        m_draggingGuide = false;
        m_dragGuideIndex = -1;
        updateCursor(event->pos());
        update();
        event->accept();
        return;
    }

    if (m_panning
        && (event->button() == Qt::MiddleButton
            || event->button() == Qt::LeftButton)) {
        m_panning = false;
        if (m_spacePanning)
            setCursor(Qt::OpenHandCursor);
        else
            updateCursor(event->pos());
        event->accept();
        return;
    }

    const QPointF docPos = deviceToDoc().map(QPointF(event->pos()));

    if (m_tool != CanvasTool::Select && !m_gestureHandler.isInteracting() && !m_rubberBanding) {
        if (m_activeTool) {
            m_activeTool->mouseRelease(event, docPos, makeToolContext());
        }
        return;
    }

    if (m_activeTool) {
        m_activeTool->mouseRelease(event, docPos, makeToolContext());
    }

    if (m_rubberBanding && event->button() == Qt::LeftButton) {
        m_rubberBanding = false;
        if (m_document) {
            const QRectF selRect = QRectF(m_rubberBandStart, m_rubberBandCurrent).normalized();
            if (selRect.width() > 4 || selRect.height() > 4) {
                const bool containment = m_rubberBandCurrent.x() >= m_rubberBandStart.x();
                QList<Layer*> hits = hitTestRubberBand(selRect, containment);
                QList<LayerId> ids;
                for (Layer* l : hits)
                    ids.append(l->id());
                setMultiSelection(ids);
            }
        }
        update();
        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton && m_gestureHandler.isInteracting()) {
        if (m_document && !m_selectedId.isNull()) {
            if (m_multiSelection.size() > 1) {
                // A3: UM passo de undo para o gesto inteiro — antes cada
                // camada arrastada virava um comando separado e o Ctrl+Z
                // movia uma camada por vez, criando estados que nunca
                // existiram.
                if (m_history) {
                    auto compound = std::make_unique<CompoundCommand>(
                        QStringLiteral("layer.transform"));
                    const auto& multiStarts = m_gestureHandler.multiGestureStarts();
                    for (int i = 0; i < m_multiSelection.size(); ++i) {
                        Layer* ml = m_document->findLayer(m_multiSelection[i]);
                        if (!ml) continue;
                        const AffineTransform oldT =
                            (m_multiSelection[i] == m_selectedId)
                                ? m_gestureHandler.gestureStart()
                                : (i < multiStarts.size()
                                       ? multiStarts[i]
                                       : ml->transform);
                        if (oldT != ml->transform)
                            compound->addCommand(
                                std::make_unique<SetLayerTransformCommand>(
                                    *m_document, m_multiSelection[i], oldT,
                                    ml->transform));
                    }
                    if (!compound->isEmpty())
                        m_history->execute(std::move(compound));
                } else {
                    const auto& multiStarts = m_gestureHandler.multiGestureStarts();
                    for (int i = 0; i < m_multiSelection.size(); ++i) {
                        if (m_multiSelection[i] == m_selectedId) continue;
                        if (Layer* ml = m_document->findLayer(m_multiSelection[i])) {
                            if (i < multiStarts.size())
                                emit transformCommitted(m_multiSelection[i],
                                                        multiStarts[i], ml->transform);
                        }
                    }
                }
                // Caixa de texto da camada principal segue o fluxo existente.
                if (Layer* layer = m_document->findLayer(m_selectedId)) {
                    if (layer->type() == LayerType::Text) {
                        const QSizeF newBox = static_cast<TextLayer*>(layer)->box;
                        if (newBox != m_gestureHandler.gestureStartBox())
                            emit textBoxCommitted(m_selectedId, m_gestureHandler.gestureStartBox(),
                                                  newBox);
                    }
                }
            } else if (Layer* layer = m_document->findLayer(m_selectedId)) {
                emit transformCommitted(m_selectedId, m_gestureHandler.gestureStart(),
                                        layer->transform);
                if (layer->type() == LayerType::Text) {
                    const QSizeF newBox = static_cast<TextLayer*>(layer)->box;
                    if (newBox != m_gestureHandler.gestureStartBox())
                        emit textBoxCommitted(m_selectedId, m_gestureHandler.gestureStartBox(),
                                              newBox);
                }
            }
        }
        // Finaliza o gesto interativo e limpa o handle ativo
        m_gestureHandler.finish();

        // Limpa as guias inteligentes da tela assim que o usuário solta o botão do mouse
        // e solicita uma repintura imediata para remover as linhas de guia
        m_activeGuides.clear();
        update();
        event->accept();
        return;
    }

    event->ignore();
}

void CanvasView::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (m_mockupPlacementActive && event->button() == Qt::LeftButton) {
        finishMockupPlacement();
        event->accept();
        return;
    }
    if (m_activeTool) {
        const QPointF docPos = deviceToDoc().map(QPointF(event->pos()));
        m_activeTool->mouseDoubleClick(event, docPos, makeToolContext());
        if (event->isAccepted())
            return;
    }

    if (event->button() == Qt::LeftButton && m_document) {
        const QPointF docPos = deviceToDoc().map(QPointF(event->pos()));
        Layer* layer = hitTestLayer(docPos);
        if (layer && layer->type() == LayerType::Text) {
            beginTextEdit(layer->id());
            event->accept();
            return;
        }
    }
    event->ignore();
}

bool CanvasView::eventFilter(QObject* watched, QEvent* event)
{
    return QWidget::eventFilter(watched, event);
}

void CanvasView::flushPendingNudge()
{
    if (m_nudgeTimer) m_nudgeTimer->stop();
    if (m_pendingNudgeOld.isEmpty())
        return;
    struct Entry { LayerId id; AffineTransform oldT; AffineTransform newT; };
    QList<Entry> moves;
    if (m_document) {
        for (auto it = m_pendingNudgeOld.constBegin();
             it != m_pendingNudgeOld.constEnd(); ++it) {
            Layer* layer = m_document->findLayer(it.key());
            if (layer && layer->transform != it.value())
                moves.append({it.key(), it.value(), layer->transform});
        }
    }
    m_pendingNudgeOld.clear();
    if (moves.size() == 1) {
        emit transformCommitted(moves.first().id, moves.first().oldT,
                                moves.first().newT);
    } else if (moves.size() > 1 && m_history) {
        auto compound = std::make_unique<CompoundCommand>(QStringLiteral("layer.nudge"));
        for (const auto& m : moves)
            compound->addCommand(std::make_unique<SetLayerTransformCommand>(
                *m_document, m.id, m.oldT, m.newT));
        m_history->execute(std::move(compound));
    } else {
        for (const auto& m : moves)
            emit transformCommitted(m.id, m.oldT, m.newT);
    }
}

void CanvasView::keyPressEvent(QKeyEvent* event)
{
    // Qualquer tecla que não seja seta fecha a rajada de nudge pendente.
    const int k = event ? event->key() : 0;
    if (k != Qt::Key_Left && k != Qt::Key_Right && k != Qt::Key_Up && k != Qt::Key_Down)
        flushPendingNudge();
    // Mockup: Esc cancela (equivale ao botão direito), Enter confirma.
    // Verificado ANTES da ferramenta ativa — senão a ferramenta consumia o
    // Esc e o posicionamento nunca era cancelável pelo teclado.
    if (m_mockupPlacementActive && event->key() == Qt::Key_Escape) {
        cancelMockupPlacement();
        event->accept();
        return;
    }
    if (m_mockupPlacementActive
        && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        && m_mockupCorners.size() >= 4) {
        finishMockupPlacement();
        event->accept();
        return;
    }
    // Caps Lock alterna o cursor com a forma real da ponta (Paint).
    if (event->key() == Qt::Key_CapsLock && m_tool == CanvasTool::Paint) {
        setBrushTipCursor(!m_brushTipCursor);
        event->accept();
        return;
    }

    // [ ] ajustam o tamanho/raio da ferramenta de pincel activa (a dica do
    // Pincel promete isto; vale também para Carimbo/Retoque/Reparo).
    if ((event->key() == Qt::Key_BracketLeft || event->key() == Qt::Key_BracketRight)
        && (m_tool == CanvasTool::Paint || m_tool == CanvasTool::CloneStamp
            || m_tool == CanvasTool::Retouch || m_tool == CanvasTool::Healing
            || m_tool == CanvasTool::QuickSelection || m_tool == CanvasTool::Liquify
            || m_tool == CanvasTool::HistoryBrush)) {
        const int step = (event->modifiers() & Qt::ShiftModifier) ? 10 : 2;
        const int delta = event->key() == Qt::Key_BracketLeft ? -step : step;
        switch (m_tool) {
        case CanvasTool::Paint:
            if (m_paintTool) setPaintSize(qBound(1, m_paintTool->size() + delta, 200));
            break;
        case CanvasTool::CloneStamp:
            if (m_cloneTool) setCloneRadius(qBound(1, m_cloneTool->radius() + delta, 100));
            break;
        case CanvasTool::Retouch:
            if (m_retouchTool) setRetouchSize(qBound(4, m_retouchTool->size() + delta, 200));
            break;
        case CanvasTool::Healing:
            if (m_healingTool) setHealingRadius(qBound(4, m_healingTool->radius() + delta, 120));
            break;
        case CanvasTool::QuickSelection:
            if (m_quickSelectTool) setQuickSelectBrushSize(qBound(2, m_quickSelectTool->brushSize() + delta, 300));
            break;
        case CanvasTool::Liquify:
            if (m_liquifyTool) setLiquifyBrushSize(qBound(4, m_liquifyTool->brushSize() + delta, 600));
            break;
        case CanvasTool::HistoryBrush:
            if (m_historyBrushTool) setHistoryBrushSize(qBound(2, m_historyBrushTool->brushSize() + delta, 400));
            break;
        default:
            break;
        }
        event->accept();
        return;
    }

    if (m_activeTool) {
        m_activeTool->keyPress(event, makeToolContext());
        if (event->isAccepted())
            return;
    }

    if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
        if (m_document && !m_document->pixelSelection().isNull()) {
            emit clearPixelSelectionRequested();
            event->accept();
            return;
        }
        if (!m_selectedId.isNull() || !m_multiSelection.isEmpty()) {
            const LayerId targetId = !m_selectedId.isNull() ? m_selectedId : m_multiSelection.first();
            if (!m_document || !m_document->effectiveLocks(targetId).all) {
                emit deleteRequested(targetId);
            }
            event->accept();
            return;
        }
    }

    // Nudge: movimentação fina de 1px (ou 10px segurando Shift) com as setas do teclado
    if ((!m_selectedId.isNull() || !m_multiSelection.isEmpty()) && m_document &&
        (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right ||
         event->key() == Qt::Key_Up || event->key() == Qt::Key_Down)) {
        const double step = (event->modifiers() & Qt::ShiftModifier) ? 10.0 : 1.0;
        double dx = 0.0;
        double dy = 0.0;
        if (event->key() == Qt::Key_Left)
            dx = -step;
        else if (event->key() == Qt::Key_Right)
            dx = step;
        else if (event->key() == Qt::Key_Up)
            dy = -step;
        else if (event->key() == Qt::Key_Down)
            dy = step;

        QList<LayerId> targets = m_multiSelection;
        if (!m_selectedId.isNull() && !targets.contains(m_selectedId))
            targets.prepend(m_selectedId);

        // Mudança de seleção entre setas fecha a rajada anterior.
        {
            QSet<LayerId> targetSet(targets.begin(), targets.end());
            targetSet.remove(LayerId());
            const QList<LayerId> pendingKeys = m_pendingNudgeOld.keys();
            if (!m_pendingNudgeOld.isEmpty()
                && QSet<LayerId>(pendingKeys.begin(), pendingKeys.end()) != targetSet)
                flushPendingNudge();
        }
        bool moved = false;
        QSet<LayerId> seen;
        for (const LayerId& id : targets) {
            if (id.isNull() || seen.contains(id))
                continue;
            seen.insert(id);
            Layer* layer = m_document->findLayer(id);
            const auto locks = m_document->effectiveLocks(id);
            if (layer && !locks.position && !locks.all && layer->type() != LayerType::Background) {
                if (!m_pendingNudgeOld.contains(id))
                    m_pendingNudgeOld.insert(id, layer->transform);
                AffineTransform newT = layer->transform;
                newT.position.rx() += dx;
                newT.position.ry() += dy;
                m_document->setLayerTransform(id, newT);
                moved = true;
            }
        }
        if (moved) {
            if (m_nudgeTimer) m_nudgeTimer->start(); // rajada: reinicia o prazo
            update();
            event->accept();
            return;
        }
    }

    if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
        m_spacePanning = true;
        setCursor(Qt::OpenHandCursor);
        event->accept();
        return;
    }

    switch (event->key()) {
    case Qt::Key_F: fitToViewport(); event->accept(); return;
    case Qt::Key_Plus:
    case Qt::Key_Equal: zoomIn(); event->accept(); return;
    case Qt::Key_Minus: zoomOut(); event->accept(); return;
    case Qt::Key_1: zoomTo(1.0); event->accept(); return;
    default: event->ignore();
    }
}

// Menu de contexto com botão direito diretamente sobre qualquer camada no canvas
void CanvasView::contextMenuEvent(QContextMenuEvent* event)
{
    if (!m_document)
        return;

    if (m_tool == CanvasTool::CloneStamp) {
        event->accept();
        return;
    }

    // Caneta a desenhar: o botão direito fecha o caminho (gesto documentado
    // da PenTool) em vez de abrir o menu do canvas.
    if (m_tool == CanvasTool::Vector && m_activeTool) {
        QMouseEvent synthetic(QEvent::MouseButtonPress,
                              QPointF(event->pos()), QPointF(event->pos()),
                              Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        m_activeTool->mousePress(&synthetic, deviceToDoc().map(QPointF(event->pos())),
                                 makeToolContext());
        event->accept();
        return;
    }

    const QPointF docPos = deviceToDoc().map(QPointF(event->pos()));
    Layer* layer = hitTestLayer(docPos, true);
    if (!layer || layer->type() == LayerType::Background)
    {
        QMenu menu(this);
        const QString pasteText = m_i18n ? m_i18n->t("common", "menu.edit.paste") : QStringLiteral("Paste");
        QAction* pasteAct = menu.addAction(pasteText);
        connect(pasteAct, &QAction::triggered, this, &CanvasView::pasteRequested);

        if (!m_document->pixelSelection().isNull()) {
            const QString deselectText = m_i18n
                ? m_i18n->t("editor", "canvas.context.cancelSelection")
                : QStringLiteral("Deselect");
            QAction* deselectAct = menu.addAction(deselectText);
            connect(deselectAct, &QAction::triggered, this, [this] {
                if (m_document) {
                    cc::executeSetPixelSelection(*m_document, m_history, QImage(), QStringLiteral("selection.clear"));
                    update();
                }
            });
        }

        menu.addSeparator();
        const QString fitText = m_i18n ? m_i18n->t("common", "action.zoomFit") : QStringLiteral("Fit to Window");
        QAction* fitAct = menu.addAction(fitText);
        connect(fitAct, &QAction::triggered, this, &CanvasView::fitToViewport);

        menu.exec(event->globalPos());
        event->accept();
        return;
    }

    m_multiSelection.clear();
    selectLayer(layer->id());

    CanvasContextMenu::show(this, *m_document, m_history, m_i18n, layer->id(), event->globalPos(), this);
}

void CanvasView::keyReleaseEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
        m_spacePanning = false;
        setCursor(Qt::ArrowCursor);
        event->accept();
        return;
    }
    event->ignore();
}

void CanvasView::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);

    const QSize oldSize = event->oldSize();
    m_transform->setViewportSize(size());
    if (m_document)
        m_transform->setDocumentSize(QSize(m_document->width(), m_document->height()));

    if (!m_document)
        return;

    // Modo "ajustado à janela": continua ajustando ao redimensionar.
    if (m_transform->autoFit()) {
        m_transform->fit();
        update();
        return;
    }

    // Zoom manual: preserva o zoom e mantém o conteúdo centralizado.
    // Antes, todo resize refazia o fit e o usuário perdia o zoom.
    m_transform->keepCenteredOnResize(oldSize, event->size());
    update();
}

void CanvasView::leaveEvent(QEvent* event)
{
    m_eyedropperDragging = false;
    m_hoverValid = false;
    if (m_activeTool)
        m_activeTool->mouseLeave(makeToolContext());
    update();
    QWidget::leaveEvent(event);
}

void CanvasView::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        update();
    }
}

void CanvasView::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void CanvasView::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void CanvasView::dropEvent(QDropEvent* event)
{
    const auto urls = event->mimeData()->urls();
    for (const QUrl& url : urls) {
        const QString path = url.toLocalFile();
        if (!path.isEmpty()) {
            emit fileDropped(path);
            event->acceptProposedAction();
            return;
        }
    }
}

void CanvasView::setTool(CanvasTool tool)
{
    if (m_tool == tool)
        return;
    flushPendingNudge();

    const ToolContext ctx = makeToolContext();
    if (m_activeTool) {
        m_activeTool->deactivate(ctx);
    }

    m_tool = tool;

    switch (m_tool) {
    case CanvasTool::Select:
        m_activeTool = m_selectTool.get();
        break;
    case CanvasTool::Crop:
        m_activeTool = m_cropTool.get();
        break;
    case CanvasTool::Scissors:
        m_activeTool = m_scissorsTool.get();
        break;
    case CanvasTool::TypeMask:
        m_activeTool = m_typeMaskTool.get();
        break;
    case CanvasTool::Frame:
        m_activeTool = m_frameTool.get();
        break;
    case CanvasTool::MagicWand:
        m_activeTool = m_wandTool.get();
        break;
    case CanvasTool::CloneStamp:
        m_activeTool = m_cloneTool.get();
        break;
    case CanvasTool::Paint:
        m_activeTool = m_paintTool.get();
        break;
    case CanvasTool::FloodFill:
        m_activeTool = m_floodTool.get();
        break;
    case CanvasTool::Eyedropper:
        m_activeTool = nullptr;
        setCursor(Qt::CrossCursor);
        break;
    case CanvasTool::Marquee:
        m_activeTool = m_marqueeTool.get();
        break;
    case CanvasTool::Lasso:
        m_activeTool = m_lassoTool.get();
        break;
    case CanvasTool::Gradient:
        m_activeTool = m_gradientTool.get();
        break;
    case CanvasTool::Retouch:
        m_activeTool = m_retouchTool.get();
        break;
    case CanvasTool::Healing:
        m_activeTool = m_healingTool.get();
        break;
    case CanvasTool::Vector:
        m_activeTool = m_penTool.get();
        break;
    case CanvasTool::VectorNodes:
        m_activeTool = m_vectorNodeTool.get();
        break;
    case CanvasTool::QuickSelection:
        m_activeTool = m_quickSelectTool.get();
        break;
    case CanvasTool::Hand:
        m_activeTool = m_handTool.get();
        break;
    case CanvasTool::Zoom:
        m_activeTool = m_zoomTool.get();
        break;
    case CanvasTool::HistoryBrush:
        m_activeTool = m_historyBrushTool.get();
        break;
    case CanvasTool::Liquify:
        m_activeTool = m_liquifyTool.get();
        break;
    }

    if (m_tool != CanvasTool::Eyedropper && !m_activeTool) {
        unsetCursor();
    }

    if (m_activeTool) {
        m_activeTool->activate(ctx);
    }

    update();
    emit toolChanged(m_tool);
}

void CanvasView::beginMockupPlacement(const QImage& logo, bool freeShape)
{
    if (!m_document)
        return;
    m_mockupPlacementLogo = logo;
    m_mockupPlacementFreeShape = freeShape;
    m_mockupCorners.clear();
    m_mockupPlacementActive = true;
    setCursor(Qt::CrossCursor);
    emit statusMessageRequested(QStringLiteral("Mockup (como o Photoshop Distort): marque os 4 CANTOS da área — a imagem é encaixada em perspectiva. Pontos extras na borda são só referência. Duplo clique ou Enter confirma; botão direito cancela. Shift+clique reposiciona um ponto."));
    update();
}

void CanvasView::cancelMockupPlacement()
{
    if (!m_mockupPlacementActive)
        return;
    m_mockupPlacementActive = false;
    m_mockupCorners.clear();
    m_mockupPlacementLogo = QImage();
    m_mockupPlacementFreeShape = false;
    setCursor(Qt::ArrowCursor);
    emit statusMessageRequested(QStringLiteral("Posicionamento do mockup cancelado."));
    emit mockupPlacementCancelled();
    update();
}

QColor CanvasView::sampleColorAt(const QPointF& docPos) const
{
    if (!m_document)
        return {};

    // Amostra por área (1/3/5/11/31): média da janela SxS em redor do pixel.
    auto sampleAveraged = [this](const QImage& img, int cx, int cy) {
        if (m_sampleSize <= 1)
            return img.pixelColor(cx, cy);
        const int r = (m_sampleSize - 1) / 2;
        long sr = 0, sg = 0, sb = 0, sa = 0, count = 0;
        for (int y = std::max(0, cy - r); y <= std::min(img.height() - 1, cy + r); ++y) {
            for (int x = std::max(0, cx - r); x <= std::min(img.width() - 1, cx + r); ++x) {
                const QColor c = img.pixelColor(x, y);
                sr += c.red(); sg += c.green(); sb += c.blue(); sa += c.alpha();
                ++count;
            }
        }
        if (count == 0)
            return img.pixelColor(cx, cy);
        return QColor(static_cast<int>(sr / count), static_cast<int>(sg / count),
                      static_cast<int>(sb / count), static_cast<int>(sa / count));
    };

    // 1. Se uma camada de imagem estiver selecionada, prioriza a amostragem direta dos pixels da camada
    if (!m_selectedId.isNull()) {
        if (auto* layer = m_document->findLayer(m_selectedId)) {
            if (layer->type() == LayerType::Image) {
                const auto* imgLayer = static_cast<const ImageLayer*>(layer);
                const QRectF bounds = imgLayer->contentBounds();
                if (!bounds.isEmpty()) {
                    const QPointF local = imgLayer->transform.matrix(bounds).inverted().map(docPos);
                    if (bounds.contains(local)) {
                        const QImage img = (!m_previewImage.isNull() && m_previewLayerId == imgLayer->id())
                            ? m_previewImage
                            : m_document->assets().decodedImage(imgLayer->assetId);
                        if (!img.isNull()) {
                            const int imgX = qBound(0, qFloor(local.x() * img.width() / imgLayer->naturalWidth), img.width() - 1);
                            const int imgY = qBound(0, qFloor(local.y() * img.height() / imgLayer->naturalHeight), img.height() - 1);
                            return sampleAveraged(img, imgX, imgY);
                        }
                    }
                }
            }
        }
    }

    // 2. Tenta amostragem em qualquer camada clicada (de cima para baixo)
    if (Layer* hit = hitTestLayer(docPos)) {
        if (hit->type() == LayerType::Image) {
            const auto* imgLayer = static_cast<const ImageLayer*>(hit);
            const QRectF bounds = imgLayer->contentBounds();
            if (!bounds.isEmpty()) {
                const QPointF local = imgLayer->transform.matrix(bounds).inverted().map(docPos);
                const QImage img = m_document->assets().decodedImage(imgLayer->assetId);
                if (!img.isNull() && bounds.contains(local)) {
                    const int imgX = qBound(0, qFloor(local.x() * img.width() / imgLayer->naturalWidth), img.width() - 1);
                    const int imgY = qBound(0, qFloor(local.y() * img.height() / imgLayer->naturalHeight), img.height() - 1);
                    return sampleAveraged(img, imgX, imgY);
                }
            }
        }
    }

    // 3. Fallback: Render 1x1 pixel into an offscreen image using renderDocument
    const int px = qFloor(docPos.x());
    const int py = qFloor(docPos.y());
    if (px < 0 || px >= m_document->width() || py < 0 || py >= m_document->height())
        return {};

    QImage pixelImg(1, 1, QImage::Format_ARGB32_Premultiplied);
    pixelImg.fill(Qt::transparent);

    QPainter p(&pixelImg);
    p.translate(-px, -py);

    RenderOptions opt;
    opt.previewLayerId = m_previewLayerId;
    opt.previewImage = m_previewImage;
    renderDocument(*m_document, &p, QTransform(), opt);
    p.end();

    const QRgb rgb = pixelImg.pixel(0, 0);
    return QColor::fromRgba(rgb);
}

void CanvasView::finishMockupPlacement()
{
    if (!m_mockupPlacementActive || m_mockupCorners.size() < 4)
        return;
    const QPolygonF completed = m_mockupCorners;
    m_mockupPlacementActive = false;
    m_mockupCorners.clear();
    m_mockupPlacementLogo = QImage();
    m_mockupPlacementFreeShape = false;
    setCursor(Qt::ArrowCursor);
    update();
    emit mockupAreaSelected(completed);
}

void CanvasView::setCropAspectRatio(double ratio)
{
    if (m_cropTool)
        m_cropTool->setAspectRatio(ratio, makeToolContext());
    update();
}

QRectF CanvasView::cropRect() const
{
    return m_cropTool ? m_cropTool->cropRect() : QRectF();
}

void CanvasView::setCropRect(const QRectF& rect)
{
    if (!m_cropTool || rect.isEmpty())
        return;
    QRectF clamped = rect.normalized();
    // Limitar ao bitmap da camada de imagem selecionada (espaço do CropTool).
    if (m_document && !m_selectedId.isNull()) {
        if (const Layer* layer = m_document->findLayer(m_selectedId);
            layer && layer->type() == LayerType::Image) {
            const auto* img = static_cast<const ImageLayer*>(layer);
            clamped = clamped.intersected(QRectF(0, 0, img->naturalWidth, img->naturalHeight));
            if (clamped.isEmpty())
                return;
        }
    }
    m_cropTool->setCropRect(clamped);
    update();
}

void CanvasView::applyCrop()
{
    if (m_cropTool)
        m_cropTool->applyCrop(makeToolContext());
    update();
}

void CanvasView::cancelCrop()
{
    if (m_cropTool)
        m_cropTool->cancel(makeToolContext());
    update();
}

void CanvasView::setScissorsKeepInside(bool keepInside)
{
    if (m_scissorsTool)
        m_scissorsTool->setKeepInside(keepInside);
    update();
}


void CanvasView::applyScissorsCut()
{
    if (m_scissorsTool)
        m_scissorsTool->applyCut(makeToolContext());
    update();
}

void CanvasView::cancelScissorsCut()
{
    if (m_scissorsTool)
        m_scissorsTool->cancel(makeToolContext());
    update();
}

void CanvasView::setWandTolerance(int tolerance)
{
    if (m_wandTool)
        m_wandTool->setTolerance(tolerance);
    if (m_floodTool)
        m_floodTool->setTolerance(tolerance);
}

void CanvasView::setWandContiguous(bool contiguous)
{
    if (m_wandTool)
        m_wandTool->setContiguous(contiguous);
}

void CanvasView::openSelectionActionsMenu()
{
    if (!m_document || m_document->pixelSelection().isNull() || m_selectedId.isNull())
        return;
    const QPoint center = rect().center();
    QContextMenuEvent event(QContextMenuEvent::Mouse, center, mapToGlobal(center));
    contextMenuEvent(&event);
}

void CanvasView::setCloneRadius(int radius)
{
    if (m_cloneTool) {
        m_cloneTool->setRadius(radius);
        emit cloneRadiusChanged(m_cloneTool->radius());
    }
    update();
}

void CanvasView::setCloneHardness(qreal hardness)
{
    if (m_cloneTool)
        m_cloneTool->setHardness(hardness);
}

void CanvasView::setCloneOpacity(qreal opacity)
{
    if (m_cloneTool)
        m_cloneTool->setOpacity(opacity);
}

void CanvasView::setPaintBrush(int brushType)
{
    if (m_paintTool)
        m_paintTool->setBrushType(brushType);
    update();
}

void CanvasView::setPenStrokeColor(const QColor& color)
{
    if (m_penTool)
        m_penTool->setStrokeColor(color);
}

void CanvasView::setPenStrokeWidth(double width)
{
    if (m_penTool)
        m_penTool->setStrokeWidth(width);
}

void CanvasView::setQuickSelectTolerance(int tol)
{
    if (m_quickSelectTool)
        m_quickSelectTool->setTolerance(tol);
}

void CanvasView::setQuickSelectBrushSize(int size)
{
    if (m_quickSelectTool)
        m_quickSelectTool->setBrushSize(size);
}

int CanvasView::quickSelectBrushSize() const
{
    return m_quickSelectTool ? m_quickSelectTool->brushSize() : 0;
}

int CanvasView::liquifyBrushSize() const
{
    return m_liquifyTool ? m_liquifyTool->brushSize() : 0;
}

int CanvasView::historyBrushSize() const
{
    return m_historyBrushTool ? m_historyBrushTool->brushSize() : 0;
}

void CanvasView::setQuickSelectCombineMode(int mode)
{
    if (m_quickSelectTool)
        m_quickSelectTool->setCombineMode(mode);
}

void CanvasView::setSampleSize(int size)
{
    m_sampleSize = (size == 3 || size == 5 || size == 11 || size == 31) ? size : 1;
}

void CanvasView::setColorSamplers(const QVector<QPointF>& points)
{
    m_colorSamplers = points;
    while (m_colorSamplers.size() > 4)
        m_colorSamplers.removeLast();
    emit colorSamplersChanged();
    update();
}

void CanvasView::setBrushTipCursor(bool enabled)
{
    if (m_brushTipCursor == enabled)
        return;
    m_brushTipCursor = enabled;
    emit brushTipCursorChanged(enabled);
    update();
}

void CanvasView::zoomAtWidget(const QPointF& widgetPos, qreal factor)
{
    m_transform->zoomAt(widgetPos, factor);
    update();
}

void CanvasView::panByWidget(const QPointF& delta)
{
    m_transform->panBy(delta);
    update();
}

void CanvasView::zoomToDocRect(const QRectF& rect)
{
    if (rect.isEmpty() || size().width() <= 0 || size().height() <= 0)
        return;
    const double z = std::min(size().width() * 0.9 / rect.width(),
                              size().height() * 0.9 / rect.height());
    m_transform->zoomTo(z);
    m_transform->centerOn(rect.center());
    update();
}

void CanvasView::setHistorySnapshots(const QVector<LayerId>& assetIds)
{
    if (m_historyBrushTool)
        m_historyBrushTool->setSnapshots(assetIds);
}

void CanvasView::setHistorySnapshotIndex(int index)
{
    if (m_historyBrushTool)
        m_historyBrushTool->setSnapshotIndex(index);
}

void CanvasView::setHistoryBrushSize(int size)
{
    if (m_historyBrushTool)
        m_historyBrushTool->setBrushSize(size);
}

void CanvasView::setHistoryBrushOpacity(qreal opacity)
{
    if (m_historyBrushTool)
        m_historyBrushTool->setOpacity(opacity);
}

void CanvasView::setLiquifyMode(int mode)
{
    if (m_liquifyTool)
        m_liquifyTool->setMode(mode);
}

void CanvasView::setLiquifyBrushSize(int size)
{
    if (m_liquifyTool)
        m_liquifyTool->setBrushSize(size);
}

void CanvasView::setLiquifyStrength(qreal strength)
{
    if (m_liquifyTool)
        m_liquifyTool->setStrength(strength);
}

void CanvasView::setHealingHardness(qreal hardness)
{
    if (m_healingTool)
        m_healingTool->setHardness(hardness);
}

void CanvasView::setCloneAligned(bool aligned)
{
    if (m_cloneTool)
        m_cloneTool->setAligned(aligned);
}

void CanvasView::setWandFeather(int feather)
{
    if (m_wandTool)
        m_wandTool->setFeather(feather);
}

void CanvasView::setQuickSelectFeather(int feather)
{
    if (m_quickSelectTool)
        m_quickSelectTool->setFeather(feather);
}

void CanvasView::setFloodOpacity(qreal opacity)
{
    if (m_floodTool)
        m_floodTool->setOpacity(opacity);
}

void CanvasView::setWandCombineMode(int mode)
{
    if (m_wandTool)
        m_wandTool->setCombineMode(mode);
}

void CanvasView::setMarqueeCombineMode(int mode)
{
    if (m_marqueeTool)
        m_marqueeTool->setCombineMode(mode);
}

void CanvasView::setLassoCombineMode(int mode)
{
    if (m_lassoTool)
        m_lassoTool->setCombineMode(mode);
}

void CanvasView::setPenFillColor(const QColor& color)
{
    if (m_penTool)
        m_penTool->setFillColor(color);
}

void CanvasView::finishPenPath()
{
    if (m_penTool)
        m_penTool->finishPath(makeToolContext());
}

void CanvasView::cancelPenPath()
{
    if (m_penTool)
        m_penTool->cancel(makeToolContext());
}

void CanvasView::vectorToggleClosed()
{
    if (m_vectorNodeTool)
        m_vectorNodeTool->toggleClosed(makeToolContext());
}

void CanvasView::vectorDeleteNode()
{
    if (m_vectorNodeTool)
        m_vectorNodeTool->deleteSelectedNode(makeToolContext());
}

double CanvasView::marqueeFixedRatio() const
{
    return m_marqueeTool ? m_marqueeTool->fixedRatio() : 0.0;
}

double CanvasView::marqueeFixedWidth() const
{
    return m_marqueeTool ? m_marqueeTool->fixedWidth() : 0.0;
}

double CanvasView::marqueeFixedHeight() const
{
    return m_marqueeTool ? m_marqueeTool->fixedHeight() : 0.0;
}

void CanvasView::setPaintSpacing(qreal spacing)
{
    if (m_paintTool)
        m_paintTool->setSpacing(spacing);
}

void CanvasView::setPaintJitter(qreal jitter)
{
    if (m_paintTool)
        m_paintTool->setJitter(jitter);
}

void CanvasView::setPaintHardness(qreal hardness)
{
    if (m_paintTool)
        m_paintTool->setHardness(hardness);
}

void CanvasView::setPaintReplacementMode(int mode)
{
    if (m_paintTool)
        m_paintTool->setReplacementMode(mode);
}

void CanvasView::setPaintMixWetness(qreal wetness)
{
    if (m_paintTool)
        m_paintTool->setMixWetness(wetness);
}

void CanvasView::setPaintTexture(const QImage& texture)
{
    if (m_paintTool)
        m_paintTool->setTexture(texture);
}

void CanvasView::setPaintTextureScale(qreal scale)
{
    if (m_paintTool)
        m_paintTool->setTextureScale(scale);
}

void CanvasView::setPaintRotation(qreal degrees)
{
    if (m_paintTool)
        m_paintTool->setRotation(degrees);
}

void CanvasView::setPaintRotationJitter(qreal degrees)
{
    if (m_paintTool)
        m_paintTool->setRotationJitter(degrees);
}

void CanvasView::tabletEvent(QTabletEvent* event)
{
    // Caneta gráfica: traduzir para eventos de rato sintéticos com a pressão
    // guardada no contexto (o pipeline de ferramentas é mouse-based).
    const QTabletEvent::Type t = event->type();
    if (t == QTabletEvent::TabletPress || t == QTabletEvent::TabletMove) {
        if (event->pressure() > 0.0)
            m_tabletPressure = event->pressure();
    }
    QMouseEvent::Type type;
    switch (t) {
    case QTabletEvent::TabletPress: type = QEvent::MouseButtonPress; break;
    case QTabletEvent::TabletRelease: type = QEvent::MouseButtonRelease; break;
    default: type = QEvent::MouseMove; break;
    }
    QMouseEvent synthetic(type, event->position(), event->globalPosition(),
                          event->button(), event->buttons(), event->modifiers());
    if (type == QEvent::MouseButtonPress)
        mousePressEvent(&synthetic);
    else if (type == QEvent::MouseButtonRelease)
        mouseReleaseEvent(&synthetic);
    else
        mouseMoveEvent(&synthetic);
    if (t == QTabletEvent::TabletRelease)
        m_tabletPressure = 1.0;
    event->accept();
}

void CanvasView::setPaintColor(const QColor& color)
{
    if (m_paintTool)
        m_paintTool->setColor(color);
    if (m_floodTool)
        m_floodTool->setColor(color);
    update();
}

void CanvasView::setPaintSize(int size)
{
    if (m_paintTool) {
        m_paintTool->setSize(size);
        emit paintSizeChanged(m_paintTool->size());
    }
    update();
}

void CanvasView::setPaintOpacity(qreal opacity)
{
    if (m_paintTool)
        m_paintTool->setOpacity(opacity);
    update();
}

MarqueeTool* CanvasView::marqueeTool() const
{
    return m_marqueeTool.get();
}

GradientTool* CanvasView::gradientTool() const
{
    return m_gradientTool.get();
}

RetouchTool* CanvasView::retouchTool() const
{
    return m_retouchTool.get();
}

HealingTool* CanvasView::healingTool() const
{
    return m_healingTool.get();
}

void CanvasView::setMarqueeEllipse(bool ellipse)
{
    if (m_marqueeTool) m_marqueeTool->setEllipse(ellipse);
}

void CanvasView::setMarqueeFeather(int feather)
{
    if (m_marqueeTool) m_marqueeTool->setFeather(feather);
}

void CanvasView::setMarqueeFixedRatio(double ratio)
{
    if (m_marqueeTool) m_marqueeTool->setFixedRatio(ratio);
}

void CanvasView::setMarqueeFixedSize(double width, double height)
{
    if (m_marqueeTool) m_marqueeTool->setFixedSize(width, height);
}

void CanvasView::clearMarqueeFixedGeometry()
{
    if (m_marqueeTool) m_marqueeTool->clearFixedGeometry();
}

void CanvasView::setLassoPolygonal(bool polygonal)
{
    if (m_lassoTool) m_lassoTool->setPolygonal(polygonal);
}

void CanvasView::setLassoFeather(int feather)
{
    if (m_lassoTool) m_lassoTool->setFeather(feather);
}

void CanvasView::setLassoMagnetic(bool magnetic)
{
    if (m_lassoTool) m_lassoTool->setMagnetic(magnetic);
}

void CanvasView::setLassoMagneticRadius(int radius)
{
    if (m_lassoTool) m_lassoTool->setMagneticRadius(radius);
}

bool CanvasView::lassoPolygonal() const
{
    return m_lassoTool && m_lassoTool->isPolygonal();
}

int CanvasView::lassoFeather() const
{
    return m_lassoTool ? m_lassoTool->feather() : 0;
}

bool CanvasView::lassoMagnetic() const
{
    return m_lassoTool && m_lassoTool->isMagnetic();
}

int CanvasView::lassoMagneticRadius() const
{
    return m_lassoTool ? m_lassoTool->magneticRadius() : 12;
}


void CanvasView::setGradientRadial(bool radial)
{
    if (m_gradientTool) m_gradientTool->setRadial(radial);
}

void CanvasView::setGradientMode(int mode)
{
    if (m_gradientTool) m_gradientTool->setMode(mode);
}

void CanvasView::setGradientStartColor(const QColor& color)
{
    if (m_gradientTool) m_gradientTool->setStartColor(color);
}

void CanvasView::setGradientEndColor(const QColor& color)
{
    if (m_gradientTool) m_gradientTool->setEndColor(color);
}

void CanvasView::setGradientOpacity(qreal opacity)
{
    if (m_gradientTool) m_gradientTool->setOpacity(opacity);
}

void CanvasView::setRetouchMode(int mode)
{
    if (m_retouchTool) m_retouchTool->setMode(mode);
}

void CanvasView::setRetouchSize(int size)
{
    if (m_retouchTool) {
        m_retouchTool->setSize(size);
        emit retouchSizeChanged(m_retouchTool->size());
    }
}

void CanvasView::setRetouchStrength(qreal strength)
{
    if (m_retouchTool) m_retouchTool->setStrength(strength);
}

void CanvasView::setHealingMode(int mode)
{
    if (m_healingTool) m_healingTool->setMode(mode);
}

void CanvasView::setHealingRadius(int radius)
{
    if (m_healingTool) {
        m_healingTool->setRadius(radius);
        emit healingRadiusChanged(m_healingTool->radius());
    }
}

void CanvasView::setHealingStrength(qreal strength)
{
    if (m_healingTool) m_healingTool->setStrength(strength);
}

void CanvasView::openAiBackgroundRemoval(const LayerId& id)
{
    if (!m_document)
        return;
    Layer* layer = m_document->findLayer(id);
    if (!layer || layer->type() != LayerType::Image)
        return;

    auto* imgLayer = static_cast<ImageLayer*>(layer);
    const LayerId layerId = imgLayer->id();
    const QImage srcImg = m_document->assets().decodedImage(imgLayer->assetId);
    if (srcImg.isNull())
        return;

    AiBackgroundDialog dlg(srcImg, m_i18n, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const QImage result = dlg.finalImage();
    if (result.isNull() || result.size() != srcImg.size())
        return;
    // Re-resolve após o dialog aninhado: undo/async podem ter apagado a
    // camada enquanto estava aberto; o ponteiro `imgLayer` anterior seria
    // dangling. oldMask é lido agora (pode ter mudado no meio tempo).
    Layer* current = m_document ? m_document->findLayer(layerId) : nullptr;
    if (!current || current->type() != LayerType::Image)
        return;
    auto* currentImg = static_cast<ImageLayer*>(current);
    const QString cmdName = m_i18n ? m_i18n->t("editor", "canvas.command.aiBackground")
                                   : QStringLiteral("AI Background Removal");
    const QImage oldMask = currentImg->alphaMask;
    const QImage newMask = composeAlphaMask(oldMask, alphaMaskFromImage(result));
    if (m_history)
        m_history->execute(std::make_unique<LayerPropertyCommand<QImage>>(
            *m_document, layerId, cmdName,
            &Document::setLayerAlphaMask, oldMask, newMask));
    else
        m_document->setLayerAlphaMask(layerId, newMask);
    update();
}
bool CanvasView::isQuickAiRunning() const
{
    return m_quickAiThread && m_quickAiThread->isRunning();
}

void CanvasView::selectSubjectWithAi(const LayerId& id)
{
    if (!m_document)
        return;
    Layer* layer = m_document->findLayer(id);
    if (!layer || layer->type() != LayerType::Image)
        return;

    auto* imgLayer = static_cast<ImageLayer*>(layer);
    const QImage srcImg = m_document->assets().decodedImage(imgLayer->assetId);
    if (srcImg.isNull())
        return;

    // Modo seleção: recorte não-destrutivo. A silhueta vira uma seleção de
    // píxeis no espaço do bitmap da camada (mesmo espaço da varinha mágica
    // e da tesoura), fundida com a seleção atual quando existir — o cursor
    // do diálogo mantém Replace, e a fusão fina fica para a UI do canvas.
    AiBackgroundDialog dlg(srcImg, m_i18n, this, /*autoRunInference=*/true,
                           /*selectionMode=*/true);
    if (dlg.exec() != QDialog::Accepted)
        return;

    QImage selection = cc::SelectionEngine::fromAlphaMask(
        dlg.finalSelection(), srcImg.size(), m_document->pixelSelection(),
        cc::SelectionMode::Replace);
    if (selection.isNull())
        return;

    const QString cmdName = m_i18n
        ? m_i18n->t("editor", "canvas.command.selectSubject")
        : QStringLiteral("Select Subject (AI)");
    cc::executeSetPixelSelection(*m_document, m_history, std::move(selection), cmdName);
    update();
}

void CanvasView::removeBackgroundAiQuick(const LayerId& id)
{
    if (!m_document)
        return;
    Layer* layer = m_document->findLayer(id);
    if (!layer || layer->type() != LayerType::Image)
        return;

    // Photocraft: locks bloqueiam a remoção de fundo por IA também.
    if (!m_document->effectiveLocks(id).pixels
        && !m_document->effectiveLocks(id).all) {
        // ok, sem locks
    } else {
        emit statusMessageRequested(
            m_i18n ? m_i18n->t("editor", "canvas.status.layerLocked")
                   : QStringLiteral("The layer is locked (image pixels)."));
        return;
    }

    auto* imgLayer = static_cast<ImageLayer*>(layer);
    const QImage srcImg = m_document->assets().decodedImage(imgLayer->assetId);
    if (srcImg.isNull())
        return;

    // Se já havia uma tarefa em execução, cancela cooperativamente e agenda a próxima sem travar a UI
    if (m_quickAiThread && m_quickAiThread->isRunning()) {
        m_pendingQuickAiLayerId = id;
        if (m_quickAiCancelFlag) {
            m_quickAiCancelFlag->store(true);
        }
        return;
    }

    m_pendingQuickAiLayerId = LayerId();
    m_quickAiCancelFlag = std::make_shared<std::atomic<bool>>(false);
    auto cancelFlag = m_quickAiCancelFlag;

    emit quickAiBusyChanged(true);

    const QString processingMsg = m_i18n ? m_i18n->t("editor", "canvas.status.aiQuickProcessing")
                                         : QStringLiteral("⏳ Removing background with AI in background...");
    emit statusMessageRequested(processingMsg);

    const LayerId layerId = id;
    const LayerId oldAssetId = imgLayer->assetId;
    const int oldW = imgLayer->naturalWidth;
    const int oldH = imgLayer->naturalHeight;
    const AffineTransform oldT = layer->transform;

    QPointer<CanvasView> self(this);

    auto* thread = QThread::create([self, cancelFlag, layerId, oldAssetId, oldW, oldH, oldT, srcImg]() {
        // Modelo leve primeiro (u2netp/u2net rodam com entrada 320px — muito mais
        // rápidos na CPU que o ISNet de 1024px); cai no padrão se não houver.
        // A sessão vem do cache (sharedInstance): antes cada clique recarregava
        // o ONNX do zero, deixando o "quick AI" com vários segundos de delay.
        QString modelPath = BackgroundRemover::findModelPath(QStringLiteral("u2netp.onnx"));
        if (modelPath.isEmpty())
            modelPath = BackgroundRemover::findModelPath(QStringLiteral("u2net.onnx"));
        if (modelPath.isEmpty())
            modelPath = BackgroundRemover::findModelPath();

        const auto remover = BackgroundRemover::sharedInstance(modelPath);
        const bool loaded = remover && remover->isLoaded();
        QImage rawAlpha;
        QString inferenceError;
        const QImage result = loaded
            ? remover->removeBackground(srcImg, cancelFlag.get(), {}, &rawAlpha, &inferenceError)
            : QImage();
        // removeBackground devolve a ENTRADA em caso de erro — só é sucesso de
        // verdade se a máscara bruta da IA veio junto, sem erro e no tamanho certo.
        const bool ok = !cancelFlag->load() && loaded && !result.isNull()
            && !rawAlpha.isNull() && inferenceError.isEmpty()
            && result.size() == srcImg.size();

        if (cancelFlag->load())
            return;

        QMetaObject::invokeMethod(qApp, [self, cancelFlag, layerId, oldAssetId, oldW, oldH, oldT, result, ok, loaded]() {
            if (!self || cancelFlag->load())
                return;

            if (!ok || !self->m_document || result.isNull()) {
                const QString failMsg = !loaded
                    ? (self->m_i18n ? self->m_i18n->t("editor", "canvas.status.aiQuickNoModel")
                                    : QStringLiteral("No AI model found. Install an ONNX model (e.g. u2netp.onnx) in ~/.local/share/bg-remover/models or next to the app."))
                    : (self->m_i18n ? self->m_i18n->t("editor", "canvas.status.aiQuickFailed")
                                    : QStringLiteral("Failed to remove background with AI."));
                emit self->statusMessageRequested(failMsg);
                return;
            }
            const QString cmdName = self->m_i18n ? self->m_i18n->t("editor", "canvas.command.aiBackgroundQuick")
                                                 : QStringLiteral("AI Background Removal (Quick)");
            Layer* currentLayer = self->m_document->findLayer(layerId);
            if (currentLayer && currentLayer->type() == LayerType::Image
                && result.size() == QSize(oldW, oldH)) {
                auto* imageLayer = static_cast<ImageLayer*>(currentLayer);
                const QImage oldMask = imageLayer->alphaMask;
                const QImage newMask = composeAlphaMask(oldMask, alphaMaskFromImage(result));
                if (self->m_history)
                    self->m_history->execute(std::make_unique<LayerPropertyCommand<QImage>>(
                        *self->m_document, layerId, cmdName,
                        &Document::setLayerAlphaMask, oldMask, newMask));
            }
            const QString successMsg = self->m_i18n ? self->m_i18n->t("editor", "canvas.status.aiQuickSuccess")
                                                   : QStringLiteral("✓ Background removed successfully with AI!");
            emit self->statusMessageRequested(successMsg);
            self->update();
        });
    });

    m_quickAiThread = thread;
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [self, thread]() {
        if (!self)
            return;
        // Só limpa se for ESTE thread: um finished atrasado (queued) de um
        // thread antigo não pode anular o ponteiro do thread novo — senão
        // começavamos threads concorrentes na mesma sessão ONNX (Run não é
        // thread-safe).
        if (self->m_quickAiThread != thread)
            return;
        self->m_quickAiThread = nullptr;
        if (!self->m_pendingQuickAiLayerId.isNull()) {
            const LayerId nextId = self->m_pendingQuickAiLayerId;
            self->m_pendingQuickAiLayerId = LayerId();
            self->removeBackgroundAiQuick(nextId);
        } else {
            emit self->quickAiBusyChanged(false);
        }
    });
    thread->start();
}

} // namespace cc
