#include "canvasoverlayrenderer.h"
#include "designtokens.h"
#include "core/image/ImageProcessing.h"

#include <QFontMetrics>
#include <QLineF>
#include <QPolygonF>
#include <QVector>
#include <QtMath>
#include <algorithm>
#include <limits>

namespace cc {

namespace {

// Cache do warp de prévia: a deformação COMPLETA por pixel (Newton + LUTs)
// é pesada demais para rodar em cada repaint (exposições de janela, hover…).
// Recalcula só quando os pontos ou a logo mudam. UI thread apenas.
struct MockupPreviewCache {
    QPolygonF points;
    QImage logo;
    bool freeShape = false;
    QImage image;
    QPointF topLeft;
    bool valid = false;
};
} // namespace

void CanvasOverlayRenderer::drawSelection(QPainter* painter,
                                          const CanvasHandles& handles,
                                          bool isLocked)
{
    if (!handles.valid)
        return;

    painter->save();
    painter->resetTransform();
    const QColor accent = isLocked ? QColor(0xe7, 0x4c, 0x3c) : Design::Accent();

    QPen pen(accent, 1.0);
    if (isLocked)
        pen.setStyle(Qt::DashLine);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    QPolygonF box;
    box << handles.points[0] << handles.points[1] << handles.points[2] << handles.points[3];
    painter->drawPolygon(box);

    painter->setPen(QPen(accent, 1.0));
    for (int i = 0; i < 8; ++i) {
        const QRectF rect(handles.points[i] - QPointF(3, 3), QSizeF(6, 6));
        painter->setBrush(isLocked ? QColor(0xff, 0xdd, 0xdd) : Qt::white);
        painter->drawRoundedRect(rect, 2.0, 2.0);
    }
    if (!isLocked) {
        painter->setBrush(accent);
        painter->drawEllipse(handles.points[8], 4, 4);
    }
    painter->restore();
}

void CanvasOverlayRenderer::drawMultiSelection(QPainter* painter,
                                               const QVector<CanvasHandles>& handleSets)
{
    painter->save();
    painter->resetTransform();
    const QColor accent(0x2f, 0x6f, 0xed);
    QPen dashed(accent, 1.0, Qt::DashLine);
    painter->setPen(dashed);
    painter->setBrush(Qt::NoBrush);

    for (const auto& set : handleSets) {
        if (!set.valid)
            continue;
        QPolygonF box;
        box << set.points[0] << set.points[1] << set.points[2] << set.points[3];
        painter->drawPolygon(box);
    }
    painter->restore();
}

void CanvasOverlayRenderer::drawRubberBand(QPainter* painter,
                                           const QPointF& startDocPos,
                                           const QPointF& currentDocPos,
                                           const QTransform& toDevice)
{
    painter->save();
    const QPointF p1 = toDevice.map(startDocPos);
    const QPointF p2 = toDevice.map(currentDocPos);
    const QRectF rect = QRectF(p1, p2).normalized();

    painter->resetTransform();
    QColor selFill = Design::Accent();
    selFill.setAlpha(35);
    painter->setPen(QPen(Design::Accent(), 1.0, Qt::DashLine));
    painter->setBrush(selFill);
    painter->drawRect(rect);
    painter->restore();
}

void CanvasOverlayRenderer::drawGrid(QPainter* painter,
                                     int docW,
                                     int docH,
                                     int gridSpacing,
                                     const QTransform& toDevice)
{
    if (gridSpacing <= 0 || docW <= 0 || docH <= 0)
        return;

    painter->save();
    painter->resetTransform();

    QPen gridPen(QColor(0xff, 0xff, 0xff, 22), 0);
    painter->setPen(gridPen);
    painter->setBrush(Qt::NoBrush);

    // Culling do viewport: desenha apenas as linhas que intersectam a tela
    const QTransform inv = toDevice.inverted();
    const QRectF visibleDoc = inv.mapRect(QRectF(painter->viewport())).intersected(QRectF(0, 0, docW, docH));
    if (visibleDoc.isEmpty()) {
        painter->restore();
        return;
    }

    const int startX = qMax(0, static_cast<int>(std::floor(visibleDoc.left() / gridSpacing)) * gridSpacing);
    const int endX = qMin(docW, static_cast<int>(std::ceil(visibleDoc.right() / gridSpacing)) * gridSpacing);
    const int startY = qMax(0, static_cast<int>(std::floor(visibleDoc.top() / gridSpacing)) * gridSpacing);
    const int endY = qMin(docH, static_cast<int>(std::ceil(visibleDoc.bottom() / gridSpacing)) * gridSpacing);

    for (int x = startX; x <= endX; x += gridSpacing) {
        const QPointF p1 = toDevice.map(QPointF(x, visibleDoc.top()));
        const QPointF p2 = toDevice.map(QPointF(x, visibleDoc.bottom()));
        painter->drawLine(p1, p2);
    }
    for (int y = startY; y <= endY; y += gridSpacing) {
        const QPointF p1 = toDevice.map(QPointF(visibleDoc.left(), y));
        const QPointF p2 = toDevice.map(QPointF(visibleDoc.right(), y));
        painter->drawLine(p1, p2);
    }
    painter->restore();
}

void CanvasOverlayRenderer::drawPixelGrid(QPainter* painter,
                                          int docW,
                                          int docH,
                                          const QTransform& toDevice,
                                          bool darkTheme)
{
    if (docW <= 0 || docH <= 0)
        return;

    painter->save();
    painter->resetTransform();

    // Grade sutil de 1px por pixel para precisão cirúrgica no zoom alto (Figma / Photoshop style)
    const QColor pixelGridColor = darkTheme ? QColor(0xff, 0xff, 0xff, 18)
                                            : QColor(0x00, 0x00, 0x00, 20);
    painter->setPen(QPen(pixelGridColor, 0));
    painter->setBrush(Qt::NoBrush);

    const QTransform inv = toDevice.inverted();
    const QRectF visibleDoc = inv.mapRect(QRectF(painter->viewport())).intersected(QRectF(0, 0, docW, docH));
    if (visibleDoc.isEmpty()) {
        painter->restore();
        return;
    }

    const int startX = qMax(0, static_cast<int>(std::floor(visibleDoc.left())));
    const int endX = qMin(docW, static_cast<int>(std::ceil(visibleDoc.right())));
    const int startY = qMax(0, static_cast<int>(std::floor(visibleDoc.top())));
    const int endY = qMin(docH, static_cast<int>(std::ceil(visibleDoc.bottom())));

    for (int x = startX; x <= endX; ++x) {
        const QPointF p1 = toDevice.map(QPointF(x, visibleDoc.top()));
        const QPointF p2 = toDevice.map(QPointF(x, visibleDoc.bottom()));
        painter->drawLine(p1, p2);
    }
    for (int y = startY; y <= endY; ++y) {
        const QPointF p1 = toDevice.map(QPointF(visibleDoc.left(), y));
        const QPointF p2 = toDevice.map(QPointF(visibleDoc.right(), y));
        painter->drawLine(p1, p2);
    }
    painter->restore();
}

void CanvasOverlayRenderer::drawSafeZones(QPainter* painter,
                                          int docW,
                                          int docH,
                                          int safeZoneMode,
                                          const QTransform& toDevice)
{
    if (safeZoneMode == 0 || docW <= 0 || docH <= 0)
        return;

    painter->save();
    painter->resetTransform();

    const double w = double(docW);
    const double h = double(docH);

    QPen zonePen(QColor(0xff, 0x44, 0x44, 160), 1.5, Qt::DashDotLine);
    painter->setPen(zonePen);
    painter->setBrush(Qt::NoBrush);
    QFont labelFont = painter->font();
    labelFont.setPointSize(9);
    labelFont.setBold(true);
    painter->setFont(labelFont);

    auto drawZoneRect = [&](double x, double y, double zw, double zh, const QString& label, const QColor& fillColor = QColor(0, 0, 0, 0)) {
        const QRectF docRect(x, y, zw, zh);
        const QPolygonF screenPoly = toDevice.map(QPolygonF(docRect));
        painter->setPen(zonePen);
        painter->setBrush(fillColor.alpha() == 0 ? Qt::NoBrush : QBrush(fillColor));
        painter->drawPolygon(screenPoly);
        if (!label.isEmpty()) {
            const QPointF labelPos = toDevice.map(QPointF(x + 6, y + 16));
            const QFontMetrics metrics(labelFont);
            const QRectF textRect = metrics.boundingRect(label);
            const QRectF background(labelPos.x() - 3.0, labelPos.y() - metrics.ascent(),
                                    textRect.width() + 6.0, metrics.height());
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(20, 20, 30, 150));
            painter->drawRoundedRect(background, 3.0, 3.0);
            painter->setPen(QColor(0xff, 0x99, 0x99));
            painter->drawText(labelPos, label);
        }
    };

