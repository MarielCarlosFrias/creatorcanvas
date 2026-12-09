#include <QtTest>
#include <QBuffer>
#include <QTemporaryDir>
#include <QImage>
#include <QImageWriter>
#include <QFile>

#include <array>

#include "core/color/IccProfiles.h"
#include "services/BatchProcessor.h"

using namespace cc;

namespace {

void appendU16(QByteArray& d, quint16 v)
{
    d.append(char(v >> 8));
    d.append(char(v & 0xff));
}

void appendU32(QByteArray& d, quint32 v)
{
    d.append(char(v >> 24));
    d.append(char((v >> 16) & 0xff));
    d.append(char((v >> 8) & 0xff));
    d.append(char(v & 0xff));
}

QByteArray minimalRgbPsd(int w = 2, int h = 1)
{
    QByteArray d("8BPS", 4);
    appendU16(d, 1);
    d.append(QByteArray(6, '\0'));
    appendU16(d, 3);
    appendU32(d, quint32(h));
    appendU32(d, quint32(w));
    appendU16(d, 8);
    appendU16(d, 3);
    appendU32(d, 0);
    appendU32(d, 0);
    appendU32(d, 0);
    appendU16(d, 0);
    for (int c = 0; c < 3; ++c)
        for (int i = 0; i < w * h; ++i)
            d.append(char(20 + c * 60 + i));
    return d;
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    return f.write(bytes) == bytes.size();
}

} // namespace

class TestBatchProcessor final : public QObject
{
    Q_OBJECT

private slots:
    void resizeAndPng();
    void exactResizeCanIgnoreAspectRatio();
    void rotationAndFlipUseExpectedPixels();
    void cancellationIsCheckedBetweenOperations();
    void resizeWithoutConvertPreservesJpeg();
    void outputSuffixFollowsContentAndJpegAlias();
    void rasterIccRoundTrip_data();
    void rasterIccRoundTrip();
    void failedEncodingKeepsPreviousFile();
    void psdToPdf();
    void psdToSvg();
    void invalidInputFails();
    void overwriteRule();
};

void TestBatchProcessor::resizeAndPng()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = dir.filePath(QStringLiteral("in.png"));
    QImage source(40, 20, QImage::Format_ARGB32);
    source.fill(QColor(10, 120, 200));
    QVERIFY(source.save(input));

    BatchImageOptions options;
    options.operations = {QStringLiteral("resize"), QStringLiteral("convert")};
    options.resizeSize = QSize(20, 20);
    QVERIFY(options.keepAspectRatio);
    options.outputFormat = QByteArray("png");
    const QString output = dir.filePath(QStringLiteral("out"));
    QString error;
    QVERIFY2(processBatchImageFile(input, output, options, &error), qPrintable(error));

    const QImage actual(output + QStringLiteral(".png"));
    QVERIFY(!actual.isNull());
    // KeepAspectRatio 40x20 -> 20x20 resulta em 20x10.
    QCOMPARE(actual.size(), QSize(20, 10));
}

void TestBatchProcessor::exactResizeCanIgnoreAspectRatio()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = dir.filePath(QStringLiteral("in.png"));
    QImage source(40, 20, QImage::Format_ARGB32);
    source.fill(QColor(10, 120, 200));
    QVERIFY(source.save(input));

    BatchImageOptions options;
    options.operations = {QStringLiteral("resize"), QStringLiteral("convert")};
    options.resizeSize = QSize(20, 20);
    options.keepAspectRatio = false;
    options.outputFormat = QByteArray("png");
    const QString output = dir.filePath(QStringLiteral("out"));
    QString error;
    QVERIFY2(processBatchImageFile(input, output, options, &error), qPrintable(error));

    const QImage actual(output + QStringLiteral(".png"));
    QVERIFY(!actual.isNull());
    QCOMPARE(actual.size(), QSize(20, 20));
}

