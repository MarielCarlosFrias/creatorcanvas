#include <QtTest>
#include <QFile>
#include <QImage>
#include <QColorSpace>
#include <QImageWriter>
#include <QTemporaryDir>
#include <QThread>

#include <atomic>
#include <memory>
#include <vector>

#include "core/color/IccProfiles.h"
#include "core/Document.h"
#include "core/serialization/ProjectFile.h"
#include "imageio/DocumentExporter.h"
#include "imageio/ImageImporter.h"

using namespace cc;

/// ICC profile embedding in exported files: profiles come from the system
/// (none ship in the repository), so assertions degrade gracefully when the
/// platform has no profile for a space.
class TestIcc : public QObject
{
    Q_OBJECT

private slots:
    void testProfileResolution();
    void testPngRoundTrip();
    void testConcurrentPngEmbedding();
    void testJpegRoundTrip();
    void testExportEmbedsProfile();
    void testExportFormatAliases_data();
    void testExportFormatAliases();
    void testProfileFallback();
    void testSliceEmbedsProfile();
    void testWebpRoundTrip();
    void testImportAndProjectRoundTrip();
    void testExportPrefersImportedProfile();
    void testMalformedMetadataIsRejected();
    void testPixelConversionForExistingDocument();
};

void TestIcc::testProfileResolution()
{
    // sRGB and AdobeRGB are expected on the usual Linux colour setups.
    const QByteArray srgb = iccProfileFor(ColorSpace::sRGB);
    QVERIFY2(!srgb.isEmpty(), "an sRGB profile must be resolvable on this machine");
    QVERIFY2(srgb.size() >= 128, "profile must carry a full header");
    QVERIFY2(!iccProfilePathFor(ColorSpace::sRGB).isEmpty(), "path reported");

    // Lab is not exported as an image space, but resolution must not crash
    // and must stay consistent between the two accessors.
    const QByteArray lab = iccProfileFor(ColorSpace::Lab);
    QCOMPARE(lab.isEmpty(), iccProfilePathFor(ColorSpace::Lab).isEmpty());
}

void TestIcc::testPngRoundTrip()
{
    const QByteArray profile = iccProfileFor(ColorSpace::sRGB);
    if (profile.isEmpty())
        QSKIP("no sRGB profile installed");

    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::red);
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    QVERIFY(image.save(&buffer, "PNG"));

    QVERIFY(extractIccProfileFromPng(png).isEmpty()); // none to begin with
    QVERIFY2(embedIccProfileInPng(png, profile), "embed must succeed");
    QCOMPARE(extractIccProfileFromPng(png), profile); // byte-identical

    // iCCP must precede IDAT, not be appended just before IEND.
    const int iccpOffset = png.indexOf("iCCP");
    const int idatOffset = png.indexOf("IDAT");
    QVERIFY(iccpOffset > 0 && idatOffset > 0);
    QVERIFY(iccpOffset < idatOffset);

    // The payload is still a valid PNG that Qt can read back.
    QImage reloaded;
    QVERIFY(reloaded.loadFromData(png, "PNG"));
    QCOMPARE(reloaded.size(), QSize(8, 8));
    QCOMPARE(reloaded.pixelColor(0, 0), QColor(Qt::red));
}

void TestIcc::testConcurrentPngEmbedding()
{
    const QByteArray profile = iccProfileFor(ColorSpace::sRGB);
    if (profile.isEmpty())
        QSKIP("no sRGB profile installed");

    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::red);
    QByteArray source;
    QBuffer buffer(&source);
    buffer.open(QIODevice::WriteOnly);
    QVERIFY(image.save(&buffer, "PNG"));
    buffer.close();

    std::atomic<bool> valid{true};
    std::atomic<int> ready{0};
    std::atomic<bool> start{false};
    std::vector<std::unique_ptr<QThread>> workers;
    for (int n = 0; n < 8; ++n) {
        workers.emplace_back(QThread::create(
            [source, profile, &valid, &ready, &start] {
                ready.fetch_add(1);
                while (!start.load())
                    QThread::yieldCurrentThread();
                for (int iteration = 0; iteration < 100 && valid.load(); ++iteration) {
                    QByteArray png = source;
                    if (!embedIccProfileInPng(png, profile)
                        || extractIccProfileFromPng(png) != profile) {
                        valid.store(false);
                        return;
                    }
                }
            }));
    }
    for (const auto& worker : workers)
        worker->start();
    while (ready.load() < static_cast<int>(workers.size()))
        QThread::yieldCurrentThread();
    start.store(true);

    // Nenhum assert pode retornar enquanto um worker ainda usa estado local.
    // Se um timeout acontecer, sinalizamos paragem e juntamos todos primeiro.
    bool allFinished = true;
    for (const auto& worker : workers) {
        if (!worker->wait(10000)) {
            allFinished = false;
            valid.store(false);
        }
    }
    for (const auto& worker : workers) {
        if (worker->isRunning())
            worker->wait();
    }
    QVERIFY(allFinished);
    QVERIFY(valid.load());
}