    switch (safeZoneMode) {
    case 1: {
        const double margin = w * 0.05;
        drawZoneRect(margin, margin, w - 2 * margin, h - 2 * margin,
                     QStringLiteral("YouTube Safe Title Margin"));
        const double tsW = 140.0;
        const double tsH = 44.0;
        drawZoneRect(w - tsW - 16, h - tsH - 16, tsW, tsH,
                     QStringLiteral("Timestamp [0:00]"), QColor(255, 68, 68, 45));
        break;
    }
    case 2: {
        if (w != h) {
            const double side = std::min(w, h);
            const double x = (w - side) / 2.0;
            const double y = (h - side) / 2.0;
            drawZoneRect(x, y, side, side, QStringLiteral("Feed Grid (1:1)"), QColor(50, 150, 255, 20));
        }
        const double m = std::min(w, h) * 0.08;
        drawZoneRect(m, m, w - 2 * m, h - 2 * m, QStringLiteral("Instagram Safe"));
        break;
    }
    case 3: {
        const double topH = h * 0.085;
        drawZoneRect(0, 0, w, topH, QStringLiteral("Header / Status"), QColor(255, 68, 68, 40));
        const double botH = h * 0.17;
        drawZoneRect(0, h - botH, w, botH, QStringLiteral("Caption / Sound"), QColor(255, 68, 68, 40));
        const double rightW = w * 0.15;
        drawZoneRect(w - rightW, topH, rightW, h - topH - botH,
                     QStringLiteral("Buttons"), QColor(255, 68, 68, 40));
        const double safeMargin = w * 0.08;
        drawZoneRect(safeMargin, topH + 20, w - rightW - safeMargin * 1.5,
                     h - topH - botH - 40, QStringLiteral("Core Safe Zone"));
        break;
    }
    }
    painter->restore();
}

