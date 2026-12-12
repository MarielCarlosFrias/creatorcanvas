#include <QTest>
#include <QSignalSpy>
#include <QAction>
#include <QImage>
#include <QMenu>
#include <QPainter>
#include <QPointer>
#include <QToolButton>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QApplication>
#include <atomic>
#include <memory>

#include "core/Document.h"
#include "core/document/NewDocumentSpec.h"
#include "core/image/BackgroundRemover.h"
#include "ui/aibackgrounddialog.h"
#include "ui/canvasview.h"
#include "ui/canvasoverlayrenderer.h"
#include "core/history/CommandStack.h"
#include "core/commands/LayerTransformCommands.h"
#include <QWheelEvent>

using namespace cc;

class TestAiQuick final : public QObject
{
    Q_OBJECT

private slots:
    void testRemoverCancellationPreSet();
    void testCanvasViewDestructionDuringQuickAi();
    void testCanvasViewConsecutiveCalls();
    void testResultAppliedOnlyToTargetLayer();
    void testDialogResetActionReachesMaskCanvas();
    void testMaskBrushStrokeIsContinuous();
    void testPaintSizeBracketKeys();
    void testAltEyedropperDoesNotStealSelectionGestures();
    void testEyedropperSampleSizeAverages();
    void testColorSamplerPinsAddMoveRemove();
    void testGuideDragMovesAndRemoves();
    void testArrowNudgeCoalescesToOneUndoStep();
    void testShiftWheelPansHorizontally();
    void testRulerStepsAdaptToZoom();
    void testEyedropperDragSamplesContinuously();
    void testBracketKeysResizeMoreBrushTools();
    void testCtrlTrackpadWheelPinchZooms();
    void testVisibleCenterFollowsPan();
    void testSharedInstanceCachesSessionPerModelPath();
    void testApplyMatteSubjectHoleSpecksAndCancel();
};

void TestAiQuick::testRemoverCancellationPreSet()
{
    QImage testImg(128, 128, QImage::Format_ARGB32_Premultiplied);
    testImg.fill(Qt::red);

    std::atomic<bool> cancelFlag(true);
    BackgroundRemover remover;
    QImage result = remover.removeBackground(testImg, &cancelFlag);

    // Deve abortar imediatamente e retornar imagem nula
    QVERIFY(result.isNull());
}

void TestAiQuick::testCanvasViewDestructionDuringQuickAi()
{
    NewDocumentSpec spec;
    spec.width = 400;
    spec.height = 400;
    spec.transparentBackground = true;
    auto doc = createDocument(spec);

    QImage img(64, 64, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::blue);
    LayerId assetId = doc->assets().addImage(img);

    auto imgLayer = std::make_unique<ImageLayer>();
    imgLayer->assetId = assetId;
    imgLayer->naturalWidth = 64;
    imgLayer->naturalHeight = 64;
    LayerId layerId = imgLayer->id();
    doc->addLayer(std::move(imgLayer));

    // Instancia CanvasView dinamicamente
    auto* view = new CanvasView();
    view->setDocument(doc.get());

    // Dispara a remoção rápida
    view->removeBackgroundAiQuick(layerId);
    QVERIFY(view->isQuickAiRunning());

    // Deleta o CanvasView imediatamente com a thread ainda em execução
    delete view;

    // Se chegou aqui sem falha de segmentação (use-after-free) ou assert, o teste passou
    QVERIFY(true);
}

