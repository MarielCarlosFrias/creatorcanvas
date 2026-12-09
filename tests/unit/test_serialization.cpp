#include <miniz.h>
#include "core/Document.h"
#include "core/serialization/ProjectFile.h"

#include <QFile>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>

#include <cstring>
#include <limits>

using namespace cc;

namespace {

std::unique_ptr<TextLayer> makeText(const QString& name)
{
    auto layer = std::make_unique<TextLayer>();
    layer->name = name;
    return layer;
}

bool craftZip(const QString& path, const char* entryName, const QByteArray& bytes)
{
    mz_zip_archive zip;
    std::memset(&zip, 0, sizeof(zip));
    if (!mz_zip_writer_init_file(&zip, QFile::encodeName(path).constData(), 0))
        return false;
    const bool ok =
        mz_zip_writer_add_mem(&zip, entryName, bytes.constData(),
                              static_cast<size_t>(bytes.size()),
                              MZ_DEFAULT_LEVEL)
        && mz_zip_writer_finalize_archive(&zip);
    mz_zip_writer_end(&zip);
    return ok;
}

} // namespace

class TestSerialization final : public QObject
{
    Q_OBJECT

private slots:
    void roundTripPreservesEverything()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("test.creatorcanvas");

        Document doc(1280, 720, 96);

        auto bg = std::make_unique<BackgroundLayer>();
        const LayerId bgId = bg->id();
        bg->name = QStringLiteral("Background");
        bg->fill = QColor(16, 16, 20);
        bg->gradient.enabled = true;
        bg->gradient.kind = GradientKind::Radial;
        bg->gradient.center = QPointF(0.5, 0.4);
        bg->gradient.radius = 0.9;
        bg->gradient.stops = {{0.0f, QColor(30, 42, 74)}, {1.0f, QColor(5, 7, 15)}};

        auto group = std::make_unique<GroupLayer>();
        const LayerId groupId = group->id();
        group->name = QStringLiteral("Characters");

        auto text = std::make_unique<TextLayer>();
        const LayerId textId = text->id();
        text->name = QStringLiteral("Title");
        text->content = QStringLiteral("HELLO");
        text->fontFamily = QStringLiteral("Impact");
        text->sizePt = 72.0;
        text->bold = true;
        text->underline = true;
        text->color = QColor(255, 128, 0);
        text->letterSpacingPx = 2.5;
        text->lineHeightMult = 1.2;
        text->align = TextAlignment::Right;

        auto shape = std::make_unique<ShapeLayer>();
        const LayerId shapeId = shape->id();
        shape->name = QStringLiteral("Badge");
        shape->kind = ShapeKind::RoundedRect;
        shape->fill = QColor(10, 200, 30);
        shape->stroke = QColor(255, 255, 255);
        shape->strokeWidth = 3.0;
        shape->cornerRadius = 12.0;
        shape->gradient.enabled = true;
        shape->gradient.kind = GradientKind::Linear;
        shape->gradient.angleDeg = 45.0;
        shape->gradient.stops = {{0.2f, QColor(255, 210, 0)}, {0.8f, QColor(255, 45, 0)}};
        shape->strokeDashRatio = 2.0;
        shape->starPoints = 7;
        shape->starInnerRatio = 0.6;
        shape->shadow.enabled = true;
        shape->shadow.color = QColor(10, 20, 30, 200);
        shape->shadow.offsetX = 6.0;
        shape->shadow.offsetY = 7.0;
        shape->shadow.blur = 9.0;

