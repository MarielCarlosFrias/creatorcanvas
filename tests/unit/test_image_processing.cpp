#include <QTest>
#include <QImage>
#include <QPainter>
#include <QPolygonF>
#include <QDebug>

#include "core/image/ImageProcessing.h"
#include "core/assets/AssetStore.h"
#include "core/Document.h"
#include "core/history/CommandStack.h"
#include "core/history/DocumentCommands.h"

using namespace cc;

class TestImageProcessing : public QObject
{
    Q_OBJECT

private slots:
    void testContentAwareFill();
    void testCropImage();
    void testFindAlphaContentBounds();
    void testCalculateAspectCropRect();
    void testRemoveBackgroundContiguous();
    void testRemoveBackgroundNonContiguous();
    void testScissorsCutKeepInside();
    void testScissorsCutEraseInside();
    void testCloneStamp();
    void testCloneStampHardnessAndOpacity();
    void testMagicWandTolerance();
    void testScissorsCutFreehand();
    void testAssetStoreAddImage();
    void testModifyImageLayerCommand();
    void testColorToAlpha();
    void testMockupWarpQuadIdentity();
    void testMockupWarpFreeShapeHexagon();
    void testMockupWarpModesDiffer();
    void testMockupWarpQuadAnyOrder();
    void testMockupWarpFollowsClickOrder();
    void testMockupWarpFivePointsHonorsEdgePoint();
    void testMockupWarpFivePointsShapeFit();
    void testMockupWarpPolygonShapeFit();
};

void TestImageProcessing::testCropImage()
{
    QImage img(100, 100, QImage::Format_ARGB32);
    img.fill(Qt::blue);

    // Recorte valido 40x30
    QRect cropRect(10, 20, 40, 30);
    QImage cropped = ImageProcessing::cropImage(img, cropRect);
    QCOMPARE(cropped.width(), 40);
    QCOMPARE(cropped.height(), 30);
    QCOMPARE(cropped.pixelColor(0, 0), QColor(Qt::blue));

    // Recorte que ultrapassa os limites da imagem original (deve intersectar)
    QRect overflowRect(80, 80, 50, 50);
    QImage clipped = ImageProcessing::cropImage(img, overflowRect);
    QCOMPARE(clipped.width(), 20);
    QCOMPARE(clipped.height(), 20);

    // Recorte totalmente fora dos limites
    QRect outsideRect(200, 200, 50, 50);
    QImage empty = ImageProcessing::cropImage(img, outsideRect);
    QVERIFY(empty.isNull());
}