void TestAiQuick::testCanvasViewConsecutiveCalls()
{
    NewDocumentSpec spec;
    spec.width = 400;
    spec.height = 400;
    spec.transparentBackground = true;
    auto doc = createDocument(spec);

    QImage img1(64, 64, QImage::Format_ARGB32_Premultiplied);
    img1.fill(Qt::yellow);
    LayerId asset1 = doc->assets().addImage(img1);

    auto layer1 = std::make_unique<ImageLayer>();
    layer1->assetId = asset1;
    layer1->naturalWidth = 64;
    layer1->naturalHeight = 64;
    LayerId id1 = layer1->id();
    doc->addLayer(std::move(layer1));

    QImage img2(64, 64, QImage::Format_ARGB32_Premultiplied);
    img2.fill(Qt::cyan);
    LayerId asset2 = doc->assets().addImage(img2);

    auto layer2 = std::make_unique<ImageLayer>();
    layer2->assetId = asset2;
    layer2->naturalWidth = 64;
    layer2->naturalHeight = 64;
    LayerId id2 = layer2->id();
    doc->addLayer(std::move(layer2));

    CanvasView view;
    view.setDocument(doc.get());

    QSignalSpy busySpy(&view, &CanvasView::quickAiBusyChanged);

    // Dispara a primeira chamada para a camada 1
    view.removeBackgroundAiQuick(id1);
    QVERIFY(view.isQuickAiRunning());

    // Imediatamente dispara a segunda chamada para a camada 2
    // Não deve travar a UI e deve agendar a camada 2
    view.removeBackgroundAiQuick(id2);
    QVERIFY(view.isQuickAiRunning());

    // Aguarda conclusão de todo o processamento de background
    QTRY_VERIFY_WITH_TIMEOUT(!view.isQuickAiRunning(), 30000);

    QVERIFY(busySpy.count() >= 1);
}

void TestAiQuick::testResultAppliedOnlyToTargetLayer()
{
    NewDocumentSpec spec;
    spec.width = 400;
    spec.height = 400;
    spec.transparentBackground = true;
    auto doc = createDocument(spec);

    QImage img1(64, 64, QImage::Format_ARGB32_Premultiplied);
    img1.fill(Qt::green);
    LayerId asset1 = doc->assets().addImage(img1);

    auto layer1 = std::make_unique<ImageLayer>();
    layer1->name = QStringLiteral("Layer1");
    layer1->assetId = asset1;
    layer1->naturalWidth = 64;
    layer1->naturalHeight = 64;
    LayerId id1 = layer1->id();
    doc->addLayer(std::move(layer1));

    QImage img2(48, 48, QImage::Format_ARGB32_Premultiplied);
    img2.fill(Qt::magenta);
    LayerId asset2 = doc->assets().addImage(img2);

    auto layer2 = std::make_unique<ImageLayer>();
    layer2->name = QStringLiteral("Layer2");
    layer2->assetId = asset2;
    layer2->naturalWidth = 48;
    layer2->naturalHeight = 48;
    LayerId id2 = layer2->id();
    doc->addLayer(std::move(layer2));

    CanvasView view;
    view.setDocument(doc.get());

    // Dispara remoção rápida apenas na Layer 1
    view.removeBackgroundAiQuick(id1);

    // Aguarda finalização
    QTRY_VERIFY_WITH_TIMEOUT(!view.isQuickAiRunning(), 30000);

    // Verifica que Layer 2 permaneceu estritamente intacta
    Layer* l2 = doc->findLayer(id2);
    QVERIFY(l2 != nullptr);
    auto* imgL2 = static_cast<ImageLayer*>(l2);
    QCOMPARE(imgL2->assetId, asset2);
    QCOMPARE(imgL2->naturalWidth, 48);
    QCOMPARE(imgL2->naturalHeight, 48);
    QCOMPARE(imgL2->name, QStringLiteral("Layer2"));
}

    void testSelectionModeApiContract()
    {
        // Modo normal: finalSelection() é sempre nulo (o resultado é imagem).
        QImage src(16, 16, QImage::Format_ARGB32);
        src.fill(qRgba(200, 30, 30, 255));

        AiBackgroundDialog normal(src, nullptr, nullptr, /*autoRunInference=*/false);
        // Sem inferência, o canvas devolve a própria imagem de origem.
        QCOMPARE(normal.finalImage().size(), QSize(16, 16));
        // ...mas nunca uma seleção: o motor de seleção é exclusivo do modo.
        QVERIFY(normal.finalSelection().isNull());

        // Modo seleção: a máscara da silhueta fica disponível (Alpha8 do
        // tamanho da imagem original) mesmo sem inferência corrida.
        AiBackgroundDialog selection(src, nullptr, nullptr, /*autoRunInference=*/false,
                                     /*selectionMode=*/true);
        const QImage mask = selection.finalSelection();
        QVERIFY(!mask.isNull());
        QCOMPARE(mask.size(), QSize(16, 16));
    }

