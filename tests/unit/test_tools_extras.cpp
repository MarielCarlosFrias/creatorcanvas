#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTest>

#include <cstring>

#include "core/Document.h"
#include "core/history/CommandStack.h"
#include "core/image/ImageProcessing.h"
#include "core/layers/Layer.h"
#include "tools/MarqueeTool.h"
#include "tools/QuickSelectTool.h"
#include "tools/EffectBrushTools.h"
#include "tools/FrameTool.h"
#include "tools/LassoTool.h"
#include "core/selection/SelectionOperations.h"
#include "core/selection/SelectionState.h"
#include "core/commands/SelectionCommands.h"
#include "tools/PaintTool.h"
#include "tools/PaintExtras.h"
#include "tools/HealingTool.h"
#include "tools/PenTool.h"
#include "tools/VectorNodeTool.h"
#include "tools/CropTool.h"
#include "tools/ViewTools.h"
#include "tools/RasterTools.h"
#include "rendering/CanvasRenderer.h"

#include <QPainter>

using namespace cc;

namespace {

/// Documento com uma camada de imagem cujo bitmap é mapeado 1:1 no
/// espaço do documento (transform identity) — simplifica os testes.
std::unique_ptr<ImageLayer> makeImageLayer(Document& doc, int w, int h,
                                           const QImage& bitmap)
{
    auto layer = std::make_unique<ImageLayer>();
    layer->assetId = doc.assets().addImage(bitmap);
    layer->naturalWidth = w;
    layer->naturalHeight = h;
    layer->transform.position = QPointF(w / 2.0, h / 2.0); // matrix = identidade
    return layer;
}

QMouseEvent makeMouse(QEvent::Type type, const QPointF& pos,
                      Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    // ctor local+global (o de 5 argumentos está deprecado no Qt 6.10)
    return QMouseEvent(type, pos, pos, Qt::LeftButton, Qt::LeftButton, mods);
}

int diffPixels(const QImage& a, const QImage& b)
{
    if (a.size() != b.size())
        return -1;
    int diff = 0;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x)
            if (a.pixel(x, y) != b.pixel(x, y))
                ++diff;
    return diff;
}

} // namespace

class TestToolsExtras final : public QObject
{
    Q_OBJECT

private slots:
    void toolProperties()
    {
        MarqueeTool marquee;
        QCOMPARE(marquee.type(), CanvasToolType::Marquee);
        marquee.setEllipse(true);
        QVERIFY(marquee.isEllipse());
        marquee.setFeather(500);
        QCOMPARE(marquee.feather(), 50); // clampado

        GradientTool gradient;
        QCOMPARE(gradient.type(), CanvasToolType::Gradient);
        gradient.setRadial(true);
        QVERIFY(gradient.isRadial());
        gradient.setOpacity(0.0);
        QVERIFY(gradient.opacity() >= 0.05); // clampado

        RetouchTool retouch;
        QCOMPARE(retouch.type(), CanvasToolType::Retouch);
        retouch.setMode(3);
        QCOMPARE(retouch.mode(), 3);
        retouch.setSize(0);
        QVERIFY(retouch.size() >= 2);

        HealingTool healing;
        QCOMPARE(healing.type(), CanvasToolType::Healing);
        healing.setMode(1);
        QCOMPARE(healing.mode(), 1);
        healing.setRadius(10000);
        QVERIFY(healing.radius() <= 400);
    }

    void selectionShapesAndCombine()
    {
        const QSize size(40, 30);
        const QImage rectSel = ImageProcessing::makeShapeSelection(
            size, QRectF(10, 10, 20, 10), false);
        QCOMPARE(rectSel.size(), size);
        QCOMPARE(rectSel.format(), QImage::Format_Alpha8);
        QVERIFY(rectSel.constScanLine(12)[15] > 200);  // dentro
        QVERIFY(rectSel.constScanLine(2)[2] == 0);     // fora

        const QImage ellipseSel = ImageProcessing::makeShapeSelection(
            size, QRectF(10, 10, 20, 10), true);
        QVERIFY(ellipseSel.constScanLine(15)[20] > 100); // centro
        QVERIFY(ellipseSel.constScanLine(11)[11] == 0);  // canto do bbox (fora da elipse)

        // Feather suaviza a borda
        const QImage feathered = ImageProcessing::makeShapeSelection(
            size, QRectF(10, 10, 20, 10), false, 4);
        QVERIFY(feathered.constScanLine(10)[15] < 255);
        QVERIFY(feathered.constScanLine(10)[15] > 0);

        // União e diferença
        const QImage left = ImageProcessing::makeShapeSelection(size, QRectF(0, 0, 20, 30), false);
        const QImage right = ImageProcessing::makeShapeSelection(size, QRectF(20, 0, 20, 30), false);
        const QImage united = ImageProcessing::combineSelections(left, right, false);
        QVERIFY(united.constScanLine(5)[2] > 200);
        QVERIFY(united.constScanLine(5)[37] > 200);
        const QImage subtracted = ImageProcessing::combineSelections(united, right, true);
        QVERIFY(subtracted.constScanLine(5)[2] > 200);
        QVERIFY(subtracted.constScanLine(5)[37] == 0);
    }

    void gradientChangesPixels()
    {
        QImage base(40, 20, QImage::Format_ARGB32_Premultiplied);
        base.fill(QColor(30, 30, 30));
        const QImage out = ImageProcessing::paintGradient(
            base, QPointF(0, 10), QPointF(39, 10), QColor(255, 0, 0),
            QColor(0, 0, 255), ImageProcessing::GradientMode::Linear, 1.0);
        QCOMPARE(out.size(), base.size());
        const QColor left = QColor::fromRgba(qUnpremultiply(out.pixel(0, 10)));
        const QColor right = QColor::fromRgba(qUnpremultiply(out.pixel(39, 10)));
        QVERIFY(left.red() > right.red());
        QVERIFY(right.blue() > left.blue());
        QVERIFY(diffPixels(base, out) > 0);
    }

    void gradientRespectsSelectionMask()
    {
        QImage base(40, 20, QImage::Format_ARGB32_Premultiplied);
        base.fill(Qt::black);
        const QImage mask = ImageProcessing::makeShapeSelection(
            base.size(), QRectF(0, 0, 20, 20), false);
        const QImage out = ImageProcessing::paintGradient(
            base, QPointF(0, 10), QPointF(39, 10), Qt::white, Qt::white,
            ImageProcessing::GradientMode::Linear, 1.0, mask);
        QVERIFY(QColor::fromRgba(qUnpremultiply(out.pixel(5, 10))).red() > 200);
        QVERIFY(QColor::fromRgba(qUnpremultiply(out.pixel(35, 10))).red() < 40);
    }

