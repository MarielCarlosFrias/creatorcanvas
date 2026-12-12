// Regression tests for the full-app hardening pass: malicious/hostile project
// files must be rejected or clamped on load, and defensive guards in commands,
// tools and blend/image helpers must never crash or read out of bounds.
#include <miniz.h>
#include "core/Document.h"
#include "core/commands/LayerStructureCommands.h"
#include "core/image/ImageProcessing.h"
#include "core/serialization/ProjectFile.h"
#include "rendering/BlendModes.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QFile>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>

#include <cstring>

using namespace cc;

namespace {

bool craftZip(const QString& path, const QList<QPair<QString, QByteArray>>& entries)
{
    mz_zip_archive zip;
    std::memset(&zip, 0, sizeof(zip));
    if (!mz_zip_writer_init_file(&zip, QFile::encodeName(path).constData(), 0))
        return false;
    bool ok = true;
    for (const auto& e : entries) {
        const QByteArray name = e.first.toUtf8();
        ok = ok && mz_zip_writer_add_mem(&zip, name.constData(),
                                         e.second.constData(),
                                         static_cast<size_t>(e.second.size()),
                                         MZ_DEFAULT_LEVEL);
    }
    ok = ok && mz_zip_writer_finalize_archive(&zip);
    mz_zip_writer_end(&zip);
    return ok;
}

QByteArray tinyPng()
{
    QImage img(2, 2, QImage::Format_ARGB32);
    img.fill(QColor(255, 0, 0, 255));
    QByteArray bytes;
    QBuffer buf(&bytes);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    return bytes;
}

// Builds a minimal valid project.json referencing one embedded asset.
QByteArray projectJson(const QString& assetId, const QString& assetFormat,
                       int assetW, int assetH, const QString& sha256,
                       const QString& layerJsonExtra = QString())
{
    QByteArray json = "{"
        "\"formatVersion\": 1,"
        "\"document\": {\"width\": 64, \"height\": 64, \"dpi\": 96},"
        "\"assets\": [{"
        "\"id\": \"" + assetId.toUtf8() + "\","
        "\"file\": \"media/kef7.png\","
        "\"format\": \"" + assetFormat.toUtf8() + "\","
        "\"width\": " + QByteArray::number(assetW) + ","
        "\"height\": " + QByteArray::number(assetH) + ","
        "\"sha256\": \"" + sha256.toUtf8() + "\""
        "}],"
        "\"layers\": [{"
        "\"id\": \"11111111-1111-1111-1111-111111111111\","
        "\"type\": \"image\","
        "\"name\": \"img\","
        "\"assetId\": \"" + assetId.toUtf8() + "\","
        "\"naturalWidth\": 2,"
        "\"naturalHeight\": 2" + layerJsonExtra.toUtf8() +
        "}]"
        "}";
    return json;
}

} // namespace

class TestHardening final : public QObject
{
    Q_OBJECT

private slots:
    // --- Hostile project files must be rejected, not crash/OOM ---

    void svgAssetFormatRejectedOnLoad()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("evil.creatorcanvas");
        const QByteArray png = tinyPng();
        const QString sha = QString::fromLatin1(
            QCryptographicHash::hash(png, QCryptographicHash::Sha256).toHex());
        const QString assetId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QVERIFY(craftZip(path, {
            { QStringLiteral("project.json"),
              projectJson(assetId, QStringLiteral("svg"), 2, 2, sha) },
            { QStringLiteral("media/kef7.png"), png },
        }));