void TestAiQuick::testDialogResetActionReachesMaskCanvas()
{
    QImage src(16, 16, QImage::Format_ARGB32);
    src.fill(qRgba(200, 30, 30, 255));

    AiBackgroundDialog dialog(src, nullptr, nullptr, /*autoRunInference=*/false);
    auto* canvas = dialog.findChild<MaskEditCanvas*>();
    QVERIFY(canvas);

    QSignalSpy doneSpy(canvas, &MaskEditCanvas::editingDone);
    QAction* resetAction = nullptr;
    const auto menus = dialog.findChildren<QMenu*>();
    for (QMenu* menu : menus) {
        for (QAction* action : menu->actions()) {
            if (action->text().contains(QStringLiteral("Reset"), Qt::CaseInsensitive))
                resetAction = action;
        }
    }
    QVERIFY(resetAction);
    resetAction->trigger();
    QTRY_COMPARE_WITH_TIMEOUT(doneSpy.count(), 1, 1000);
}

void TestAiQuick::testMaskBrushStrokeIsContinuous()
{
    // Fast mouse movement must produce a continuous stroke, not disconnected
    // stamps at the sampled event positions.
    QImage src(100, 100, QImage::Format_RGBA8888);
    src.fill(qRgba(200, 30, 30, 255));

    MaskEditCanvas canvas;
    canvas.resize(200, 200); // scale 2x: widget (20,100) <-> image (10,50)
    canvas.show();
    canvas.setImage(src, src);
    canvas.setMode(MaskEditCanvas::Erase);
    canvas.setBrushRadius(3);

    auto send = [&canvas](QEvent::Type type, const QPoint& pos, Qt::MouseButtons buttons) {
        QMouseEvent ev(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &ev);
    };
    send(QEvent::MouseButtonPress, QPoint(21, 101), Qt::LeftButton);
    send(QEvent::MouseMove, QPoint(181, 101), Qt::LeftButton); // jump to image x=90
    send(QEvent::MouseButtonRelease, QPoint(181, 101), Qt::NoButton);

    const QImage edited = canvas.getEditedImage();
    QVERIFY(!edited.isNull());
    // Midpoint of the stroke must be erased (alpha 0) thanks to interpolation.
    QCOMPARE(qAlpha(edited.pixel(50, 50)), 0);
    QCOMPARE(qAlpha(edited.pixel(10, 50)), 0);
    QCOMPARE(qAlpha(edited.pixel(90, 50)), 0);
    // Away from the stroke the image stays opaque.
    QCOMPARE(qAlpha(edited.pixel(50, 10)), 255);
}

void TestAiQuick::testPaintSizeBracketKeys()
{
    // A dica do pincel promete [ e ] para o tamanho: as teclas têm de
    // ajustar de facto (e avisar a barra de opções via sinal).
    CanvasView canvas;
    canvas.show();
    canvas.setFocus();
    QVERIFY(QTest::qWaitForWindowExposed(&canvas));
    canvas.setTool(CanvasTool::Paint);
    QSignalSpy sizeSpy(&canvas, &CanvasView::paintSizeChanged);
    QVERIFY(sizeSpy.isValid());

    canvas.setPaintSize(20);
    QCOMPARE(sizeSpy.count(), 1);
    QCOMPARE(sizeSpy.last().at(0).toInt(), 20);

    QTest::keyPress(&canvas, Qt::Key_BracketRight);
    QCOMPARE(sizeSpy.last().at(0).toInt(), 22);

    QTest::keyPress(&canvas, Qt::Key_BracketLeft, Qt::ShiftModifier);
    QCOMPARE(sizeSpy.last().at(0).toInt(), 12);

    // Fora da ferramenta de pintura as teclas não mexem no tamanho.
    canvas.setTool(CanvasTool::Select);
    QTest::keyPress(&canvas, Qt::Key_BracketRight);
    QCOMPARE(sizeSpy.last().at(0).toInt(), 12);
}

