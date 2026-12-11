#include "maskeditcanvas.h"
#include <QPainter>
#include <QMouseEvent>
#include <QResizeEvent>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace cc {

MaskEditCanvas::MaskEditCanvas(QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_StaticContents, true);
    setMouseTracking(true);
    setFocusPolicy(Qt::ClickFocus);
}

void MaskEditCanvas::setImage(const QImage& original, const QImage& currentMasked, const QColor& bgColor)
{
    m_originalImage = original.convertToFormat(QImage::Format_RGBA8888);
    m_editBuffer = currentMasked.isNull()
        ? m_originalImage.copy()
        : currentMasked.convertToFormat(QImage::Format_RGBA8888);
    m_bgColor = bgColor;
    m_undoBuffer = QImage();
    m_hasUndo = false;
    m_painting = false;
    m_cursorPos = QPoint(-1, -1);
    m_compositeCacheKey = 0;
    m_compositeCache = QImage();
    update();
}

void MaskEditCanvas::setBackgroundColor(const QColor& bgColor)
{
    if (m_bgColor == bgColor)
        return;
    m_bgColor = bgColor;
    update(); // invalidação da cache por m_compositeCacheBg != m_bgColor
}

void MaskEditCanvas::setMode(Mode mode)
{
    m_mode = mode;
    update();
}

void MaskEditCanvas::setBrushRadius(int radius)
{
    m_brushRadius = std::clamp(radius, 1, 200);
    update();
}

QImage MaskEditCanvas::getEditedImage() const
{
    return m_editBuffer.isNull() ? QImage() : m_editBuffer.copy();
}

QImage MaskEditCanvas::getEditedMask() const
{
    if (m_editBuffer.isNull())
        return {};
    // O buffer é RGBA8888: o alfa É a cobertura da máscara (0 = fundo
    // removido, 255 = sujeito). Extrair o canal devolve uma Alpha8 pronta
    // para Document::setPixelSelection().
    return m_editBuffer.convertToFormat(QImage::Format_Alpha8);
}

void MaskEditCanvas::undo()
{
    if (!m_hasUndo || m_undoBuffer.isNull())
        return;
    m_editBuffer = m_undoBuffer.copy();
    m_hasUndo = false;
    m_compositeCacheKey = 0;
    m_compositeCache = QImage();
    update();
    emit editingDone();
}

void MaskEditCanvas::clearEdits()
{
    if (m_originalImage.isNull())
        return;
    m_editBuffer = m_originalImage.copy();
    m_undoBuffer = QImage();
    m_hasUndo = false;
    m_painting = false;
    m_cursorPos = QPoint(-1, -1);
    m_compositeCacheKey = 0;
    m_compositeCache = QImage();
    update();
    emit editingDone();
}

bool MaskEditCanvas::hasEdits() const
{
    return !m_editBuffer.isNull() && m_editBuffer != m_originalImage;
}

float MaskEditCanvas::scaleFactor() const
{
    if (m_editBuffer.isNull() || width() == 0 || height() == 0)
        return 1.0f;
    const float scaleW = static_cast<float>(width()) / static_cast<float>(m_editBuffer.width());
    const float scaleH = static_cast<float>(height()) / static_cast<float>(m_editBuffer.height());
    return std::min(scaleW, scaleH);
}

QRect MaskEditCanvas::getPixmapRect() const
{
    if (m_editBuffer.isNull())
        return rect();
    const float scale = scaleFactor();
    const int pw = static_cast<int>(m_editBuffer.width() * scale);
    const int ph = static_cast<int>(m_editBuffer.height() * scale);
    const int ox = (width() - pw) / 2;
    const int oy = (height() - ph) / 2;
    return QRect(ox, oy, pw, ph);
}

QPoint MaskEditCanvas::widgetToImage(const QPoint& wgt) const
{
    const QRect pr = getPixmapRect();
    if (!pr.contains(wgt))
        return QPoint(-1, -1);
    const float scale = scaleFactor();
    int imgX = static_cast<int>((wgt.x() - pr.x()) / scale);
    int imgY = static_cast<int>((wgt.y() - pr.y()) / scale);
    imgX = std::clamp(imgX, 0, m_editBuffer.width() - 1);
    imgY = std::clamp(imgY, 0, m_editBuffer.height() - 1);
    return QPoint(imgX, imgY);
}