        QString error;
        QVERIFY(loadDocument(path, &error) == nullptr);
        QVERIFY(!error.isEmpty());
    }

    void oversizedAssetRejectedOnLoad()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("huge.creatorcanvas");
        const QByteArray png = tinyPng();
        const QString sha = QString::fromLatin1(
            QCryptographicHash::hash(png, QCryptographicHash::Sha256).toHex());
        const QString assetId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        // 20000x20000 = 400 MP > 256 MP cap
        QVERIFY(craftZip(path, {
            { QStringLiteral("project.json"),
              projectJson(assetId, QStringLiteral("png"), 20000, 20000, sha) },
            { QStringLiteral("media/kef7.png"), png },
        }));

        QString error;
        QVERIFY(loadDocument(path, &error) == nullptr);
        QVERIFY(!error.isEmpty());
    }

    void invalidNaturalSizeRejectedOnLoad()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("badsize.creatorcanvas");
        const QByteArray png = tinyPng();
        const QString sha = QString::fromLatin1(
            QCryptographicHash::hash(png, QCryptographicHash::Sha256).toHex());
        const QString assetId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        // naturalWidth beyond the 256 MP cap must be rejected, not trusted.
        const QByteArray json = "{"
            "\"formatVersion\": 1,"
            "\"document\": {\"width\": 64, \"height\": 64, \"dpi\": 96},"
            "\"assets\": [{"
            "\"id\": \"" + assetId.toUtf8() + "\","
            "\"file\": \"media/kef7.png\","
            "\"format\": \"png\","
            "\"width\": 2, \"height\": 2,"
            "\"sha256\": \"" + sha.toUtf8() + "\""
            "}],"
            "\"layers\": [{"
            "\"id\": \"11111111-1111-1111-1111-111111111111\","
            "\"type\": \"image\","
            "\"name\": \"img\","
            "\"assetId\": \"" + assetId.toUtf8() + "\","
            "\"naturalWidth\": 46341,"
            "\"naturalHeight\": 46341"
            "}]"
            "}";
        QVERIFY(craftZip(path, {
            { QStringLiteral("project.json"), json },
            { QStringLiteral("media/kef7.png"), png },
        }));

        QString error;
        QVERIFY(loadDocument(path, &error) == nullptr);
        QVERIFY(!error.isEmpty());
    }

    void deepJsonNestingRejectedOnLoad()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("deep.creatorcanvas");
        // 600 nested arrays: the Qt JSON parser is recursive — pre-scan must
        // reject before fromJson() stack-overflows.
        QByteArray json(600, '[');
        json.append("1");
        json.append(QByteArray(600, ']'));
        QVERIFY(craftZip(path, { { QStringLiteral("project.json"), json } }));

        QString error;
        QVERIFY(loadDocument(path, &error) == nullptr);
        QVERIFY(!error.isEmpty());
    }

    void absurdEffectValuesClampedOnLoad()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("clamp.creatorcanvas");
        const QByteArray png = tinyPng();
        const QString sha = QString::fromLatin1(
            QCryptographicHash::hash(png, QCryptographicHash::Sha256).toHex());
        const QString assetId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString extra = QStringLiteral(
            ", \"effects\": {\"outline\": {\"enabled\": true, \"width\": 1e12, \"blur\": 1e12, \"opacity\": 1e12},"
            "\"dropShadow\": {\"enabled\": true, \"distance\": 1e18, \"blur\": 1e12}}");
        QVERIFY(craftZip(path, {
            { QStringLiteral("project.json"),
              projectJson(assetId, QStringLiteral("png"), 2, 2, sha, extra) },
            { QStringLiteral("media/kef7.png"), png },
        }));

        QString error;
        auto doc = loadDocument(path, &error);
        QVERIFY2(doc != nullptr, qPrintable(error));
        const Layer* layer = doc->rootGroup()->children.front().get();
        QVERIFY(layer->type() == LayerType::Image);
        const auto* img = static_cast<const ImageLayer*>(layer);
        QVERIFY(img->effects.outline.width <= 4096.0);
        QVERIFY(img->effects.outline.blur <= 1024.0);
        QVERIFY(img->effects.outline.opacity <= 1.0);
        QVERIFY(img->effects.dropShadow.distance <= 100000.0);
        QVERIFY(img->effects.dropShadow.blur <= 1024.0);
    }

    // --- Defensive guards in commands/tools/blend helpers ---

    void textBehindSubjectInvalidIdsIsNoOp()
    {
        Document doc(64, 64, 96);
        auto text = std::make_unique<TextLayer>();
        text->name = QStringLiteral("t");
        const LayerId textId = text->id();
        QVERIFY(doc.addLayer(std::move(text)));
        const int countBefore = static_cast<int>(doc.rootGroup()->children.size());

        TextBehindSubjectCommand cmd(doc, textId, LayerId(QUuid::createUuid()));
        cmd.redo(); // must not crash on the invalid subject id
        cmd.undo();
        QCOMPARE(static_cast<int>(doc.rootGroup()->children.size()), countBefore);
        QVERIFY(doc.findLayer(textId) != nullptr);
    }

    void floodFillNegativeToleranceBehavesAsZero()
    {
        QImage img(8, 8, QImage::Format_ARGB32);
        img.fill(QColor(200, 10, 10, 255));
        img.setPixel(4, 4, qRgb(255, 255, 255)); // seed de cor distinta
        const QImage a = ImageProcessing::floodFill(img, QPoint(4, 4), QColor(0, 0, 255, 255), -50);
        const QImage b = ImageProcessing::floodFill(img, QPoint(4, 4), QColor(0, 0, 255, 255), 0);
        // A negative tolerance squared would have become positive and flooded
        // the whole image; clamped to 0 only the seed changes.
        QCOMPARE(a.pixel(4, 4), b.pixel(4, 4));
        QCOMPARE(a.pixel(0, 0), b.pixel(0, 0));
        QCOMPARE(qRed(a.pixel(0, 0)), 200); // untouched corner stays red
        QCOMPARE(qBlue(a.pixel(4, 4)), 255);
    }

    void blendCustomCanvasSizeMismatchIsSafe()
    {
        QImage backdrop(8, 8, QImage::Format_ARGB32);
        backdrop.fill(QColor(10, 20, 30, 255));
        QImage source(4, 4, QImage::Format_ARGB32);
        source.fill(QColor(200, 100, 50, 255));
        // Mismatched sizes used to read out of bounds of `source`.
        const QImage out = blendmodes::blendCustomCanvas(backdrop, source, BlendMode::Normal);
        QVERIFY(!out.isNull());
        QCOMPARE(out.size(), source.size());
    }

    void softBrushHardnessFallsOff()
    {
        // hardness=0: radial falloff - centre solid, near-edge faint.
        QImage img(41, 41, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        ImageProcessing::BrushParams params;
        params.type = ImageProcessing::BrushType::Brush;
        params.color = QColor(0, 0, 0, 255);
        params.size = 21;
        params.opacity = 1.0;
        params.hardness = 0.0;
        ImageProcessing::paintStrokeInPlace(img, QPointF(20, 20), QPointF(20, 20), params);
        QVERIFY(qAlpha(img.pixel(20, 20)) >= 250);
        QVERIFY(qAlpha(img.pixel(29, 20)) < 120); // d/r ~0.86 -> quase transparente

        // hardness=1 (default): edge stays solid inside the ellipse.
        QImage hard = img;
        hard.fill(Qt::transparent);
        params.hardness = 1.0;
        ImageProcessing::paintStrokeInPlace(hard, QPointF(20, 20), QPointF(20, 20), params);
        QVERIFY(qAlpha(hard.pixel(29, 20)) >= 250);
    }

    void textureAndRotationBrushStamps()
    {
        // Texture brush stamps the texture itself (checker -> both extremes).
        QImage tex(8, 8, QImage::Format_ARGB32);
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
                tex.setPixel(x, y, ((x + y) % 2 == 0) ? qRgb(0, 0, 0) : qRgb(255, 255, 255));
        ImageProcessing::BrushParams params;
        params.type = ImageProcessing::BrushType::Texture;
        params.texture = tex;
        params.size = 16;
        params.opacity = 1.0;
        QImage canvas(32, 32, QImage::Format_ARGB32_Premultiplied);
        canvas.fill(Qt::transparent);
        ImageProcessing::paintStrokeInPlace(canvas, QPointF(16, 16), QPointF(16, 16), params);
        bool hasBlack = false, hasWhite = false;
        int minR = 255, maxR = 0;
        for (int y = 10; y < 22; ++y)
            for (int x = 10; x < 22; ++x) {
                const QRgb px = canvas.pixel(x, y);
                if (qAlpha(px) <= 150)
                    continue;
                minR = std::min(minR, qRed(px));
                maxR = std::max(maxR, qRed(px));
                // O scaling suave mistura texels vizinhos: basta haver
                // alternância nítida (pretos bem abaixo / brancos bem acima do meio).
                hasBlack = hasBlack || qRed(px) < 110;
                hasWhite = hasWhite || qRed(px) > 145;
            }
        QVERIFY2(hasBlack && hasWhite,
                 qPrintable(QStringLiteral("red range %1..%2").arg(minR).arg(maxR)));

        // Rotation: left-of-centre pixel flips when the stamp rotates 90°.
        QImage half(16, 16, QImage::Format_ARGB32);
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x)
                half.setPixel(x, y, x < 8 ? qRgb(0, 0, 0) : qRgb(255, 255, 255));
        auto stampPixel = [&half](double rotation) {
            ImageProcessing::BrushParams p;
            p.type = ImageProcessing::BrushType::Rotation;
            p.texture = half;
            p.size = 16;
            p.opacity = 1.0;
            p.rotation = rotation;
            QImage c(32, 32, QImage::Format_ARGB32_Premultiplied);
            c.fill(Qt::transparent);
            ImageProcessing::paintStrokeInPlace(c, QPointF(16, 16), QPointF(16, 16), p);
            return qRed(c.pixel(12, 16));
        };
        QVERIFY(stampPixel(0.0) < 60);   // left half black
        QVERIFY(stampPixel(90.0) > 180); // rotated: white texels move to the left
    }

    void colorReplacementKeepsLightness()
    {
        // Grey target (L~0.5) + pure red brush in Color mode -> red kept at
        // the target's lightness; the grey texture survives as lightness.
        QImage img(32, 32, QImage::Format_ARGB32_Premultiplied);
        img.fill(QColor(128, 128, 128, 255));
        ImageProcessing::BrushParams params;
        params.type = ImageProcessing::BrushType::ColorReplacement;
        params.color = QColor(255, 0, 0);
        params.size = 12;
        params.opacity = 1.0;
        params.replacementMode = 2; // Color (H+S)
        ImageProcessing::paintStrokeInPlace(img, QPointF(16, 16), QPointF(16, 16), params);
        const QRgb px = img.pixel(16, 16);
        QVERIFY(qRed(px) > 200);
        QVERIFY(qGreen(px) < 90 && qBlue(px) < 90);
        QCOMPARE(qRed(img.pixel(2, 2)), 128); // outside stamp untouched
    }

    void patternStampTiles()
    {
        QImage tile(8, 8, QImage::Format_ARGB32);
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
                tile.setPixel(x, y, ((x + y) % 2 == 0) ? qRgb(0, 0, 0) : qRgb(255, 255, 255));
        ImageProcessing::BrushParams params;
        params.type = ImageProcessing::BrushType::PatternStamp;
        params.texture = tile;
        params.size = 16;
        params.opacity = 1.0;
        QImage canvas(32, 32, QImage::Format_ARGB32_Premultiplied);
        canvas.fill(Qt::transparent);
        ImageProcessing::paintStrokeInPlace(canvas, QPointF(16, 16), QPointF(16, 16), params);
        const int a = qRed(canvas.pixel(12, 16));
        const int b = qRed(canvas.pixel(16, 16));
        QVERIFY(std::abs(a - b) > 40);
    }

    void angularAndDiamondGradients()
    {
        QImage base(33, 33, QImage::Format_ARGB32_Premultiplied);
        base.fill(Qt::black);
        const QImage angular = ImageProcessing::paintGradient(
            base, QPointF(16, 16), QPointF(32, 16), Qt::black, Qt::white,
            ImageProcessing::GradientMode::Angular, 1.0);
        QVERIFY(qRed(angular.pixel(24, 16)) < 40);        // 0°
        const int below = qRed(angular.pixel(16, 24));    // 90°
        QVERIFY(below > 30 && below < 100);
        QVERIFY(qRed(angular.pixel(8, 16)) > 90);         // 180°

        const QImage diamond = ImageProcessing::paintGradient(
            base, QPointF(16, 16), QPointF(32, 16), Qt::black, Qt::white,
            ImageProcessing::GradientMode::Diamond, 1.0);
        QVERIFY(qRed(diamond.pixel(16, 16)) < 10);         // centro = início
        QVERIFY(qRed(diamond.pixel(30, 16)) > 120);        // perto da ponta = fim
    }

    void contentAwareScalePreservesImportantStripe()
    {
        // 40x20: black background with a white vertical stripe at x=18..21.
        // Shrinking width by 10 must remove background seams, keeping white.
        QImage img(40, 20, QImage::Format_ARGB32);
        img.fill(Qt::black);
        for (int y = 0; y < 20; ++y)
            for (int x = 18; x <= 21; ++x)
                img.setPixel(x, y, qRgb(255, 255, 255));
        const QImage out = ImageProcessing::contentAwareScale(img, 30, 20);
        QCOMPARE(out.size(), QSize(30, 20));
        int whiteCols = 0;
        for (int x = 0; x < out.width(); ++x) {
            if (qRed(out.pixel(x, 10)) > 200)
                ++whiteCols;
        }
        QVERIFY2(whiteCols >= 3, qPrintable(QStringLiteral("white columns left: %1").arg(whiteCols)));
    }

    void frameLayerSerializationRoundTrip()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("frame.creatorcanvas");
        Document doc(80, 60);
        QImage red(8, 8, QImage::Format_ARGB32);
        red.fill(QColor(255, 0, 0, 255));
        const LayerId assetId = doc.assets().addImage(red);
        auto frame = std::make_unique<FrameLayer>();
        frame->frameRect = QRectF(0, 0, 40, 30);
        frame->imageAssetId = assetId;
        frame->transform.position = QPointF(40, 30);
        QVERIFY(doc.addLayer(std::move(frame)));
        QString error;
        QVERIFY2(saveDocument(doc, path, &error), qPrintable(error));
        auto loaded = loadDocument(path, &error);
        QVERIFY2(loaded != nullptr, qPrintable(error));
        const Layer* found = nullptr;
        for (const auto& child : loaded->rootGroup()->children) {
            if (child->type() == LayerType::Frame)
                found = child.get();
        }
        QVERIFY(found != nullptr);
        const auto* loadedFrame = static_cast<const FrameLayer*>(found);
        QCOMPARE(loadedFrame->frameRect, QRectF(0, 0, 40, 30));
        QVERIFY(!loadedFrame->imageAssetId.isNull());
        QVERIFY(!loaded->assets().decodedImage(loadedFrame->imageAssetId).isNull());
    }

    void combineSelectionsMismatchReturnsBaseUnchanged()
    {
        QImage base(8, 8, QImage::Format_Alpha8);
        base.fill(255);
        QImage overlay(4, 4, QImage::Format_Alpha8);
        overlay.fill(0);
        const QImage out = ImageProcessing::combineSelections(base, overlay, false);
        QCOMPARE(out.size(), base.size());
        QCOMPARE(out.constScanLine(0)[0], static_cast<uchar>(255));
        QCOMPARE(out.constScanLine(7)[7], static_cast<uchar>(255));
    }
};

QTEST_MAIN(TestHardening)
#include "test_hardening.moc"