void TestAiQuick::testAltEyedropperDoesNotStealSelectionGestures()
{
    // Alt+click samples a colour with paint-like tools, but with the
    // selection tools Alt is their OWN gesture (subtract/intersect) and
    // must not be stolen by the temporary eyedropper.
    Document doc(64, 64);
    QImage red(64, 64, QImage::Format_ARGB32);
    red.fill(QColor(200, 30, 30, 255));
    auto layer = std::make_unique<ImageLayer>();
    layer->assetId = doc.assets().addImage(red);
    layer->naturalWidth = 64;
    layer->naturalHeight = 64;
    layer->transform.position = QPointF(32, 32);
    const LayerId layerId = layer->id();
    QVERIFY(doc.addLayer(std::move(layer)));

    CanvasView view;
    view.setDocument(&doc);
    view.resize(256, 256);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    view.setSelectedLayer(layerId);

    const QPoint devPos = view.docToDevice().map(QPointF(32, 32)).toPoint();
    QSignalSpy pickedSpy(&view, &CanvasView::colorPicked);
    QVERIFY(pickedSpy.isValid());

    auto sendAltPress = [&view, devPos]() {
        QMouseEvent press(QEvent::MouseButtonPress, devPos, devPos, Qt::LeftButton,
                          Qt::LeftButton, Qt::AltModifier);
        QApplication::sendEvent(&view, &press);
        QMouseEvent release(QEvent::MouseButtonRelease, devPos, devPos, Qt::LeftButton,
                            Qt::NoButton, Qt::AltModifier);
        QApplication::sendEvent(&view, &release);
    };

    view.setTool(CanvasTool::Paint);
    sendAltPress();
    QCOMPARE(pickedSpy.count(), 1); // Alt+click with Paint still samples

    pickedSpy.clear();
    view.setTool(CanvasTool::Marquee);
    sendAltPress();
    QCOMPARE(pickedSpy.count(), 0); // Marquee owns Alt (subtract)

    pickedSpy.clear();
    view.setTool(CanvasTool::MagicWand);
    sendAltPress();
    QCOMPARE(pickedSpy.count(), 0); // Wand owns Alt (subtract)
}

void TestAiQuick::testEyedropperSampleSizeAverages()
{
    // Sample size 3x3 averages the neighbourhood: a single white pixel on
    // black samples near-black, while point sampling returns pure white.
    Document doc(64, 64);
    QImage img(64, 64, QImage::Format_ARGB32);
    img.fill(QColor(0, 0, 0, 255));
    img.setPixel(32, 32, qRgb(255, 255, 255));
    auto layer = std::make_unique<ImageLayer>();
    layer->assetId = doc.assets().addImage(img);
    layer->naturalWidth = 64;
    layer->naturalHeight = 64;
    layer->transform.position = QPointF(32, 32);
    const LayerId layerId = layer->id();
    QVERIFY(doc.addLayer(std::move(layer)));

    CanvasView view;
    view.setDocument(&doc);
    view.resize(256, 256);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    view.setSelectedLayer(layerId);
    view.setTool(CanvasTool::Eyedropper);
    const QPoint devPos = view.docToDevice().map(QPointF(32, 32)).toPoint();

    QSignalSpy pickedSpy(&view, &CanvasView::colorPicked);
    auto clickCenter = [&view, devPos]() {
        QMouseEvent press(QEvent::MouseButtonPress, devPos, devPos, Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&view, &press);
    };

    view.setSampleSize(1);
    clickCenter();
    QCOMPARE(pickedSpy.count(), 1);
    QCOMPARE(pickedSpy.last().at(0).value<QColor>().red(), 255);

    pickedSpy.clear();
    view.setSampleSize(3);
    clickCenter();
    QCOMPARE(pickedSpy.count(), 1);
    QVERIFY(pickedSpy.last().at(0).value<QColor>().red() < 100); // 255/9 ≈ 28
}