    void paintCommitsOnlyInsideActiveSelection()
    {
        Document doc(40, 30);
        QImage bitmap(40, 30, QImage::Format_ARGB32_Premultiplied);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 40, 30, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        QImage selection(bitmap.size(), QImage::Format_Alpha8);
        selection.fill(0);
        for (int y = 8; y < 22; ++y)
            std::memset(selection.scanLine(y) + 10, 255, 15);
        doc.setPixelSelection(selection);

        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        PaintTool tool;
        tool.setColor(Qt::red);
        tool.setSize(8);

        // O gesto passa por dentro e por fora da seleção. O commit deve
        // preservar os pixels externos, mesmo que a prévia os tenha tocado.
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(5, 15));
        auto move = makeMouse(QEvent::MouseMove, QPointF(30, 15));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(30, 15));
        tool.mousePress(&press, QPointF(5, 15), ctx);
        tool.mouseMove(&move, QPointF(30, 15), ctx);
        tool.mouseRelease(&release, QPointF(30, 15), ctx);

        const auto* resultLayer = static_cast<const ImageLayer*>(doc.findLayer(layerId));
        const QImage result = doc.assets().decodedImage(resultLayer->assetId);
        QCOMPARE(result.pixel(5, 15), bitmap.pixel(5, 15));
        QVERIFY(result.pixel(16, 15) != bitmap.pixel(16, 15));
        QCOMPARE(result.pixel(30, 15), bitmap.pixel(30, 15));
    }

    void marqueeCreatesDocumentSelection()
    {
        Document doc(40, 30);
        QImage bitmap(40, 30, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 40, 30, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        MarqueeTool tool;
        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;

        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(5, 5));
        auto move = makeMouse(QEvent::MouseMove, QPointF(25, 20));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(25, 20));
        tool.mousePress(&press, QPointF(5, 5), ctx);
        tool.mouseMove(&move, QPointF(25, 20), ctx);
        tool.mouseRelease(&release, QPointF(25, 20), ctx);

        const QImage sel = doc.pixelSelection();
        QVERIFY(!sel.isNull());
        QCOMPARE(sel.size(), QSize(40, 30));
        QVERIFY(sel.constScanLine(10)[10] > 200); // dentro do retângulo
        QVERIFY(sel.constScanLine(2)[2] == 0);    // fora
    }

    void mixerBrushBlendsBoundaryColors()
    {
        // Mixer reservoir: starting on black and crossing into white leaves
        // intermediate grey at the boundary (colour is picked up & mixed).
        Document doc(60, 30);
        QImage bitmap(60, 30, QImage::Format_ARGB32);
        for (int y = 0; y < 30; ++y)
            for (int x = 0; x < 60; ++x)
                bitmap.setPixel(x, y, x < 30 ? qRgb(0, 0, 0) : qRgb(255, 255, 255));
        auto layer = makeImageLayer(doc, 60, 30, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.requestUpdate = [] {};

        PaintTool tool;
        tool.setBrushType(static_cast<int>(ImageProcessing::BrushType::MixerBrush));
        tool.setSize(8);
        tool.setOpacity(1.0);
        tool.setMixWetness(0.5);
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(10, 15));
        auto move = makeMouse(QEvent::MouseMove, QPointF(50, 15));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(50, 15));
        tool.mousePress(&press, QPointF(10, 15), ctx);
        tool.mouseMove(&move, QPointF(50, 15), ctx);
        tool.mouseRelease(&release, QPointF(50, 15), ctx);

        const auto* result = static_cast<const ImageLayer*>(doc.findLayer(layerId));
        const QImage out = doc.assets().decodedImage(result->assetId);
        const int boundary = qRed(out.pixel(30, 15));
        QVERIFY2(boundary > 60 && boundary < 200,
                 qPrintable(QStringLiteral("boundary red=%1").arg(boundary)));
        QVERIFY(qRed(out.pixel(10, 15)) < 60); // start stays black
    }

    void mixerReservoirDepletesOverLongStroke()
    {
        // Wetness 0: reservoir never refills, so a long stroke fades out
        // (far pixels deposit far less black than near ones).
        Document doc(60, 30);
        QImage bitmap(60, 30, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        for (int y = 0; y < 30; ++y)
            for (int x = 0; x < 12; ++x)
                bitmap.setPixel(x, y, qRgb(0, 0, 0));
        auto layer = makeImageLayer(doc, 60, 30, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.requestUpdate = [] {};

        PaintTool tool;
        tool.setBrushType(static_cast<int>(ImageProcessing::BrushType::MixerBrush));
        tool.setSize(8);
        tool.setOpacity(1.0);
        tool.setMixWetness(0.0);
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(6, 15));
        auto move = makeMouse(QEvent::MouseMove, QPointF(54, 15));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(54, 15));
        tool.mousePress(&press, QPointF(6, 15), ctx);
        tool.mouseMove(&move, QPointF(54, 15), ctx);
        tool.mouseRelease(&release, QPointF(54, 15), ctx);

        const auto* result = static_cast<const ImageLayer*>(doc.findLayer(layerId));
        const QImage out = doc.assets().decodedImage(result->assetId);
        const int nearRed = qRed(out.pixel(8, 15));
        const int farRed = qRed(out.pixel(52, 15));
        QVERIFY2(nearRed < 80, qPrintable(QStringLiteral("near=%1").arg(nearRed)));
        QVERIFY2(farRed > nearRed + 60, qPrintable(QStringLiteral("near=%1 far=%2").arg(nearRed).arg(farRed)));
    }

    void cloneAlignedContinuesAcrossStrokes()
    {
        // Aligned: the second stroke keeps the source offset from the first
        // (source resumes where it stopped), instead of restarting at the
        // original source point.
        Document doc(80, 40);
        QImage bitmap(80, 40, QImage::Format_ARGB32);
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 80; ++x)
                bitmap.setPixel(x, y, qRgb(x * 3, 0, 0));
        auto layer = makeImageLayer(doc, 80, 40, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.requestUpdate = [] {};

        CloneStampTool tool;
        tool.setRadius(6);
        tool.setHardness(1.0);
        tool.setOpacity(1.0);
        tool.setAligned(true);

        auto altPress = makeMouse(QEvent::MouseButtonPress, QPointF(10, 20), Qt::AltModifier);
        auto press1 = makeMouse(QEvent::MouseButtonPress, QPointF(40, 20));
        auto move1 = makeMouse(QEvent::MouseMove, QPointF(50, 20));
        auto rel1 = makeMouse(QEvent::MouseButtonRelease, QPointF(50, 20));
        auto press2 = makeMouse(QEvent::MouseButtonPress, QPointF(60, 20));
        auto rel2 = makeMouse(QEvent::MouseButtonRelease, QPointF(60, 20));
        tool.mousePress(&altPress, QPointF(10, 20), ctx); // source = (10,20)
        tool.mousePress(&press1, QPointF(40, 20), ctx);
        tool.mouseMove(&move1, QPointF(50, 20), ctx);
        tool.mouseRelease(&rel1, QPointF(50, 20), ctx);
        tool.mousePress(&press2, QPointF(60, 20), ctx);
        tool.mouseRelease(&rel2, QPointF(60, 20), ctx);

        const auto* result = static_cast<const ImageLayer*>(doc.findLayer(layerId));
        const QImage out = doc.assets().decodedImage(result->assetId);
        // Aligned: source at second press = 60-30=30 -> red ~= 90.
        // (Restarting at the original source would give red ~= 30.)
        QVERIFY2(qRed(out.pixel(60, 20)) > 65,
                 qPrintable(QStringLiteral("red=%1").arg(qRed(out.pixel(60, 20)))));
    }

    void cropDragCreatesNewRect()
    {
        Document doc(100, 80);
        QImage bitmap(100, 80, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 100, 80, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.requestUpdate = [] {};

        CropTool tool;
        tool.activate(ctx);
        tool.setCropRect(QRectF(30, 30, 40, 40));
        // Press outside the current crop rect but inside the image: new drag.
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(10, 10));
        auto move = makeMouse(QEvent::MouseMove, QPointF(45, 55));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(45, 55));
        tool.mousePress(&press, QPointF(10, 10), ctx);
        tool.mouseMove(&move, QPointF(45, 55), ctx);
        tool.mouseRelease(&release, QPointF(45, 55), ctx);
        QCOMPARE(tool.cropRect(), QRectF(10, 10, 35, 45));
    }

    void marqueeEscapeCancelsDragNotSelection()
    {
        Document doc(40, 30);
        QImage bitmap(40, 30, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 40, 30, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        MarqueeTool tool;
        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.requestUpdate = [] {};

        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(5, 5));
        auto move = makeMouse(QEvent::MouseMove, QPointF(25, 20));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(25, 20));
        tool.mousePress(&press, QPointF(5, 5), ctx);
        tool.mouseMove(&move, QPointF(25, 20), ctx);
        tool.mouseRelease(&release, QPointF(25, 20), ctx);
        QVERIFY(!doc.pixelSelection().isNull());

        // Second drag aborted with Esc: existing selection must survive.
        auto press2 = makeMouse(QEvent::MouseButtonPress, QPointF(2, 2));
        auto move2 = makeMouse(QEvent::MouseMove, QPointF(15, 15));
        auto release2 = makeMouse(QEvent::MouseButtonRelease, QPointF(15, 15));
        tool.mousePress(&press2, QPointF(2, 2), ctx);
        tool.mouseMove(&move2, QPointF(15, 15), ctx);
        QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        tool.keyPress(&esc, ctx);
        tool.mouseRelease(&release2, QPointF(15, 15), ctx);

        const QImage sel = doc.pixelSelection();
        QVERIFY(!sel.isNull());
        QVERIFY(sel.constScanLine(10)[10] > 200); // original selection intact
    }

    void spotHealHardnessShapesEdge()
    {
        QImage base(64, 32, QImage::Format_ARGB32_Premultiplied);
        base.fill(QColor(60, 60, 60));
        // Isolated red pixels at the centre and near the rim: the heal's
        // average-offset compensation stays ~0, so the falloff weight is
        // directly observable at the rim pixel.
        base.setPixelColor(16, 16, QColor(240, 20, 20));
        base.setPixelColor(25, 16, QColor(240, 20, 20));
        const QImage hard = ImageProcessing::spotHeal(
            base, QPoint(16, 16), QPoint(48, 16), 10, 1.0, 1.0);
        const QImage soft = ImageProcessing::spotHeal(
            base, QPoint(16, 16), QPoint(48, 16), 10, 1.0, 0.0);
        // Near the rim (9px of 10): hard heals strongly, soft barely.
        const int hardEdge = qRed(hard.pixel(25, 16));
        const int softEdge = qRed(soft.pixel(25, 16));
        QVERIFY2(hardEdge < softEdge - 40,
                 qPrintable(QStringLiteral("hard=%1 soft=%2").arg(hardEdge).arg(softEdge)));
        QVERIFY(qRed(hard.pixel(16, 16)) < 80); // centre healed either way
    }

    void zoomAltDragScalesZoomOut()
    {
        ToolContext ctx;
        qreal factor = 0.0;
        bool called = false;
        ctx.zoomAtWidget = [&](const QPointF&, qreal f) { factor = f; called = true; };
        ctx.requestUpdate = [] {};

        ZoomTool tool;
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(100, 100));
        auto move = makeMouse(QEvent::MouseMove, QPointF(220, 100));
        auto releaseAlt = makeMouse(QEvent::MouseButtonRelease, QPointF(220, 100), Qt::AltModifier);
        tool.mousePress(&press, QPointF(100, 100), ctx);
        tool.mouseMove(&move, QPointF(220, 100), ctx);
        tool.mouseRelease(&releaseAlt, QPointF(220, 100), ctx);
        QVERIFY(called);
        // Drag of 120px -> factor^-1 = clamp(120/60)=2 -> zoom factor 0.5
        QVERIFY(factor > 0.4 && factor < 0.6);
    }

    void frameShiftDragCreatesOverExisting()
    {
        Document doc(100, 80);
        ToolContext ctx;
        ctx.document = &doc;
        ctx.requestUpdate = [] {};
        int fillCalls = 0;
        ctx.requestFrameFill = [&fillCalls](const LayerId&) { ++fillCalls; };

        FrameTool tool;
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(10, 10));
        auto move = makeMouse(QEvent::MouseMove, QPointF(50, 40));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(50, 40));
        tool.mousePress(&press, QPointF(10, 10), ctx);
        tool.mouseMove(&move, QPointF(50, 40), ctx);
        tool.mouseRelease(&release, QPointF(50, 40), ctx);

        // Shift+drag starting INSIDE the frame creates a second frame
        // instead of opening the fill dialog.
        auto pressShift = makeMouse(QEvent::MouseButtonPress, QPointF(20, 20), Qt::ShiftModifier);
        auto move2 = makeMouse(QEvent::MouseMove, QPointF(80, 70));
        auto release2 = makeMouse(QEvent::MouseButtonRelease, QPointF(80, 70));
        tool.mousePress(&pressShift, QPointF(20, 20), ctx);
        tool.mouseMove(&move2, QPointF(80, 70), ctx);
        tool.mouseRelease(&release2, QPointF(80, 70), ctx);

        int frames = 0;
        for (const auto& child : doc.rootGroup()->children)
            if (child->type() == LayerType::Frame)
                ++frames;
        QCOMPARE(frames, 2);
        QCOMPARE(fillCalls, 0);
    }

    void paintShiftClickDrawsStraightLine()
    {
        // Classic brush behaviour: after a dot/stroke, Shift+click paints a
        // straight segment from the previous stroke end to the click.
        Document doc(60, 30);
        QImage bitmap(60, 30, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 60, 30, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.requestUpdate = [] {};

        PaintTool tool;
        tool.setColor(Qt::black);
        tool.setSize(4);
        tool.setOpacity(1.0);
        auto press1 = makeMouse(QEvent::MouseButtonPress, QPointF(10, 15));
        auto rel1 = makeMouse(QEvent::MouseButtonRelease, QPointF(10, 15));
        tool.mousePress(&press1, QPointF(10, 15), ctx);
        tool.mouseRelease(&rel1, QPointF(10, 15), ctx);

        auto pressShift = makeMouse(QEvent::MouseButtonPress, QPointF(50, 15), Qt::ShiftModifier);
        auto rel2 = makeMouse(QEvent::MouseButtonRelease, QPointF(50, 15));
        tool.mousePress(&pressShift, QPointF(50, 15), ctx);
        tool.mouseRelease(&rel2, QPointF(50, 15), ctx);

        const auto* result = static_cast<const ImageLayer*>(doc.findLayer(layerId));
        const QImage out = doc.assets().decodedImage(result->assetId);
        QVERIFY2(qRed(out.pixel(30, 15)) < 60,
                 qPrintable(QStringLiteral("midline red=%1").arg(qRed(out.pixel(30, 15)))));
        QVERIFY(qRed(out.pixel(30, 5)) > 200); // off the line: untouched
    }

    void retouchShiftClickBlursStraightLine()
    {
        // Dot on the black side, then Shift+click across the edge: the
        // blur segment between them softens the edge midpoint.
        Document doc(60, 30);
        QImage bitmap(60, 30, QImage::Format_ARGB32);
        for (int y = 0; y < 30; ++y)
            for (int x = 0; x < 60; ++x)
                bitmap.setPixel(x, y, x < 30 ? qRgb(0, 0, 0) : qRgb(255, 255, 255));
        auto layer = makeImageLayer(doc, 60, 30, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.requestUpdate = [] {};

        RetouchTool tool;
        tool.setMode(0); // Blur
        tool.setSize(24);
        tool.setStrength(1.0);
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(10, 15));
        auto rel = makeMouse(QEvent::MouseButtonRelease, QPointF(10, 15));
        tool.mousePress(&press, QPointF(10, 15), ctx);
        tool.mouseRelease(&rel, QPointF(10, 15), ctx);
        auto pressShift = makeMouse(QEvent::MouseButtonPress, QPointF(50, 15), Qt::ShiftModifier);
        auto rel2 = makeMouse(QEvent::MouseButtonRelease, QPointF(50, 15));
        tool.mousePress(&pressShift, QPointF(50, 15), ctx);
        tool.mouseRelease(&rel2, QPointF(50, 15), ctx);

        const auto* result = static_cast<const ImageLayer*>(doc.findLayer(layerId));
        const QImage out = doc.assets().decodedImage(result->assetId);
        const int mid = qRed(out.pixel(30, 15));
        QVERIFY2(mid > 40 && mid < 215, qPrintable(QStringLiteral("edge mid=%1").arg(mid)));
    }

    void historyBrushShiftClickPaintsStraightLine()
    {
        Document doc(60, 30);
        QImage black(60, 30, QImage::Format_ARGB32);
        black.fill(Qt::black);
        auto layer = makeImageLayer(doc, 60, 30, black);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));
        QImage white(60, 30, QImage::Format_ARGB32);
        white.fill(Qt::white);
        const LayerId snapshotAsset = doc.assets().addImage(white);

        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.requestUpdate = [] {};

        HistoryBrushTool tool;
        tool.setSnapshots({snapshotAsset});
        tool.setBrushSize(6);
        tool.setOpacity(1.0);
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(10, 15));
        auto rel = makeMouse(QEvent::MouseButtonRelease, QPointF(10, 15));
        tool.mousePress(&press, QPointF(10, 15), ctx);
        tool.mouseRelease(&rel, QPointF(10, 15), ctx);
        auto pressShift = makeMouse(QEvent::MouseButtonPress, QPointF(50, 15), Qt::ShiftModifier);
        auto rel2 = makeMouse(QEvent::MouseButtonRelease, QPointF(50, 15));
        tool.mousePress(&pressShift, QPointF(50, 15), ctx);
        tool.mouseRelease(&rel2, QPointF(50, 15), ctx);

        const auto* result = static_cast<const ImageLayer*>(doc.findLayer(layerId));
        const QImage out = doc.assets().decodedImage(result->assetId);
        QVERIFY2(qRed(out.pixel(30, 15)) > 200,
                 qPrintable(QStringLiteral("mid line red=%1").arg(qRed(out.pixel(30, 15)))));
        QVERIFY(qRed(out.pixel(30, 3)) < 60);
    }

    void tabletPressureScalesStrokeOpacity()
    {
        // ctx.eventPressure (tablet) multiplies stroke opacity: a 0.4
        // pressure dot on white lands far lighter than a full-pressure one.
        auto paintDot = [](qreal pressure) {
            Document doc(40, 40);
            QImage bitmap(40, 40, QImage::Format_ARGB32);
            bitmap.fill(Qt::white);
            auto layer = makeImageLayer(doc, 40, 40, bitmap);
            const LayerId layerId = layer->id();
            doc.addLayer(std::move(layer));
            ToolContext ctx;
            ctx.document = &doc;
            ctx.selectedLayerId = layerId;
            ctx.eventPressure = pressure;
            PaintTool tool;
            tool.setColor(Qt::black);
            tool.setSize(8);
            tool.setOpacity(1.0);
            auto press = makeMouse(QEvent::MouseButtonPress, QPointF(20, 20));
            auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(20, 20));
            tool.mousePress(&press, QPointF(20, 20), ctx);
            tool.mouseRelease(&release, QPointF(20, 20), ctx);
            const auto* result = static_cast<const ImageLayer*>(doc.findLayer(layerId));
            return doc.assets().decodedImage(result->assetId).pixel(20, 20);
        };
        const QRgb full = paintDot(1.0);
        const QRgb light = paintDot(0.4);
        QVERIFY(qRed(full) < 60);
        QVERIFY(qRed(light) > 120 && qRed(light) < 210);
    }

    void frameToolCreatesFrameLayer()
    {
        Document doc(100, 80);
        ToolContext ctx;
        ctx.document = &doc;
        ctx.requestUpdate = [] {};

        FrameTool tool;
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(10, 10));
        auto move = makeMouse(QEvent::MouseMove, QPointF(50, 40));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(50, 40));
        tool.mousePress(&press, QPointF(10, 10), ctx);
        tool.mouseMove(&move, QPointF(50, 40), ctx);
        tool.mouseRelease(&release, QPointF(50, 40), ctx);

        const Layer* found = nullptr;
        for (const auto& child : doc.rootGroup()->children) {
            if (child->type() == LayerType::Frame)
                found = child.get();
        }
        QVERIFY(found != nullptr);
        const auto* frame = static_cast<const FrameLayer*>(found);
        QCOMPARE(frame->frameRect, QRectF(0, 0, 40, 30));
        QVERIFY(frame->imageAssetId.isNull());
    }

    void historyBrushPaintsFromSnapshot()
    {
        Document doc(40, 40);
        QImage black(40, 40, QImage::Format_ARGB32);
        black.fill(Qt::black);
        auto layer = makeImageLayer(doc, 40, 40, black);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        QImage white(40, 40, QImage::Format_ARGB32);
        white.fill(Qt::white);
        const LayerId snapshotAsset = doc.assets().addImage(white);

        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.requestUpdate = [] {};

        HistoryBrushTool tool;
        tool.setSnapshots({snapshotAsset});
        tool.setBrushSize(12);
        tool.setOpacity(1.0);
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(20, 20));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(20, 20));
        tool.mousePress(&press, QPointF(20, 20), ctx);
        tool.mouseRelease(&release, QPointF(20, 20), ctx);

        const auto* result = static_cast<const ImageLayer*>(doc.findLayer(layerId));
        const QImage out = doc.assets().decodedImage(result->assetId);
        QVERIFY(qRed(out.pixel(20, 20)) > 200); // painted back from the white state
        QVERIFY(qRed(out.pixel(2, 2)) < 60);    // untouched corner stays black
    }

    void liquifyForwardWarpPushesPixels()
    {
        Document doc(60, 30);
        QImage bitmap(60, 30, QImage::Format_ARGB32);
        for (int y = 0; y < 30; ++y)
            for (int x = 0; x < 60; ++x)
                bitmap.setPixel(x, y, x < 30 ? qRgb(0, 0, 0) : qRgb(255, 255, 255));
        auto layer = makeImageLayer(doc, 60, 30, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.requestUpdate = [] {};

        LiquifyTool tool;
        tool.setMode(0); // Forward Warp
        tool.setBrushSize(20);
        tool.setStrength(1.0);
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(28, 15));
        auto move = makeMouse(QEvent::MouseMove, QPointF(48, 15));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(48, 15));
        tool.mousePress(&press, QPointF(28, 15), ctx);
        tool.mouseMove(&move, QPointF(48, 15), ctx);
        tool.mouseRelease(&release, QPointF(48, 15), ctx);

        const auto* result = static_cast<const ImageLayer*>(doc.findLayer(layerId));
        const QImage out = doc.assets().decodedImage(result->assetId);
        // Content pushed right: just right of the old edge now samples black.
        QVERIFY(qRed(out.pixel(35, 15)) < 128);
        QVERIFY(qRed(out.pixel(55, 15)) > 200); // far right untouched
    }

    void cropAltDragAdjustsFromCenter()
    {
        // Alt while dragging the BR crop handle: the TL corner moves
        // symmetrically (box grows from its centre).
        Document doc(100, 80);
        QImage bitmap(100, 80, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 100, 80, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.requestUpdate = [] {};

        CropTool tool;
        tool.activate(ctx);
        tool.setCropRect(QRectF(30, 30, 40, 40)); // centre (50,50), BR at (70,70)
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(70, 70));
        auto moveAlt = makeMouse(QEvent::MouseMove, QPointF(80, 75), Qt::AltModifier);
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(80, 75));
        tool.mousePress(&press, QPointF(70, 70), ctx);
        tool.mouseMove(&moveAlt, QPointF(80, 75), ctx);
        tool.mouseRelease(&release, QPointF(80, 75), ctx);
        // BR (+10,+5) from centre -> box (20,25)..(80,75).
        QCOMPARE(tool.cropRect(), QRectF(20, 25, 60, 50));
    }

    void marqueeAltMidDragCentersRect()
    {
        // Alt pressed MID-drag (not at press, where it means subtract):
        // the rect grows centred on the start point.
        Document doc(60, 50);
        QImage bitmap(60, 50, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 60, 50, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        MarqueeTool tool;
        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.requestUpdate = [] {};

        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(30, 25));
        auto moveAlt = makeMouse(QEvent::MouseMove, QPointF(40, 30), Qt::AltModifier);
        auto releaseAlt = makeMouse(QEvent::MouseButtonRelease, QPointF(40, 30), Qt::AltModifier);
        tool.mousePress(&press, QPointF(30, 25), ctx);
        tool.mouseMove(&moveAlt, QPointF(40, 30), ctx);
        tool.mouseRelease(&releaseAlt, QPointF(40, 30), ctx);

        const QImage sel = doc.pixelSelection();
        QVERIFY(!sel.isNull());
        QVERIFY2(sel.constScanLine(22)[22] > 200,
                 qPrintable(QStringLiteral("sel size=%1x%2 p22=%3 p35=%4 p45=%5")
                                .arg(sel.width()).arg(sel.height())
                                .arg(int(sel.constScanLine(22)[22]))
                                .arg(int(sel.constScanLine(28)[35]))
                                .arg(int(sel.constScanLine(35)[45]))));
        QVERIFY(sel.constScanLine(28)[35] > 200);  // ...and (40,30)
        QVERIFY(sel.constScanLine(35)[45] == 0);   // outside both interpretations
    }

    void liquifyShiftClickWarpsAlongSegment()
    {
        // Dot-press (no warp in Forward mode), then Shift+click across the
        // edge: stamps along the segment push the edge right.
        Document doc(60, 30);
        QImage bitmap(60, 30, QImage::Format_ARGB32);
        for (int y = 0; y < 30; ++y)
            for (int x = 0; x < 60; ++x)
                bitmap.setPixel(x, y, x < 30 ? qRgb(0, 0, 0) : qRgb(255, 255, 255));
        auto layer = makeImageLayer(doc, 60, 30, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.requestUpdate = [] {};

        LiquifyTool tool;
        tool.setMode(0);
        tool.setBrushSize(20);
        tool.setStrength(1.0);
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(28, 15));
        auto rel = makeMouse(QEvent::MouseButtonRelease, QPointF(28, 15));
        tool.mousePress(&press, QPointF(28, 15), ctx);
        tool.mouseRelease(&rel, QPointF(28, 15), ctx);
        auto pressShift = makeMouse(QEvent::MouseButtonPress, QPointF(48, 15), Qt::ShiftModifier);
        auto rel2 = makeMouse(QEvent::MouseButtonRelease, QPointF(48, 15));
        tool.mousePress(&pressShift, QPointF(48, 15), ctx);
        tool.mouseRelease(&rel2, QPointF(48, 15), ctx);

        const auto* result = static_cast<const ImageLayer*>(doc.findLayer(layerId));
        const QImage out = doc.assets().decodedImage(result->assetId);
        QVERIFY2(qRed(out.pixel(35, 15)) < 128,
                 qPrintable(QStringLiteral("pushed edge red=%1").arg(qRed(out.pixel(35, 15)))));
    }

    void quickSelectionGrowsAlongEdgesAndSubtracts()
    {
        Document doc(60, 30);
        QImage bitmap(60, 30, QImage::Format_ARGB32);
        for (int y = 0; y < 30; ++y)
            for (int x = 0; x < 60; ++x)
                bitmap.setPixel(x, y, x < 30 ? qRgb(0, 0, 0) : qRgb(255, 255, 255));
        auto layer = makeImageLayer(doc, 60, 30, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.requestUpdate = [] {};

        QuickSelectTool tool;
        tool.setTolerance(10);
        tool.setBrushSize(12);
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(10, 15));
        auto move = makeMouse(QEvent::MouseMove, QPointF(20, 15));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(20, 15));
        tool.mousePress(&press, QPointF(10, 15), ctx);
        tool.mouseMove(&move, QPointF(20, 15), ctx);
        tool.mouseRelease(&release, QPointF(20, 15), ctx);

        QImage sel = doc.pixelSelection();
        QVERIFY(!sel.isNull());
        QCOMPARE(sel.size(), QSize(60, 30));
        QVERIFY(sel.constScanLine(15)[15] > 200); // painted black side selected
        QVERIFY(sel.constScanLine(15)[50] == 0);  // white side untouched

        // Latched subtract removes what it paints over.
        tool.setCombineMode(1);
        auto press2 = makeMouse(QEvent::MouseButtonPress, QPointF(14, 15));
        auto release2 = makeMouse(QEvent::MouseButtonRelease, QPointF(16, 15));
        tool.mousePress(&press2, QPointF(14, 15), ctx);
        tool.mouseRelease(&release2, QPointF(16, 15), ctx);
        sel = doc.pixelSelection();
        QVERIFY(sel.constScanLine(15)[15] == 0);
    }

    void marqueeFixedSizePreviewAndLatchedSubtract()
    {
        Document doc(100, 80);
        QImage bitmap(100, 80, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 100, 80, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        MarqueeTool tool;
        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.requestUpdate = [] {};

        // Fixed size: dragging far beyond 30x20 still commits 30x20 at start.
        tool.setFixedSize(30, 20);
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(10, 10));
        auto move = makeMouse(QEvent::MouseMove, QPointF(90, 70));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(90, 70));
        tool.mousePress(&press, QPointF(10, 10), ctx);
        tool.mouseMove(&move, QPointF(90, 70), ctx);
        tool.mouseRelease(&release, QPointF(90, 70), ctx);

        QImage sel = doc.pixelSelection();
        QVERIFY(!sel.isNull());
        QVERIFY(sel.constScanLine(11)[11] > 200);   // inside fixed rect
        QVERIFY(sel.constScanLine(11)[45] == 0);    // beyond fixed width
        QVERIFY(sel.constScanLine(35)[11] == 0);    // beyond fixed height

        // Latched subtract (no modifiers): a new drag removes its area.
        tool.setFixedSize(0, 0);
        tool.setCombineMode(2); // subtract
        auto press2 = makeMouse(QEvent::MouseButtonPress, QPointF(20, 15));
        auto release2 = makeMouse(QEvent::MouseButtonRelease, QPointF(35, 25));
        tool.mousePress(&press2, QPointF(20, 15), ctx);
        tool.mouseRelease(&release2, QPointF(35, 25), ctx);
        sel = doc.pixelSelection();
        QVERIFY(!sel.isNull());
        QVERIFY(sel.constScanLine(20)[25] == 0);    // subtracted overlap
        QVERIFY(sel.constScanLine(11)[11] > 200);   // remainder kept
    }

    void marqueeShiftAddsToSelection()
    {
        Document doc(40, 20);
        QImage bitmap(40, 20, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 40, 20, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        MarqueeTool tool;
        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;

        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(0, 0));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(5, 5));
        tool.mousePress(&press, QPointF(0, 0), ctx);
        tool.mouseRelease(&release, QPointF(5, 5), ctx);

        auto press2 = makeMouse(QEvent::MouseButtonPress, QPointF(30, 10),
                                Qt::ShiftModifier);
        auto release2 = makeMouse(QEvent::MouseButtonRelease, QPointF(38, 18),
                                  Qt::ShiftModifier);
        tool.mousePress(&press2, QPointF(30, 10), ctx);
        tool.mouseRelease(&release2, QPointF(38, 18), ctx);

        const QImage sel = doc.pixelSelection();
        QVERIFY(sel.constScanLine(2)[2] > 200);   // 1ª seleção
        QVERIFY(sel.constScanLine(15)[35] > 200); // 2ª soma
    }

    void marqueeRespectsRotatedLayerGeometry()
    {
        Document doc(160, 140);
        QImage bitmap(80, 60, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 80, 60, bitmap);
        layer->transform.position = QPointF(80, 70);
        layer->transform.rotationDeg = 37.0;
        layer->transform.shearX = 0.15;
        const LayerId layerId = layer->id();
        const AffineTransform transform = layer->transform;
        QVERIFY(doc.addLayer(std::move(layer)));

        MarqueeTool tool;
        CommandStack history;
        ToolContext ctx;
        ctx.document = &doc;
        ctx.history = &history;
        ctx.selectedLayerId = layerId;

        const QRectF wanted(55, 55, 50, 30);
        auto press = makeMouse(QEvent::MouseButtonPress, wanted.topLeft());
        auto release = makeMouse(QEvent::MouseButtonRelease, wanted.bottomRight());
        tool.mousePress(&press, wanted.topLeft(), ctx);
        tool.mouseRelease(&release, wanted.bottomRight(), ctx);

        const QImage sel = doc.pixelSelection();
        QVERIFY(!sel.isNull());
        QCOMPARE(sel.size(), bitmap.size());
        const QTransform forward = transform.matrix(QRectF(0, 0, 80, 60));
        int selected = 0;
        QPointF firstOutside;
        bool hasOutside = false;
        for (int y = 0; y < sel.height() && !hasOutside; ++y) {
            for (int x = 0; x < sel.width(); ++x) {
                if (sel.constScanLine(y)[x] <= 128)
                    continue;
                ++selected;
                const QPointF docPoint = forward.map(QPointF(x + 0.5, y + 0.5));
                if (!wanted.adjusted(-0.75, -0.75, 0.75, 0.75).contains(docPoint)) {
                    firstOutside = docPoint;
                    hasOutside = true;
                    break;
                }
            }
        }
        QVERIFY(selected > 0);
        QVERIFY2(!hasOutside,
                 qPrintable(QStringLiteral("selected pixel outside marquee: %1,%2")
                                .arg(firstOutside.x()).arg(firstOutside.y())));
    }

    void gradientToolAppliesAndUndoes()
    {
        Document doc(32, 32);
        QImage bitmap(32, 32, QImage::Format_ARGB32_Premultiplied);
        bitmap.fill(QColor(20, 20, 20));
        auto layer = makeImageLayer(doc, 32, 32, bitmap);
        const LayerId layerId = layer->id();
        auto* img = layer.get();
        const LayerId originalAsset = img->assetId;
        QVERIFY(doc.addLayer(std::move(layer)));

        CommandStack history;
        GradientTool tool;
        tool.setStartColor(Qt::red);
        tool.setEndColor(Qt::blue);

        ToolContext ctx;
        ctx.document = &doc;
        ctx.history = &history;
        ctx.selectedLayerId = layerId;

        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(2, 16));
        auto move = makeMouse(QEvent::MouseMove, QPointF(30, 16));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(30, 16));
        tool.mousePress(&press, QPointF(2, 16), ctx);
        tool.mouseMove(&move, QPointF(30, 16), ctx);
        tool.mouseRelease(&release, QPointF(30, 16), ctx);

        QCOMPARE(history.undoCount(), 1);
        auto* after = static_cast<ImageLayer*>(doc.findLayer(layerId));
        QVERIFY(after->assetId != originalAsset);
        const QImage result = doc.assets().decodedImage(after->assetId);
        QVERIFY(!result.isNull());

        history.undo();
        auto* undone = static_cast<ImageLayer*>(doc.findLayer(layerId));
        QCOMPARE(undone->assetId, originalAsset);
    }

    void retouchStrokeChangesPixelsForAllModes()
    {
        // Imagem colorida com borda vertical: Blur/Sharpen/Smudge dependem
        // da borda; Dodge/Burn/Sponge dependem da cor (sponge é no-op em
        // cinza, então a cor é necessária aqui).
        QImage base(48, 24, QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < base.height(); ++y) {
            for (int x = 0; x < base.width(); ++x) {
                base.setPixelColor(x, y, x < 24 ? QColor(200, 40, 40)
                                                : QColor(40, 40, 200));
            }
        }

        for (int mode = 0; mode <= 5; ++mode) {
            const QImage out = ImageProcessing::retouchStroke(
                base, QPointF(20, 12), QPointF(26, 12),
                static_cast<ImageProcessing::RetouchMode>(mode), 12, 0.8);
            QVERIFY2(diffPixels(base, out) > 0,
                     qPrintable(QStringLiteral("mode %1 não alterou pixels").arg(mode)));
        }

        // Blur reduz o contraste na borda
        const QImage blurred = ImageProcessing::retouchStroke(
            base, QPointF(20, 12), QPointF(26, 12),
            ImageProcessing::RetouchMode::Blur, 12, 0.8);
        const int before = qAbs(QColor(base.pixel(23, 12)).red() - QColor(base.pixel(24, 12)).red());
        const int after = qAbs(QColor(blurred.pixel(23, 12)).red() - QColor(blurred.pixel(24, 12)).red());
        QVERIFY2(after < before, qPrintable(QStringLiteral("antes %1, depois %2").arg(before).arg(after)));
    }

    void inPlaceToolsMatchReturningImplementations()
    {
        QImage base(48, 24, QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < base.height(); ++y) {
            for (int x = 0; x < base.width(); ++x) {
                base.setPixelColor(x, y, x < 24 ? QColor(200, 40, 40, 220)
                                                : QColor(40, 40, 200, 180));
            }
        }

        for (int mode = 0; mode <= 5; ++mode) {
            const auto kind = static_cast<ImageProcessing::RetouchMode>(mode);
            const QImage expected = ImageProcessing::retouchStroke(
                base, QPointF(20, 12), QPointF(26, 12), kind, 12, 0.8);
            QImage actual = base;
            const QImage snapshot = actual;
            ImageProcessing::retouchStrokeInPlace(
                actual, snapshot, QPointF(20, 12), QPointF(26, 12), kind, 12, 0.8);
            QCOMPARE(diffPixels(expected, actual), 0);
        }

        for (int y = 12; y <= 20; ++y)
            for (int x = 12; x <= 20; ++x)
                base.setPixelColor(x, y, QColor(220, 20, 20));
        const QImage expected = ImageProcessing::spotHeal(
            base, QPoint(16, 16), QPoint(48, 16), 10, 0.95);
        QImage actual = base;
        const QImage snapshot = actual;
        const QRect patch = ImageProcessing::spotHealInPlace(
            actual, snapshot, QPoint(16, 16), QPoint(48, 16), 10, 0.95);
        QCOMPARE(diffPixels(expected, actual), 0);

        // Healing preview restoration touches only the previous patch.
        QVERIFY(patch.isValid());
        QPainter restore(&actual);
        restore.setCompositionMode(QPainter::CompositionMode_Source);
        restore.drawImage(patch, snapshot, patch);
        restore.end();
        QCOMPARE(diffPixels(base, actual), 0);
    }

    void retouchToolCommitsOneUndoStep()
    {
        Document doc(48, 24);
        QImage bitmap(48, 24, QImage::Format_ARGB32_Premultiplied);
        bitmap.fill(QColor(120, 120, 120));
        auto layer = makeImageLayer(doc, 48, 24, bitmap);
        const LayerId layerId = layer->id();
        auto* img = layer.get();
        const LayerId originalAsset = img->assetId;
        QVERIFY(doc.addLayer(std::move(layer)));

        CommandStack history;
        RetouchTool tool;
        tool.setMode(0); // Blur
        tool.setSize(16);
        tool.setStrength(0.6);

        ToolContext ctx;
        ctx.document = &doc;
        ctx.history = &history;
        ctx.selectedLayerId = layerId;

        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(10, 10));
        auto move = makeMouse(QEvent::MouseMove, QPointF(30, 10));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(30, 10));
        tool.mousePress(&press, QPointF(10, 10), ctx);
        tool.mouseMove(&move, QPointF(30, 10), ctx);
        tool.mouseRelease(&release, QPointF(30, 10), ctx);

        QCOMPARE(history.undoCount(), 1);
        auto* after = static_cast<ImageLayer*>(doc.findLayer(layerId));
        QVERIFY(after->assetId != originalAsset);
        history.undo();
        QCOMPARE(static_cast<ImageLayer*>(doc.findLayer(layerId))->assetId, originalAsset);
    }

    void spotHealCopiesNearbyPixels()
    {
        QImage base(64, 32, QImage::Format_ARGB32_Premultiplied);
        base.fill(QColor(50, 50, 50));
        // "Defeito" vermelho na região alvo
        for (int y = 12; y <= 20; ++y)
            for (int x = 12; x <= 20; ++x)
                base.setPixelColor(x, y, QColor(220, 20, 20));

        const QImage healed = ImageProcessing::spotHeal(
            base, QPoint(16, 16), QPoint(48, 16), 10, 0.95);
        const QColor center = QColor::fromRgba(qUnpremultiply(healed.pixel(16, 16)));
        QVERIFY(center.red() < 120); // defeito removido
    }

    void redEyeNeutralizesRedPixels()
    {
        QImage base(32, 32, QImage::Format_ARGB32_Premultiplied);
        base.fill(QColor(60, 60, 60));
        for (int y = 12; y <= 20; ++y)
            for (int x = 12; x <= 20; ++x)
                base.setPixelColor(x, y, QColor(240, 30, 30));

        const QImage fixed = ImageProcessing::removeRedEye(base, QPoint(16, 16), 10);
        const QColor center = QColor::fromRgba(qUnpremultiply(fixed.pixel(16, 16)));
        QVERIFY(center.red() < 120);
        QVERIFY(center.green() > 20);
    }

    void healingToolRedEyeCommits()
    {
        Document doc(32, 32);
        QImage bitmap(32, 32, QImage::Format_ARGB32_Premultiplied);
        bitmap.fill(QColor(60, 60, 60));
        for (int y = 12; y <= 20; ++y)
            for (int x = 12; x <= 20; ++x)
                bitmap.setPixelColor(x, y, QColor(240, 30, 30));
        auto layer = makeImageLayer(doc, 32, 32, bitmap);
        const LayerId layerId = layer->id();
        auto* img = layer.get();
        const LayerId originalAsset = img->assetId;
        QVERIFY(doc.addLayer(std::move(layer)));

        CommandStack history;
        HealingTool tool;
        tool.setMode(1); // Red Eye
        tool.setRadius(10);

        ToolContext ctx;
        ctx.document = &doc;
        ctx.history = &history;
        ctx.selectedLayerId = layerId;

        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(16, 16));
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(16, 16));
        tool.mousePress(&press, QPointF(16, 16), ctx);
        tool.mouseRelease(&release, QPointF(16, 16), ctx);

        QCOMPARE(history.undoCount(), 1);
        auto* after = static_cast<ImageLayer*>(doc.findLayer(layerId));
        QVERIFY(after->assetId != originalAsset);
        const QImage result = doc.assets().decodedImage(after->assetId);
        const QColor center = QColor::fromRgba(qUnpremultiply(result.pixel(16, 16)));
        QVERIFY(center.red() < 120);
    }

    void vectorNodeToolMovesInsertsAndDeletes()
    {
        Document doc(80, 60);
        auto vec = std::make_unique<VectorLayer>();
        VectorNode a; a.position = QPointF(10, 10);
        VectorNode b; b.position = QPointF(60, 40);
        VectorNode c; c.position = QPointF(20, 50);
        vec->nodes = {a, b, c};
        vec->closed = false;
        const LayerId id = vec->id();
        QVERIFY(doc.addLayer(std::move(vec)));
        CommandStack history;

        VectorNodeTool tool;
        ToolContext ctx;
        ctx.document = &doc;
        ctx.history = &history;
        ctx.selectedLayerId = id;
        ctx.zoom = 1.0;
        ctx.requestUpdate = [] {};
        ctx.requestStatusMessage = [](const QString&) {};
        tool.activate(ctx);

        // Espaço local: os nós estão centrados no bounds do caminho — a
        // ferramenta converte documento->local (e o renderer aplica a mesma
        // matriz que AffineTransform::matrix produz).
        auto* vecStart = dynamic_cast<VectorLayer*>(doc.findLayer(id));
        const QRectF bounds = vecStart->contentBounds();
        const QTransform localToDoc = vecStart->transform.matrix(bounds);

        // 1) Arrastar o primeiro nó move-o e commitA UM passo de undo.
        const QPointF nodePosLocal = static_cast<VectorLayer*>(doc.findLayer(id))->nodes[0].position;
        const QPointF pressDoc = localToDoc.map(nodePosLocal);   // onde o nó aparece
        QMouseEvent press = makeMouse(QEvent::MouseButtonPress, pressDoc);
        tool.mousePress(&press, pressDoc, ctx);
        const QPointF movedDoc = pressDoc + QPointF(20, 15);
        QMouseEvent move = makeMouse(QEvent::MouseMove, movedDoc);
        tool.mouseMove(&move, movedDoc, ctx);
        QMouseEvent release = makeMouse(QEvent::MouseButtonRelease, movedDoc);
        tool.mouseRelease(&release, movedDoc, ctx);

        auto* vecLayer = dynamic_cast<VectorLayer*>(doc.findLayer(id));
        QVERIFY(vecLayer);
        const QPointF expectedLocal = localToDoc.inverted().map(pressDoc + QPointF(20, 15));
        QCOMPARE(vecLayer->nodes[0].position, expectedLocal);
        QCOMPARE(history.undoCount(), 1);

        // Undo volta ao estado original; reido reaplica.
        history.undo();
        QCOMPARE(dynamic_cast<VectorLayer*>(doc.findLayer(id))->nodes[0].position,
                 nodePosLocal);
        history.redo();
        QCOMPARE(dynamic_cast<VectorLayer*>(doc.findLayer(id))->nodes[0].position,
                 expectedLocal);

        // 2) Duplo-clique num nó apaga-o (mínimo 2 ficam).
        // Matriz FRESCA: o arraste mudou o bounds (e portanto o centro).
        auto* vecNow = dynamic_cast<VectorLayer*>(doc.findLayer(id));
        const QTransform localToDocNow = vecNow->transform.matrix(vecNow->contentBounds());
        const QPointF node2Local = vecNow->nodes[1].position;
        const QPointF node2Doc = localToDocNow.map(node2Local);
        QMouseEvent dbl = makeMouse(QEvent::MouseButtonDblClick, node2Doc);
        tool.mouseDoubleClick(&dbl, node2Doc, ctx);
        vecLayer = dynamic_cast<VectorLayer*>(doc.findLayer(id));
        QCOMPARE(vecLayer->nodes.size(), 2u);
        QCOMPARE(history.undoCount(), 2);

        // 3) Clicar no caminho insere um nó novo.
        // Matriz recalculada: o delete mudou o caminho (e o centro) de novo.
        const QTransform localToDocAfterDelete =
            vecLayer->transform.matrix(vecLayer->contentBounds());
        const QPointF mid((vecLayer->nodes[0].position.x() + vecLayer->nodes[1].position.x()) / 2,
                          (vecLayer->nodes[0].position.y() + vecLayer->nodes[1].position.y()) / 2);
        const QPointF midDoc = localToDocAfterDelete.map(mid);
        QMouseEvent press2 = makeMouse(QEvent::MouseButtonPress, midDoc);
        tool.mousePress(&press2, midDoc, ctx);
        vecLayer = dynamic_cast<VectorLayer*>(doc.findLayer(id));
        QCOMPARE(vecLayer->nodes.size(), 3u);

        // 4) O setter do Document recusa camadas que não são vectoriais.
        auto text = std::make_unique<TextLayer>();
        const LayerId textId = text->id();
        QVERIFY(doc.addLayer(std::move(text)));
        QVERIFY(!doc.setVectorLayerNodes(textId, {}));
        QVERIFY(doc.setVectorLayerNodes(id, vecLayer->nodes));   // idempotente = true
    }


    void penCreatesEditableNodesAndSelectsLayer()
    {
        // Regressão do "node path não funciona": a caneta criava o caminho
        // mas não os nós nem a selecção — a ferramenta de nós não tinha o
        // que agarrar nem sabia em que camada mexer.
        Document doc(200, 120);
        CommandStack history;
        LayerId created;

        PenTool pen;
        ToolContext ctx;
        ctx.document = &doc;
        ctx.history = &history;
        ctx.zoom = 1.0;
        ctx.i18n = nullptr;
        ctx.requestUpdate = [] {};
        ctx.requestStatusMessage = [](const QString&) {};
        ctx.selectLayer = [&created](const LayerId& id) { created = id; };
        pen.activate(ctx);

        // Três cliques = três pontos; Alt+clique fecha e cria a camada.
        for (const QPointF& p : {QPointF(20, 20), QPointF(100, 60), QPointF(180, 90)}) {
            QMouseEvent press = makeMouse(QEvent::MouseButtonPress, p);
            pen.mousePress(&press, p, ctx);
        }
        QMouseEvent close = makeMouse(QEvent::MouseButtonPress, QPointF(20, 20), Qt::AltModifier);
        pen.mousePress(&close, QPointF(20, 20), ctx);

        QVERIFY2(!created.isNull(), "a caneta devia selecionar a camada criada");
        auto* vec = dynamic_cast<VectorLayer*>(doc.findLayer(created));
        QVERIFY(vec != nullptr);
        QCOMPARE(vec->nodes.size(), 3u);          // nós criados para edição
        QVERIFY(!vec->path.isEmpty());            // e o caminho desenhado
        // Os nós ficam em espaço LOCAL centrado (a caneta subtrai o centro
        // das âncoras) e a posição da camada passa a ser esse centro.
        // Âncoras: (20,20), (100,60), (180,90) -> centro (100, 55).
        const QPointF expectedFirst = QPointF(20, 20) - QPointF(100, 55);
        QCOMPARE(vec->nodes.front().position, expectedFirst);
        QCOMPARE(vec->transform.position, QPointF(100, 55));

        // Editar um nó muda o CAMINHO desenhado (fonte de verdade única).
        const QPointF before = vec->path.pointAtPercent(0.0);
        const QPointF firstLocal = vec->nodes.front().position;
        const QPointF firstDoc = vec->transform.matrix(vec->contentBounds()).map(firstLocal);
        VectorNodeTool nodes;
        ToolContext nctx = ctx;
        nctx.selectedLayerId = created;
        nodes.activate(nctx);
        QMouseEvent press = makeMouse(QEvent::MouseButtonPress, firstDoc);
        nodes.mousePress(&press, firstDoc, nctx);
        const QPointF movedDoc = firstDoc + QPointF(20, 15);
        QMouseEvent move = makeMouse(QEvent::MouseMove, movedDoc);
        nodes.mouseMove(&move, movedDoc, nctx);
        QMouseEvent release = makeMouse(QEvent::MouseButtonRelease, movedDoc);
        nodes.mouseRelease(&release, movedDoc, nctx);

        vec = dynamic_cast<VectorLayer*>(doc.findLayer(created));
        // O arraste desloca o nó pelo MESMO delta no espaço local (a matriz
        // da camada é identidade aqui): primeiro nó + (20,15).
        const QPointF expectedLocal = firstLocal + QPointF(20, 15);
        QCOMPARE(vec->nodes.front().position, expectedLocal);
        QVERIFY2(vec->path.pointAtPercent(0.0) != before,
                 "mover o nó devia mudar o caminho desenhado");

        // E o RENDER também muda: é o que o utilizador vê.
        QImage imgBefore(200, 120, QImage::Format_ARGB32);
        QImage imgAfter(200, 120, QImage::Format_ARGB32);
        {
            QPainter p(&imgBefore);
            cc::RenderOptions opt;
            opt.drawCheckerboard = false;
            cc::renderDocument(doc, &p, QTransform(), opt);
        }
        QVERIFY(!imgBefore.isNull());
        // O caminho tem de ser visível: o contorno azul aparece no render.
        int painted = 0;
        for (int y = 0; y < imgBefore.height(); ++y)
            for (int x = 0; x < imgBefore.width(); ++x)
                if (imgBefore.pixelColor(x, y).alpha() != 0)
                    ++painted;
        QVERIFY2(painted > 0, "o caminho criado pela caneta devia ser visível");
    }




    void nodeToolKeyboardOps()
    {
        // Delete remove o nó seleccionado; Enter alterna caminho
        // fechado/aberto; cada um é um passo de undo.
        Document doc(200, 120);
        auto vec = std::make_unique<VectorLayer>();
        // Como a caneta cria: nós em espaço LOCAL centrado e a posição da
        // camada = centro das âncoras.
        const QPointF anchors[3] = {QPointF(20, 60), QPointF(100, 20), QPointF(180, 80)};
        const QPointF center((anchors[0].x() + anchors[2].x()) / 2,
                             (anchors[0].y() + anchors[1].y() + anchors[2].y()) / 3);
        for (const QPointF& a : anchors) {
            VectorNode n;
            n.position = a - center;
            vec->nodes.push_back(n);
        }
        vec->transform.position = center;
        vec->rebuildPath();
        const LayerId id = vec->id();
        QVERIFY(doc.addLayer(std::move(vec)));
        CommandStack history;

        VectorNodeTool tool;
        ToolContext ctx;
        ctx.document = &doc;
        ctx.history = &history;
        ctx.selectedLayerId = id;
        ctx.zoom = 1.0;
        ctx.requestUpdate = [] {};
        ctx.requestStatusMessage = [](const QString&) {};
        tool.activate(ctx);

        auto key = [](int k) {
            return QKeyEvent(QEvent::KeyPress, k, Qt::NoModifier);
        };

        // Selecciona o nó do meio por clique.
        auto* vecLayer = dynamic_cast<VectorLayer*>(doc.findLayer(id));
        const QPointF grabDoc = vecLayer->transform.matrix(vecLayer->contentBounds())
                                    .map(vecLayer->nodes[1].position);
        QMouseEvent press = makeMouse(QEvent::MouseButtonPress, grabDoc);
        tool.mousePress(&press, grabDoc, ctx);
        QMouseEvent release = makeMouse(QEvent::MouseButtonRelease, grabDoc);
        tool.mouseRelease(&release, grabDoc, ctx);

        // Delete remove o nó do meio.
        QKeyEvent del = key(Qt::Key_Delete);
        tool.keyPress(&del, ctx);
        vecLayer = dynamic_cast<VectorLayer*>(doc.findLayer(id));
        QCOMPARE(vecLayer->nodes.size(), 2u);
        QCOMPARE(vecLayer->nodes[0].position, anchors[0] - center);
        QCOMPARE(history.undoCount(), 1);
        history.undo();
        QCOMPARE(dynamic_cast<VectorLayer*>(doc.findLayer(id))->nodes.size(), 3u);

        // Enter fecha o caminho.
        QVERIFY(!dynamic_cast<VectorLayer*>(doc.findLayer(id))->closed);
        QKeyEvent enter = key(Qt::Key_Return);
        tool.keyPress(&enter, ctx);
        QVERIFY(dynamic_cast<VectorLayer*>(doc.findLayer(id))->closed);
        // O undo anterior tirou o comando de delete da pilha: agora só resta
        // o do Enter (1 passo).
        QCOMPARE(history.undoCount(), 1);
        history.undo();
        QVERIFY(!dynamic_cast<VectorLayer*>(doc.findLayer(id))->closed);

        // Escape não estoura e não cria histórico.
        const int depth = history.undoCount();
        QKeyEvent esc = key(Qt::Key_Escape);
        tool.keyPress(&esc, ctx);
        QCOMPARE(history.undoCount(), depth);
    }

    void maskInDocumentSpaceRoundTripIdentity()
    {
        Document doc(40, 30);
        QImage bitmap(40, 30, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 40, 30, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));
        auto* img = static_cast<ImageLayer*>(doc.findLayer(layerId));
        QVERIFY(img);

        QImage local(bitmap.size(), QImage::Format_Alpha8);
        local.fill(0);
        for (int y = 5; y < 25; ++y) {
            uchar* row = local.scanLine(y);
            for (int x = 4; x < 30; ++x)
                row[x] = 255;
        }

        const QImage inDoc = SelectionOperations::maskInDocumentSpace(
            doc, *img, local, SelectionSpace::Layer);
        QVERIFY(!inDoc.isNull());
        QCOMPARE(inDoc.size(), QSize(40, 30));
        // identity transform + canvas-sized layer: pixels line up
        QCOMPARE(inDoc.constScanLine(10)[10], local.constScanLine(10)[10]);
        QCOMPARE(inDoc.constScanLine(10)[10], uchar(255));
        QCOMPARE(inDoc.constScanLine(10)[35], local.constScanLine(10)[35]);
        QCOMPARE(inDoc.constScanLine(28)[10], uchar(0));

        const QImage back = SelectionOperations::selectionMaskInLayerSpace(
            doc, *img, inDoc, SelectionSpace::Document);
        QVERIFY(!back.isNull());
        QCOMPARE(back.constScanLine(10)[10], uchar(255));
        QCOMPARE(back.constScanLine(28)[10], uchar(0));
    }

    void maskInDocumentSpaceAppliesTransforms()
    {
        Document doc(160, 140);
        QImage bitmap(80, 60, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 80, 60, bitmap);
        layer->transform.position = QPointF(80, 70);
        layer->transform.scaleX = 2.0;
        layer->transform.scaleY = 2.0;
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));
        auto* img = static_cast<ImageLayer*>(doc.findLayer(layerId));
        QVERIFY(img);

        QImage local(bitmap.size(), QImage::Format_Alpha8);
        local.fill(255); // full layer mask
        const QImage inDoc = SelectionOperations::maskInDocumentSpace(
            doc, *img, local, SelectionSpace::Layer);
        QVERIFY(!inDoc.isNull());
        QCOMPARE(inDoc.size(), QSize(160, 140));
        // A full layer mask scaled 2x covers a 160x120 doc-space rect centred
        // on (80,70); points outside it remain unselected.
        QVERIFY(inDoc.constScanLine(70)[80] == 255);
        QVERIFY(inDoc.constScanLine(5)[5] == 0);
        QVERIFY(inDoc.constScanLine(135)[80] == 0);
    }

    void marqueeShiftAltIntersects()
    {
        Document doc(40, 20);
        QImage bitmap(40, 20, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 40, 20, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        // Start with a wide left selection.
        QImage current(40, 20, QImage::Format_Alpha8);
        current.fill(0);
        for (int y = 0; y < current.height(); ++y) {
            uchar* row = current.scanLine(y);
            for (int x = 0; x < 25; ++x)
                row[x] = 255;
        }
        executeSetPixelSelection(doc, nullptr, current,
                                 QStringLiteral("selection.test"),
                                 SelectionSpace::Document);

        MarqueeTool tool;
        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;

        // Drag a rect covering right side; Shift+Alt = intersect.
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(20, 0),
                               Qt::ShiftModifier | Qt::AltModifier);
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(39, 19),
                                 Qt::ShiftModifier | Qt::AltModifier);
        tool.mousePress(&press, QPointF(20, 0), ctx);
        tool.mouseRelease(&release, QPointF(39, 19), ctx);

        const QImage sel = doc.pixelSelection();
        QVERIFY(!sel.isNull());
        // Inside both: selected. Inside incoming only / current only: not.
        QVERIFY(sel.constScanLine(10)[5] == 0);   // current only (left)
        QVERIFY(sel.constScanLine(10)[22] == 255); // overlap 20..24
        QVERIFY(sel.constScanLine(10)[30] == 0);   // incoming only (right)
    }

    void marqueeAddConvertsDocumentAndLayerSpace()
    {
        Document doc(160, 140);
        QImage bitmap(80, 60, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 80, 60, bitmap);
        layer->transform.position = QPointF(80, 70);
        layer->transform.scaleX = 2.0;
        layer->transform.scaleY = 2.0;
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));

        // Existing document-space selection in top-left corner.
        QImage current(160, 140, QImage::Format_Alpha8);
        current.fill(0);
        for (int y = 0; y < 20; ++y) {
            uchar* row = current.scanLine(y);
            for (int x = 0; x < 20; ++x)
                row[x] = 255;
        }
        executeSetPixelSelection(doc, nullptr, current,
                                 QStringLiteral("selection.test"),
                                 SelectionSpace::Document);

        MarqueeTool tool;
        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;

        // Shift-drag anywhere; combination converts spaces instead of no-op.
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(80, 70),
                               Qt::ShiftModifier);
        auto release = makeMouse(QEvent::MouseButtonRelease, QPointF(95, 80),
                                 Qt::ShiftModifier);
        tool.mousePress(&press, QPointF(80, 70), ctx);
        tool.mouseRelease(&release, QPointF(95, 80), ctx);

        const QImage sel = doc.pixelSelection();
        QVERIFY(!sel.isNull());
        QCOMPARE(sel.size(), QSize(160, 140));
        QVERIFY(sel.constScanLine(10)[10] == 255); // old area kept
        QVERIFY(sel.constScanLine(75)[87] > 0);    // new area added
    }
    void paintMaskShiftClickDrawsStraightLine()
    {
        // Shift+click line works in mask mode too: dot, then Shift+click
        // far away conceals the whole segment in between.
        Document doc(60, 30);
        QImage bitmap(60, 30, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 60, 30, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));
        auto* img = static_cast<ImageLayer*>(doc.findLayer(layerId));
        QVERIFY(img);

        ToolContext ctx;
        ctx.document = &doc;
        ctx.selectedLayerId = layerId;
        ctx.paintIntoMask = true;
        ctx.requestUpdate = [] {};

        PaintTool tool;
        tool.setSize(6);
        tool.setOpacity(1.0);
        tool.setColor(Qt::black);
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(10, 15));
        auto rel = makeMouse(QEvent::MouseButtonRelease, QPointF(10, 15));
        tool.mousePress(&press, QPointF(10, 15), ctx);
        tool.mouseRelease(&rel, QPointF(10, 15), ctx);

        auto pressShift = makeMouse(QEvent::MouseButtonPress, QPointF(50, 15), Qt::ShiftModifier);
        auto rel2 = makeMouse(QEvent::MouseButtonRelease, QPointF(50, 15));
        tool.mousePress(&pressShift, QPointF(50, 15), ctx);
        tool.mouseRelease(&rel2, QPointF(50, 15), ctx);

        QVERIFY(!img->alphaMask.isNull());
        QVERIFY2(img->alphaMask.constScanLine(15)[30] < 160,
                 qPrintable(QStringLiteral("mid mask=%1").arg(int(img->alphaMask.constScanLine(15)[30]))));
        QCOMPARE(img->alphaMask.constScanLine(15)[55] > 200 || img->alphaMask.constScanLine(15)[5] > 200, true);
    }

    void paintIntoMaskPaintsAlphaMaskAndUndoes()
    {
        Document doc(40, 30);
        QImage bitmap(40, 30, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 40, 30, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));
        auto* img = static_cast<ImageLayer*>(doc.findLayer(layerId));
        QVERIFY(img);
        QVERIFY(img->alphaMask.isNull());

        CommandStack history;
        ToolContext ctx;
        ctx.document = &doc;
        ctx.history = &history;
        ctx.selectedLayerId = layerId;
        ctx.paintIntoMask = true;

        // PaintTool + mask painting; we exercise PaintTool mask branch.
        PaintTool tool;
        tool.setSize(8);
        tool.setOpacity(1.0);
        tool.setColor(Qt::black);   // conceal
        QPointF a(10, 10), b(12, 10);
        auto press = makeMouse(QEvent::MouseButtonPress, a);
        auto move = makeMouse(QEvent::MouseMove, b);
        auto release = makeMouse(QEvent::MouseButtonRelease, b);
        tool.mousePress(&press, a, ctx);
        tool.mouseMove(&move, b, ctx);
        tool.mouseRelease(&release, b, ctx);

        QVERIFY(!img->alphaMask.isNull());
        QCOMPARE(img->alphaMask.format(), QImage::Format_Alpha8);
        QCOMPARE(img->alphaMask.size(), bitmap.size());
        QVERIFY(img->alphaMask.constScanLine(10)[10] < 255);   // painted conceal
        QCOMPARE(img->alphaMask.constScanLine(0)[0], uchar(255)); // untouched visible
        QVERIFY(!img->alphaMask.isNull());

        // Pixels untouched; only mask changed.
        const QImage pixels = doc.assets().decodedImage(img->assetId);
        QCOMPARE(qAlpha(pixels.pixel(10, 10)), 255);

        history.undo();
        QVERIFY(img->alphaMask.isNull());
    }

    void paintIntoRedChannelOnlyAndUndoes()
    {
        Document doc(40, 30);
        QImage bitmap(40, 30, QImage::Format_ARGB32);
        bitmap.fill(Qt::white);
        auto layer = makeImageLayer(doc, 40, 30, bitmap);
        const LayerId layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));
        auto* img = static_cast<ImageLayer*>(doc.findLayer(layerId));
        QVERIFY(img);
        const LayerId origAsset = img->assetId;

        CommandStack history;
        ToolContext ctx;
        ctx.document = &doc;
        ctx.history = &history;
        ctx.selectedLayerId = layerId;
        ctx.paintIntoChannel = PaintChannel::Red;

        PaintTool tool;
        tool.setSize(8);
        tool.setOpacity(1.0);
        tool.setColor(Qt::black);   // pen RED component = 0 in painted area
        QPointF a(10,10), b(12,10);
        auto press = makeMouse(QEvent::MouseButtonPress, a);
        auto move = makeMouse(QEvent::MouseMove, b);
        auto release = makeMouse(QEvent::MouseButtonRelease, b);
        tool.mousePress(&press, a, ctx);
        tool.mouseMove(&move, b, ctx);
        tool.mouseRelease(&release, b, ctx);

        const QImage pixels = doc.assets().decodedImage(img->assetId);
        QCOMPARE(img->assetId == origAsset, false);   // new asset committed
        const QRgb inside = pixels.pixel(10, 10);
        const QRgb outside = pixels.pixel(30, 25);
        QVERIFY(qRed(inside) < 250);        // Red reduced in painted area
        QCOMPARE(qGreen(inside), 255);      // Green untouched
        QCOMPARE(qBlue(inside), 255);       // Blue untouched
        QCOMPARE(qAlpha(inside), 255);      // Alpha untouched
        QCOMPARE(outside, qRgba(255,255,255,255)); // outside unchanged

        history.undo();
        QCOMPARE(img->assetId, origAsset);  // undo restores original asset
        const QImage restored = doc.assets().decodedImage(img->assetId);
        QCOMPARE(restored.pixel(10,10), qRgba(255,255,255,255));
    }

    void paintIntoAlphaChannelOnlyAndUndoes()
    {
        Document doc(40, 30);
        QImage bitmap(40, 30, QImage::Format_ARGB32); bitmap.fill(Qt::white);
        auto layer=makeImageLayer(doc,40,30,bitmap); const LayerId id=layer->id(); QVERIFY(doc.addLayer(std::move(layer)));
        CommandStack history; ToolContext ctx; ctx.document=&doc; ctx.history=&history; ctx.selectedLayerId=id; ctx.paintIntoChannel=PaintChannel::Alpha;
        PaintTool tool; tool.setSize(8); tool.setOpacity(1.0); tool.setColor(Qt::black); // pen ALPHA=255; black still has A=255! set transparent
        tool.setColor(QColor(0,0,0,0));   // pen alpha component = 0 in painted area
        QPointF a(10,10), b(12,10);
        auto p=makeMouse(QEvent::MouseButtonPress,a); auto m=makeMouse(QEvent::MouseMove,b); auto r=makeMouse(QEvent::MouseButtonRelease,b);
        tool.mousePress(&p,a,ctx); tool.mouseMove(&m,b,ctx); tool.mouseRelease(&r,b,ctx);
        const QImage px = doc.assets().decodedImage(static_cast<ImageLayer*>(doc.findLayer(id))->assetId);
        const QRgb inside = px.pixel(10,10); const QRgb outside=px.pixel(30,25);
        QVERIFY(qAlpha(inside) < 250); QCOMPARE(qRed(inside),255); QCOMPARE(qGreen(inside),255); QCOMPARE(qBlue(inside),255);
        QCOMPARE(outside, qRgba(255,255,255,255));
    }

    void marqueeFixedRatioAndSize()
    {
        Document doc(100, 100); doc.addLayer(std::make_unique<BackgroundLayer>()); // any
        MarqueeTool tool; ToolContext ctx; ctx.document=&doc;
        // fixed ratio 1.0 square from (10,10) drag (30,20)
        tool.setFixedRatio(1.0);
        auto p=makeMouse(QEvent::MouseButtonPress,QPointF(10,10)); auto r=makeMouse(QEvent::MouseButtonRelease,QPointF(30,20));
        tool.mousePress(&p,QPointF(10,10),ctx); tool.mouseRelease(&r,QPointF(30,20),ctx);
        QImage sel=doc.pixelSelection(); QVERIFY(!sel.isNull());
        // square output region: find ink bbox in document space (no image layer->doc space)
        int minX=100,maxX=-1,minY=100,maxY=-1;
        for (int y=0;y<sel.height();++y){ const uchar* row=sel.constScanLine(y); for (int x=0;x<sel.width();++x) if (row[x]>128){minX=qMin(minX,x);maxX=qMax(maxX,x);minY=qMin(minY,y);maxY=qMax(maxY,y);} }
        QVERIFY(maxX>minX && maxY>minY);
        const int bw=maxX-minX+1; const int bh=maxY-minY+1;
        QVERIFY2(qAbs(bw-bh) <= 2, qPrintable(QStringLiteral("bw=%1 bh=%2").arg(bw).arg(bh)));  // square

        // fixed size 20x15 overrides
        tool.setFixedRatio(0.0); tool.setFixedSize(20,15);
        // clear prior selection
        executeSetPixelSelection(doc,nullptr,QImage(),QStringLiteral("clear"));
        auto p2=makeMouse(QEvent::MouseButtonPress,QPointF(10,10)); auto r2=makeMouse(QEvent::MouseButtonRelease,QPointF(50,50));
        tool.mousePress(&p2,QPointF(10,10),ctx); tool.mouseRelease(&r2,QPointF(50,50),ctx);
        QImage sel2=doc.pixelSelection(); QVERIFY(!sel2.isNull());
        int x0=-1,x1=-1,y0=-1,y1=-1;
        for (int y=0;y<sel2.height();++y){ const uchar* row=sel2.constScanLine(y); for (int x=0;x<sel2.width();++x) if (row[x]>128){ if(x0<0)x0=x; x1=x; if(y0<0)y0=y; y1=y; } }
        // just verify no wider than ~22 + content present
        QVERIFY(sel2.constScanLine(10)[10] > 200);   // inside top-left of fixed rect
        QVERIFY(sel2.constScanLine(35)[35] == 0);    // outside fixed 20x15
    }

    void lassoFreehandPolygonalAddFeather()
    {
        Document doc(100, 100);
        doc.addLayer(std::make_unique<BackgroundLayer>());
        CommandStack history;
        ToolContext ctx;
        ctx.document = &doc;
        ctx.history = &history;
        ctx.requestUpdate = [] {};
        ctx.requestStatusMessage = [](const QString&) {};

        LassoTool tool;
        QCOMPARE(tool.type(), CanvasToolType::Lasso);

        // --- Freehand: arrasta um "L" e solta -> seleção Document-space ---
        auto press = makeMouse(QEvent::MouseButtonPress, QPointF(10, 10));
        tool.mousePress(&press, QPointF(10, 10), ctx);
        const QPointF path[] = { QPointF(60, 10), QPointF(60, 60), QPointF(10, 60) };
        for (const QPointF& p : path) {
            auto mv = makeMouse(QEvent::MouseMove, p);
            tool.mouseMove(&mv, p, ctx);
        }
        auto rel = makeMouse(QEvent::MouseButtonRelease, QPointF(10, 10));
        tool.mouseRelease(&rel, QPointF(10, 10), ctx);
        QImage sel = doc.pixelSelection();
        QVERIFY(!sel.isNull());
        QCOMPARE(doc.pixelSelectionSpace(), SelectionSpace::Document);
        QVERIFY(sel.constScanLine(30)[30] > 200);  // dentro
        QVERIFY(sel.constScanLine(5)[90] == 0);    // canto distante fora

        // --- Shift = add: segundo laço em outro canto preserva o primeiro ---
        auto press2 = makeMouse(QEvent::MouseButtonPress, QPointF(70, 70), Qt::ShiftModifier);
        tool.mousePress(&press2, QPointF(70, 70), ctx);
        auto mv2 = makeMouse(QEvent::MouseMove, QPointF(90, 70), Qt::ShiftModifier);
        tool.mouseMove(&mv2, QPointF(90, 70), ctx);
        auto mv3 = makeMouse(QEvent::MouseMove, QPointF(90, 90), Qt::ShiftModifier);
        tool.mouseMove(&mv3, QPointF(90, 90), ctx);
        auto rel2 = makeMouse(QEvent::MouseButtonRelease, QPointF(70, 70), Qt::ShiftModifier);
        tool.mouseRelease(&rel2, QPointF(70, 70), ctx);
        QImage sel2 = doc.pixelSelection();
        QVERIFY(sel2.constScanLine(30)[30] > 200);  // região 1 mantida
        QVERIFY(sel2.constScanLine(75)[85] > 200);  // região 2 adicionada (dentro do triângulo)

        // --- Polygonal: cliques em vértices, Enter confirma ---
        executeSetPixelSelection(doc, nullptr, QImage(), QStringLiteral("clear"));
        tool.setPolygonal(true);
        QVERIFY(tool.isPolygonal());
        auto c1 = makeMouse(QEvent::MouseButtonPress, QPointF(20, 20));
        tool.mousePress(&c1, QPointF(20, 20), ctx);
        auto c2 = makeMouse(QEvent::MouseButtonPress, QPointF(50, 20));
        tool.mousePress(&c2, QPointF(50, 20), ctx);
        auto c3 = makeMouse(QEvent::MouseButtonPress, QPointF(50, 50));
        tool.mousePress(&c3, QPointF(50, 50), ctx);
        QVERIFY(doc.pixelSelection().isNull()); // ainda não comitou
        // Esc cancela sem criar seleção
        QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        tool.keyPress(&esc, ctx);
        QVERIFY(doc.pixelSelection().isNull());
        // refaz os 3 vértices e confirma com Enter
        auto d1 = makeMouse(QEvent::MouseButtonPress, QPointF(20, 20));
        tool.mousePress(&d1, QPointF(20, 20), ctx);
        auto d2 = makeMouse(QEvent::MouseButtonPress, QPointF(50, 20));
        tool.mousePress(&d2, QPointF(50, 20), ctx);
        auto d3 = makeMouse(QEvent::MouseButtonPress, QPointF(50, 50));
        tool.mousePress(&d3, QPointF(50, 50), ctx);
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        tool.keyPress(&enter, ctx);
        QImage sel3 = doc.pixelSelection();
        QVERIFY(!sel3.isNull());
        QVERIFY(sel3.constScanLine(30)[40] > 200);  // dentro do triângulo (y <= x)
        QVERIFY(sel3.constScanLine(45)[25] == 0);   // fora do triângulo

        // --- Feather: borda fica parcialmente opaca ---
        executeSetPixelSelection(doc, nullptr, QImage(), QStringLiteral("clear"));
        tool.setPolygonal(false);
        tool.setFeather(6);
        QCOMPARE(tool.feather(), 6);
        auto p4 = makeMouse(QEvent::MouseButtonPress, QPointF(30, 30));
        tool.mousePress(&p4, QPointF(30, 30), ctx);
        auto m4 = makeMouse(QEvent::MouseMove, QPointF(70, 30));
        tool.mouseMove(&m4, QPointF(70, 30), ctx);
        auto m5 = makeMouse(QEvent::MouseMove, QPointF(70, 70));
        tool.mouseMove(&m5, QPointF(70, 70), ctx);
        auto r4 = makeMouse(QEvent::MouseButtonRelease, QPointF(30, 30));
        tool.mouseRelease(&r4, QPointF(30, 30), ctx);
        QImage sel4 = doc.pixelSelection();
        QVERIFY(!sel4.isNull());
        QVERIFY(sel4.constScanLine(40)[60] == 255); // interior profundo totalmente opaco
        bool foundPartial = false;
        for (int y = 0; y < sel4.height() && !foundPartial; ++y) {
            const uchar* row = sel4.constScanLine(y);
            for (int x = 0; x < sel4.width(); ++x)
                if (row[x] > 0 && row[x] < 250) { foundPartial = true; break; }
        }
        QVERIFY(foundPartial); // feather gera pixels parciais na borda
    }

    void lassoMagneticEdgeSnapAndPath()
    {
        // Imagem sintética: quadrado branco (20,20)-(39,39) sobre fundo preto.
        QImage img(60, 60, QImage::Format_ARGB32);
        img.fill(Qt::black);
        {
            QPainter p(&img);
            p.fillRect(20, 20, 20, 20, Qt::white);
        }

        const std::vector<float> edges = LassoTool::computeEdgeMap(img);
        QCOMPARE(edges.size(), static_cast<std::size_t>(60 * 60));
        auto at = [&](int x, int y) { return edges[static_cast<std::size_t>(y) * 60 + x]; };
        QVERIFY(at(20, 30) > 100);   // borda esquerda do quadrado: gradiente forte (cantos normalizam o máx.)
        QVERIFY(at(30, 30) < 20);    // interior: plano
        QVERIFY(at(5, 5) < 20);      // fundo: plano

        // snapToEdge: de (17,30) com raio 6 cai na borda x≈20
        const QPointF s = LassoTool::snapToEdge(edges, img.size(), QPointF(17, 30), 6);
        QVERIFY(qAbs(s.x() - 20.0) <= 2.0);
        QVERIFY(qAbs(s.y() - 30.0) <= 3.0);
        // snap em área plana devolve o próprio ponto
        const QPointF flat = LassoTool::snapToEdge(edges, img.size(), QPointF(5, 5), 3);
        QCOMPARE(flat, QPointF(5, 5));

        // magneticPath ao longo da borda superior: fica perto de y=20
        const auto path = LassoTool::magneticPath(edges, img.size(), QPointF(20, 20), QPointF(39, 20), 8);
        QVERIFY(path.size() >= 2);
        for (const QPointF& pt : path)
            QVERIFY2(qAbs(pt.y() - 20.0) <= 4.0, qPrintable(QStringLiteral("y=%1").arg(pt.y())));

        // Teste de ponta a ponta: documento com a mesma imagem 1:1 e arraste
        // magnético ao redor do quadrado -> seleção cobre o interior.
        Document doc(60, 60);
        QImage bmp(60, 60, QImage::Format_ARGB32);
        bmp.fill(Qt::black);
        {
            QPainter bp(&bmp);
            bp.fillRect(20, 20, 20, 20, Qt::white);
        }
        QVERIFY(doc.addLayer(makeImageLayer(doc, 60, 60, bmp)));
        CommandStack history;
        ToolContext ctx;
        ctx.document = &doc;
        ctx.history = &history;
        ctx.requestUpdate = [] {};
        ctx.requestStatusMessage = [](const QString&) {};

        LassoTool tool;
        tool.setMagnetic(true);
        QVERIFY(tool.isMagnetic());
        tool.setMagneticRadius(8);
        QCOMPARE(tool.magneticRadius(), 8);
        tool.setMagneticRadius(500);      // clamp em 64
        QCOMPARE(tool.magneticRadius(), 64);
        tool.setMagneticRadius(8);

        const QPointF ring[] = { QPointF(18, 18), QPointF(41, 18), QPointF(41, 41), QPointF(18, 41) };
        auto press = makeMouse(QEvent::MouseButtonPress, ring[0]);
        tool.mousePress(&press, ring[0], ctx);
        for (int i = 1; i < 4; ++i) {
            auto mv = makeMouse(QEvent::MouseMove, ring[i]);
            tool.mouseMove(&mv, ring[i], ctx);
        }
        auto rel = makeMouse(QEvent::MouseButtonRelease, ring[0]);
        tool.mouseRelease(&rel, ring[0], ctx);

        const QImage sel = doc.pixelSelection();
        QVERIFY(!sel.isNull());
        QCOMPARE(doc.pixelSelectionSpace(), SelectionSpace::Document);
        QVERIFY(sel.constScanLine(30)[30] > 200);  // interior do quadrado selecionado
        QVERIFY(sel.constScanLine(10)[10] == 0);    // fora não selecionado
    }

    void lassoMagneticLongSegmentFollowsCurve()
    {
        // Vertical wavy boundary: white where x > curve(y), y in [0,900).
        // Arm-like contours are long and curved; a single click pair can be
        // 600+ px apart (the reported failure: straight chord cutting across).
        const int W = 240, H = 900;
        auto curveX = [](double y) { return 120.0 + 55.0 * std::sin(y / 170.0); };
        QImage img(W, H, QImage::Format_ARGB32);
        img.fill(Qt::black);
        {
            QPainter p(&img);
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::white);
            QPainterPath path;
            path.moveTo(curveX(0), 0);
            for (int y = 0; y <= H; y += 8)
                path.lineTo(curveX(y), y);
            path.lineTo(W, H);
            path.lineTo(W, 0);
            path.closeSubpath();
            p.fillPath(path, Qt::white);
        }
        const std::vector<float> edges = LassoTool::computeEdgeMap(img);
        const QPointF from(curveX(100), 100);
        const QPointF to(curveX(800), 800);
        const auto path = LassoTool::magneticPath(edges, img.size(), from, to, 12);
        QVERIFY2(path.size() > 100, qPrintable(QStringLiteral("path points=%1").arg(path.size())));
        double maxDev = 0;
        for (const QPointF& pt : path)
            maxDev = std::max(maxDev, std::abs(pt.x() - curveX(pt.y())));
        QVERIFY2(maxDev <= 6.0,
                 qPrintable(QStringLiteral("max deviation from curve = %1 px (path points=%2)")
                                .arg(maxDev, 0, 'f', 1).arg(path.size())));
    }

    void lassoSnapPrefersNearEdgeOverDistantStrongEdge()
    {
        // Within the snap radius there is a moderate edge 2 px away (where the
        // cursor actually is) and a very strong texture edge 10 px away.
        // Snapping to the distant texture destroys precision.
        const QSize size(100, 100);
        std::vector<float> edges(static_cast<std::size_t>(size.width()) * size.height(), 0.0f);
        auto setE = [&](int x, int y, float v) { edges[static_cast<std::size_t>(y) * size.width() + x] = v; };
        setE(52, 50, 120.0f);   // near, moderate
        setE(53, 50, 130.0f);   // near, moderate
        setE(60, 50, 255.0f);   // far, strong
        const QPointF s = LassoTool::snapToEdge(edges, size, QPointF(50, 50), 12);
        const double dist = QLineF(s, QPointF(50, 50)).length();
        QVERIFY2(dist <= 4.0,
                 qPrintable(QStringLiteral("snapped to (%1,%2), %3 px away")
                                .arg(s.x()).arg(s.y()).arg(dist, 0, 'f', 1)));
    }

};

QTEST_MAIN(TestToolsExtras)
#include "test_tools_extras.moc"