void TestIcc::testJpegRoundTrip()
{
    const QByteArray profile = iccProfileFor(ColorSpace::sRGB);
    if (profile.isEmpty())
        QSKIP("no sRGB profile installed");

    QImage image(16, 16, QImage::Format_RGB32);
    image.fill(Qt::blue);
    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    buffer.open(QIODevice::WriteOnly);
    QVERIFY(image.save(&buffer, "JPG", 90));

    QVERIFY2(embedIccProfileInJpeg(jpeg, profile), "embed must succeed");
    QCOMPARE(extractIccProfileFromJpeg(jpeg), profile);

    // A payload over the 64 KB APP2 limit must split into several markers:
    // patch a copy of the profile to 3x its size so the header stays valid
    // and the payload crosses the chunk threshold.
    const QByteArray base = iccProfileFor(ColorSpace::sRGB);
    const int baseSize = base.size();
    QByteArray doubled;
    doubled.resize(4);
    const std::uint32_t tripledSize = static_cast<std::uint32_t>(baseSize * 3);
    doubled[0] = static_cast<char>((tripledSize >> 24) & 0xFF);
    doubled[1] = static_cast<char>((tripledSize >> 16) & 0xFF);
    doubled[2] = static_cast<char>((tripledSize >> 8) & 0xFF);
    doubled[3] = static_cast<char>(tripledSize & 0xFF);
    doubled.append(base.constData() + 4, baseSize - 4);
    doubled.append(base.constData(), baseSize);
    doubled.append(base.constData(), baseSize);
    QCOMPARE(doubled.size(), baseSize * 3);

    QByteArray jpegChunked;
    {
        QBuffer out(&jpegChunked);
        out.open(QIODevice::WriteOnly);
        QVERIFY(image.save(&out, "JPG", 90));
    }
    QVERIFY(extractIccProfileFromJpeg(jpegChunked).isEmpty()); // fresh payload

    QVERIFY2(embedIccProfileInJpeg(jpegChunked, doubled), "multi-marker embed");
    QCOMPARE(extractIccProfileFromJpeg(jpegChunked), doubled);
    (void)jpegChunked;

    QImage reloaded;
    QVERIFY(reloaded.loadFromData(jpeg, "JPG"));
    QCOMPARE(reloaded.size(), QSize(16, 16));
    const QColor pixel = reloaded.pixelColor(0, 0); // JPEG is lossy
    QVERIFY(qAbs(pixel.red() - 0) <= 6 && qAbs(pixel.green() - 0) <= 6 &&
            qAbs(pixel.blue() - 255) <= 6);
}

void TestIcc::testExportEmbedsProfile()
{
    const QByteArray profile = iccProfileFor(ColorSpace::AdobeRGB);
    if (profile.isEmpty())
        QSKIP("no AdobeRGB profile installed");

    QTemporaryDir dir;
    Document doc(64, 64, 96);
    doc.setColorSpace(ColorSpace::AdobeRGB);

    const QString path = dir.filePath(QStringLiteral("out.png"));
    QString error;
    QVERIFY2(exportDocumentToImage(doc, path, QStringLiteral("png"), 100, 1.0, &error),
              qPrintable(error));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray extracted = extractIccProfileFromPng(file.readAll());
    file.close();
    QCOMPARE(extracted, profile);
}

void TestIcc::testExportFormatAliases_data()
{
    QTest::addColumn<QString>("format");
    QTest::addColumn<QString>("extension");
    QTest::addColumn<QString>("kind");

    QTest::newRow("PNG uppercase") << QStringLiteral("PNG")
                                   << QStringLiteral("png") << QStringLiteral("png");
    QTest::newRow("JPG alias") << QStringLiteral("jpg")
                               << QStringLiteral("jpg") << QStringLiteral("jpeg");
    QTest::newRow("JPEG uppercase") << QStringLiteral("JPEG")
                                    << QStringLiteral("jpg") << QStringLiteral("jpeg");
    QTest::newRow("WebP uppercase") << QStringLiteral("WEBP")
                                    << QStringLiteral("webp") << QStringLiteral("webp");
}