void TestImageProcessing::testFindAlphaContentBounds()
{
    QImage image(8, 6, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QVERIFY(!ImageProcessing::findAlphaContentBounds(image).isValid());

    image.setPixelColor(3, 2, QColor(10, 20, 30, 1));
    image.setPixelColor(5, 4, QColor(40, 50, 60, 255));
    QCOMPARE(ImageProcessing::findAlphaContentBounds(image), QRect(3, 2, 3, 3));

    image.fill(QColor(1, 2, 3, 255));
    QCOMPARE(ImageProcessing::findAlphaContentBounds(image), image.rect());
    QVERIFY(!ImageProcessing::findAlphaContentBounds(QImage()).isValid());
}

void TestImageProcessing::testCalculateAspectCropRect()
{
    QSize size(200, 100);

    // Proporcao quadrada 1:1 -> deve gerar 100x100 centralizado (x=50, y=0)
    QRect squareCrop = ImageProcessing::calculateAspectCropRect(size, 1.0);
    QCOMPARE(squareCrop.width(), 100);
    QCOMPARE(squareCrop.height(), 100);
    QCOMPARE(squareCrop.x(), 50);
    QCOMPARE(squareCrop.y(), 0);

    // Proporcao 2:1 -> cabe perfeitamente na imagem 200x100
    QRect exactCrop = ImageProcessing::calculateAspectCropRect(size, 2.0);
    QCOMPARE(exactCrop.width(), 200);
    QCOMPARE(exactCrop.height(), 100);
}

void TestImageProcessing::testRemoveBackgroundContiguous()
{
    // Cria imagem 100x100 com fundo vermelho, retangulo central verde e circulo interno vermelho
    QImage img(100, 100, QImage::Format_ARGB32);
    img.fill(QColor(255, 0, 0)); // Fundo vermelho

    {
        QPainter p(&img);
        p.fillRect(20, 20, 60, 60, QColor(0, 255, 0)); // Ilha verde isolando o centro
        p.fillRect(40, 40, 20, 20, QColor(255, 0, 0)); // Ponto interno vermelho
    }

    // Varinha magica no ponto (0, 0) com contiguous = true
    QImage result = ImageProcessing::removeBackground(img, QPoint(0, 0), 10, true);

    // O fundo externo deve estar transparente
    QCOMPARE(result.pixelColor(0, 0).alpha(), 0);
    QCOMPARE(result.pixelColor(10, 10).alpha(), 0);

    // A barreira verde deve continuar opaca
    QCOMPARE(result.pixelColor(25, 25).alpha(), 255);
    QCOMPARE(result.pixelColor(25, 25), QColor(0, 255, 0));

    // O ponto vermelho interno estava isolado pela barreira verde, portanto NAO deve ter sido removido
    QCOMPARE(result.pixelColor(45, 45).alpha(), 255);
    QCOMPARE(result.pixelColor(45, 45), QColor(255, 0, 0));
}

void TestImageProcessing::testRemoveBackgroundNonContiguous()
{
    // Mesma imagem anterior
    QImage img(100, 100, QImage::Format_ARGB32);
    img.fill(QColor(255, 0, 0));

    {
        QPainter p(&img);
        p.fillRect(20, 20, 60, 60, QColor(0, 255, 0));
        p.fillRect(40, 40, 20, 20, QColor(255, 0, 0));
    }

    // Varinha magica com contiguous = false (remove todos os vermelhos da imagem)
    QImage result = ImageProcessing::removeBackground(img, QPoint(0, 0), 10, false);

    // Fundo externo transparente
    QCOMPARE(result.pixelColor(0, 0).alpha(), 0);
    // Ponto vermelho interno agora TAMBEM deve estar transparente
    QCOMPARE(result.pixelColor(45, 45).alpha(), 0);
    // Barreira verde permanece intacta
    QCOMPARE(result.pixelColor(25, 25).alpha(), 255);
}

void TestImageProcessing::testScissorsCutKeepInside()
{
    QImage img(100, 100, QImage::Format_ARGB32);
    img.fill(Qt::yellow);

    // Poligono triangular de corte
    QPolygonF triangle;
    triangle << QPointF(50, 10) << QPointF(90, 80) << QPointF(10, 80);

    ScissorsCutResult res = ImageProcessing::scissorsCut(img, triangle, true, true);

    QVERIFY(!res.image.isNull());
    // Caixa delimitadora do triangulo: x=10..90 (w=80), y=10..80 (h=70)
    QCOMPARE(res.offset.x(), 10);
    QCOMPARE(res.offset.y(), 10);
    QCOMPARE(res.image.width(), 80);
    QCOMPARE(res.image.height(), 70);

    // Ponto no centro do triangulo deve ser opaco
    // Centro do triangulo original (50, 55), relativo ao recorte (50-10, 55-10) = (40, 45)
    QVERIFY(res.image.pixelColor(40, 45).alpha() > 200);

    // Canto superior esquerdo da caixa delimitadora (0, 0) relativo ao recorte esta fora do triangulo
    QCOMPARE(res.image.pixelColor(0, 0).alpha(), 0);
}

void TestImageProcessing::testScissorsCutEraseInside()
{
    QImage img(100, 100, QImage::Format_ARGB32);
    img.fill(Qt::yellow);

    QPolygonF rectPoly;
    rectPoly << QPointF(30, 30) << QPointF(70, 30) << QPointF(70, 70) << QPointF(30, 70);

    ScissorsCutResult res = ImageProcessing::scissorsCut(img, rectPoly, false, false);

    QCOMPARE(res.image.size(), img.size());
    // O interior do retangulo foi apagado (transparente)
    QCOMPARE(res.image.pixelColor(50, 50).alpha(), 0);
    // O exterior permanece opaco
    QCOMPARE(res.image.pixelColor(10, 10).alpha(), 255);
    QCOMPARE(res.image.pixelColor(10, 10), QColor(Qt::yellow));
}

void TestImageProcessing::testCloneStamp()
{
    QImage src(100, 100, QImage::Format_ARGB32);
    src.fill(Qt::white);
    // Desenha uma marca vermelha na regiao de origem (20, 20)
    {
        QPainter p(&src);
        p.fillRect(15, 15, 10, 10, Qt::red);
    }

    QImage dst(100, 100, QImage::Format_ARGB32);
    dst.fill(Qt::white);

    // Clona da origem (20, 20) para o destino (80, 80) com raio 8 e dureza total (1.0)
    QImage result = ImageProcessing::cloneStamp(dst, src, QPoint(20, 20), QPoint(80, 80), 8, 1.0, 1.0);

    // O destino agora deve conter a cor vermelha clonada
    QCOMPARE(result.pixelColor(80, 80), QColor(Qt::red));
    // Areas fora do raio devem permanecer brancas
    QCOMPARE(result.pixelColor(10, 10), QColor(Qt::white));
}

void TestImageProcessing::testCloneStampHardnessAndOpacity()
{
    // Testa mistura ponderada por opacidade (50% alpha blend)
    QImage src(50, 50, QImage::Format_ARGB32);
    src.fill(QColor(255, 0, 0)); // Vermelho 255

    QImage dst(50, 50, QImage::Format_ARGB32);
    dst.fill(QColor(0, 0, 0)); // Preto 0

    // Opacidade 0.5: 255 * 0.5 + 0 * 0.5 ~= 128
    QImage result = ImageProcessing::cloneStamp(dst, src, QPoint(25, 25), QPoint(25, 25), 10, 0.5, 1.0);
    const QColor centerCol = result.pixelColor(25, 25);
    QVERIFY(std::abs(centerCol.red() - 128) <= 2);
    QCOMPARE(centerCol.green(), 0);
    QCOMPARE(centerCol.blue(), 0);
}

void TestImageProcessing::testMagicWandTolerance()
{
    // Testa limiares de tolerância de cor
    QImage img(60, 60, QImage::Format_ARGB32);
    img.fill(QColor(255, 0, 0)); // Vermelho puro (255, 0, 0)
    {
        QPainter p(&img);
        p.fillRect(20, 0, 20, 60, QColor(235, 0, 0)); // Vermelho próximo (delta R = 20)
        p.fillRect(40, 0, 20, 60, QColor(0, 0, 255));   // Azul distante
    }

    // Com tolerância baixa (2%), delta 20 NÃO deve ser removido
    QImage lowTol = ImageProcessing::removeBackground(img, QPoint(5, 30), 2, false);
    QCOMPARE(lowTol.pixelColor(5, 30).alpha(), 0);       // Vermelho puro removido
    QCOMPARE(lowTol.pixelColor(25, 30).alpha(), 255);    // Vermelho próximo preservado
    QCOMPARE(lowTol.pixelColor(45, 30).alpha(), 255);    // Azul preservado

    // Com tolerância moderada (10%), delta 20 DEVE ser removido, mas azul preservado
    QImage midTol = ImageProcessing::removeBackground(img, QPoint(5, 30), 10, false);
    QCOMPARE(midTol.pixelColor(5, 30).alpha(), 0);       // Vermelho puro removido
    QCOMPARE(midTol.pixelColor(25, 30).alpha(), 0);      // Vermelho próximo removido
    QCOMPARE(midTol.pixelColor(45, 30).alpha(), 255);    // Azul permanece intacto
}

void TestImageProcessing::testScissorsCutFreehand()
{
    // Testa polígono livre de corte com 6 vértices
    QImage img(120, 120, QImage::Format_ARGB32);
    img.fill(Qt::magenta);

    QPolygonF poly;
    poly << QPointF(20, 20) << QPointF(60, 10) << QPointF(100, 30)
         << QPointF(90, 80) << QPointF(50, 100) << QPointF(15, 70);

    ScissorsCutResult res = ImageProcessing::scissorsCut(img, poly, true, true);
    QVERIFY(!res.image.isNull());
    QCOMPARE(res.offset.x(), 15);
    QCOMPARE(res.offset.y(), 10);
    QCOMPARE(res.image.width(), 85);
    QCOMPARE(res.image.height(), 90);

    // Centro do polígono deve ser mantido opaco
    QPoint localCenter = (QPointF(60, 50) - QPointF(res.offset)).toPoint();
    QVERIFY(res.image.pixelColor(localCenter.x(), localCenter.y()).alpha() > 200);
}

void TestImageProcessing::testAssetStoreAddImage()
{
    AssetStore store;
    QImage img(64, 48, QImage::Format_ARGB32);
    img.fill(Qt::cyan);

    LayerId id = store.addImage(img, QStringLiteral("png"));
    QVERIFY(!id.isNull());

    const Asset* asset = store.find(id);
    QVERIFY(asset != nullptr);
    QCOMPARE(asset->width, 64);
    QCOMPARE(asset->height, 48);
    // Codificação é preguiçosa: os bytes só existem após o pedido
    // explícito (no salvamento do projeto).
    QVERIFY(asset->encoded.isEmpty());
    QVERIFY(asset->needsEncoding());

    // Pedir os bytes dispara a codificação sob demanda.
    const QByteArray& bytes = store.encodedBytes(id);
    QVERIFY(!bytes.isEmpty());
    QCOMPARE(store.find(id)->sha256.size(), 64); // SHA-256 em hex
    QVERIFY(!store.find(id)->encoded.isEmpty());
    QVERIFY(!store.find(id)->needsEncoding());

    QImage decoded = store.decodedImage(id);
    QCOMPARE(decoded.size(), QSize(64, 48));
    QCOMPARE(decoded.pixelColor(0, 0), QColor(Qt::cyan));
}

void TestImageProcessing::testModifyImageLayerCommand()
{
    Document doc(800, 600);
    CommandStack stack;

    // Adiciona uma camada de imagem
    QImage originalImg(100, 100, QImage::Format_ARGB32);
    originalImg.fill(Qt::red);
    LayerId oldAssetId = doc.assets().addImage(originalImg);

    auto layer = std::make_unique<ImageLayer>();
    layer->assetId = oldAssetId;
    layer->naturalWidth = 100;
    layer->naturalHeight = 100;
    layer->transform.position = QPointF(200, 200);
    LayerId layerId = layer->id();
    doc.addLayer(std::move(layer));

    // Novo asset (apos corte ou processamento)
    QImage newImg(50, 50, QImage::Format_ARGB32);
    newImg.fill(Qt::green);
    LayerId newAssetId = doc.assets().addImage(newImg);

    AffineTransform oldTransform;
    oldTransform.position = QPointF(200, 200);

    AffineTransform newTransform;
    newTransform.position = QPointF(225, 225);

    auto cmd = std::make_unique<ModifyImageLayerCommand>(
        doc, layerId,
        oldAssetId, 100, 100, oldTransform,
        newAssetId, 50, 50, newTransform,
        QStringLiteral("Crop")
    );

    stack.execute(std::move(cmd));

    // Verifica que aplicou o novo estado
    auto* imgLayer = static_cast<ImageLayer*>(doc.findLayer(layerId));
    QCOMPARE(imgLayer->assetId, newAssetId);
    QCOMPARE(imgLayer->naturalWidth, 50);
    QCOMPARE(imgLayer->naturalHeight, 50);
    QCOMPARE(imgLayer->transform.position, QPointF(225, 225));

    // Desfazer (Undo)
    stack.undo();
    QCOMPARE(imgLayer->assetId, oldAssetId);
    QCOMPARE(imgLayer->naturalWidth, 100);
    QCOMPARE(imgLayer->naturalHeight, 100);
    QCOMPARE(imgLayer->transform.position, QPointF(200, 200));

    // Refazer (Redo)
    stack.redo();
    QCOMPARE(imgLayer->assetId, newAssetId);
    QCOMPARE(imgLayer->naturalWidth, 50);
    QCOMPARE(imgLayer->naturalHeight, 50);
    QCOMPARE(imgLayer->transform.position, QPointF(225, 225));
}

void TestImageProcessing::testColorToAlpha()
{
    // 1. Pure green should become completely transparent when key is green
    QImage greenImg(10, 10, QImage::Format_ARGB32);
    greenImg.fill(QColor(0, 255, 0));
    QImage res1 = ImageProcessing::colorToAlpha(greenImg, QColor(0, 255, 0));
    QCOMPARE(res1.pixelColor(5, 5).alpha(), 0);

    // 2. Pure black should stay opaque black when key is white
    QImage blackImg(10, 10, QImage::Format_ARGB32);
    blackImg.fill(QColor(0, 0, 0));
    QImage res2 = ImageProcessing::colorToAlpha(blackImg, QColor(255, 255, 255));
    QCOMPARE(res2.pixelColor(5, 5).alpha(), 255);
    QCOMPARE(res2.pixelColor(5, 5).red(), 0);
    QCOMPARE(res2.pixelColor(5, 5).green(), 0);
    QCOMPARE(res2.pixelColor(5, 5).blue(), 0);

    // 3. Gray (128, 128, 128) over white key becomes black with ~50% alpha
    QImage grayImg(10, 10, QImage::Format_ARGB32);
    grayImg.fill(QColor(128, 128, 128));
    QImage res3 = ImageProcessing::colorToAlpha(grayImg, QColor(255, 255, 255));
    QVERIFY(res3.pixelColor(5, 5).alpha() > 100 && res3.pixelColor(5, 5).alpha() < 155);
    QVERIFY(res3.pixelColor(5, 5).red() < 10);
    QVERIFY(res3.pixelColor(5, 5).green() < 10);
    QVERIFY(res3.pixelColor(5, 5).blue() < 10);
}

void TestImageProcessing::testMockupWarpFreeShapeHexagon()
{
    // FORMA LIVRE: hexágono regular (forma NÃO quadricular). A imagem deve
    // preencher a FORMA — as larguras variam seguindo o hexágono (afunila
    // no topo e na base), ao contrário do modo perspectiva (que só encheria
    // o quad central).
    QImage src(60, 60, QImage::Format_ARGB32);
    src.fill(Qt::red);

    const QPolygonF hex{
        QPointF(50, 0), QPointF(100, 30), QPointF(100, 80),
        QPointF(50, 110), QPointF(0, 80), QPointF(0, 30)
    };
    const auto r = ImageProcessing::mockupWarp(src, hex, true);
    QVERIFY(!r.image.isNull());

    auto widthAt = [&](int dy) {
        const int y = qRound(dy - r.topLeft.y());
        if (y < 0 || y >= r.image.height())
            return 0;
        int f = -1, la = -1;
        for (int x = 0; x < r.image.width(); ++x) {
            if (qAlpha(r.image.pixel(x, y)) > 128) {
                if (f < 0) f = x;
                la = x;
            }
        }
        return f < 0 ? 0 : la - f + 1;
    };
    // Meio do hexágono: largura total (100). Topo e base: mais estreitos.
    const int wTop = widthAt(10);
    const int wMid = widthAt(55);
    const int wBot = widthAt(100);
    QVERIFY2(wMid >= 95, qPrintable(QString("meio cheio: %1").arg(wMid)));
    QVERIFY2(wTop < wMid && wBot < wMid,
             qPrintable(QString("forma hexagonal: topo %1 / meio %2 / base %3")
                            .arg(wTop).arg(wMid).arg(wBot)));
    // Centro preenchido com a cor da fonte.
    const int cx = qRound(50 - r.topLeft.x());
    const int cy = qRound(55 - r.topLeft.y());
    QVERIFY(qAlpha(r.image.pixel(cx, cy)) > 250);
    QVERIFY(qRed(r.image.pixel(cx, cy)) > 200);
}

void TestImageProcessing::testMockupWarpModesDiffer()
{
    // Os dois modos têm de produzir resultados DIFERENTES para a mesma
    // marcação não quadricular — o usuário escolhe entre eles.
    QImage src(50, 50, QImage::Format_ARGB32);
    src.fill(Qt::blue);
    const QPolygonF pts{
        QPointF(20, 5), QPointF(80, 5), QPointF(95, 50),
        QPointF(80, 95), QPointF(20, 95), QPointF(5, 50)
    };
    const auto distort = ImageProcessing::mockupWarp(src, pts, false);
    const auto livre = ImageProcessing::mockupWarp(src, pts, true);
    QVERIFY(!distort.image.isNull());
    QVERIFY(!livre.image.isNull());
    // Ambos preenchidos, mas com cobertura diferente.
    auto area = [](const MockupWarpResult& r) {
        int cnt = 0;
        for (int y = 0; y < r.image.height(); ++y)
            for (int x = 0; x < r.image.width(); ++x)
                if (qAlpha(r.image.pixel(x, y)) > 128)
                    ++cnt;
        return cnt;
    };
    QVERIFY2(area(livre) != area(distort),
             qPrintable(QString("áreas devem diferir: livre %1 vs distort %2")
                            .arg(area(livre)).arg(area(distort))));
    // Regressão: nenhum dos dois pode ser nulo nem degenerar.
    QVERIFY(distort.image.width() > 4 && distort.image.height() > 4);
    QVERIFY(livre.image.width() > 4 && livre.image.height() > 4);
}

void TestImageProcessing::testMockupWarpQuadIdentity()
{
    // Fonte com gradiente: red = x, green = y
    QImage src(100, 80, QImage::Format_ARGB32);
    for (int y = 0; y < 80; ++y)
        for (int x = 0; x < 100; ++x)
            src.setPixel(x, y, qRgb(x * 255 / 99, y * 255 / 79, 0));

    // Quad igual ao bbox da fonte (identidade). Margem pad = 2 →
    // canvas 104x84 e topLeft (-2,-2).
    const auto r = ImageProcessing::mockupWarp(src, {
        QPointF(0, 0), QPointF(100, 0), QPointF(100, 80), QPointF(0, 80)
    });
    QCOMPARE(r.image.width(), 104);
    QCOMPARE(r.image.height(), 84);
    QCOMPARE(r.topLeft, QPointF(-2.0, -2.0));

    // Converte coordenada do documento em coordenada do canvas (margem!)
    auto px = [&r](int dx, int dy) {
        return r.image.pixel(qRound(dx - r.topLeft.x()),
                             qRound(dy - r.topLeft.y()));
    };
    // O mapeamento projetivo de um quad idêntico preserva o gradiente
    const QRgb c = px(30, 50);
    QVERIFY(qAlpha(c) > 250);
    QVERIFY(qAbs(qRed(c) - 30 * 255 / 99) <= 3);
    QVERIFY(qAbs(qGreen(c) - 50 * 255 / 79) <= 3);
    const QRgb c2 = px(70, 20);
    QVERIFY(qAlpha(c2) > 250);
    QVERIFY(qAbs(qRed(c2) - 70 * 255 / 99) <= 3);
    QVERIFY(qAbs(qGreen(c2) - 20 * 255 / 79) <= 3);
}

void TestImageProcessing::testMockupWarpQuadAnyOrder()
{
    QImage src(60, 40, QImage::Format_ARGB32);
    src.fill(Qt::red);

    // Contrato: a ordem de clique define o anel. Contornar a MESMA área em
    // sentido horário (a) ou anti-horário (b) tem de dar o mesmo resultado
    // (a orientação é normalizada por shoelace). ANTES este teste usava
    // permutação arbitrária e exigia igualdade — premissa errada que
    // mascarava a reordenação por ângulo.
    const auto a = ImageProcessing::mockupWarp(src, {
        QPointF(10, 10), QPointF(70, 10), QPointF(70, 50), QPointF(10, 50)
    });
    const auto b = ImageProcessing::mockupWarp(src, {
        QPointF(10, 10), QPointF(10, 50), QPointF(70, 50), QPointF(70, 10)
    });
    QCOMPARE(a.image.size(), b.image.size());
    QCOMPARE(a.topLeft, b.topLeft);

    auto px = [](const auto& r, int dx, int dy) {
        return r.image.pixel(qRound(dx - r.topLeft.x()),
                             qRound(dy - r.topLeft.y()));
    };
    // Pixel do centro deve ser vermelho opaco e igual nas duas ordens
    QCOMPARE(px(a, 40, 30), px(b, 40, 30));
    QVERIFY(qAlpha(px(a, 40, 30)) > 250);
    QVERIFY(qRed(px(a, 40, 30)) > 240);
}

void TestImageProcessing::testMockupWarpFollowsClickOrder()
{
    // Semântica PHOTOSHOP (Free Transform → Distort): 5 pontos marcados
    // contornando um TRAPÉZIO; o 5º ponto é extra na borda. O warp usa os
    // 4 CANTOS do quadrilátero (0,0),(100,0),(75,50),(25,50) em perspectiva
    // exata — o conteúdo converge para o topo, não achata nem vira retângulo.
    // (Este era o bug: saía numa faixa achatada/deitada.)
    QImage src(40, 40, QImage::Format_ARGB32);
    src.fill(Qt::green);

    const auto r = ImageProcessing::mockupWarp(src, {
        QPointF(0, 0),        // TL
        QPointF(100, 0),      // TR
        QPointF(75, 50),      // BR
        QPointF(50, 80),      // extra: dobra da base (referência, não canto)
        QPointF(25, 50)       // BL
    });
    QVERIFY(!r.image.isNull());

    auto px = [&r](int dx, int dy) {
        return r.image.pixel(qRound(dx - r.topLeft.x()),
                             qRound(dy - r.topLeft.y()));
    };
    // Os 4 cantos do quadrilátero recebem conteúdo.
    QVERIFY2(qAlpha(px(1, 1)) > 250, "TL tem conteúdo");
    QVERIFY2(qAlpha(px(98, 1)) > 250, "TR tem conteúdo");
    QVERIFY2(qAlpha(px(73, 48)) > 250, "BR tem conteúdo");
    QVERIFY2(qAlpha(px(27, 48)) > 250, "BL tem conteúdo");

    // PERSPECTIVA: a largura do conteúdo diminui com a altura (trapézio).
    auto widthAt = [&](int dy) {
        const int y = qRound(dy - r.topLeft.y());
        int f = -1, la = -1;
        for (int x = 0; x < r.image.width(); ++x) {
            if (qAlpha(r.image.pixel(x, y)) > 128) {
                if (f < 0) f = x;
                la = x;
            }
        }
        return f < 0 ? 0 : la - f + 1;
    };
    const int wTop = widthAt(5);
    const int wMid = widthAt(25);
    const int wLow = widthAt(45);
    QVERIFY2(wTop > wMid && wMid > wLow,
             qPrintable(QString("perspectiva: larguras %1 > %2 > %3")
                            .arg(wTop).arg(wMid).arg(wLow)));
    // O topo é a base larga (100px) — não é faixa achatada.
    QVERIFY2(wTop >= 90, qPrintable(QString("topo largo: %1").arg(wTop)));

    // Abaixo da base do trapézio (y > 50): transparente.
    QVERIFY2(qAlpha(px(50, 55)) == 0, "abaixo do trapézio é transparente");
}

void TestImageProcessing::testMockupWarpFivePointsHonorsEdgePoint()
{
    // 6 pontos de uma ESTRADA em perspectiva (trapézio convexo com 2 pontos
    // extras nas arestas laterais). O quad são os 4 cantos; os extras nas
    // arestas não devem degenerar o warp (regressão: RDP colapsava para 3
    // vértices e produzia imagem NULA).
    QImage src(40, 40, QImage::Format_ARGB32);
    src.fill(Qt::yellow);

    const auto r = ImageProcessing::mockupWarp(src, {
        QPointF(20, 10),      // TL
        QPointF(80, 10),      // TR
        QPointF(95, 40),      // extra na aresta direita
        QPointF(70, 90),      // BR
        QPointF(30, 90),      // BL
        QPointF(5, 40)        // extra na aresta esquerda
    });
    QVERIFY2(!r.image.isNull(), "imagem não pode ser nula (bug do RDP)");

    auto px = [&r](int dx, int dy) {
        return r.image.pixel(qRound(dx - r.topLeft.x()),
                             qRound(dy - r.topLeft.y()));
    };
    // Os 4 cantos recebem conteúdo.
    // Pontos INTERIORES do trapézio recebem conteúdo (cantos exatos podem
    // cair em alpha parcial por bilinear).
    QVERIFY(qAlpha(px(25, 15)) > 250);   // topo-esquerda interno
    QVERIFY(qAlpha(px(75, 15)) > 250);   // topo-direita interno
    QVERIFY(qAlpha(px(35, 85)) > 250);   // base-esquerda interno
    QVERIFY(qAlpha(px(65, 85)) > 250);   // base-direita interno
    // Perspectiva: as larguras VARIAM com a altura (não é retângulo reto).
    auto widthAt = [&](int dy) {
        const int y = qRound(dy - r.topLeft.y());
        int f = -1, la = -1;
        for (int x = 0; x < r.image.width(); ++x) {
            if (qAlpha(r.image.pixel(x, y)) > 128) {
                if (f < 0) f = x;
                la = x;
            }
        }
        return f < 0 ? 0 : la - f + 1;
    };
    const int wTop = widthAt(15);
    const int wBase = widthAt(85);
    QVERIFY2(wTop != wBase,
             qPrintable(QString("perspectiva: larguras diferem (%1 vs %2)")
                            .arg(wTop).arg(wBase)));
    QVERIFY2(qAlpha(px(50, 95)) == 0, "abaixo da estrada é transparente");
}

void TestImageProcessing::testMockupWarpFivePointsShapeFit()
{
    // 5 pontos, o 5º EXATAMENTE sobre a aresta inferior (colinear): o
    // polígono continua o quad completo — a perspectiva é a do quad.
    QImage src(50, 50, QImage::Format_ARGB32);
    src.fill(Qt::blue);

    const auto r = ImageProcessing::mockupWarp(src, {
        QPointF(0, 0), QPointF(100, 0), QPointF(100, 80),
        QPointF(50, 80), QPointF(0, 80)
    });
    QVERIFY(!r.image.isNull());
    auto px = [&r](int dx, int dy) {
        return r.image.pixel(qRound(dx - r.topLeft.x()),
                             qRound(dy - r.topLeft.y()));
    };
    // Quad (0,0)-(100,80): cantos preenchidos.
    QVERIFY(qAlpha(px(1, 1)) > 250);
    QVERIFY(qAlpha(px(99, 1)) > 250);
    QVERIFY(qAlpha(px(99, 79)) > 250);
    QVERIFY(qAlpha(px(1, 79)) > 250);
    // Ponto do meio da base (colinear) dentro do quad.
    QVERIFY(qAlpha(px(50, 79)) > 250);
    QVERIFY(qBlue(px(50, 79)) > 200);
}

void TestImageProcessing::testMockupWarpPolygonShapeFit()
{
    // Perspectiva de um quadrilátero convexo RASREADO com 7 pontos (3 por
    // aresta, como um rastro de contorno). Resultado: perspectiva dos 4
    // cantos — NÃO é retângulo reto e NÃO é imagem nula.
    QImage src(60, 60, QImage::Format_ARGB32);
    src.fill(Qt::red);

    const auto r = ImageProcessing::mockupWarp(src, {
        QPointF(10, 10),      // TL
        QPointF(55, 10),      // aresta superior
        QPointF(100, 10),     // TR
        QPointF(120, 45),     // aresta direita
        QPointF(100, 80),     // BR
        QPointF(50, 80),      // aresta inferior
        QPointF(10, 80)       // BL
    });
    QVERIFY(!r.image.isNull());
    auto px = [&r](int dx, int dy) {
        return r.image.pixel(qRound(dx - r.topLeft.x()),
                             qRound(dy - r.topLeft.y()));
    };
    // Cantos do quadrilátero (10,10),(100,10),(100,80),(10,80) preenchidos.
    QVERIFY(qAlpha(px(11, 12)) > 250);
    QVERIFY(qAlpha(px(98, 12)) > 250);
    QVERIFY(qAlpha(px(98, 78)) > 250);
    QVERIFY(qAlpha(px(11, 78)) > 250);
    // Ponto extra da aresta direita (120,45) está FORA do quad → transparente.
    QVERIFY2(qAlpha(px(115, 45)) == 0,
             " ponto extra na aresta não puxa conteúdo (não é Coons)");
}

    void testMotionBlur()
    {
        QImage img(32, 32, QImage::Format_ARGB32);
        img.fill(Qt::black);
        img.setPixelColor(16, 16, QColor(255, 255, 255, 255));

        // amount/length inválido = identidade
        QCOMPARE(ImageProcessing::applyMotionBlur(img, 0, 0), img);
        QVERIFY(ImageProcessing::applyMotionBlur(QImage(), 0, 10).isNull());

        const QImage blurred = ImageProcessing::applyMotionBlur(img, 0.0, 10.0);
        QCOMPARE(blurred.size(), img.size());
        // o rasto espalha o píxel branco na horizontal (y=16)
        QVERIFY(qRed(blurred.pixel(16, 16)) < 255);          // centro diluído
        QVERIFY(qRed(blurred.pixel(20, 16)) > 0);             // vizinho aceso
        QVERIFY(qRed(blurred.pixel(16, 20)) == 0);             // fora do eixo, preto
        // alfa preservado (fundo opaco preto continua opaco)
        QCOMPARE(qAlpha(blurred.pixel(5, 5)), 255);
    }

    void testNoise()
    {
        QImage img(24, 24, QImage::Format_ARGB32);
        img.fill(QColor(100, 100, 100, 200));

        // amount 0 = identidade
        QCOMPARE(ImageProcessing::applyNoise(img, 0.0), img);
        QVERIFY(ImageProcessing::applyNoise(QImage(), 50.0).isNull());

        const QImage noisy = ImageProcessing::applyNoise(img, 50.0);
        QCOMPARE(noisy.size(), img.size());
        // alfa preservado em todos os píxeis
        for (int y = 0; y < noisy.height(); ++y)
            for (int x = 0; x < noisy.width(); ++x)
                QCOMPARE(qAlpha(noisy.pixel(x, y)), 200);
        // algum píxel mudou de cor
        bool anyDiff = false;
        for (int y = 0; y < noisy.height() && !anyDiff; ++y)
            for (int x = 0; x < noisy.width(); ++x)
                if (noisy.pixel(x, y) != img.pixel(x, y)) { anyDiff = true; break; }
        QVERIFY(anyDiff);
        // determinístico (seed fixa)
        QCOMPARE(ImageProcessing::applyNoise(img, 50.0), noisy);

        // monochrome: R==G==B em cada píxel
        const QImage mono = ImageProcessing::applyNoise(img, 80.0, true);
        for (int y = 0; y < mono.height(); ++y)
            for (int x = 0; x < mono.width(); ++x) {
                const QRgb p = mono.pixel(x, y);
                QCOMPARE(qRed(p), qGreen(p));
                QCOMPARE(qGreen(p), qBlue(p));
            }
    }

    void testDistort()
    {
        QImage img(40, 40, QImage::Format_ARGB32);
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 40; ++x)
                img.setPixelColor(x, y, QColor(x * 6 % 256, y * 6 % 256, 128, 255));

        QVERIFY(ImageProcessing::applyDistort(QImage(), ImageProcessing::DistortMode::Twirl, 0.5).isNull());
        // amount 0 = identidade nos três modos
        QCOMPARE(ImageProcessing::applyDistort(img, ImageProcessing::DistortMode::Twirl, 0.0), img);
        QCOMPARE(ImageProcessing::applyDistort(img, ImageProcessing::DistortMode::Pinch, 0.0), img);
        QCOMPARE(ImageProcessing::applyDistort(img, ImageProcessing::DistortMode::Ripple, 0.0), img);

        for (auto mode : {ImageProcessing::DistortMode::Twirl,
                          ImageProcessing::DistortMode::Pinch,
                          ImageProcessing::DistortMode::Ripple}) {
            const QImage out = ImageProcessing::applyDistort(img, mode, 0.5);
            QCOMPARE(out.size(), img.size());          // tamanho preservado
            // o centro não se move no twirl/pinch
            if (mode != ImageProcessing::DistortMode::Ripple)
                QCOMPARE(out.pixel(20, 20), img.pixel(20, 20));
            // alfa preservado
            QCOMPARE(qAlpha(out.pixel(0, 0)), 255);
        }

        // twirl realmente desloca um píxel fora do centro
        const QImage twirled = ImageProcessing::applyDistort(img, ImageProcessing::DistortMode::Twirl, 0.8);
        QVERIFY(twirled.pixel(30, 20) != img.pixel(30, 20)
                || twirled.pixel(20, 30) != img.pixel(20, 30));
    }

void TestImageProcessing::testContentAwareFill()
{
    QImage source(3, 1, QImage::Format_ARGB32);
    source.fill(Qt::transparent);
    source.setPixel(0, 0, qRgba(255, 0, 0, 255));
    source.setPixel(1, 0, qRgba(0, 0, 255, 255));   // será reconstruído
    source.setPixel(2, 0, qRgba(0, 255, 0, 255));
    QImage mask(3, 1, QImage::Format_Alpha8);
    mask.fill(0);
    mask.scanLine(0)[1] = 255;

    const QImage output = ImageProcessing::contentAwareFill(source, mask);
    QVERIFY(!output.isNull());
    QCOMPARE(output.pixel(0, 0), source.pixel(0, 0));
    QCOMPARE(output.pixel(2, 0), source.pixel(2, 0));
    QVERIFY(output.pixel(1, 0) != source.pixel(1, 0));
    QCOMPARE(ImageProcessing::contentAwareFill(source, QImage()), source);
    QCOMPARE(ImageProcessing::contentAwareFill(QImage(), mask), QImage());
}

QTEST_MAIN(TestImageProcessing)
#include "test_image_processing.moc"