        auto image = std::make_unique<ImageLayer>();
        const LayerId imageId = image->id();
        image->name = QStringLiteral("Photo");
        // Asset real no store: id pendurado sem asset agora é rejeitado
        // no load (antes virava uma camada invisível e silenciosa).
        QImage src(3, 2, QImage::Format_ARGB32);
        src.fill(Qt::red);
        const LayerId assetId = doc.assets().addImage(src);
        image->assetId = assetId;
        image->naturalWidth = 3;
        image->naturalHeight = 2;
        image->alphaMask = QImage(3, 2, QImage::Format_Alpha8);
        image->alphaMask.fill(0);
        image->alphaMask.scanLine(0)[0] = 255;
        image->alphaMask.scanLine(0)[1] = 127;
        image->alphaMask.scanLine(1)[2] = 64;
        // Transformação + efeitos precisam sobreviver ao arquivo.
        image->transform.position = QPointF(41.5, 33.25);
        image->transform.rotationDeg = 12.5;
        image->transform.scaleX = 1.25;
        image->transform.scaleY = 0.8;
        image->transform.shearX = 0.1;
        image->transform.shearY = -0.05;
        image->effects.outline.enabled = true;
        image->effects.outline.color = QColor(10, 240, 30);
        image->effects.outline.width = 6.5;
        image->effects.outline.blur = 2.0;
        image->effects.outline.opacity = 0.9;
        image->effects.dropShadow.enabled = true;
        image->effects.dropShadow.color = QColor(0, 0, 0, 160);
        image->effects.dropShadow.distance = 11.0;
        image->effects.dropShadow.angleDeg = 130.0;
        image->effects.dropShadow.blur = 7.5;
        image->effects.dropShadow.opacity = 0.65;
        image->effects.innerShadow.enabled = true;
        image->effects.innerShadow.distance = 4.0;
        image->effects.colorOverlay.enabled = true;
        image->effects.colorOverlay.color = QColor(255, 0, 128);
        image->effects.colorOverlay.opacity = 0.35;
        // Copiado ANTES do std::move(image): depois o unique_ptr é nulo.
        const ImageEffects expectedEffects = image->effects;

        group->children.push_back(std::move(text));
        group->children.push_back(std::move(shape));

        QVERIFY(doc.addLayer(std::move(bg)));
        QVERIFY(doc.addLayer(std::move(group)));
        QVERIFY(doc.addLayer(std::move(image)));

        QString error;
        QVERIFY(saveDocument(doc, path, &error));

        auto loaded = loadDocument(path, &error);
        QVERIFY(loaded != nullptr);
        QCOMPARE(loaded->width(), 1280);
        QCOMPARE(loaded->height(), 720);
        QCOMPARE(loaded->dpi(), 96);

        QVERIFY(loaded->rootGroup()->id() != doc.rootGroup()->id());

        const GroupLayer* root = loaded->rootGroup();
        QCOMPARE(root->children.size(), std::size_t(3));
        QVERIFY(root->children[0]->id() == bgId);
        QVERIFY(root->children[1]->id() == groupId);
        QVERIFY(root->children[2]->id() == imageId);

        auto* loadedBg = static_cast<BackgroundLayer*>(root->children[0].get());
        QCOMPARE(loadedBg->name, QStringLiteral("Background"));
        QCOMPARE(loadedBg->fill, QColor(16, 16, 20));
        QVERIFY(loadedBg->gradient.isValid());
        QCOMPARE(static_cast<int>(loadedBg->gradient.kind),
                 static_cast<int>(GradientKind::Radial));
        QCOMPARE(loadedBg->gradient.center, QPointF(0.5, 0.4));
        QCOMPARE(loadedBg->gradient.radius, 0.9);
        QCOMPARE(loadedBg->gradient.stops.size(), 2);
        QCOMPARE(loadedBg->gradient.stops[0].color, QColor(30, 42, 74));
        QCOMPARE(loadedBg->gradient.stops[1].color, QColor(5, 7, 15));

        auto* loadedGroup = static_cast<GroupLayer*>(root->children[1].get());
        QCOMPARE(loadedGroup->name, QStringLiteral("Characters"));
        QCOMPARE(loadedGroup->children.size(), std::size_t(2));
        QVERIFY(loadedGroup->children[0]->id() == textId);
        QVERIFY(loadedGroup->children[1]->id() == shapeId);

        auto* loadedText = static_cast<TextLayer*>(loadedGroup->children[0].get());
        QCOMPARE(loadedText->content, QStringLiteral("HELLO"));
        QCOMPARE(loadedText->fontFamily, QStringLiteral("Impact"));
        QCOMPARE(loadedText->sizePt, 72.0);
        QCOMPARE(loadedText->bold, true);
        QCOMPARE(loadedText->underline, true);
        QCOMPARE(loadedText->color, QColor(255, 128, 0));
        QCOMPARE(loadedText->letterSpacingPx, 2.5);
        QCOMPARE(loadedText->lineHeightMult, 1.2);
        QCOMPARE(static_cast<int>(loadedText->align),
                 static_cast<int>(TextAlignment::Right));

