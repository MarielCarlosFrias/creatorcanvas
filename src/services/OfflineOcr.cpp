#include "OfflineOcr.h"

#include "OcrGlyphGrid.h"

#include <algorithm>
#include <limits>

#include <QFile>
#include <QPainter>
#include <QVector>

// Força o linker a puxar o objeto de recurso ocr.qrc da biblioteca estática
// (sem isso o membro do archive não é linkado e :/ocr/glyphs.bin não registra).
extern int qInitResources_ocr();

namespace cc {
namespace {

const int kOcrResourceInit = (qInitResources_ocr(), 0);

using ocrgrid::kDefaultGridHeight;
using ocrgrid::kDefaultGridWidth;

OCRResult failure(OCRStatus status, const QString& error)
{
    OCRResult result;
    result.status = status;
    result.error = error;
    return result;
}

struct TemplateFont {
    QString name;
    QVector<float> aspects;     // one per character
    QVector<QByteArray> pixels; // packed 4-bit grids, one per character
};

struct GlyphTemplates {
    int gridW = 0;
    int gridH = 0;
    int firstChar = 0;
    int charCount = 0;
    QVector<TemplateFont> fonts;
};

/// Parses the embedded template resource produced by
/// scripts/generate_ocr_templates.sh (version 2):
///   magic "CCOG" | u8 version=2 | u8 gridW | u8 gridH | u8 firstChar
///   u8 charCount | u8 fontCount | per font: u8 nameLen, name, u8 sizeCount,
///   per rendered size: charCount * (u8 aspect*50 clamped, gridW*gridH/2
///   packed bytes)
bool loadTemplates(GlyphTemplates& out)
{
    QFile file(QStringLiteral(":/ocr/glyphs.bin"));
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray data = file.readAll();
    if (data.size() < 10 || data.mid(0, 4) != QByteArrayLiteral("CCOG"))
        return false;
    const uchar* p = reinterpret_cast<const uchar*>(data.constData());
    const int version = p[4];
    if (version != 2)
        return false;
    out.gridW = p[5];
    out.gridH = p[6];
    out.firstChar = p[7];
    out.charCount = p[8];
    const int fontCount = p[9];
    if (out.gridW < 8 || out.gridH < 8 || out.charCount < 1 || fontCount < 1)
        return false;
    const int packedSize = out.gridW * out.gridH / 2;
    int offset = 10;
    out.fonts.clear();
    for (int f = 0; f < fontCount; ++f) {
        if (offset + 2 > data.size())
            return false;
        const int nameLen = static_cast<uchar>(data[offset++]);
        if (offset + nameLen + 1 > data.size())
            return false;
        const QString family = QString::fromUtf8(data.mid(offset, nameLen));
        offset += nameLen;
        const int sizeCount = static_cast<uchar>(data[offset++]);
        for (int s = 0; s < sizeCount; ++s) {
            if (offset + out.charCount * (1 + packedSize) > data.size())
                return false;
            TemplateFont font;
            font.name = family + QStringLiteral("@%1").arg(s);
            font.aspects.reserve(out.charCount);
            font.pixels.reserve(out.charCount);
            for (int c = 0; c < out.charCount; ++c) {
                const float aspect = static_cast<uchar>(data[offset++]) / 50.0F;
                font.aspects.append(aspect);
                font.pixels.append(data.mid(offset, packedSize));
                offset += packedSize;
            }
            out.fonts.append(font);
        }
    }
    return offset == data.size();
}

QImage toGrayscale(const QImage& image)
{
    QImage gray(image.size(), QImage::Format_Grayscale8);
    gray.fill(Qt::white);
    QPainter painter(&gray);
    painter.drawImage(0, 0, image);
    painter.end();
    return gray;
}

double meanBrightness(const QImage& gray)
{
    if (gray.isNull() || gray.width() * gray.height() == 0)
        return 255.0;
    const uchar* bits = gray.constBits();
    const int stride = gray.bytesPerLine();
    double sum = 0.0;
    qsizetype n = 0;
    for (int y = 0; y < gray.height(); ++y) {
        for (int x = 0; x < gray.width(); ++x) {
            sum += bits[y * stride + x];
            ++n;
        }
    }
    return n > 0 ? sum / n : 255.0;
}

/// Otsu threshold over the 256-bin histogram. Returns 0 when the image is
/// uniform (no ink).
int otsuThreshold(const QImage& gray)
{
    int histogram[256] = {0};
    const uchar* bits = gray.constBits();
    const int stride = gray.bytesPerLine();
    qsizetype n = 0;
    for (int y = 0; y < gray.height(); ++y) {
        for (int x = 0; x < gray.width(); ++x) {
            ++histogram[bits[y * stride + x]];
            ++n;
        }
    }
    double sum = 0.0;
    for (int i = 0; i < 256; ++i)
        sum += i * histogram[i];
    double sumB = 0.0;
    int wB = 0;
    double best = -1.0;
    int bestT = 0;
    for (int t = 0; t < 256; ++t) {
        wB += histogram[t];
        if (wB == 0)
            continue;
        const int wF = static_cast<int>(n) - wB;
        if (wF == 0)
            break;
        sumB += t * histogram[t];
        const double mB = sumB / wB;
        const double mF = (sum - sumB) / wF;
        const double between = wB * static_cast<double>(wF) * (mB - mF) * (mB - mF);
        if (between > best) {
            best = between;
            bestT = t;
        }
    }
    return bestT;
}

struct Band {
    int y0 = 0;
    int y1 = 0; // exclusive
};

struct Segment {
    int x0 = 0;
    int x1 = 0; // exclusive
    int gapBefore = 0;
};

} // namespace

bool OfflineOcr::templatesAvailable()
{
    GlyphTemplates templates;
    return loadTemplates(templates);
}

OCRResult OfflineOcr::recognize(const QImage& image)
{
    if (image.isNull() || image.width() < 1 || image.height() < 1)
        return failure(OCRStatus::Failed, QStringLiteral("Input image is null or empty."));

    GlyphTemplates templates;
    if (!loadTemplates(templates))
        return failure(OCRStatus::Failed,
                       QStringLiteral("Embedded OCR glyph templates are missing or invalid."));

    QImage gray = toGrayscale(image);
    if (meanBrightness(gray) < 128.0) {
        // Light text on a dark background: normalize to dark ink on white.
        uchar* bits = gray.bits();
        const int stride = gray.bytesPerLine();
        for (int y = 0; y < gray.height(); ++y)
            for (int x = 0; x < gray.width(); ++x)
                bits[y * stride + x] = static_cast<uchar>(255 - bits[y * stride + x]);
    }

    const int threshold = otsuThreshold(gray);
    if (threshold < 1)
        return failure(OCRStatus::Failed, QStringLiteral("No text contrast found in image."));

    const int w = gray.width();
    const int h = gray.height();
    const int stride = gray.bytesPerLine(); // scanlines are 4-byte aligned
    const uchar* bits = gray.constBits();
    auto inkAt = [&](int x, int y) { return bits[y * stride + x] < threshold; };

    QVector<int> rowInk(h, 0);
    for (int y = 0; y < h; ++y) {
        int count = 0;
        for (int x = 0; x < w; ++x)
            if (inkAt(x, y))
                ++count;
        rowInk[y] = count;
    }

    // Group rows with ink into line bands, bridging single empty rows.
    QVector<Band> bands;
    int bandStart = -1;
    int emptyRun = 0;
    for (int y = 0; y <= h; ++y) {
        const bool hasInk = y < h && rowInk[y] > 0;
        if (hasInk) {
            if (bandStart < 0)
                bandStart = y;
            emptyRun = 0;
        } else if (bandStart >= 0) {
            ++emptyRun;
            if (y == h || emptyRun > 1) {
                const int y1 = y - emptyRun + (y == h ? 1 : 0);
                const int bandH = y1 - bandStart;
                int area = 0;
                for (int yy = bandStart; yy < y1; ++yy)
                    area += rowInk[yy];
                if (bandH >= 3 && area >= 16)
                    bands.append({bandStart, y1});
                bandStart = -1;
                emptyRun = 0;
            }
        }
    }

    if (bands.isEmpty())
        return failure(OCRStatus::Failed, QStringLiteral("No text lines found in image."));

    const int maxL1 = 15 * templates.gridW * templates.gridH;
    QStringList lines;
    double confidenceSum = 0.0;
    int confidenceCount = 0;

    for (const Band& band : bands) {
        const int bandH = band.y1 - band.y0;
        QVector<int> colInk(w, 0);
        for (int y = band.y0; y < band.y1; ++y)
            for (int x = 0; x < w; ++x)
                if (inkAt(x, y))
                    ++colInk[x];

        // Column runs with ink become glyph segments; the empty gap before
        // each segment is recorded for space detection.
        QVector<Segment> segments;
        int segStart = -1;
        int gap = 0;
        for (int x = 0; x <= w; ++x) {
            const bool hasInk = x < w && colInk[x] > 0;
            if (hasInk) {
                if (segStart < 0 || gap > 0) {
                    // New glyph: the empty run since the previous glyph is
                    // recorded as gapBefore for space detection.
                    segments.append({x, x + 1, gap});
                    segStart = x;
                } else {
                    segments.last().x1 = x + 1;
                }
                gap = 0;
            } else if (segStart >= 0) {
                ++gap;
            }
        }

        // Space detection: inter-glyph gaps are bimodal (letter gap vs word
        // space). Twice the median gap separates them, with a floor relative
        // to the line height for lines without any wide gap.
        QVector<int> gaps;
        for (const Segment& s : segments)
            if (s.gapBefore > 0)
                gaps.append(s.gapBefore);
        std::sort(gaps.begin(), gaps.end());
        const int spaceGap = gaps.isEmpty()
            ? std::numeric_limits<int>::max()
            : qMax(qMax(2, static_cast<int>(0.25 * bandH + 0.5)),
                   gaps[gaps.size() / 2] * 2 + 1);
        if (qEnvironmentVariableIsSet("CC_OCR_DEBUG"))
            qWarning("OCR band y=%d..%d h=%d segments=%lld spaceGap=%d threshold=%d",
                     band.y0, band.y1, bandH, static_cast<long long>(segments.size()),
                     spaceGap, threshold);
        QString line;
        for (const Segment& segment : segments) {
            // Ink bounding box inside the segment.
            int bx0 = segment.x1, bx1 = segment.x0, by0 = band.y1, by1 = band.y0;
            for (int y = band.y0; y < band.y1; ++y) {
                for (int x = segment.x0; x < segment.x1; ++x) {
                    if (inkAt(x, y)) {
                        bx0 = qMin(bx0, x);
                        bx1 = qMax(bx1, x + 1);
                        by0 = qMin(by0, y);
                        by1 = qMax(by1, y + 1);
                    }
                }
            }
            const int bw = bx1 - bx0;
            const int bh = by1 - by0;
            if (bw < 1 || bh < 1 || bw * bh < 4)
                continue; // noise speck

            if (!line.isEmpty() && segment.gapBefore >= spaceGap)
                line += QLatin1Char(' ');

            QByteArray packed;
            float aspect = 0.0F;
            ocrgrid::normalizeGlyphToGrid(gray, QRect(bx0, by0, bw, bh),
                                          templates.gridW, templates.gridH,
                                          packed, aspect);

            int bestScore = std::numeric_limits<int>::max();
            int bestL1 = maxL1;
            QChar bestChar = QLatin1Char('?');
            for (const TemplateFont& font : templates.fonts) {
                for (int c = 0; c < templates.charCount; ++c) {
                    const int l1 = ocrgrid::l1Distance(packed, font.pixels[c]);
                    const float aspectPenalty = qAbs(aspect - font.aspects[c]) * 1200.0F;
                    const int score = l1 + static_cast<int>(aspectPenalty);
                    if (score < bestScore) {
                        bestScore = score;
                        bestL1 = l1;
                        bestChar = QChar(templates.firstChar + c);
                    }
                }
            }
            const double glyphConfidence = 1.0 - static_cast<double>(bestL1) / maxL1;
            if (qEnvironmentVariableIsSet("CC_OCR_DEBUG"))
                qWarning("  seg x=%d..%d box=%dx%d -> '%c' conf=%.2f l1=%d aspect=%.2f",
                         segment.x0, segment.x1, bw, bh, bestChar.toLatin1(),
                         glyphConfidence, bestL1, aspect);
            line += (glyphConfidence >= 0.55) ? bestChar : QLatin1Char('?');
            confidenceSum += glyphConfidence;
            ++confidenceCount;
        }

        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty())
            lines.append(trimmed);
    }

    if (lines.isEmpty() || confidenceCount == 0)
        return failure(OCRStatus::Failed, QStringLiteral("No recognizable glyphs found in image."));

    OCRResult result;
    result.status = OCRStatus::Ok;
    result.text = lines.join(QLatin1Char('\n'));
    result.confidence = confidenceSum / confidenceCount;
    return result;
}

} // namespace cc
