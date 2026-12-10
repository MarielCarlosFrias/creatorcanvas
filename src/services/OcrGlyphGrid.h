#pragma once

#include <QByteArray>
#include <QImage>
#include <QPainter>
#include <QRect>

namespace cc::ocrgrid {

/// Fixed normalization grid for glyph template matching. 4 bits per pixel
/// keeps the embedded template set small while preserving antialiasing.
constexpr int kDefaultGridWidth = 24;
constexpr int kDefaultGridHeight = 24;

/// Packs the ink bounding box of a grayscale image into a 4-bit-per-pixel
/// grid (high nibble first), preserving aspect ratio with a 1 px margin.
/// White (255) is background. Shared by the runtime engine and the offline
/// template generator so both produce bit-identical layouts.
inline void normalizeGlyphToGrid(const QImage& gray, const QRect& inkBox,
                                 int gridW, int gridH,
                                 QByteArray& packed, float& aspect)
{
    packed.clear();
    aspect = 0.0F;
    const QRect box = inkBox.intersected(QRect(0, 0, gray.width(), gray.height()));
    QImage canvas(gridW, gridH, QImage::Format_Grayscale8);
    canvas.fill(255);
    if (!box.isEmpty() && box.width() > 0 && box.height() > 0) {
        const QImage crop = gray.copy(box).convertToFormat(QImage::Format_Grayscale8);
        const int margin = 1;
        const int availW = gridW - 2 * margin;
        const int availH = gridH - 2 * margin;
        // Scale so the LONG side of the ink box fills the grid.
        const double scale = static_cast<double>(qMin(availW, availH))
                             / qMax(box.width(), box.height());
        int nw = qMax(1, static_cast<int>(box.width() * scale + 0.5));
        int nh = qMax(1, static_cast<int>(box.height() * scale + 0.5));
        // Very narrow or very flat glyphs (l, |, i, _, -) would quantize to
        // 1-2 px on the short axis and lose their profile; stretch the short
        // axis to a fixed 4 px so the vertical/horizontal detail survives.
        if (box.width() * 4 < box.height())
            nw = qMin(4, availW);
        else if (box.height() * 4 < box.width())
            nh = qMin(4, availH);
        const QImage scaled = crop.scaled(nw, nh, Qt::IgnoreAspectRatio,
                                          Qt::SmoothTransformation)
                                  .convertToFormat(QImage::Format_Grayscale8);
        QPainter painter(&canvas);
        painter.drawImage((gridW - nw) / 2, (gridH - nh) / 2, scaled);
        painter.end();
        aspect = static_cast<float>(box.width()) / static_cast<float>(box.height());
    }
    packed.resize(gridW * gridH / 2);
    packed.fill('\0');
    const uchar* bits = canvas.constBits();
    const int stride = canvas.bytesPerLine(); // scanlines are 4-byte aligned
    for (int y = 0; y < gridH; ++y) {
        for (int x = 0; x < gridW; ++x) {
            const int i = y * gridW + x;
            const int nibble = bits[y * stride + x] >> 4;
            if ((i & 1) == 0)
                packed[i / 2] = static_cast<char>(nibble << 4);
            else
                packed[i / 2] = static_cast<char>((packed[i / 2] & 0xF0) | nibble);
        }
    }
}

/// L1 distance between two packed 4-bit grids. Maximum is 15 * pixelCount.
inline int l1Distance(const QByteArray& a, const QByteArray& b)
{
    const int n = qMin(a.size(), b.size());
    int distance = 0;
    for (int i = 0; i < n; ++i) {
        const char ca = a[i];
        const char cb = b[i];
        distance += qAbs((ca >> 4) - (cb >> 4));
        distance += qAbs((ca & 0x0F) - (cb & 0x0F));
    }
    return distance;
}

} // namespace cc::ocrgrid