void MaskEditCanvas::applyBrush(const QPoint& imgPos)
{
    if (m_editBuffer.isNull() || m_originalImage.isNull())
        return;
    const int r = m_brushRadius;
    const int w = m_editBuffer.width();
    const int h = m_editBuffer.height();

    // scanLine em vez de QImage::pixel/setPixel (muito mais lento); operar
    // linha a linha no círculo, por spans horizontais em vez de ponto a ponto.
    const int rSq = r * r;
    const int y0 = std::max(0, imgPos.y() - r);
    const int y1 = std::min(h - 1, imgPos.y() + r);
    for (int py = y0; py <= y1; ++py) {
        const int dy = py - imgPos.y();
        const int dxMax = static_cast<int>(std::sqrt(static_cast<double>(rSq - dy * dy)));
        const int px0 = std::max(0, imgPos.x() - dxMax);
        const int px1 = std::min(w - 1, imgPos.x() + dxMax);
        if (px0 > px1)
            continue;
        uchar* dstRow = m_editBuffer.scanLine(py);
        if (m_mode == Restore) {
            const uchar* srcRow = m_originalImage.constScanLine(py);
            const int bytes = (px1 - px0 + 1) * 4; // RGBA8888
            std::memcpy(dstRow + px0 * 4, srcRow + px0 * 4, static_cast<std::size_t>(bytes));
        } else {
            for (int px = px0; px <= px1; ++px)
                dstRow[px * 4 + 3] = 0; // Erase: só limpa o alfa, mantém RGB
        }
    }
    // QImage::cacheKey NÃO é bumpado por escrita direta em scanLine; invalidar
    // a cache de composição explicitamente.
    m_compositeCacheKey = 0;
    m_compositeCache = QImage();
}

QImage MaskEditCanvas::renderWithBackground(const QImage& img, const QColor& bgColor)
{
    if (img.isNull())
        return QImage();
    // Format_RGBA8888: scanlines em RGBA por byte, sem QImage::pixel/setPixel
    // (que são drasticamente mais lentos por píxel).
    const QImage src = img.format() == QImage::Format_RGBA8888
                           ? img
                           : img.convertToFormat(QImage::Format_RGBA8888);
    QImage result(src.size(), QImage::Format_RGBA8888);

    const int w = src.width();
    const int h = src.height();

    if (!bgColor.isValid()) {
        // checkerboard 10x10 por spans horizontais
        const QRgb light = qRgba(0xDD, 0xDD, 0xDD, 0xFF);
        const QRgb dark = qRgba(0xBB, 0xBB, 0xBB, 0xFF);
        for (int y = 0; y < h; ++y) {
            uchar* dstRow = result.scanLine(y);
            const int rowSel = (y / 10) % 2;
            int x = 0;
            while (x < w) {
                const bool lightCell = ((x / 10) + rowSel) % 2 == 0;
                const int runEnd = std::min(w, (x / 10 + 1) * 10);
                const QRgb v = lightCell ? light : dark;
                for (; x < runEnd; ++x) {
                    uchar* px = dstRow + x * 4;
                    px[0] = static_cast<uchar>(qRed(v));
                    px[1] = static_cast<uchar>(qGreen(v));
                    px[2] = static_cast<uchar>(qBlue(v));
                    px[3] = 0xFF;
                }
            }
        }
    } else {
        result.fill(bgColor);
        if (result.format() != QImage::Format_RGBA8888)
            result = result.convertToFormat(QImage::Format_RGBA8888);
    }

    for (int y = 0; y < h; ++y) {
        const uchar* srcRow = src.constScanLine(y);
        uchar* dstRow = result.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const int si = x * 4;
            const int alpha = srcRow[si + 3];
            if (alpha == 255) {
                dstRow[si + 0] = srcRow[si + 0];
                dstRow[si + 1] = srcRow[si + 1];
                dstRow[si + 2] = srcRow[si + 2];
                dstRow[si + 3] = 255;
            } else if (alpha > 0) {
                const float a = alpha / 255.0f;
                const float inv = 1.0f - a;
                dstRow[si + 0] = static_cast<uchar>(srcRow[si + 0] * a + dstRow[si + 0] * inv);
                dstRow[si + 1] = static_cast<uchar>(srcRow[si + 1] * a + dstRow[si + 1] * inv);
                dstRow[si + 2] = static_cast<uchar>(srcRow[si + 2] * a + dstRow[si + 2] * inv);
                dstRow[si + 3] = 255;
            }
        }
    }
    return result;
}

