// Offline OCR glyph template generator for CreatorCanvas.
//
// Renders every printable ASCII character with several common UI fonts and
// writes resources/ocr/glyphs.bin, which cc::OfflineOcr loads as the Qt
// resource :/ocr/glyphs.bin. The app never needs these fonts at runtime:
// only the generated binary is embedded.
//
// Regenerate with:  scripts/generate_ocr_templates.sh
//
// File format (little-endian):
//   "CCOG" | u8 version=2 | u8 gridW | u8 gridH | u8 firstChar | u8 charCount
//   u8 fontCount | per font: u8 nameLen, name bytes, u8 sizeCount,
//   per rendered size: charCount * (u8 aspect*50 clamped to 255,
//   gridW*gridH/2 packed 4-bit bytes)

#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QStringList>

#include "services/OcrGlyphGrid.h"

namespace {

void appendLE16(QByteArray& out, quint16 v)
{
    out.append(static_cast<char>(v & 0xFF));
    out.append(static_cast<char>((v >> 8) & 0xFF));
}

QRect inkBoundingBox(const QImage& gray)
{
    int x0 = gray.width(), x1 = -1, y0 = gray.height(), y1 = -1;
    const uchar* bits = gray.constBits();
    const int stride = gray.bytesPerLine(); // scanlines are 4-byte aligned
    for (int y = 0; y < gray.height(); ++y) {
        for (int x = 0; x < gray.width(); ++x) {
            if (bits[y * stride + x] < 250) {
                x0 = qMin(x0, x);
                x1 = qMax(x1, x);
                y0 = qMin(y0, y);
                y1 = qMax(y1, y);
            }
        }
    }
    if (x1 < 0)
        return {};
    return QRect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
}

} // namespace

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    const QString outPath = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                     : QStringLiteral("resources/ocr/glyphs.bin");

    const QStringList preferredFonts = {
        QStringLiteral("DejaVu Sans"),
        QStringLiteral("DejaVu Sans Mono"),
        QStringLiteral("Liberation Sans"),
        QStringLiteral("Liberation Mono"),
    };
    QStringList fonts;
    for (const QString& family : preferredFonts) {
        if (QFontDatabase::hasFamily(family))
            fonts.append(family);
    }
    if (fonts.isEmpty()) {
        qWarning("ocr_templategen: no known UI fonts installed; nothing generated.");
        return 1;
    }

    constexpr int kFirstChar = 33;  // '!'
    constexpr int kLastChar = 126;  // '~'
    constexpr int kCharCount = kLastChar - kFirstChar + 1;
    constexpr int kGridW = cc::ocrgrid::kDefaultGridWidth;
    constexpr int kGridH = cc::ocrgrid::kDefaultGridHeight;
    constexpr int kPackedSize = kGridW * kGridH / 2;
    constexpr int kRenderSize = 96;
    // Templates are rendered at several pixel sizes so that input glyphs at
    // common UI sizes match a template rendered at a similar scale (narrow
    // glyphs such as l/|/i are otherwise width-quantized into 1-2 px).
    const QList<int> kPixelSizes = {16, 24, 48};

    QByteArray out;
    out.append("CCOG", 4);
    out.append(static_cast<char>(2));            // version
    out.append(static_cast<char>(kGridW));
    out.append(static_cast<char>(kGridH));
    out.append(static_cast<char>(kFirstChar));
    out.append(static_cast<char>(kCharCount));
    out.append(static_cast<char>(fonts.size()));

    for (const QString& family : fonts) {
        const QByteArray name = family.toUtf8();
        out.append(static_cast<char>(name.size()));
        out.append(name);
        out.append(static_cast<char>(kPixelSizes.size()));
        for (const int pixelSize : kPixelSizes) {
            QFont font(family);
            font.setPixelSize(pixelSize);
            font.setKerning(false);
            const int lineHeight = QFontMetrics(font).height();
            for (int c = kFirstChar; c <= kLastChar; ++c) {
                QImage canvas(kRenderSize, kRenderSize, QImage::Format_Grayscale8);
                canvas.fill(255);
                QPainter painter(&canvas);
                painter.setFont(font);
                painter.setPen(Qt::black);
                painter.drawText(8, kRenderSize - 16, QString(QChar(c)));
                painter.end();
                const QRect box = inkBoundingBox(canvas);
                if (box.isEmpty()) {
                    qWarning("ocr_templategen: empty glyph for U+%04X in %s",
                             c, qPrintable(family));
                    return 1;
                }
                QByteArray packed;
                float aspect = 0.0F;
                cc::ocrgrid::normalizeGlyphToGrid(canvas, box, kGridW, kGridH, packed, aspect);
                int aspectByte = static_cast<int>(aspect * 50.0F + 0.5F);
                aspectByte = qBound(0, aspectByte, 255);
                out.append(static_cast<char>(aspectByte));
                out.append(packed);
                if (packed.size() != kPackedSize) {
                    qWarning("ocr_templategen: bad packed size for U+%04X", c);
                    return 1;
                }
            }
        }
    }

    QFile file(outPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        qWarning("ocr_templategen: cannot open %s for writing", qPrintable(outPath));
        return 1;
    }
    file.write(out);
    file.close();
    qInfo("ocr_templategen: wrote %s (%lld bytes, %lld fonts, %d glyphs each)",
          qPrintable(outPath), static_cast<long long>(out.size()),
          static_cast<long long>(fonts.size()), kCharCount);
    return 0;
}