        auto* loadedShape = static_cast<ShapeLayer*>(loadedGroup->children[1].get());
        QCOMPARE(static_cast<int>(loadedShape->kind),
                 static_cast<int>(ShapeKind::RoundedRect));
        QCOMPARE(loadedShape->strokeWidth, 3.0);
        QCOMPARE(loadedShape->cornerRadius, 12.0);
        QCOMPARE(loadedShape->fill, QColor(10, 200, 30));
        QCOMPARE(loadedShape->stroke, QColor(255, 255, 255));
        QVERIFY(loadedShape->gradient.isValid());
        QCOMPARE(static_cast<int>(loadedShape->gradient.kind),
                 static_cast<int>(GradientKind::Linear));
        QCOMPARE(loadedShape->gradient.angleDeg, 45.0);
        QCOMPARE(loadedShape->gradient.stops.size(), 2);
        QCOMPARE(loadedShape->gradient.stops[0].position, 0.2f);
        QCOMPARE(loadedShape->gradient.stops[0].color, QColor(255, 210, 0));
        QCOMPARE(loadedShape->gradient.stops[1].color, QColor(255, 45, 0));
        QCOMPARE(loadedShape->strokeDashRatio, 2.0);
        QCOMPARE(loadedShape->starPoints, 7);
        QCOMPARE(loadedShape->starInnerRatio, 0.6);
        QVERIFY(loadedShape->shadow.enabled);
        QCOMPARE(loadedShape->shadow.color, QColor(10, 20, 30, 200));
        QCOMPARE(loadedShape->shadow.offsetX, 6.0);
        QCOMPARE(loadedShape->shadow.offsetY, 7.0);
        QCOMPARE(loadedShape->shadow.blur, 9.0);

        auto* loadedImage = static_cast<ImageLayer*>(root->children[2].get());
        QCOMPARE(loadedImage->assetId, assetId);
        QCOMPARE(loadedImage->naturalWidth, 3);
        QCOMPARE(loadedImage->naturalHeight, 2);
        QCOMPARE(loadedImage->alphaMask.format(), QImage::Format_Alpha8);
        QCOMPARE(loadedImage->alphaMask.size(), QSize(3, 2));
        QCOMPARE(loadedImage->alphaMask.constScanLine(0)[0], uchar(255));
        QCOMPARE(loadedImage->alphaMask.constScanLine(0)[1], uchar(127));
        QCOMPARE(loadedImage->alphaMask.constScanLine(1)[2], uchar(64));