void CanvasOverlayRenderer::drawMockupPlacement(QPainter* painter,
                                                const QVector<QPointF>& mockupCorners,
                                                const QTransform& toDevice,
                                                const QImage& logo,
                                                bool freeShape)
{
    painter->save();
    painter->resetTransform();
    // O contorno da prévia segue os pontos marcados na ordem de clique
    // (número i = i-ésimo clique); o WARP usa os 4 cantos extremos.
    QPolygonF screen;
    for (const QPointF& point : mockupCorners)
        screen << toDevice.map(point);

    QColor mkFill = Design::Accent();
    mkFill.setAlpha(32);
    painter->setPen(QPen(Design::Accent(), 2.0, Qt::DashLine));
    painter->setBrush(mkFill);
    if (screen.size() >= 3)
        painter->drawPolygon(screen);
    else if (screen.size() == 2)
        painter->drawLine(screen[0], screen[1]);

    // Prévia ao vivo: usa EXATAMENTE a mesma função do resultado final
    // (ImageProcessing::mockupWarp) — projetiva com 4 pontos, Coons com 5+.
    // Antes o preview esticava o logo ao RETÂNGULO delimitador dos pontos,
    // ignorando a marcação: o que se via durante a marcação não correspondia
    // nem aos pontos nem ao resultado ("não funciona conforme previsto").
    // Custo: o warp só é recalculado quando pontos/logo mudam (por clique,
    // não por repaint), então não há custo contínuo.
    if (!logo.isNull() && mockupCorners.size() >= 4) {
        static MockupPreviewCache cache;
        bool same = cache.valid
                 && cache.logo.cacheKey() == logo.cacheKey()
                 && cache.freeShape == freeShape
                 && cache.points.size() == mockupCorners.size();
        for (int i = 0; same && i < cache.points.size(); ++i)
            same = (cache.points[i] == mockupCorners[i]);
        if (!same) {
            QImage warpLogo = logo;
            // Prévia: em forma livre o warp é por pixel (Newton por ponto) —
            // numa marcação grande isso travaria a UI. Reduz a logo só para
            // a PRÉVIA (o resultado final é sempre full-res).
            if (freeShape) {
                const int maxSide = 320;
                if (warpLogo.width() > maxSide || warpLogo.height() > maxSide)
                    warpLogo = warpLogo.scaled(maxSide, maxSide, Qt::KeepAspectRatio,
                                               Qt::SmoothTransformation);
            }
            const auto warp = ImageProcessing::mockupWarp(
                warpLogo, QPolygonF(mockupCorners), freeShape);
            cache.points = mockupCorners;
            cache.logo = logo;
            cache.freeShape = freeShape;
            cache.image = warp.image;
            cache.topLeft = warp.topLeft;
            cache.valid = true;
        }
        if (!cache.image.isNull()) {
            // Escala doc->tela derivada do próprio transform.
            const QPointF origin = toDevice.map(QPointF(0, 0));
            const QPointF unit = toDevice.map(QPointF(1, 0));
            const qreal scale = QLineF(origin, unit).length();
            if (scale > 0.0) {
                // topLeft já inclui a margem do warp: desenhar por ele
                // garante preview == resultado final.
                painter->drawImage(QRectF(toDevice.map(cache.topLeft),
                                          QSizeF(cache.image.width() * scale,
                                                 cache.image.height() * scale)),
                                   cache.image);
            }
        }
    }
    for (int i = 0; i < screen.size(); ++i) {
        painter->setBrush(Qt::white);
        painter->drawEllipse(screen[i], 5, 5);
        painter->setBrush(QColor(0x22, 0xa6, 0xf2));
        painter->drawText(screen[i] + QPointF(8, -8), QString::number(i + 1));
    }
    const QString help = QStringLiteral("MOCKUP: %1 pontos (4 cantos = perspectiva) — duplo clique/Enter confirma — botão direito cancela")
        .arg(mockupCorners.size());
    QFont font = painter->font();
    font.setBold(true);
    font.setPointSize(10);
    painter->setFont(font);
    const QRectF message(14, 14, 430, 30);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(15, 23, 42, 220));
    painter->drawRoundedRect(message, 6, 6);
    painter->setPen(Qt::white);
    painter->drawText(message, Qt::AlignCenter, help);
    painter->restore();
}