void TestBatchProcessor::rotationAndFlipUseExpectedPixels()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = dir.filePath(QStringLiteral("quadrants.png"));
    QImage source(2, 2, QImage::Format_ARGB32);
    const QColor a(Qt::red), b(Qt::green), c(Qt::blue), d(Qt::yellow);
    source.setPixelColor(0, 0, a);
    source.setPixelColor(1, 0, b);
    source.setPixelColor(0, 1, c);
    source.setPixelColor(1, 1, d);
    QVERIFY(source.save(input));

    struct Case {
        const char* operation;
        std::array<QColor, 4> expected; // TL, TR, BL, BR
    };
    const std::array cases{
        Case{"rotate90", {c, a, d, b}},
        Case{"rotate180", {d, c, b, a}},
        Case{"rotate270", {b, d, a, c}},
        Case{"flip-horizontal", {b, a, d, c}},
        Case{"flip-vertical", {c, d, a, b}},
    };
    const std::array points{QPoint(0, 0), QPoint(1, 0), QPoint(0, 1), QPoint(1, 1)};
    for (const auto& test : cases) {
        const QString operation = QString::fromLatin1(test.operation);
        BatchImageOptions options;
        options.operations = {operation, QStringLiteral("convert")};
        options.outputFormat = QByteArray("png");
        const QString output = dir.filePath(operation);
        QString error;
        QVERIFY2(processBatchImageFile(input, output, options, &error),
                 qPrintable(operation + QStringLiteral(": ") + error));
        const QImage actual(output + QStringLiteral(".png"));
        QVERIFY2(actual.size() == QSize(2, 2), qPrintable(operation));
        for (int i = 0; i < 4; ++i) {
            QVERIFY2(actual.pixelColor(points[i]) == test.expected[i],
                     qPrintable(QStringLiteral("%1 pixel %2: %3 != %4")
                                    .arg(operation).arg(i)
                                    .arg(actual.pixelColor(points[i]).name(),
                                         test.expected[i].name())));
        }
    }

    const QString rectanglePath = dir.filePath(QStringLiteral("rectangle.png"));
    QImage rectangle(2, 4, QImage::Format_ARGB32);
    rectangle.fill(Qt::red);
    QVERIFY(rectangle.save(rectanglePath));
    BatchImageOptions options;
    options.operations = {QStringLiteral("rotate90"), QStringLiteral("convert")};
    options.outputFormat = QByteArray("png");
    const QString output = dir.filePath(QStringLiteral("rectangle-rotated"));
    QVERIFY(processBatchImageFile(rectanglePath, output, options));
    QCOMPARE(QImage(output + QStringLiteral(".png")).size(), QSize(4, 2));
}

void TestBatchProcessor::resizeWithoutConvertPreservesJpeg()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = dir.filePath(QStringLiteral("in.jpg"));
    QImage source(40, 20, QImage::Format_RGB32);
    source.fill(QColor(10, 120, 200));
    QVERIFY(source.save(input, "JPG"));

    BatchImageOptions options;
    options.operations = {QStringLiteral("resize")};
    options.resizeSize = QSize(20, 20);
    options.outputFormat.clear();
    const QString output = dir.filePath(QStringLiteral("out.jpg"));
    QString error;
    QVERIFY2(processBatchImageFile(input, output, options, &error), qPrintable(error));

    QFile file(output);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.read(3), QByteArray::fromHex("ffd8ff"));
    file.close();
    const QImage actual(output);
    QCOMPARE(actual.size(), QSize(20, 10));
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("out.png"))));
}

void TestBatchProcessor::outputSuffixFollowsContentAndJpegAlias()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QImage source(8, 4, QImage::Format_RGB32);
    source.fill(QColor(20, 120, 220));

    const QString disguisedJpeg = dir.filePath(QStringLiteral("actually-jpeg.png"));
    QVERIFY(source.save(disguisedJpeg, "JPG"));
    QCOMPARE(batchOutputSuffix(disguisedJpeg), QStringLiteral("jpeg"));

    const QString jpegAlias = dir.filePath(QStringLiteral("photo.jpg"));
    QVERIFY(source.save(jpegAlias, "JPG"));
    QCOMPARE(batchOutputSuffix(jpegAlias), QStringLiteral("jpg"));

    const QString disguisedPng = dir.filePath(QStringLiteral("actually-png.jpg"));
    QVERIFY(source.save(disguisedPng, "PNG"));
    QCOMPARE(batchOutputSuffix(disguisedPng), QStringLiteral("png"));

    const QString bmp = dir.filePath(QStringLiteral("bitmap.bmp"));
    QVERIFY(source.save(bmp, "BMP"));
    QCOMPARE(batchOutputSuffix(bmp), QStringLiteral("png"));
    QCOMPARE(batchOutputSuffix(QString(), QByteArray("WEBP")),
             QStringLiteral("webp"));
}

void TestBatchProcessor::rasterIccRoundTrip_data()
{
    QTest::addColumn<QString>("format");
    QTest::addColumn<QString>("kind");
    QTest::newRow("PNG") << QStringLiteral("png") << QStringLiteral("png");
    QTest::newRow("JPEG alias") << QStringLiteral("jpg") << QStringLiteral("jpeg");
    QTest::newRow("WebP") << QStringLiteral("webp") << QStringLiteral("webp");
}