void TestIcc::testExportFormatAliases()
{
    QFETCH(QString, format);
    QFETCH(QString, extension);
    QFETCH(QString, kind);

    const QByteArray profile = iccProfileFor(ColorSpace::sRGB);
    if (profile.isEmpty())
        QSKIP("no sRGB profile installed");
    if (kind == QStringLiteral("webp")
        && !QImageWriter::supportedImageFormats().contains("webp"))
        QSKIP("WebP writer unavailable in this Qt build");

    QTemporaryDir dir;
    Document doc(24, 16);
    doc.setColorSpace(ColorSpace::sRGB);
    doc.setIccProfile(profile);
    const QString path = dir.filePath(QStringLiteral("alias.") + extension);
    QString error;
    QVERIFY2(exportDocumentToImage(doc, path, format, 90, 1.0, &error),
             qPrintable(error));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QByteArray bytes = file.readAll();
    file.close();

    QByteArray extracted;
    if (kind == QStringLiteral("png"))
        extracted = extractIccProfileFromPng(bytes);
    else if (kind == QStringLiteral("jpeg"))
        extracted = extractIccProfileFromJpeg(bytes);
    else
        extracted = extractIccProfileFromWebp(bytes);
    QCOMPARE(extracted, profile);

    // O helper público também aceita aliases quando chamado diretamente.
    QVERIFY(tagImageDataWithProfile(bytes, format, profile, ColorSpace::sRGB));
    QImage decoded;
    QVERIFY(decoded.loadFromData(bytes));
    QCOMPARE(decoded.size(), QSize(24, 16));
    QVERIFY(decoded.colorSpace().isValid());
}

void TestIcc::testProfileFallback()
{
    QTemporaryDir dir;
    Document doc(64, 64, 96);
    doc.setColorSpace(ColorSpace::DisplayP3);

    // With no Display P3 profile installed, tagging is a no-op; with one,
    // it must be embedded. Either way the PNG stays valid and readable.
    const QString path = dir.filePath(QStringLiteral("out.png"));
    QString error;
    QVERIFY(exportDocumentToImage(doc, path, QStringLiteral("png"), 100, 1.0, &error));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray bytes = file.readAll();
    file.close();

    const QByteArray profile = iccProfileFor(ColorSpace::DisplayP3);
    QCOMPARE(extractIccProfileFromPng(bytes), profile);
    QImage reloaded;
    QVERIFY(reloaded.loadFromData(bytes, "PNG"));
}

void TestIcc::testSliceEmbedsProfile()
{
    const QByteArray profile = iccProfileFor(ColorSpace::AdobeRGB);
    if (profile.isEmpty())
        QSKIP("no AdobeRGB profile installed");

    QTemporaryDir dir;
    Document doc(64, 64, 96);
    doc.setColorSpace(ColorSpace::AdobeRGB);
    cc::WebSlice slice;
    slice.name = QStringLiteral("thumb");
    slice.rect = QRectF(0, 0, 32, 32);
    doc.addWebSlice(slice);

    const QString path = dir.filePath(QStringLiteral("slice.png"));
    QString error;
    QVERIFY2(exportSliceToImage(doc, doc.webSlices().front().rect, path,
                                QStringLiteral("png"), 100, 1.0, &error),
              qPrintable(error));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(extractIccProfileFromPng(file.readAll()), profile);
    file.close();
}

void TestIcc::testWebpRoundTrip()
{
    const QByteArray profile = iccProfileFor(ColorSpace::sRGB);
    if (profile.isEmpty())
        QSKIP("no sRGB profile installed");
    if (!QImageWriter::supportedImageFormats().contains("webp"))
        QSKIP("WebP writer unavailable in this Qt build");

    QImage image(8, 8, QImage::Format_ARGB32);
    image.fill(QColor(10, 120, 240, 200));
    QByteArray webp;
    QBuffer buffer(&webp);
    buffer.open(QIODevice::WriteOnly);
    QVERIFY2(image.save(&buffer, "WEBP", 90), "WebP writer unavailable");

    QVERIFY(extractIccProfileFromWebp(webp).isEmpty());
    QVERIFY2(embedIccProfileInWebp(webp, profile), "WebP embed must succeed");
    QCOMPARE(extractIccProfileFromWebp(webp), profile);
    QImage reloaded;
    QVERIFY(reloaded.loadFromData(webp, "WEBP"));
    QCOMPARE(reloaded.size(), QSize(8, 8));
}