void CanvasOverlayRenderer::drawSnapGuides(QPainter* painter,
                                           int docW,
                                           int docH,
                                           const QList<GuideLine>& guides,
                                           double zoom,
                                           const QTransform& toDevice)
{
    if (guides.isEmpty() || docW <= 0 || docH <= 0)
        return;

    painter->save();
    painter->resetTransform();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const double marginDoc = 40.0 / std::max(0.01, zoom);

    QPen shadowPen(QColor(0, 0, 0, 140));
    shadowPen.setWidthF(3.0);
    shadowPen.setCosmetic(true);

    QPen guidePen(QColor(0xff, 0x00, 0x7f));
    guidePen.setWidthF(1.5);
    guidePen.setStyle(Qt::DashLine);
    guidePen.setCosmetic(true);

    for (const GuideLine& guide : guides) {
        QPointF p1;
        QPointF p2;

        if (guide.isVertical()) {
            p1 = toDevice.map(QPointF(guide.axisPosition, -marginDoc));
            p2 = toDevice.map(QPointF(guide.axisPosition, double(docH) + marginDoc));
        } else {
            p1 = toDevice.map(QPointF(-marginDoc, guide.axisPosition));
            p2 = toDevice.map(QPointF(double(docW) + marginDoc, guide.axisPosition));
        }

        painter->setPen(shadowPen);
        painter->drawLine(p1, p2);

        painter->setPen(guidePen);
        painter->drawLine(p1, p2);
    }

    painter->restore();
}