void TestBatchProcessor::rasterIccRoundTrip()
{
    QFETCH(QString, format);
    QFETCH(QString, kind);
    const QByteArray profile = iccProfileFor(ColorSpace::AdobeRGB);
    if (profile.isEmpty())
        QSKIP("no AdobeRGB profile installed");
    if (format == QStringLiteral("webp")
        && !QImageWriter::supportedImageFormats().contains("webp"))
        QSKIP("WebP writer unavailable in this Qt build");

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QImage source(12, 8, QImage::Format_ARGB32);
    source.fill(QColor(20, 120, 220, 180));
    QByteArray encoded;
    QBuffer buffer(&encoded);
    QVERIFY(buffer.open(QIODevice::WriteOnly));
    QVERIFY(source.save(&buffer, "PNG"));
    buffer.close();
    QVERIFY(embedIccProfileInPng(encoded, profile));
    const QString input = dir.filePath(QStringLiteral("in.png"));
    QVERIFY(writeFile(input, encoded));

    BatchImageOptions options;
    options.operations = {QStringLiteral("convert")};
    options.outputFormat = format.toLatin1();
    options.outputQuality = 90;
    const QString output = dir.filePath(QStringLiteral("out"));
    QString error;
    QVERIFY2(processBatchImageFile(input, output, options, &error), qPrintable(error));

    const QString finalPath = output + QLatin1Char('.') + format;
    QFile file(finalPath);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray bytes = file.readAll();
    file.close();
    QByteArray extracted;
    if (kind == QStringLiteral("png"))
        extracted = extractIccProfileFromPng(bytes);
    else if (kind == QStringLiteral("jpeg"))
        extracted = extractIccProfileFromJpeg(bytes);
    else
        extracted = extractIccProfileFromWebp(bytes);
    QCOMPARE(extracted, profile);
    QVERIFY(!QImage(finalPath).isNull());
}

void TestBatchProcessor::failedEncodingKeepsPreviousFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = dir.filePath(QStringLiteral("in.png"));
    QImage source(8, 8, QImage::Format_ARGB32);
    source.fill(Qt::red);
    QVERIFY(source.save(input));
    const QString output = dir.filePath(QStringLiteral("existing.img"));
    const QByteArray original("previous-batch-content");
    QVERIFY(writeFile(output, original));

    BatchImageOptions options;
    options.operations = {QStringLiteral("convert")};
    options.outputFormat = QByteArray("not-a-format");
    options.overwrite = true;
    QString error;
    QVERIFY(!processBatchImageFile(input, output, options, &error));
    QVERIFY(!error.isEmpty());

    QFile file(output);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), original);
}

void TestBatchProcessor::psdToPdf()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = dir.filePath(QStringLiteral("in.psd"));
    QVERIFY(writeFile(input, minimalRgbPsd()));

    BatchImageOptions options;
    options.operations = {QStringLiteral("convert")};
    options.outputFormat = QByteArray("pdf");
    const QString output = dir.filePath(QStringLiteral("out"));
    QString error;
    QVERIFY2(processBatchImageFile(input, output, options, &error), qPrintable(error));

    QFile file(output + QStringLiteral(".pdf"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.read(5), QByteArray("%PDF-"));
}

void TestBatchProcessor::psdToSvg()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = dir.filePath(QStringLiteral("in.psd"));
    QVERIFY(writeFile(input, minimalRgbPsd()));

    BatchImageOptions options;
    options.operations = {QStringLiteral("convert")};
    options.outputFormat = QByteArray("svg");
    const QString output = dir.filePath(QStringLiteral("out"));
    QString error;
    QVERIFY2(processBatchImageFile(input, output, options, &error), qPrintable(error));

    QFile file(output + QStringLiteral(".svg"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString svg = QString::fromUtf8(file.readAll());
    QVERIFY(svg.contains(QStringLiteral("<svg")));
    QVERIFY(svg.contains(QStringLiteral("<image")));
}

void TestBatchProcessor::invalidInputFails()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = dir.filePath(QStringLiteral("bad.psd"));
    QVERIFY(writeFile(input, QByteArray("8BPS") + QByteArray(3, '\0')));
    BatchImageOptions options;
    options.outputFormat = QByteArray("pdf");
    QString error;
    QVERIFY(!processBatchImageFile(input, dir.filePath(QStringLiteral("out")), options, &error));
    QVERIFY(!error.isEmpty());
}

void TestBatchProcessor::overwriteRule()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = dir.filePath(QStringLiteral("in.png"));
    QImage source(4, 4, QImage::Format_ARGB32);
    source.fill(Qt::red);
    QVERIFY(source.save(input));
    const QString output = dir.filePath(QStringLiteral("out.png"));
    QVERIFY(writeFile(output, QByteArray("existing")));

    BatchImageOptions options;
    options.outputFormat = QByteArray("png");
    options.overwrite = false;
    QVERIFY(!processBatchImageFile(input, output, options));
    options.overwrite = true;
    QVERIFY(processBatchImageFile(input, output, options));
}

void TestBatchProcessor::cancellationIsCheckedBetweenOperations()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = dir.filePath(QStringLiteral("in.png"));
    const QString output = dir.filePath(QStringLiteral("out.png"));
    QImage image(16, 16, QImage::Format_ARGB32);
    image.fill(Qt::blue);
    QVERIFY(image.save(input, "PNG"));

    BatchImageOptions options;
    options.operations = {QStringLiteral("rotate90"), QStringLiteral("rotate180"),
                          QStringLiteral("flip-horizontal")};
    options.outputFormat = QByteArray("png");
    int checks = 0;
    options.isCancelled = [&checks]() { return checks++ == 4; };
    QString error;
    QVERIFY(!processBatchImageFile(input, output, options, &error));
    QCOMPARE(error, QStringLiteral("Cancelled."));
    QVERIFY(!QFileInfo::exists(output));
}

QTEST_GUILESS_MAIN(TestBatchProcessor)
#include "test_batch.moc"