void TestIcc::testImportAndProjectRoundTrip()
{
    const QByteArray profile = iccProfileFor(ColorSpace::AdobeRGB);
    if (profile.isEmpty())
        QSKIP("no AdobeRGB profile installed");

    QTemporaryDir dir;
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::green);
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    QVERIFY(image.save(&buffer, "PNG"));
    QVERIFY(embedIccProfileInPng(png, profile));
    const QString path = dir.filePath(QStringLiteral("source.png"));
    {
        QFile out(path);
        QVERIFY(out.open(QIODevice::WriteOnly));
        QCOMPARE(out.write(png), static_cast<qint64>(png.size()));
        out.close();
    }

    const ImportResult imported = importImageFromFile(path);
    QCOMPARE(imported.status, ImportStatus::Ok);
    QCOMPARE(imported.iccProfile, profile);
    QVERIFY(imported.colorSpace.has_value());
    QCOMPARE(*imported.colorSpace, ColorSpace::AdobeRGB);

    Document doc(8, 8);
    doc.setColorSpace(*imported.colorSpace);
    doc.setIccProfile(imported.iccProfile);
    const QString projectPath = dir.filePath(QStringLiteral("source.ccproj"));
    QString error;
    QVERIFY2(saveDocument(doc, projectPath, &error), qPrintable(error));
    auto loaded = loadDocument(projectPath, &error);
    QVERIFY2(loaded != nullptr, qPrintable(error));
    QCOMPARE(loaded->colorSpace(), ColorSpace::AdobeRGB);
    QCOMPARE(loaded->iccProfile(), profile);
}

void TestIcc::testExportPrefersImportedProfile()
{
    const QByteArray sourceProfile = iccProfileFor(ColorSpace::AdobeRGB);
    if (sourceProfile.isEmpty())
        QSKIP("no AdobeRGB profile installed");

    QTemporaryDir dir;
    Document doc(64, 64);
    // A custom source profile is authoritative even if the document's
    // working-space enum cannot describe it exactly.
    doc.setColorSpace(ColorSpace::sRGB);
    doc.setIccProfile(sourceProfile);

    const QString path = dir.filePath(QStringLiteral("out.png"));
    QString error;
    QVERIFY(exportDocumentToImage(doc, path, QStringLiteral("png"), 100, 1.0, &error));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(extractIccProfileFromPng(file.readAll()), sourceProfile);
    file.close();
}

void TestIcc::testMalformedMetadataIsRejected()
{
    QByteArray png(32, '\0');
    png[0] = static_cast<char>(0x89);
    png[1] = 'P'; png[2] = 'N'; png[3] = 'G';
    QVERIFY(extractIccProfileFromPng(png).isEmpty());

    QByteArray jpeg = QByteArray::fromHex("ffd8ffe20020");
    QVERIFY(extractIccProfileFromJpeg(jpeg).isEmpty());

    QByteArray webp = QByteArrayLiteral("RIFF\x10\0\0\0WEBP");
    QVERIFY(extractIccProfileFromWebp(webp).isEmpty());

    const QByteArray profile = iccProfileFor(ColorSpace::sRGB);
    if (profile.isEmpty())
        QSKIP("no sRGB profile installed");
    QVERIFY(!embedIccProfileInPng(png, profile));
    QVERIFY(!embedIccProfileInJpeg(jpeg, profile));
    QVERIFY(!embedIccProfileInWebp(webp, profile));
}

void TestIcc::testPixelConversionForExistingDocument()
{
    const QByteArray sourceProfile = iccProfileFor(ColorSpace::AdobeRGB);
    const QByteArray targetProfile = iccProfileFor(ColorSpace::sRGB);
    if (sourceProfile.isEmpty() || targetProfile.isEmpty())
        QSKIP("AdobeRGB and sRGB profiles are required");

    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(QColor(160, 100, 50));
    QByteArray encoded;
    QBuffer buffer(&encoded);
    buffer.open(QIODevice::WriteOnly);
    QVERIFY(image.save(&buffer, "PNG"));
    buffer.close();
    QVERIFY(embedIccProfileInPng(encoded, sourceProfile));

    ImportResult result;
    result.status = ImportStatus::Ok;
    result.format = QStringLiteral("png");
    result.image = image;
    result.encoded = encoded;
    result.iccProfile = sourceProfile;
    result.colorSpace = ColorSpace::AdobeRGB;

    QVERIFY2(convertImportToColorSpace(result, targetProfile),
             "Qt must support conversion between these installed RGB profiles");
    QCOMPARE(result.format, QStringLiteral("png"));
    QCOMPARE(result.iccProfile, targetProfile);
    QVERIFY(result.image.colorSpace().isValid());
    QCOMPARE(result.image.size(), image.size());
    QVERIFY(result.image.pixelColor(0, 0) != image.pixelColor(0, 0));

    // The encoded asset, not only the preview QImage, carries converted
    // pixels and the target profile for subsequent AssetStore decodes.
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("converted.png"));
    {
        QFile out(path);
        QVERIFY(out.open(QIODevice::WriteOnly));
        QCOMPARE(out.write(result.encoded), static_cast<qint64>(result.encoded.size()));
        out.close();
    }
    const ImportResult decoded = importImageFromFile(path);
    QCOMPARE(decoded.status, ImportStatus::Ok);
    QCOMPARE(decoded.iccProfile, targetProfile);
    QCOMPARE(decoded.image.pixelColor(0, 0), result.image.pixelColor(0, 0));
}

QTEST_MAIN(TestIcc)

#include "test_icc.moc"