void CanvasOverlayRenderer::drawWebSlices(QPainter* painter,
                                           const std::vector<WebSlice>& slices,
                                           const QTransform& toDevice)
{
    if (slices.empty())
        return;

    painter->save();
    painter->resetTransform();

    // Cor por fatia (cicla): rectângulo tracejado + etiqueta com nome e
    // formato, para o utilizador perceber o que cada uma exporta.
    static const QColor kPalette[] = {
        QColor(0x43, 0x78, 0xff), QColor(0x22, 0xc5, 0x5e),
        QColor(0xf5, 0x9e, 0x0b), QColor(0xec, 0x48, 0x99),
        QColor(0x8b, 0x5c, 0xf6), QColor(0x14, 0xb8, 0xa6),
    };

    QFont labelFont = painter->font();
    labelFont.setPointSize(9);
    labelFont.setBold(true);

    for (size_t i = 0; i < slices.size(); ++i) {
        const WebSlice& slice = slices[i];
        if (slice.rect.isNull() || slice.rect.isEmpty())
            continue;

        const QColor color = kPalette[i % (sizeof(kPalette) / sizeof(kPalette[0]))];
        QPen pen(color, 1.5, Qt::DashLine);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);

        const QRectF screenRect = toDevice.mapRect(slice.rect);
        painter->drawRect(screenRect);

        // Etiqueta com o nome (ou id) e o formato de exportação.
        const QString label = QStringLiteral("%1 [%2]")
                .arg(slice.name.isEmpty() ? slice.id.left(8) : slice.name,
                     slice.exportFormat.toUpper());
        painter->setFont(labelFont);
        const QFontMetrics fm(labelFont);
        const int textWidth = fm.horizontalAdvance(label) + 8;
        QRectF labelRect(screenRect.left(), screenRect.top() - 16, textWidth, 16);
        if (labelRect.top() < 0)
            labelRect.moveTop(screenRect.top() + 2);   // não sai da vista
        const double maxLabelLeft = std::max(0.0, static_cast<double>(painter->device()->width() - textWidth));
        labelRect.setLeft(std::clamp<double>(labelRect.left(), 0.0, maxLabelLeft));
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(color.red(), color.green(), color.blue(), 190));
        painter->drawRoundedRect(labelRect, 3, 3);
        painter->setPen(Qt::white);
        painter->drawText(labelRect, Qt::AlignCenter, label);
    }

    painter->restore();
}

QImage CanvasOverlayRenderer::buildSelectionOverlay(const QImage& mask, int antsPhase)
{
    // Véu subtil sobre a área selecionada (torna-a legível em qualquer
    // fundo — antes só a fronteira era desenhada, e em fotos claras ou
    // escuras a selecção "desaparecia") + antenas preto/branco, que
    // garantem contraste sobre qualquer cor.
    QImage selectionOverlay(mask.size(), QImage::Format_ARGB32);
    selectionOverlay.fill(Qt::transparent);
    if (mask.isNull())
        return selectionOverlay;

    const int h = mask.height();
    const int w = mask.width();
    const QRgb tint = qRgba(0x43, 0x78, 0xff, 26);   // accent a ~10%
    constexpr int kSelectedThreshold = 8;

    for (int y = 0; y < h; ++y) {
        QRgb* dst = reinterpret_cast<QRgb*>(selectionOverlay.scanLine(y));
        const uchar* src = mask.constScanLine(y);
        const uchar* upRow = (y > 0) ? mask.constScanLine(y - 1) : src;
        const uchar* downRow = (y + 1 < h) ? mask.constScanLine(y + 1) : src;

        for (int x = 0; x < w; ++x) {
            const uchar here = src[x];
            if (here >= kSelectedThreshold)
                dst[x] = tint;
            const uchar left = x > 0 ? src[x - 1] : here;
            const uchar right = (x + 1 < w) ? src[x + 1] : here;
            const uchar up = upRow[x];
            const uchar down = downRow[x];
            const bool edge = qAbs(int(here) - int(left)) > 20
                           || qAbs(int(here) - int(right)) > 20
                           || qAbs(int(here) - int(up)) > 20
                           || qAbs(int(here) - int(down)) > 20;

            if (edge) {
                dst[x] = (((x + y) / 3 + antsPhase) % 2)
                    ? qRgba(255, 255, 255, 255)
                    : qRgba(0, 0, 0, 255);
            }
        }
    }
    return selectionOverlay;
}