void TestAiQuick::testColorSamplerPinsAddMoveRemove()
{
    Document doc(64, 64);
    QImage img(64, 64, QImage::Format_ARGB32);
    img.fill(QColor(200, 30, 30, 255));
    auto layer = std::make_unique<ImageLayer>();
    layer->assetId = doc.assets().addImage(img);
    layer->naturalWidth = 64;
    layer->naturalHeight = 64;
    layer->transform.position = QPointF(32, 32);
    const LayerId layerId = layer->id();
    QVERIFY(doc.addLayer(std::move(layer)));

    CanvasView view;
    view.setDocument(&doc);
    view.resize(256, 256);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    view.setSelectedLayer(layerId);
    view.setTool(CanvasTool::Eyedropper);

    auto sendClick = [&view](const QPointF& docPos, Qt::MouseButton btn, Qt::KeyboardModifiers mods) {
        const QPoint devPos = view.docToDevice().map(docPos).toPoint();
        QMouseEvent press(QEvent::MouseButtonPress, devPos, devPos, btn, btn, mods);
        QApplication::sendEvent(&view, &press);
    };

    sendClick(QPointF(20, 20), Qt::LeftButton, Qt::ShiftModifier);
    QCOMPARE(view.colorSamplers().size(), 1);
    QVERIFY(qAbs(view.colorSamplers().first().x() - 20.0) <= 2.0);

    // Shift+click near the pin moves it instead of adding another.
    sendClick(QPointF(22, 21), Qt::LeftButton, Qt::ShiftModifier);
    QCOMPARE(view.colorSamplers().size(), 1);
    QVERIFY(qAbs(view.colorSamplers().first().x() - 22.0) <= 2.0);

    // Right-click on the pin removes it.
    sendClick(view.colorSamplers().first(), Qt::RightButton, Qt::NoModifier);
    QCOMPARE(view.colorSamplers().size(), 0);
}

void TestAiQuick::testSharedInstanceCachesSessionPerModelPath()
{
    // Mesma chave -> mesma instância (a sessão ONNX é carregada uma vez só).
    const auto a = BackgroundRemover::sharedInstance();
    const auto b = BackgroundRemover::sharedInstance();
    QVERIFY(a);
    QCOMPARE(a.get(), b.get());

    const QString p = BackgroundRemover::findModelPath(QStringLiteral("u2netp.onnx"));
    if (!p.isEmpty()) {
        const auto c = BackgroundRemover::sharedInstance(p);
        const auto d = BackgroundRemover::sharedInstance(p);
        QVERIFY(c);
        QCOMPARE(c.get(), d.get());
        // Caminho diferente do default -> instância diferente.
        if (BackgroundRemover::findModelPath() != p)
            QVERIFY(c.get() != a.get());
    }
}

void TestAiQuick::testApplyMatteSubjectHoleSpecksAndCancel()
{
    QImage input(16, 16, QImage::Format_ARGB32);
    input.fill(Qt::red);

    // Metade esquerda = sujeito, direita = fundo; furo 2x2 dentro do sujeito;
    // 1 píxel isolado no canto inferior direito (mancha).
    QImage raw(16, 16, QImage::Format_Grayscale8);
    for (int y = 0; y < 16; ++y) {
        uchar* row = raw.scanLine(y);
        for (int x = 0; x < 16; ++x)
            row[x] = x < 8 ? 255 : 0;
    }
    raw.scanLine(4)[4] = 0; raw.scanLine(4)[5] = 0;
    raw.scanLine(5)[4] = 0; raw.scanLine(5)[5] = 0;
    raw.scanLine(14)[14] = 255;

    const QImage out = BackgroundRemover::applyMatte(input, raw);
    QCOMPARE(out.size(), QSize(16, 16));
    QCOMPARE(out.pixelColor(2, 8).alpha(), 255);    // sujeito opaco
    QCOMPARE(out.pixelColor(12, 8).alpha(), 0);     // fundo transparente
    QCOMPARE(out.pixelColor(4, 4).alpha(), 255);    // furo interno preenchido
    QCOMPARE(out.pixelColor(14, 14).alpha(), 0);    // mancha isolada removida

    // Cancelamento presetado aborta e devolve imagem nula.
    std::atomic<bool> cancelFlag(true);
    QVERIFY(BackgroundRemover::applyMatte(input, raw, {}, &cancelFlag).isNull());
}