void MaskEditCanvas::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(rect(), QColor(25, 27, 30));

    if (m_editBuffer.isNull()) {
        painter.setPen(QColor(180, 180, 180));
        painter.drawText(rect(), Qt::AlignCenter, QStringLiteral("Nenhuma imagem carregada"));
        return;
    }

    const QRect pr = getPixmapRect();
    const quint64 key = m_editBuffer.cacheKey();
    if (m_compositeCache.isNull()
        || m_compositeCacheKey != key
        || m_compositeCacheBg != m_bgColor) {
        m_compositeCache = renderWithBackground(m_editBuffer, m_bgColor);
        m_compositeCacheKey = key;
        m_compositeCacheBg = m_bgColor;
    }
    painter.drawImage(pr, m_compositeCache);

    // Borda ao redor da imagem
    painter.setPen(QColor(70, 75, 85));
    painter.drawRect(pr);

    // Circulo do pincel no cursor
    if (m_cursorPos.x() >= 0 && m_cursorPos.y() >= 0 && pr.contains(m_cursorPos)) {
        const float scale = scaleFactor();
        const float screenR = m_brushRadius * scale;
        QPen brushPen(m_mode == Restore ? QColor(80, 220, 120) : QColor(255, 90, 90), 1.5, Qt::DashLine);
        brushPen.setCosmetic(true);
        painter.setPen(brushPen);
        painter.setBrush(m_mode == Restore ? QColor(80, 220, 120, 30) : QColor(255, 90, 90, 30));
        painter.drawEllipse(QPointF(m_cursorPos), screenR, screenR);
    }
}

void MaskEditCanvas::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_undoBuffer = m_editBuffer.copy();
        m_hasUndo = true;
        m_painting = true;
        const QPoint imgPos = widgetToImage(event->pos());
        if (imgPos.x() >= 0 && imgPos.y() >= 0) {
            applyBrush(imgPos);
            m_lastPoint = imgPos;
            update();
        }
    }
}

void MaskEditCanvas::applyBrushLine(const QPoint& from, const QPoint& to)
{
    // Interpola carimbos entre eventos do rato: sem isto, movimentos rápidos
    // deixavam pontos desligados em vez de um traço contínuo.
    const double dist = std::hypot(double(to.x() - from.x()), double(to.y() - from.y()));
    const int step = std::max(1, m_brushRadius / 2);
    const int steps = std::max(1, static_cast<int>(std::ceil(dist / step)));
    for (int i = 1; i <= steps; ++i) {
        const double t = static_cast<double>(i) / steps;
        const QPoint p(qRound(from.x() + (to.x() - from.x()) * t),
                       qRound(from.y() + (to.y() - from.y()) * t));
        applyBrush(p);
    }
}

void MaskEditCanvas::mouseMoveEvent(QMouseEvent* event)
{
    const QPoint oldCursor = m_cursorPos;
    m_cursorPos = event->pos();
    bool needRepaint = m_cursorPos != oldCursor; // só o anel do pincel mudou
    if (m_painting && (event->buttons() & Qt::LeftButton)) {
        const QPoint imgPos = widgetToImage(event->pos());
        if (imgPos.x() >= 0 && imgPos.y() >= 0) {
            const bool lastValid = !m_editBuffer.isNull()
                && m_lastPoint.x() >= 0 && m_lastPoint.y() >= 0
                && m_lastPoint.x() < m_editBuffer.width()
                && m_lastPoint.y() < m_editBuffer.height();
            if (lastValid && m_lastPoint != imgPos)
                applyBrushLine(m_lastPoint, imgPos);
            else
                applyBrush(imgPos);
            m_lastPoint = imgPos;
            needRepaint = true;
        }
    }
    if (needRepaint)
        update();
}

void MaskEditCanvas::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && m_painting) {
        m_painting = false;
        emit editingDone();
        update();
    }
}

void MaskEditCanvas::leaveEvent(QEvent*)
{
    m_cursorPos = QPoint(-1, -1);
    update();
}

} // namespace cc