void CanvasOverlayRenderer::drawPixelSelectionOutline(QPainter* painter,
                                                      const ImageLayer* layer,
                                                      const QImage& pixelSelection,
                                                      const QImage& sourceImage,
                                                      const QTransform& toDevice,
                                                      QImage* cachedOverlay,
                                                      int antsPhase)
{
    // painter incluído: a função também DESENHA o resultado, por isso um
    // ponteiro nulo crasharia (apanhado por um teste que passava null).
    if (!painter || !layer || pixelSelection.isNull() || sourceImage.isNull()
        || pixelSelection.size() != sourceImage.size())
        return;

    // Caminho rápido: o caller trouxe o contorno já construído (a malha
    // preto/branco só depende da máscara, não da câmera).
    if (cachedOverlay && !cachedOverlay->isNull()
        && cachedOverlay->size() == pixelSelection.size()) {
        painter->save();
        painter->setTransform(layer->transform.matrix(layer->contentBounds()) * toDevice);
        painter->drawImage(QPointF(0, 0), *cachedOverlay);
        painter->restore();
        return;
    }

    // Caminho lento: constrói a malha (era feito em CADA pintura).
    const QImage selectionOverlay = buildSelectionOverlay(pixelSelection, antsPhase);

    if (cachedOverlay)
        *cachedOverlay = selectionOverlay;

    painter->save();
    painter->setTransform(layer->transform.matrix(layer->contentBounds()) * toDevice);
    painter->drawImage(QPointF(0, 0), selectionOverlay);
    painter->restore();
}

void CanvasOverlayRenderer::drawDocumentSelectionOutline(QPainter* painter,
                                                         const QImage& pixelSelection,
                                                         const QTransform& docToDevice,
                                                         QImage* cachedOverlay,
                                                         int antsPhase)
{
    if (!painter || pixelSelection.isNull())
        return;

    if (cachedOverlay && !cachedOverlay->isNull()
        && cachedOverlay->size() == pixelSelection.size()) {
        painter->save();
        painter->setTransform(docToDevice);
        painter->drawImage(QPointF(0, 0), *cachedOverlay);
        painter->restore();
        return;
    }

    const QImage selectionOverlay = buildSelectionOverlay(pixelSelection, antsPhase);
    if (cachedOverlay)
        *cachedOverlay = selectionOverlay;

    painter->save();
    painter->setTransform(docToDevice);
    painter->drawImage(QPointF(0, 0), selectionOverlay);
    painter->restore();
}

void CanvasOverlayRenderer::drawGuides(QPainter* painter,
                                        int docW,
                                        int docH,
                                        const std::vector<Guide>& guides,
                                        const QTransform& toDevice)
{
    if (guides.empty() || docW <= 0 || docH <= 0)
        return;

    painter->save();
    painter->resetTransform();

    QPen pen(QColor(0x00, 0xb7, 0xeb, 220)); // cyan
    pen.setWidthF(1.0);
    pen.setStyle(Qt::DashLine);
    pen.setCosmetic(true);
    painter->setPen(pen);

    const double minX = toDevice.inverted().map(QPointF(0, 0)).x();
    const double maxX = toDevice.inverted().map(QPointF(1e9, 0)).x();
    const double minY = toDevice.inverted().map(QPointF(0, 0)).y();
    const double maxY = toDevice.inverted().map(QPointF(0, 1e9)).y();

    for (const Guide& g : guides) {
        if (g.horizontal) {
            if (g.position < minY || g.position > maxY)
                continue;
            const double devY = toDevice.map(QPointF(0, g.position)).y();
            painter->drawLine(QPointF(0, devY), QPointF(1e9, devY));
        } else {
            if (g.position < minX || g.position > maxX)
                continue;
            const double devX = toDevice.map(QPointF(g.position, 0)).x();
            painter->drawLine(QPointF(devX, 0), QPointF(devX, 1e9));
        }
    }
    painter->restore();
}