namespace {
std::unique_ptr<ImageLayer> makeRed64Layer(Document& doc, LayerId& outId)
{
    QImage red(64, 64, QImage::Format_ARGB32);
    red.fill(QColor(200, 30, 30, 255));
    auto layer = std::make_unique<ImageLayer>();
    layer->assetId = doc.assets().addImage(red);
    layer->naturalWidth = 64;
    layer->naturalHeight = 64;
    layer->transform.position = QPointF(32, 32);
    outId = layer->id();
    return layer;
}
QPoint toDev(CanvasView& view, const QPointF& doc)
{
    return view.docToDevice().map(doc).toPoint();
}
void sendMouse(CanvasView& view, QEvent::Type type, const QPoint& pos,
               Qt::MouseButtons buttons)
{
    QMouseEvent ev(type, QPointF(pos), QPointF(pos), Qt::LeftButton, buttons,
                   Qt::NoModifier);
    QApplication::sendEvent(&view, &ev);
}
} // namespace

void TestAiQuick::testGuideDragMovesAndRemoves()
{
    Document doc(64, 64);
    LayerId layerId;
    QVERIFY(doc.addLayer(makeRed64Layer(doc, layerId)));
    doc.addGuide(Guide{false, 20.0}); // vertical at x=20

    CanvasView view;
    view.setDocument(&doc);
    view.resize(256, 256);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    view.setShowRulers(true);

    // Drag the existing guide from x=20 to x=34: it moves (no copy left).
    const QPoint from = toDev(view, QPointF(20, 32));
    const QPoint to = toDev(view, QPointF(34, 32));
    sendMouse(view, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(view, QEvent::MouseMove, to, Qt::LeftButton);
    sendMouse(view, QEvent::MouseButtonRelease, to, Qt::NoButton);
    QCOMPARE(doc.guides().size(), size_t(1));
    QVERIFY(std::abs(doc.guides().front().position - 34.0) < 1.0);

    // Drag it off-canvas: removed.
    const QPoint from2 = toDev(view, QPointF(doc.guides().front().position, 32));
    const QPoint out = toDev(view, QPointF(-40, 32));
    sendMouse(view, QEvent::MouseButtonPress, from2, Qt::LeftButton);
    sendMouse(view, QEvent::MouseMove, out, Qt::LeftButton);
    sendMouse(view, QEvent::MouseButtonRelease, out, Qt::NoButton);
    QVERIFY(doc.guides().empty());
}

void TestAiQuick::testArrowNudgeCoalescesToOneUndoStep()
{
    Document doc(64, 64);
    LayerId layerId;
    QVERIFY(doc.addLayer(makeRed64Layer(doc, layerId)));

    CommandStack history;
    CanvasView view;
    view.setDocument(&doc);
    view.setHistory(&history);
    view.resize(256, 256);
    view.show();
    view.setFocus();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    view.setSelectedLayer(layerId);
    connect(&view, &CanvasView::transformCommitted, this,
            [&](const LayerId& id, const AffineTransform& oldT,
                const AffineTransform& newT) {
                history.execute(std::make_unique<SetLayerTransformCommand>(
                    doc, id, oldT, newT));
            });
    QSignalSpy committedSpy(&view, &CanvasView::transformCommitted);
    QVERIFY(committedSpy.isValid());

    const double startX = doc.findLayer(layerId)->transform.position.x();
    auto sendKey = [&view](int key) {
        QKeyEvent ev(QEvent::KeyPress, key, Qt::NoModifier);
        ev.ignore(); // synthetic events start accepted; view checks isAccepted()
        QApplication::sendEvent(&view, &ev);
    };
    sendKey(Qt::Key_Right);
    sendKey(Qt::Key_Right);
    sendKey(Qt::Key_Right);
    // Applied immediately, but still one pending burst (no undo step yet).
    QCOMPARE(doc.findLayer(layerId)->transform.position.x(), startX + 3.0);
    QCOMPARE(committedSpy.count(), 0);

    // A non-arrow key flushes the burst as a single commit.
    sendKey(Qt::Key_F);
    QCOMPARE(committedSpy.count(), 1);
    QCOMPARE(history.undoCount(), 1);
    history.undo();
    QCOMPARE(doc.findLayer(layerId)->transform.position.x(), startX);
}

void TestAiQuick::testShiftWheelPansHorizontally()
{
    Document doc(64, 64);
    LayerId layerId;
    QVERIFY(doc.addLayer(makeRed64Layer(doc, layerId)));

    CanvasView view;
    view.setDocument(&doc);
    view.resize(256, 256);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));

    const double zoom0 = view.zoom();
    const double tx0 = view.docToDevice().m11() * 0 + view.docToDevice().m31();
    const double ty0 = view.docToDevice().m32();
    QWheelEvent ev(QPointF(128, 128), QPointF(128, 128), QPoint(),
                   QPoint(0, 120), Qt::NoButton, Qt::ShiftModifier,
                   Qt::ScrollPhase::NoScrollPhase, false);
    QApplication::sendEvent(&view, &ev);
    // One notch (120) pans 60 px horizontally; zoom and Y unchanged.
    QVERIFY(std::abs(view.docToDevice().m31() - tx0 - 60.0) < 0.01);
    QVERIFY(std::abs(view.docToDevice().m32() - ty0) < 0.01);
    QVERIFY(std::abs(view.zoom() - zoom0) < 1e-9);
}