        QCOMPARE(loadedImage->transform.position, QPointF(41.5, 33.25));
        QCOMPARE(loadedImage->transform.rotationDeg, 12.5);
        QCOMPARE(loadedImage->transform.scaleX, 1.25);
        QCOMPARE(loadedImage->transform.scaleY, 0.8);
        QCOMPARE(loadedImage->transform.shearX, 0.1);
        QCOMPARE(loadedImage->transform.shearY, -0.05);
        QVERIFY(loadedImage->effects == expectedEffects);
    }

    /// Regressão de estabilidade do formato: máscara alpha e seleção ativa
    /// com valores PARCIAIS (não só 0/255) no mesmo arquivo, junto de
    /// transformação e efeitos. Comparação pixel a pixel (QImage::operator==)
    /// garante que nada foi binarizado nem desalinhado pelo ZIP.
    void roundTripKeepsPartialSelectionAndMaskExact()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("selection-mask.creatorcanvas"));

        Document doc(48, 32);
        auto image = std::make_unique<ImageLayer>();
        const LayerId imageId = image->id();
        QImage bitmap(48, 32, QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < bitmap.height(); ++y)
            for (int x = 0; x < bitmap.width(); ++x)
                bitmap.setPixelColor(x, y, QColor(x * 5 % 256, y * 7 % 256, 128));
        image->assetId = doc.assets().addImage(bitmap);
        image->naturalWidth = 48;
        image->naturalHeight = 32;
        image->transform.position = QPointF(24.0, 16.0);
        image->transform.rotationDeg = -7.5;
        image->transform.scaleX = 1.1;
        image->transform.scaleY = 0.9;
        image->effects.dropShadow.enabled = true;
        image->effects.dropShadow.distance = 9.0;
        image->effects.colorOverlay.enabled = true;

        QImage mask(48, 32, QImage::Format_Alpha8);
        QImage selection(48, 32, QImage::Format_Alpha8);
        for (int y = 0; y < 32; ++y) {
            uchar* mrow = mask.scanLine(y);
            uchar* srow = selection.scanLine(y);
            for (int x = 0; x < 48; ++x) {
                // valores intermediários reais (feather/anti-aliasing)
                mrow[x] = static_cast<uchar>((x * 5 + y * 3) % 256);
                srow[x] = static_cast<uchar>((x * 11 + y * 7) % 256);
            }
        }
        image->alphaMask = mask;
        QVERIFY(doc.addLayer(std::move(image)));
        doc.setPixelSelection(selection);

        QString error;
        QVERIFY2(saveDocument(doc, path, &error), qPrintable(error));
        auto loaded = loadDocument(path, &error);
        QVERIFY2(loaded != nullptr, qPrintable(error));

        QCOMPARE(loaded->pixelSelection().size(), selection.size());
        QVERIFY2(loaded->pixelSelection() == selection,
                 "seleção parcialmente transparente não sobreviveu ao round-trip");

        auto* loadedImage = static_cast<ImageLayer*>(loaded->findLayer(imageId));
        QVERIFY(loadedImage != nullptr);
        QVERIFY2(loadedImage->alphaMask == mask,
                 "máscara alpha parcial não sobreviveu ao round-trip");
        QCOMPARE(loadedImage->transform.position, QPointF(24.0, 16.0));
        QCOMPARE(loadedImage->transform.rotationDeg, -7.5);
        QVERIFY(loadedImage->effects.dropShadow.enabled);
        QVERIFY(loadedImage->effects.colorOverlay.enabled);

        // Segundo round-trip: reabrir e salvar de novo não pode degradar.
        const QString path2 = dir.filePath(QStringLiteral("selection-mask-2.creatorcanvas"));
        QVERIFY2(saveDocument(*loaded, path2, &error), qPrintable(error));
        auto reloaded = loadDocument(path2, &error);
        QVERIFY2(reloaded != nullptr, qPrintable(error));
        QVERIFY2(reloaded->pixelSelection() == selection, "2º round-trip degradou a seleção");
        auto* reloadedImage = static_cast<ImageLayer*>(reloaded->findLayer(imageId));
        QVERIFY(reloadedImage != nullptr);
        QVERIFY2(reloadedImage->alphaMask == mask, "2º round-trip degradou a máscara");
    }

    void roundTripEmptyDocument()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("empty.creatorcanvas");

        Document doc(500, 500, 72);
        QString error;
        QVERIFY(saveDocument(doc, path, &error));

        auto loaded = loadDocument(path, &error);
        QVERIFY(loaded != nullptr);
        QCOMPARE(loaded->width(), 500);
        QCOMPARE(loaded->height(), 500);
        QCOMPARE(loaded->dpi(), 72);
        QCOMPARE(loaded->rootGroup()->children.size(), std::size_t(0));
    }

    void roundTripAllShapeKinds()
    {
        // Regressão: shapeKindFromString não parseava os 8 shapes do Power
        // Pack — ao recarregar, viravam Rectangle silenciosamente.
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("kinds.creatorcanvas");

        const std::vector<ShapeKind> kinds = {
            ShapeKind::Rectangle,   ShapeKind::RoundedRect, ShapeKind::Ellipse,
            ShapeKind::Line,       ShapeKind::Polygon,      ShapeKind::ArrowRight,
            ShapeKind::ArrowCurved, ShapeKind::Star,        ShapeKind::Badge,
            ShapeKind::SpeechBubble, ShapeKind::Heart,      ShapeKind::Triangle,
            ShapeKind::Diamond,    ShapeKind::Pentagon,     ShapeKind::Hexagon,
            ShapeKind::Cross,      ShapeKind::Checkmark,    ShapeKind::Cloud,
            ShapeKind::Explosion,
        };

        Document doc(400, 400);
        std::vector<std::pair<LayerId, ShapeKind>> created;
        for (ShapeKind kind : kinds) {
            auto shape = std::make_unique<ShapeLayer>();
            shape->name = QStringLiteral("k%1").arg(static_cast<int>(kind));
            shape->kind = kind;
            created.emplace_back(shape->id(), kind);
            QVERIFY(doc.addLayer(std::move(shape)));
        }

        QString error;
        QVERIFY(saveDocument(doc, path, &error));
        auto loaded = loadDocument(path, &error);
        QVERIFY(loaded != nullptr);

        const auto* root = loaded->rootGroup();
        QVERIFY(root->children.size() == kinds.size());
        for (std::size_t i = 0; i < created.size(); ++i) {
            const auto* layer = static_cast<const ShapeLayer*>(root->children[i].get());
            QCOMPARE(layer->id(), created[i].first);
            QCOMPARE(layer->kind, created[i].second);
        }
    }

    void saveSkipsTransientAndOrphanAssets()
    {
        // B5 + GC: prévia transitória (mockup) e assets que só a pilha
        // sustenta NÃO pertencem ao arquivo persistido.
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("transient.creatorcanvas");

        Document doc(200, 200);
        QImage img(4, 4, QImage::Format_ARGB32);
        img.fill(Qt::blue);
        const LayerId keepAsset = doc.assets().addImage(img);

        auto keeper = std::make_unique<ImageLayer>();
        keeper->assetId = keepAsset;
        keeper->naturalWidth = 4;
        keeper->naturalHeight = 4;
        QVERIFY(doc.addLayer(std::move(keeper)));

        // Asset órfão (ninguém referencia) e camada transitória de prévia.
        [[maybe_unused]] const LayerId orphanAsset = doc.assets().addImage(img);
        auto preview = std::make_unique<ImageLayer>();
        preview->transient = true;
        const LayerId previewAsset = doc.assets().addImage(img);
        preview->assetId = previewAsset;
        preview->naturalWidth = 4;
        preview->naturalHeight = 4;
        doc.addLayer(std::move(preview));
        QCOMPARE(doc.assets().assets().size(), 3);

        QString error;
        QVERIFY(saveDocument(doc, path, &error));
        auto loaded = loadDocument(path, &error);
        QVERIFY(loaded != nullptr);

        // Só o asset da camada real entrou no arquivo.
        QCOMPARE(loaded->assets().assets().size(), 1);
        QCOMPARE(loaded->assets().assets().first().id, keepAsset);
        QVERIFY(loaded->rootGroup()->children.size() == std::size_t(1));
        QCOMPARE(static_cast<const ImageLayer*>(loaded->rootGroup()->children[0].get())->assetId,
                 keepAsset);
    }

    void roundTripSpecialValues()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("special.creatorcanvas");

        Document doc(100, 100);
        auto text = makeText("T");
        text->visible = false;
        text->locked = true;
        text->setOpacity(0.25f);
        text->blendMode = BlendMode::Add;
        text->color = QColor(10, 20, 30, 40);
        QVERIFY(doc.addLayer(std::move(text)));

        QString error;
        QVERIFY(saveDocument(doc, path, &error));
        auto loaded = loadDocument(path, &error);
        QVERIFY(loaded != nullptr);

        auto* layer = static_cast<TextLayer*>(loaded->rootGroup()->children[0].get());
        QCOMPARE(layer->visible, false);
        QCOMPARE(layer->locked, true);
        QCOMPARE(layer->opacity(), 0.25f);
        QCOMPARE(static_cast<int>(layer->blendMode), static_cast<int>(BlendMode::Add));
        QCOMPARE(layer->color, QColor(10, 20, 30, 40));
    }

    void notAZipRejected()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("garbage.creatorcanvas");
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("this is plain text, not a zip archive");
        f.close();

        QString error;
        QVERIFY(loadDocument(path, &error) == nullptr);
        QVERIFY(!error.isEmpty());
    }

    void missingEntryRejected()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("noentry.creatorcanvas");
        QVERIFY(craftZip(path, "readme.txt", QByteArray("hello")));

        QString error;
        QVERIFY(loadDocument(path, &error) == nullptr);
        QVERIFY(!error.isEmpty());
    }

    void corruptJsonRejected()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("badjson.creatorcanvas");
        QVERIFY(craftZip(path, "project.json", QByteArray("this is not { json")));

        QString error;
        QVERIFY(loadDocument(path, &error) == nullptr);
        QVERIFY(!error.isEmpty());
    }

    void futureVersionRejected()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("future.creatorcanvas");
        const QByteArray json = R"({
            "formatVersion": 999,
            "document": {"width": 800, "height": 600, "dpi": 96},
            "layers": []
        })";
        QVERIFY(craftZip(path, "project.json", json));

        QString error;
        QVERIFY(loadDocument(path, &error) == nullptr);
        QVERIFY(!error.isEmpty());
    }

    void unknownLayerTypeDegradesToPlaceholder()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("unknown.creatorcanvas");

        const QString placeholderId =
            QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString childId =
            QUuid::createUuid().toString(QUuid::WithoutBraces);

        const QByteArray json = QString(R"({
            "formatVersion": 1,
            "document": {"width": 800, "height": 600, "dpi": 96},
            "layers": [
                {"type": "hologram", "id": "%1", "name": "Future",
                 "visible": false, "locked": true, "opacity": 0.5,
                 "blendMode": "normal",
                 "children": [
                     {"type": "text", "id": "%2", "name": "Kid",
                      "content": "Hi"}
                 ]}
            ]
        })").arg(placeholderId, childId).toUtf8();

        QVERIFY(craftZip(path, "project.json", json));

        QString error;
        auto doc = loadDocument(path, &error);
        QVERIFY(doc != nullptr);

        QCOMPARE(doc->rootGroup()->children.size(), std::size_t(1));
        Layer* placeholder = doc->rootGroup()->children[0].get();
        QVERIFY(placeholder->id() == LayerId(placeholderId));
        QCOMPARE(placeholder->type(), LayerType::Group);
        QCOMPARE(placeholder->name, QStringLiteral("Future"));
        QCOMPARE(placeholder->visible, false);
        QCOMPARE(placeholder->locked, true);
        QCOMPARE(placeholder->opacity(), 0.5f);

        auto* group = static_cast<GroupLayer*>(placeholder);
        QCOMPARE(group->children.size(), std::size_t(1));
        QVERIFY(group->children[0]->id() == LayerId(childId));
        QCOMPARE(static_cast<TextLayer*>(group->children[0].get())->content,
                 QStringLiteral("Hi"));
    }

    void legacyFormatMigratesSuccessfully()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("legacy.creatorcanvas");

        const QByteArray json = R"({
            "formatVersion": 1,
            "document": {"width": 1024, "height": 768},
            "layers": [
                {"type": "text", "id": "11111111-2222-3333-4444-555555555555", "name": "LegacyText",
                 "content": "Legacy Works"}
            ]
        })";
        QVERIFY(craftZip(path, "project.json", json));

        QString error;
        auto doc = loadDocument(path, &error);
        QVERIFY2(doc != nullptr, qPrintable(error));
        QCOMPARE(doc->width(), 1024);
        QCOMPARE(doc->height(), 768);
        QCOMPARE(doc->dpi(), 96);
        QCOMPARE(doc->rootGroup()->children.size(), std::size_t(1));
    }

    void saveToEmptyPathFails()
    {
        Document doc(100, 100);
        QString error;
        QVERIFY(!saveDocument(doc, QString(), &error));
        QVERIFY(!error.isEmpty());
    }

    void vectorLayerRoundTrip()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("vector_test.creatorcanvas");

        Document doc(800, 600);
        auto vec = std::make_unique<VectorLayer>();
        const LayerId vecId = vec->id();
        vec->name = QStringLiteral("MyVectorCurve");
        vec->fill = QColor(100, 150, 250);
        vec->stroke = QColor(255, 0, 100);
        vec->strokeWidth = 3.5;
        vec->fillEnabled = true;
        vec->strokeEnabled = true;
        vec->closed = true;

        VectorNode n1;
        n1.position = QPointF(100, 100);
        n1.handleOut = QPointF(30, -20);
        n1.smooth = true;

        VectorNode n2;
        n2.position = QPointF(200, 150);
        n2.handleIn = QPointF(-40, 10);
        n2.handleOut = QPointF(50, -10);
        n2.smooth = true;

        VectorNode n3;
        n3.position = QPointF(150, 250);
        n3.handleIn = QPointF(20, -30);
        n3.smooth = false;

        vec->nodes = {n1, n2, n3};
        vec->rebuildPath();
        doc.addLayer(std::move(vec));

        QString error;
        QVERIFY2(saveDocument(doc, path, &error), qPrintable(error));

        auto loaded = loadDocument(path, &error);
        QVERIFY2(loaded != nullptr, qPrintable(error));

        auto* loadedVec = dynamic_cast<VectorLayer*>(loaded->findLayer(vecId));
        QVERIFY2(loadedVec != nullptr, "VectorLayer must be preserved upon deserialization");
        QCOMPARE(loadedVec->name, QStringLiteral("MyVectorCurve"));
        QCOMPARE(loadedVec->nodes.size(), size_t(3));
        QCOMPARE(loadedVec->nodes[0].position, QPointF(100, 100));
        QCOMPARE(loadedVec->nodes[0].handleOut, QPointF(30, -20));
        QCOMPARE(loadedVec->nodes[1].handleIn, QPointF(-40, 10));
        QCOMPARE(loadedVec->nodes[2].smooth, false);
        QCOMPARE(loadedVec->closed, true);
        QCOMPARE(loadedVec->strokeWidth, 3.5);
        QVERIFY(!loadedVec->path.isEmpty());
    }

    void nonFiniteTransformRejected()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Document doc(100, 100);
        auto layer = makeText(QStringLiteral("Bad"));
        layer->transform.position = QPointF(std::numeric_limits<double>::quiet_NaN(), 0.0);
        layer->transform.scaleX = std::numeric_limits<double>::infinity();
        QVERIFY(doc.addLayer(std::move(layer)));
        QString error;
        QVERIFY(!saveDocument(doc, dir.filePath("bad.creatorcanvas"), &error));
        QVERIFY(!error.isEmpty());
    }

    void canvasPixelLimitRejected()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Document doc(20000, 20000);   // 400 MP
        QString error;
        QVERIFY(!saveDocument(doc, dir.filePath("huge.creatorcanvas"), &error));
        QVERIFY(error.contains(QStringLiteral("256 MP"), Qt::CaseInsensitive));
    }

    void nestedTransientLayersAreNotPersisted()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Document doc(100, 100);
        auto group = std::make_unique<GroupLayer>();
        auto child = makeText(QStringLiteral("Transient"));
        child->transient = true;
        QVERIFY(group->children.empty());
        group->children.push_back(std::move(child));
        QVERIFY(doc.addLayer(std::move(group)));
        QString error;
        const QString path = dir.filePath("transient.creatorcanvas");
        QVERIFY(saveDocument(doc, path, &error));
        auto loaded = loadDocument(path, &error);
        QVERIFY(loaded != nullptr);
        QCOMPARE(loaded->rootGroup()->children.size(), std::size_t(1));
        auto* loadedGroup = static_cast<GroupLayer*>(loaded->rootGroup()->children.front().get());
        QVERIFY(loadedGroup->children.empty());
    }


    void unsafeArchiveEntryPathsRejected()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QStringList names = {
            QStringLiteral("../escape.txt"), QStringLiteral("media/../escape.txt"),
            QStringLiteral("media/..\\escape.txt"), QStringLiteral("C:\\escape.txt"),
            QStringLiteral("C:/escape.txt")
        };
        for (int i = 0; i < names.size(); ++i) {
            const QString path = dir.filePath(QStringLiteral("unsafe%1.creatorcanvas").arg(i));
            QVERIFY(craftZip(path, names.at(i).toUtf8().constData(), QByteArray("x")));
            QString error;
            QVERIFY(!loadDocument(path, &error));
            QVERIFY(error.contains(QStringLiteral("unsafe"), Qt::CaseInsensitive));
        }
    }

};

QTEST_GUILESS_MAIN(TestSerialization)
#include "test_serialization.moc"