QPair<double, double> CanvasOverlayRenderer::rulerSteps(double zoom)
{
    const double z = std::max(1e-6, std::abs(zoom));
    for (int exp = -3; exp <= 9; ++exp) {
        const double base = std::pow(10.0, exp);
        for (double m : {1.0, 2.0, 5.0}) {
            const double major = m * base;
            if (major * z >= 64.0)
                return {major / 5.0, major};
        }
    }
    return {20000.0, 100000.0};
}

void CanvasOverlayRenderer::drawRulers(QPainter* painter,
                                        const QSize& widgetSize,
                                        const QTransform& docToDevice,
                                        int rulerSize,
                                        bool darkTheme)
{
    if (rulerSize <= 0 || widgetSize.isEmpty())
        return;

    painter->save();
    painter->resetTransform();

    const QColor bg = darkTheme ? QColor(0x2b, 0x2d, 0x30) : QColor(0xee, 0xee, 0xee);
    const QColor fg = darkTheme ? QColor(0xb0, 0xb5, 0xbd) : QColor(0x40, 0x42, 0x45);
    const QColor major = darkTheme ? QColor(0xd0, 0xd4, 0xda) : QColor(0x20, 0x22, 0x24);

    // faixas
    painter->fillRect(QRectF(0, 0, widgetSize.width(), rulerSize), bg);
    painter->fillRect(QRectF(0, 0, rulerSize, widgetSize.height()), bg);
    // canto
    painter->fillRect(QRectF(0, 0, rulerSize, rulerSize),
                      darkTheme ? QColor(0x23, 0x24, 0x27) : QColor(0xe0, 0xe0, 0xe0));

    QTransform inv = docToDevice.inverted();
    const double x0 = inv.map(QPointF(rulerSize, 0)).x();
    const double x1 = inv.map(QPointF(widgetSize.width(), 0)).x();
    const double y0 = inv.map(QPointF(0, rulerSize)).y();
    const double y1 = inv.map(QPointF(0, widgetSize.height())).y();

    QPen minorPen(fg);
    minorPen.setWidthF(1.0);
    minorPen.setCosmetic(true);
    QPen majorPen(major);
    majorPen.setWidthF(1.0);
    majorPen.setCosmetic(true);
    painter->setFont(QFont(painter->font().family(), 7));

    // Passos adaptativos ao zoom (1/2/5x10^n): com passo fixo de 10/100
    // as marcas colapsavam a zooms baixos e rareavam a zooms altos.
    const double zoomFactor = std::hypot(docToDevice.m11(), docToDevice.m12());
    const auto [minorStep, majorStep] = rulerSteps(zoomFactor);
    auto isMajorAt = [majorStep](double v) {
        const double r = std::fmod(std::abs(v), majorStep);
        return r < 1e-9 || std::abs(r - majorStep) < 1e-9;
    };
    auto formatVal = [](double v) {
        return QString::number(v, 'g', 10);
    };
    // régua horizontal (topo)
    for (double docX = std::floor(x0 / minorStep) * minorStep; docX <= x1; docX += minorStep) {
        const double devX = docToDevice.map(QPointF(docX, 0)).x();
        const bool isMajor = isMajorAt(docX);
        painter->setPen(isMajor ? majorPen : minorPen);
        const double len = isMajor ? rulerSize * 0.7 : rulerSize * 0.4;
        painter->drawLine(QPointF(devX, rulerSize), QPointF(devX, rulerSize - len));
        if (isMajor && devX > rulerSize)
            painter->drawText(QPointF(devX + 2, rulerSize - 3), formatVal(docX));
    }
    // régua vertical (esquerda)
    for (double docY = std::floor(y0 / minorStep) * minorStep; docY <= y1; docY += minorStep) {
        const double devY = docToDevice.map(QPointF(0, docY)).y();
        const bool isMajor = isMajorAt(docY);
        painter->setPen(isMajor ? majorPen : minorPen);
        const double len = isMajor ? rulerSize * 0.7 : rulerSize * 0.4;
        painter->drawLine(QPointF(rulerSize, devY), QPointF(rulerSize - len, devY));
        if (isMajor && devY > rulerSize)
            painter->drawText(QPointF(2, devY - 2), formatVal(docY));
    }
    painter->restore();
}

} // namespace cc