void TestAiQuick::testRulerStepsAdaptToZoom()
{
    // Major step is the smallest 1/2/5x10^n spanning >= 64 device px;
    // minor is major/5. Fixed 10/100 steps collapsed at low zoom.
    auto check = [this](double zoom, double expMajor) {
        const auto [minor, major] = CanvasOverlayRenderer::rulerSteps(zoom);
        QVERIFY2(std::abs(major - expMajor) < 1e-9,
                 qPrintable(QStringLiteral("zoom=%1 major=%2").arg(zoom).arg(major)));
        QVERIFY(std::abs(minor * 5.0 - major) < 1e-9);
        QVERIFY(major * zoom >= 64.0 - 1e-9);
    };
    check(0.125, 1000.0);  // 12.5%: old fixed major (100) was 12.5 device px
    check(1.0, 100.0);
    check(8.0, 10.0);      // 800%: old minor (10) was 80 device px apart
    check(0.5, 200.0);
}

void TestAiQuick::testEyedropperDragSamplesContinuously()
{
    // Pressing on red and dragging to blue keeps sampling: colorPicked
    // fires again on the move (before any release).
    Document doc(64, 64);
    QImage img(64, 64, QImage::Format_ARGB32);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            img.setPixel(x, y, x < 32 ? qRgb(200, 30, 30) : qRgb(30, 30, 200));
    auto layer = std::make_unique<ImageLayer>();
    layer->assetId = doc.assets().addImage(img);
    layer->naturalWidth = 64;
    layer->naturalHeight = 64;
    layer->transform.position = QPointF(32, 32);
    const LayerId layerId = layer->id();
    QVERIFY(doc.addLayer(std::move(layer)));

    CanvasView view;
    view.setDocument(&doc);
    view.resize(256, 256);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    view.setSelectedLayer(layerId);
    view.setTool(CanvasTool::Eyedropper);

    QSignalSpy pickedSpy(&view, &CanvasView::colorPicked);
    QVERIFY(pickedSpy.isValid());
    const QPoint redPos = view.docToDevice().map(QPointF(16, 32)).toPoint();
    const QPoint bluePos = view.docToDevice().map(QPointF(48, 32)).toPoint();
    auto send = [&view](QEvent::Type type, const QPoint& pos, Qt::MouseButtons b) {
        QMouseEvent ev(type, QPointF(pos), QPointF(pos), Qt::LeftButton, b, Qt::NoModifier);
        QApplication::sendEvent(&view, &ev);
    };
    send(QEvent::MouseButtonPress, redPos, Qt::LeftButton);
    QCOMPARE(pickedSpy.count(), 1);
    QVERIFY(pickedSpy.last().at(0).value<QColor>().red() > 150);
    send(QEvent::MouseMove, bluePos, Qt::LeftButton);
    QVERIFY(pickedSpy.count() >= 2);
    const QColor last = pickedSpy.last().at(0).value<QColor>();
    QVERIFY2(last.blue() > 150 && last.red() < 100,
             qPrintable(QStringLiteral("drag sampled #%1").arg(last.name())));
    send(QEvent::MouseButtonRelease, bluePos, Qt::NoButton);
    // After release, further moves no longer sample.
    const int afterRelease = pickedSpy.count();
    send(QEvent::MouseMove, redPos, Qt::NoButton);
    QCOMPARE(pickedSpy.count(), afterRelease);
}

void TestAiQuick::testBracketKeysResizeMoreBrushTools()
{
    // [ and ] resize Quick Selection, Liquify and History Brush too.
    CanvasView canvas;
    canvas.show();
    canvas.setFocus();
    QVERIFY(QTest::qWaitForWindowExposed(&canvas));

    canvas.setTool(CanvasTool::QuickSelection);
    const int qs0 = canvas.quickSelectBrushSize();
    QTest::keyPress(&canvas, Qt::Key_BracketRight);
    QCOMPARE(canvas.quickSelectBrushSize(), qs0 + 2);
    QTest::keyPress(&canvas, Qt::Key_BracketLeft, Qt::ShiftModifier);
    QCOMPARE(canvas.quickSelectBrushSize(), qs0 - 8);

    canvas.setTool(CanvasTool::Liquify);
    const int liq0 = canvas.liquifyBrushSize();
    QTest::keyPress(&canvas, Qt::Key_BracketRight);
    QCOMPARE(canvas.liquifyBrushSize(), liq0 + 2);

    canvas.setTool(CanvasTool::HistoryBrush);
    const int hist0 = canvas.historyBrushSize();
    QTest::keyPress(&canvas, Qt::Key_BracketLeft);
    QCOMPARE(canvas.historyBrushSize(), hist0 - 2);
}

void TestAiQuick::testCtrlTrackpadWheelPinchZooms()
{
    // Ctrl + pixelDelta (trackpad pinch, no wheel notches) zooms smoothly
    // instead of being ignored.
    Document doc(64, 64);
    LayerId layerId;
    QVERIFY(doc.addLayer(makeRed64Layer(doc, layerId)));

    CanvasView view;
    view.setDocument(&doc);
    view.resize(256, 256);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));

    const double zoom0 = view.zoom();
    QWheelEvent ev(QPointF(128, 128), QPointF(128, 128), QPoint(0, 10),
                   QPoint(0, 0), Qt::NoButton, Qt::ControlModifier,
                   Qt::ScrollPhase::NoScrollPhase, false);
    QApplication::sendEvent(&view, &ev);
    QVERIFY2(view.zoom() > zoom0 * 1.02,
             qPrintable(QStringLiteral("zoom %1 -> %2").arg(zoom0).arg(view.zoom())));
}

void TestAiQuick::testVisibleCenterFollowsPan()
{
    // New text/shapes/imports/pastes are inserted at the visible centre,
    // which follows pan/zoom instead of the document centre.
    Document doc(200, 200);
    LayerId layerId;
    {
        QImage img(200, 200, QImage::Format_ARGB32);
        img.fill(Qt::white);
        auto layer = std::make_unique<ImageLayer>();
        layer->assetId = doc.assets().addImage(img);
        layer->naturalWidth = 200;
        layer->naturalHeight = 200;
        layer->transform.position = QPointF(100, 100);
        layerId = layer->id();
        QVERIFY(doc.addLayer(std::move(layer)));
    }
    CanvasView view;
    view.setDocument(&doc);
    view.resize(256, 256);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));

    const QPointF c0 = view.visibleCenterDoc();
    QVERIFY(std::abs(c0.x() - 100.0) < 1.0 && std::abs(c0.y() - 100.0) < 1.0);
    const double z = view.zoom();
    view.panByWidget(QPointF(50, 0));
    const QPointF c1 = view.visibleCenterDoc();
    QVERIFY2(std::abs(c1.x() - (c0.x() - 50.0 / z)) < 0.01,
             qPrintable(QStringLiteral("centre x %1 -> %2 (zoom %3)").arg(c0.x()).arg(c1.x()).arg(z)));
    QVERIFY(std::abs(c1.y() - c0.y()) < 0.01);
}

QTEST_MAIN(TestAiQuick)
#include "test_ai_quick.moc"
