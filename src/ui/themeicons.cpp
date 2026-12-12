#include "themeicons.h"
#include "designtokens.h"

#include <atomic>
#include <QPainter>
#include <QMutex>
#include <QMutexLocker>
#include <QHash>

#include <QPainterPath>
#include <QFont>
#include <QLinearGradient>

namespace cc {

namespace {

inline QColor resolveIconColor(const QColor& color)
{
    return color.isValid() ? color : ThemeIcons::defaultIconColor();
}

QPixmap renderPixmap(int size, const std::function<void(QPainter&, int)>& drawFn)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    {
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        drawFn(p, size);
    }
    return pixmap;
}

QIcon makeMultiSizeIcon(const std::function<void(QPainter&, int)>& drawFn)
{
    // 16/32 cobrem todos os tamanhos usados na UI (barras 18-24 px, linhas
    // do painel 22 px, rebidos 12-18 px): o terceiro pixmap a 48 px nunca
    // era usado e custava 1/3 da memoria e do tempo de geracao de cada icone.
    QIcon icon;
    icon.addPixmap(renderPixmap(16, drawFn));
    icon.addPixmap(renderPixmap(32, drawFn));
    return icon;
}

} // namespace
// Memoizacao: cada icone vetorial era re-renderizado (3 pixmaps via QPainter)
// em TODA chamada -- paineis de camadas, barras e start screen chamam estas
// funcoes dezenas de vezes por refresh. O cache devolve o mesmo QIcon sem
// redesenhar, mantendo a API publica identica.
QIcon cachedIcon(const QString& key, const std::function<void(QPainter&, int)>& drawFn)
{
    static QMutex mutex;
    static QHash<QString, QIcon> cache;
    QMutexLocker locker(&mutex);
    auto it = cache.constFind(key);
    if (it != cache.constEnd())
        return it.value();
    const QIcon icon = makeMultiSizeIcon(drawFn);
    if (cache.size() < 1024)
        cache.insert(key, icon);
    return icon;
}

QIcon cachedIcon(const QString& key, const QColor& color,
                 const std::function<void(QPainter&, int)>& drawFn)
{
    return cachedIcon(key + QLatin1Char('|') + color.name(QColor::HexArgb), drawFn);
}

// Aceita um icone ja construido (casos com tamanhos proprios, ex. appIcon).
QIcon cachedIcon(const QString& key, const QIcon& built)
{
    static QMutex mutex;
    static QHash<QString, QIcon> cache;
    QMutexLocker locker(&mutex);
    auto it = cache.constFind(key);
    if (it != cache.constEnd())
        return it.value();
    if (cache.size() < 1024)
        cache.insert(key, built);
    return built;
}

void ThemeIcons::setDarkMode(bool dark)
{
    Design::setDarkMode(dark);
}

bool ThemeIcons::isDarkMode()
{
    return Design::isDarkMode();
}

QColor ThemeIcons::defaultIconColor()
{
    return isDarkMode() ? Design::TextHi() : Design::LTextHi();
}

QIcon ThemeIcons::toolSelect(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolSelect"), color, [color](QPainter& p, int s) {
        p.setPen(QPen(QColor(20, 20, 20), 1.5));
        p.setBrush(color);

        QPainterPath path;
        const qreal scale = s / 24.0;
        path.moveTo(4 * scale, 3 * scale);
        path.lineTo(4 * scale, 19 * scale);
        path.lineTo(8.5 * scale, 15 * scale);
        path.lineTo(12.5 * scale, 21 * scale);
        path.lineTo(14.5 * scale, 19.5 * scale);
        path.lineTo(10.5 * scale, 13.5 * scale);
        path.lineTo(16 * scale, 13.5 * scale);
        path.closeSubpath();
        p.drawPath(path);
    });
}

QIcon ThemeIcons::toolCrop(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolCrop"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        QPen pen(color, 2.0 * scale, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);

        // Top-left bracket
        p.drawLine(QPointF(4 * scale, 8 * scale), QPointF(16 * scale, 8 * scale));
        p.drawLine(QPointF(8 * scale, 4 * scale), QPointF(8 * scale, 16 * scale));

        // Bottom-right bracket
        p.drawLine(QPointF(8 * scale, 16 * scale), QPointF(20 * scale, 16 * scale));
        p.drawLine(QPointF(16 * scale, 8 * scale), QPointF(16 * scale, 20 * scale));
    });
}

QIcon ThemeIcons::toolScissors(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolScissors"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // Blades
        p.drawLine(QPointF(6 * scale, 16 * scale), QPointF(19 * scale, 5 * scale));
        p.drawLine(QPointF(6 * scale, 8 * scale), QPointF(19 * scale, 19 * scale));

        // Handles (rings)
        p.drawEllipse(QRectF(3 * scale, 15 * scale, 5 * scale, 5 * scale));
        p.drawEllipse(QRectF(3 * scale, 4 * scale, 5 * scale, 5 * scale));
    });
}

QIcon ThemeIcons::toolWand(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolWand"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        // Wand stick
        p.setPen(QPen(color, 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(4 * scale, 20 * scale), QPointF(14 * scale, 10 * scale));

        // Star sparkles
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 215, 0)); // Golden sparkle

        auto drawStar = [&](qreal cx, qreal cy, qreal r) {
            QPainterPath star;
            star.moveTo(cx, cy - r);
            star.quadTo(cx, cy, cx + r, cy);
            star.quadTo(cx, cy, cx, cy + r);
            star.quadTo(cx, cy, cx - r, cy);
            star.quadTo(cx, cy, cx, cy - r);
            p.drawPath(star);
        };

        drawStar(17 * scale, 7 * scale, 4.5 * scale);
        drawStar(11 * scale, 4 * scale, 2.5 * scale);
        drawStar(20 * scale, 13 * scale, 2.2 * scale);
    });
}

QIcon ThemeIcons::toolClone(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolClone"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(color);

        // Stamp top handle
        p.drawRoundedRect(QRectF(10 * scale, 3 * scale, 4 * scale, 4 * scale), 1 * scale, 1 * scale);
        // Stamp neck
        p.drawRect(QRectF(11 * scale, 7 * scale, 2 * scale, 6 * scale));
        // Stamp body/base
        QPainterPath base;
        base.moveTo(7 * scale, 13 * scale);
        base.lineTo(17 * scale, 13 * scale);
        base.lineTo(19 * scale, 19 * scale);
        base.lineTo(5 * scale, 19 * scale);
        base.closeSubpath();
        p.drawPath(base);
    });
}

QIcon ThemeIcons::toolPaint(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolPaint"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        // Handle
        p.setPen(QPen(color, 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(19 * scale, 5 * scale), QPointF(11 * scale, 13 * scale));

        // Metal ferrule
        p.setPen(QPen(QColor(180, 180, 180), 3.0 * scale, Qt::SolidLine, Qt::SquareCap));
        p.drawLine(QPointF(11 * scale, 13 * scale), QPointF(9 * scale, 15 * scale));

        // Bristles & tip
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(60, 150, 255));
        QPainterPath tip;
        tip.moveTo(9 * scale, 15 * scale);
        tip.quadTo(5 * scale, 17 * scale, 4 * scale, 20 * scale);
        tip.quadTo(7 * scale, 20 * scale, 9 * scale, 17 * scale);
        tip.closeSubpath();
        p.drawPath(tip);
    });
}

QIcon ThemeIcons::toolFlood(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolFlood"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // Bucket tilted
        QPainterPath bucket;
        bucket.moveTo(6 * scale, 7 * scale);
        bucket.lineTo(14 * scale, 5 * scale);
        bucket.lineTo(18 * scale, 13 * scale);
        bucket.lineTo(10 * scale, 15 * scale);
        bucket.closeSubpath();
        p.drawPath(bucket);

        // Dripping drop
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(60, 150, 255));
        QPainterPath drop;
        drop.moveTo(7 * scale, 15 * scale);
        drop.quadTo(5 * scale, 18 * scale, 5 * scale, 20 * scale);
        drop.quadTo(7 * scale, 21 * scale, 9 * scale, 20 * scale);
        drop.quadTo(9 * scale, 18 * scale, 7 * scale, 15 * scale);
        p.drawPath(drop);
    });
}

QIcon ThemeIcons::toolEyedropper(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolEyedropper"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Pipette bulb and glass tube pointing towards bottom-left (4, 20)
        QPainterPath pipette;
        pipette.moveTo(15 * scale, 9 * scale);
        pipette.lineTo(8 * scale, 16 * scale);
        pipette.lineTo(4 * scale, 20 * scale);
        pipette.lineTo(8 * scale, 20 * scale);
        pipette.lineTo(15 * scale, 13 * scale);
        pipette.closeSubpath();
        p.drawPath(pipette);

        // Bulb / Top
        p.setBrush(color);
        QPainterPath bulb;
        bulb.moveTo(14 * scale, 10 * scale);
        bulb.lineTo(17 * scale, 7 * scale);
        bulb.lineTo(20 * scale, 10 * scale);
        bulb.lineTo(17 * scale, 13 * scale);
        bulb.closeSubpath();
        p.drawPath(bulb);
    });
}

QIcon ThemeIcons::toolText(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolText"), color, [color](QPainter& p, int s) {
        p.setPen(color);
        QFont f = p.font();
        f.setPixelSize(static_cast<int>(s * 0.72));
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRect(0, 0, s, s), Qt::AlignCenter, QStringLiteral("T"));
    });
}

QIcon ThemeIcons::toolShape(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolShape"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 2.0 * scale));
        p.setBrush(QColor(color.red(), color.green(), color.blue(), 60));
        p.drawRoundedRect(QRectF(4 * scale, 4 * scale, 16 * scale, 16 * scale), 2.5 * scale, 2.5 * scale);
    });
}

QIcon ThemeIcons::layerVisibility(bool visible)
{
    const QColor visibleColor = defaultIconColor();
    const QString key = QStringLiteral("layerVisibility|") + QLatin1Char(visible ? '1' : '0')
                      + QLatin1Char('|') + visibleColor.name(QColor::HexArgb);
    return cachedIcon(key, [visible, visibleColor](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        QColor color = visible ? visibleColor : QColor(110, 110, 110);
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // Eye curve
        QPainterPath eye;
        eye.moveTo(3 * scale, 12 * scale);
        eye.quadTo(12 * scale, 5 * scale, 21 * scale, 12 * scale);
        eye.quadTo(12 * scale, 19 * scale, 3 * scale, 12 * scale);
        p.drawPath(eye);

        // Pupil
        if (visible) {
            p.setBrush(color);
            p.drawEllipse(QPointF(12 * scale, 12 * scale), 3.2 * scale, 3.2 * scale);
        } else {
            // Diagonal slash
            p.setPen(QPen(QColor(220, 80, 80), 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(4 * scale, 4 * scale), QPointF(20 * scale, 20 * scale));
        }
    });
}

QIcon ThemeIcons::layerLock(bool locked)
{
    return cachedIcon(QStringLiteral("layerLock|") + QLatin1Char(locked ? '1' : '0'), [locked](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        QColor color = locked ? QColor(240, 180, 50) : QColor(120, 120, 120);
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(locked ? color : Qt::NoBrush);

        // Lock body
        p.drawRoundedRect(QRectF(6 * scale, 11 * scale, 12 * scale, 9 * scale), 1.5 * scale, 1.5 * scale);

        // Shackle
        p.setBrush(Qt::NoBrush);
        QPainterPath shackle;
        if (locked) {
            shackle.moveTo(8.5 * scale, 11 * scale);
            shackle.lineTo(8.5 * scale, 7 * scale);
            shackle.arcTo(QRectF(8.5 * scale, 4 * scale, 7 * scale, 6 * scale), 180, -180);
            shackle.lineTo(15.5 * scale, 11 * scale);
        } else {
            // Open shackle
            shackle.moveTo(8.5 * scale, 11 * scale);
            shackle.lineTo(8.5 * scale, 7 * scale);
            shackle.arcTo(QRectF(8.5 * scale, 3 * scale, 7 * scale, 6 * scale), 180, -180);
            shackle.lineTo(15.5 * scale, 6 * scale);
        }
        p.drawPath(shackle);
    });
}

QIcon ThemeIcons::layerTypeText()
{
    return cachedIcon(QStringLiteral("layerTypeText"), [](QPainter& p, int s) {
        p.setPen(QColor(100, 180, 255));
        QFont f = p.font();
        f.setPixelSize(static_cast<int>(s * 0.75));
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRect(0, 0, s, s), Qt::AlignCenter, QStringLiteral("T"));
    });
}

QIcon ThemeIcons::layerTypeImage()
{
    return cachedIcon(QStringLiteral("layerTypeImage"), [](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(120, 210, 120), 1.6 * scale));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(4 * scale, 5 * scale, 16 * scale, 14 * scale), 1.5 * scale, 1.5 * scale);

        // Little sun
        p.setBrush(QColor(120, 210, 120));
        p.drawEllipse(QPointF(8 * scale, 9 * scale), 1.5 * scale, 1.5 * scale);

        // Mountain peak
        p.setBrush(Qt::NoBrush);
        QPainterPath m;
        m.moveTo(5 * scale, 17 * scale);
        m.lineTo(10 * scale, 12 * scale);
        m.lineTo(14 * scale, 16 * scale);
        m.lineTo(17 * scale, 13 * scale);
        m.lineTo(19 * scale, 17 * scale);
        p.drawPath(m);
    });
}

QIcon ThemeIcons::layerTypeShape()
{
    return cachedIcon(QStringLiteral("layerTypeShape"), [](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(230, 150, 70), 1.8 * scale));
        p.setBrush(QColor(230, 150, 70, 80));
        p.drawRect(QRectF(5 * scale, 5 * scale, 14 * scale, 14 * scale));
    });
}

QIcon ThemeIcons::layerTypePaint()
{
    return cachedIcon(QStringLiteral("layerTypePaint"), [](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(220, 120, 220), 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(17 * scale, 6 * scale), QPointF(10 * scale, 13 * scale));

        p.setPen(Qt::NoPen);
        p.setBrush(QColor(220, 120, 220));
        QPainterPath tip;
        tip.moveTo(9 * scale, 14 * scale);
        tip.lineTo(6 * scale, 18 * scale);
        tip.lineTo(10 * scale, 17 * scale);
        tip.closeSubpath();
        p.drawPath(tip);
    });
}

QIcon ThemeIcons::layerTypeGroup()
{
    return cachedIcon(QStringLiteral("layerTypeGroup"), [](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(200, 200, 200), 1.6 * scale));
        p.setBrush(QColor(200, 200, 200, 40));

        QPainterPath folder;
        folder.moveTo(4 * scale, 7 * scale);
        folder.lineTo(9 * scale, 7 * scale);
        folder.lineTo(11 * scale, 9 * scale);
        folder.lineTo(20 * scale, 9 * scale);
        folder.lineTo(20 * scale, 18 * scale);
        folder.lineTo(4 * scale, 18 * scale);
        folder.closeSubpath();
        p.drawPath(folder);
    });
}

QIcon ThemeIcons::layerTypeAdjustment()
{
    return cachedIcon(QStringLiteral("layerTypeAdjustment"), [](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        const QRectF rect(4 * scale, 4 * scale, 16 * scale, 16 * scale);
        p.setPen(QPen(QColor(77, 170, 252), 1.6 * scale));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(rect);

        QPainterPath half;
        half.moveTo(12 * scale, 4 * scale);
        half.arcTo(rect, 90, -180);
        half.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(77, 170, 252));
        p.drawPath(half);
    });
}

QIcon ThemeIcons::iconClipMask(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("iconClipMask"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Retângulo base (camada de destino)
        p.drawRoundedRect(QRectF(9 * scale, 10 * scale, 11 * scale, 10 * scale), 2 * scale, 2 * scale);

        // Seta de recorte angular (L virado com ponta para baixo)
        QPainterPath arrow;
        arrow.moveTo(5 * scale, 4 * scale);
        arrow.lineTo(5 * scale, 14 * scale);
        arrow.lineTo(8.5 * scale, 14 * scale);
        p.drawPath(arrow);

        // Ponta da seta apontando para a direita/camada
        QPainterPath head;
        head.moveTo(6.5 * scale, 12 * scale);
        head.lineTo(9 * scale, 14 * scale);
        head.lineTo(6.5 * scale, 16 * scale);
        p.drawPath(head);
    });
}

QIcon ThemeIcons::iconLockTransparency(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("iconLockTransparency"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(Qt::NoPen);
        p.setBrush(color);

        // Mini checkerboard
        p.drawRect(QRectF(4 * scale, 5 * scale, 4 * scale, 4 * scale));
        p.drawRect(QRectF(8 * scale, 9 * scale, 4 * scale, 4 * scale));
        p.drawRect(QRectF(4 * scale, 13 * scale, 4 * scale, 4 * scale));

        // Mini lock ao lado
        p.setPen(QPen(color, 1.5 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(13 * scale, 11 * scale, 7 * scale, 7 * scale), 1.2 * scale, 1.2 * scale);
        p.drawArc(QRectF(14.5 * scale, 7 * scale, 4 * scale, 5 * scale), 0, 180 * 16);
    });
}

QIcon ThemeIcons::iconLockPixels(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("iconLockPixels"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // Pincel inclinado
        p.drawLine(QPointF(4 * scale, 19 * scale), QPointF(12 * scale, 7 * scale));
        p.drawPoint(QPointF(4 * scale, 19 * scale));

        // Mini lock
        p.drawRoundedRect(QRectF(13 * scale, 11 * scale, 7 * scale, 7 * scale), 1.2 * scale, 1.2 * scale);
        p.drawArc(QRectF(14.5 * scale, 7 * scale, 4 * scale, 5 * scale), 0, 180 * 16);
    });
}

QIcon ThemeIcons::iconLockPosition(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("iconLockPosition"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.6 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // Cruz de movimentação
        p.drawLine(QPointF(4 * scale, 10 * scale), QPointF(11 * scale, 10 * scale));
        p.drawLine(QPointF(7.5 * scale, 6.5 * scale), QPointF(7.5 * scale, 13.5 * scale));

        // Mini lock
        p.drawRoundedRect(QRectF(13 * scale, 11 * scale, 7 * scale, 7 * scale), 1.2 * scale, 1.2 * scale);
        p.drawArc(QRectF(14.5 * scale, 7 * scale, 4 * scale, 5 * scale), 0, 180 * 16);
    });
}

QIcon ThemeIcons::iconLockAll(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("iconLockAll"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(color);

        // Cadeado completo
        p.drawRoundedRect(QRectF(6 * scale, 10 * scale, 12 * scale, 10 * scale), 2 * scale, 2 * scale);
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(8.5 * scale, 4 * scale, 7 * scale, 8 * scale), 0, 180 * 16);
    });
}

QIcon ThemeIcons::iconChevronDown(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("iconChevronDown"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 2.0 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        QPainterPath path;
        path.moveTo(7 * scale, 10 * scale);
        path.lineTo(12 * scale, 15 * scale);
        path.lineTo(17 * scale, 10 * scale);
        p.drawPath(path);
    });
}

QIcon ThemeIcons::iconChevronRight(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("iconChevronRight"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 2.0 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        QPainterPath path;
        path.moveTo(10 * scale, 7 * scale);
        path.lineTo(15 * scale, 12 * scale);
        path.lineTo(10 * scale, 17 * scale);
        p.drawPath(path);
    });
}

QIcon ThemeIcons::actionAdd()
{
    return cachedIcon(QStringLiteral("actionAdd"), [](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(100, 200, 100), 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(12 * scale, 5 * scale), QPointF(12 * scale, 19 * scale));
        p.drawLine(QPointF(5 * scale, 12 * scale), QPointF(19 * scale, 12 * scale));
    });
}

QIcon ThemeIcons::actionDuplicate()
{
    const QColor fg = defaultIconColor();
    const QColor fill = isDarkMode() ? Design::Base3() : Design::LBase2();
    return cachedIcon(QStringLiteral("actionDuplicate"), fg, [fg, fill](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(fg, 1.6 * scale));
        p.setBrush(Qt::NoBrush);
        // Back card
        p.drawRoundedRect(QRectF(7 * scale, 4 * scale, 12 * scale, 12 * scale), 1.5 * scale, 1.5 * scale);
        // Front card
        p.setBrush(fill);
        p.drawRoundedRect(QRectF(4 * scale, 7 * scale, 12 * scale, 12 * scale), 1.5 * scale, 1.5 * scale);
    });
}

QIcon ThemeIcons::actionDelete()
{
    return cachedIcon(QStringLiteral("actionDelete"), [](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(220, 80, 80), 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // Can
        QPainterPath can;
        can.moveTo(6 * scale, 8 * scale);
        can.lineTo(7 * scale, 19 * scale);
        can.lineTo(17 * scale, 19 * scale);
        can.lineTo(18 * scale, 8 * scale);
        p.drawPath(can);

        // Lid
        p.drawLine(QPointF(4 * scale, 8 * scale), QPointF(20 * scale, 8 * scale));
        p.drawLine(QPointF(9 * scale, 5 * scale), QPointF(15 * scale, 5 * scale));
    });
}

QIcon ThemeIcons::actionMoveUp()
{
    const QColor fg = defaultIconColor();
    return cachedIcon(QStringLiteral("actionMoveUp"), fg, [fg](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(fg, 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(6 * scale, 14 * scale), QPointF(12 * scale, 8 * scale));
        p.drawLine(QPointF(12 * scale, 8 * scale), QPointF(18 * scale, 14 * scale));
    });
}

QIcon ThemeIcons::actionMoveDown()
{
    const QColor fg = defaultIconColor();
    return cachedIcon(QStringLiteral("actionMoveDown"), fg, [fg](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(fg, 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(6 * scale, 10 * scale), QPointF(12 * scale, 16 * scale));
        p.drawLine(QPointF(12 * scale, 16 * scale), QPointF(18 * scale, 10 * scale));
    });
}

QIcon ThemeIcons::actionNewDocument(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionNewDocument"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale));
        p.setBrush(Qt::NoBrush);
        // Document outline with folded corner
        QPainterPath doc;
        doc.moveTo(5 * scale, 4 * scale);
        doc.lineTo(14 * scale, 4 * scale);
        doc.lineTo(19 * scale, 9 * scale);
        doc.lineTo(19 * scale, 20 * scale);
        doc.lineTo(5 * scale, 20 * scale);
        doc.closeSubpath();
        p.drawPath(doc);

        // Plus symbol
        p.setPen(QPen(QColor(43, 120, 228), 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(12 * scale, 11 * scale), QPointF(12 * scale, 17 * scale));
        p.drawLine(QPointF(9 * scale, 14 * scale), QPointF(15 * scale, 14 * scale));
    });
}

QIcon ThemeIcons::actionOpenFolder(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionOpenFolder"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale));
        p.setBrush(Qt::NoBrush);

        QPainterPath f;
        f.moveTo(4 * scale, 6 * scale);
        f.lineTo(10 * scale, 6 * scale);
        f.lineTo(12 * scale, 8 * scale);
        f.lineTo(20 * scale, 8 * scale);
        f.lineTo(20 * scale, 18 * scale);
        f.lineTo(4 * scale, 18 * scale);
        f.closeSubpath();
        p.drawPath(f);
    });
}

QPixmap ThemeIcons::brandYoutube(int size)
{
    return renderPixmap(size, [](QPainter& p, int s) {
        const qreal scale = s / 32.0;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(230, 33, 23)); // YouTube Red
        p.drawRoundedRect(QRectF(2 * scale, 6 * scale, 28 * scale, 20 * scale), 6 * scale, 6 * scale);

        p.setBrush(Qt::white);
        QPainterPath play;
        play.moveTo(13 * scale, 11 * scale);
        play.lineTo(21 * scale, 16 * scale);
        play.lineTo(13 * scale, 21 * scale);
        play.closeSubpath();
        p.drawPath(play);
    });
}

QPixmap ThemeIcons::brandInstagram(int size)
{
    return renderPixmap(size, [](QPainter& p, int s) {
        const qreal scale = s / 32.0;
        p.setPen(Qt::NoPen);

        QLinearGradient grad(2 * scale, 30 * scale, 30 * scale, 2 * scale);
        grad.setColorAt(0.0, QColor(254, 218, 119));
        grad.setColorAt(0.3, QColor(245, 133, 41));
        grad.setColorAt(0.6, QColor(221, 42, 123));
        grad.setColorAt(1.0, QColor(129, 52, 175));
        p.setBrush(grad);
        p.drawRoundedRect(QRectF(3 * scale, 3 * scale, 26 * scale, 26 * scale), 7 * scale, 7 * scale);

        p.setPen(QPen(Qt::white, 2.0 * scale));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(7 * scale, 7 * scale, 18 * scale, 18 * scale), 4.5 * scale, 4.5 * scale);
        p.drawEllipse(QPointF(16 * scale, 16 * scale), 4.5 * scale, 4.5 * scale);

        p.setBrush(Qt::white);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(21.5 * scale, 10.5 * scale), 1.2 * scale, 1.2 * scale);
    });
}

QPixmap ThemeIcons::brandTiktok(int size)
{
    return renderPixmap(size, [](QPainter& p, int s) {
        const qreal scale = s / 32.0;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(20, 20, 20));
        p.drawRoundedRect(QRectF(3 * scale, 3 * scale, 26 * scale, 26 * scale), 6 * scale, 6 * scale);

        // Music note shape with cyan/magenta effect
        p.setPen(QPen(QColor(37, 244, 238), 2.4 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(18 * scale, 8 * scale), QPointF(18 * scale, 20 * scale));
        p.drawLine(QPointF(18 * scale, 8 * scale), QPointF(23 * scale, 11 * scale));

        p.setPen(QPen(QColor(254, 44, 85), 2.4 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(11 * scale, 16 * scale, 7 * scale, 6 * scale), 0, -180 * 16);

        p.setPen(QPen(Qt::white, 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(17 * scale, 8 * scale), QPointF(17 * scale, 19 * scale));
    });
}

QPixmap ThemeIcons::brandBanner(int size)
{
    return renderPixmap(size, [](QPainter& p, int s) {
        const qreal scale = s / 32.0;
        p.setPen(Qt::NoPen);
        QLinearGradient grad(2 * scale, 10 * scale, 30 * scale, 22 * scale);
        grad.setColorAt(0.0, QColor(43, 120, 228));
        grad.setColorAt(1.0, QColor(100, 60, 220));
        p.setBrush(grad);
        p.drawRoundedRect(QRectF(2 * scale, 9 * scale, 28 * scale, 14 * scale), 3 * scale, 3 * scale);

        p.setPen(QPen(Qt::white, 1.5 * scale));
        p.drawLine(QPointF(6 * scale, 16 * scale), QPointF(18 * scale, 16 * scale));
    });
}

QPixmap ThemeIcons::brandCustom(int size)
{
    return renderPixmap(size, [](QPainter& p, int s) {
        const qreal scale = s / 32.0;
        p.setPen(QPen(QColor(180, 180, 180), 2.0 * scale, Qt::DashLine));
        p.setBrush(QColor(60, 60, 60, 80));
        p.drawRect(QRectF(5 * scale, 7 * scale, 22 * scale, 18 * scale));

        p.setPen(QPen(QColor(43, 120, 228), 1.8 * scale, Qt::SolidLine));
        // Dimension markers
        p.drawLine(QPointF(3 * scale, 7 * scale), QPointF(3 * scale, 25 * scale));
        p.drawLine(QPointF(5 * scale, 27 * scale), QPointF(27 * scale, 27 * scale));
    });
}

QPixmap ThemeIcons::emptyProjectsPlaceholder(int width, int height)
{
    QPixmap pixmap(width, height);
    pixmap.fill(Qt::transparent);
    {
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing, true);

        const qreal scale = qMin(width, height) / 64.0;
        const qreal cx = width / 2.0;
        const qreal cy = height / 2.0;

        // Subtle glowing background circle
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(50, 55, 68, 120));
        p.drawEllipse(QPointF(cx, cy), 28 * scale, 28 * scale);

        // Canvas board outline
        p.setPen(QPen(QColor(130, 140, 160), 2.0 * scale));
        p.setBrush(QColor(40, 44, 54));
        p.drawRoundedRect(QRectF(cx - 16 * scale, cy - 18 * scale, 32 * scale, 36 * scale), 3 * scale, 3 * scale);

        // Subtle mountain / landscape inside empty canvas
        p.setPen(QPen(QColor(90, 100, 120), 1.6 * scale));
        QPainterPath peak;
        peak.moveTo(cx - 12 * scale, cy + 10 * scale);
        peak.lineTo(cx - 3 * scale, cy);
        peak.lineTo(cx + 4 * scale, cy + 6 * scale);
        peak.lineTo(cx + 12 * scale, cy - 4 * scale);
        peak.lineTo(cx + 12 * scale, cy + 10 * scale);
        p.drawPath(peak);

        // Sparkle / plus near top corner
        p.setPen(QPen(QColor(43, 120, 228), 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(cx + 10 * scale, cy - 14 * scale), QPointF(cx + 16 * scale, cy - 14 * scale));
        p.drawLine(QPointF(cx + 13 * scale, cy - 17 * scale), QPointF(cx + 13 * scale, cy - 11 * scale));
    }
    return pixmap;
}

QIcon ThemeIcons::appIcon()
{
    auto drawAppLogo = [](QPainter& p, int s) {
        const qreal scale = s / 64.0;
        // Background rounded rectangle with linear gradient
        QLinearGradient g(0, 0, 0, 64 * scale);
        g.setColorAt(0.0, QColor(0x2f, 0x6f, 0xed));
        g.setColorAt(1.0, QColor(0x0d, 0x3a, 0x99));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawRoundedRect(QRectF(4 * scale, 4 * scale, 56 * scale, 56 * scale), 12 * scale, 12 * scale);

        // Canvas / document sheet
        p.setBrush(QColor(255, 255, 255, 245));
        p.drawRoundedRect(QRectF(12 * scale, 14 * scale, 40 * scale, 36 * scale), 4 * scale, 4 * scale);

        // Header bar
        p.setBrush(QColor(0x1a, 0x1b, 0x1f));
        QPainterPath headerPath;
        headerPath.addRoundedRect(QRectF(12 * scale, 14 * scale, 40 * scale, 9 * scale), 4 * scale, 4 * scale);
        p.drawPath(headerPath);
        p.drawRect(QRectF(12 * scale, 19 * scale, 40 * scale, 4 * scale));

        // Window controls dots
        p.setBrush(QColor(0xff, 0x60, 0x58));
        p.drawEllipse(QPointF(17 * scale, 18.5 * scale), 1.8 * scale, 1.8 * scale);
        p.setBrush(QColor(0xff, 0xbd, 0x2e));
        p.drawEllipse(QPointF(22 * scale, 18.5 * scale), 1.8 * scale, 1.8 * scale);
        p.setBrush(QColor(0x28, 0xc9, 0x40));
        p.drawEllipse(QPointF(27 * scale, 18.5 * scale), 1.8 * scale, 1.8 * scale);

        // Content / layout lines
        p.setPen(QPen(QColor(0x1a, 0x1b, 0x1f), 2.5 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(20 * scale, 31 * scale), QPointF(44 * scale, 31 * scale));
        p.drawLine(QPointF(20 * scale, 37 * scale), QPointF(44 * scale, 37 * scale));
        p.drawLine(QPointF(20 * scale, 43 * scale), QPointF(34 * scale, 43 * scale));
    };

    QIcon built;
    built.addPixmap(renderPixmap(16, drawAppLogo));
    built.addPixmap(renderPixmap(24, drawAppLogo));
    built.addPixmap(renderPixmap(32, drawAppLogo));
    built.addPixmap(renderPixmap(48, drawAppLogo));
    built.addPixmap(renderPixmap(64, drawAppLogo));
    built.addPixmap(renderPixmap(128, drawAppLogo));
    built.addPixmap(renderPixmap(256, drawAppLogo));
    return cachedIcon(QStringLiteral("appIcon"), built);
}

QIcon ThemeIcons::actionSave(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionSave"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Floppy outline with cut corner
        QPainterPath path;
        path.moveTo(4 * scale, 4 * scale);
        path.lineTo(17 * scale, 4 * scale);
        path.lineTo(20 * scale, 7 * scale);
        path.lineTo(20 * scale, 20 * scale);
        path.lineTo(4 * scale, 20 * scale);
        path.closeSubpath();
        p.drawPath(path);

        // Top shutter
        p.fillRect(QRectF(8 * scale, 5 * scale, 8 * scale, 5 * scale), color);
        // Slider hole
        p.fillRect(QRectF(10 * scale, 6 * scale, 2 * scale, 3 * scale), QColor(30, 34, 42));

        // Bottom label
        p.drawRoundedRect(QRectF(7 * scale, 13 * scale, 10 * scale, 7 * scale), 1 * scale, 1 * scale);
    });
}

QIcon ThemeIcons::actionSaveAs(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionSaveAs"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Floppy outline
        QPainterPath path;
        path.moveTo(3 * scale, 3 * scale);
        path.lineTo(15 * scale, 3 * scale);
        path.lineTo(18 * scale, 6 * scale);
        path.lineTo(18 * scale, 15 * scale);
        path.lineTo(3 * scale, 15 * scale);
        path.closeSubpath();
        p.drawPath(path);

        // Pen/Pencil in bottom right
        p.setPen(QPen(QColor(43, 120, 228), 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(14 * scale, 21 * scale), QPointF(21 * scale, 14 * scale));
        p.setPen(QPen(color, 1.5 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(12 * scale, 22 * scale), QPointF(14 * scale, 21 * scale));
    });
}

QIcon ThemeIcons::actionImport(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionImport"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // Picture frame
        p.drawRoundedRect(QRectF(4 * scale, 4 * scale, 16 * scale, 16 * scale), 2 * scale, 2 * scale);

        // Downward arrow
        p.setPen(QPen(QColor(43, 120, 228), 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(12 * scale, 8 * scale), QPointF(12 * scale, 15 * scale));
        p.drawLine(QPointF(9 * scale, 12 * scale), QPointF(12 * scale, 15 * scale));
        p.drawLine(QPointF(15 * scale, 12 * scale), QPointF(12 * scale, 15 * scale));
    });
}

QIcon ThemeIcons::actionExport(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionExport"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // Open tray
        QPainterPath tray;
        tray.moveTo(4 * scale, 12 * scale);
        tray.lineTo(4 * scale, 20 * scale);
        tray.lineTo(20 * scale, 20 * scale);
        tray.lineTo(20 * scale, 12 * scale);
        p.drawPath(tray);

        // Upward arrow
        p.setPen(QPen(QColor(43, 120, 228), 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(12 * scale, 15 * scale), QPointF(12 * scale, 4 * scale));
        p.drawLine(QPointF(8 * scale, 8 * scale), QPointF(12 * scale, 4 * scale));
        p.drawLine(QPointF(16 * scale, 8 * scale), QPointF(12 * scale, 4 * scale));
    });
}

QIcon ThemeIcons::actionQuit(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionQuit"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // Power arc
        p.drawArc(QRectF(4 * scale, 4 * scale, 16 * scale, 16 * scale), 45 * 16, 270 * 16);
        // Vertical power line
        p.setPen(QPen(QColor(240, 80, 80), 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(12 * scale, 3 * scale), QPointF(12 * scale, 11 * scale));
    });
}

QIcon ThemeIcons::actionUndo(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionUndo"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // Arc curving left
        QPainterPath path;
        path.moveTo(18 * scale, 19 * scale);
        path.cubicTo(18 * scale, 10 * scale, 8 * scale, 10 * scale, 7 * scale, 13 * scale);
        p.drawPath(path);

        // Arrow head pointing left
        p.drawLine(QPointF(11 * scale, 9 * scale), QPointF(6 * scale, 13 * scale));
        p.drawLine(QPointF(11 * scale, 17 * scale), QPointF(6 * scale, 13 * scale));
    });
}

QIcon ThemeIcons::actionRedo(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionRedo"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // Arc curving right
        QPainterPath path;
        path.moveTo(6 * scale, 19 * scale);
        path.cubicTo(6 * scale, 10 * scale, 16 * scale, 10 * scale, 17 * scale, 13 * scale);
        p.drawPath(path);

        // Arrow head pointing right
        p.drawLine(QPointF(13 * scale, 9 * scale), QPointF(18 * scale, 13 * scale));
        p.drawLine(QPointF(13 * scale, 17 * scale), QPointF(18 * scale, 13 * scale));
    });
}

QIcon ThemeIcons::actionHistory(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionHistory"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // Circular clock outline with arrow at top-left
        QRectF clockRect(4 * scale, 4 * scale, 16 * scale, 16 * scale);
        p.drawArc(clockRect, 45 * 16, 270 * 16);

        // Arrow head pointing counter-clockwise
        p.drawLine(QPointF(9 * scale, 2 * scale), QPointF(12 * scale, 5 * scale));
        p.drawLine(QPointF(9 * scale, 8 * scale), QPointF(12 * scale, 5 * scale));

        // Clock hands (center 12, 12)
        p.drawLine(QPointF(12 * scale, 12 * scale), QPointF(12 * scale, 8 * scale));
        p.drawLine(QPointF(12 * scale, 12 * scale), QPointF(15 * scale, 12 * scale));
    });
}

QIcon ThemeIcons::actionZoomIn(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionZoomIn"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // Glass circle
        p.drawEllipse(QRectF(4 * scale, 4 * scale, 12 * scale, 12 * scale));
        // Handle
        p.drawLine(QPointF(14.5 * scale, 14.5 * scale), QPointF(20 * scale, 20 * scale));

        // Plus
        p.drawLine(QPointF(7 * scale, 10 * scale), QPointF(13 * scale, 10 * scale));
        p.drawLine(QPointF(10 * scale, 7 * scale), QPointF(10 * scale, 13 * scale));
    });
}

QIcon ThemeIcons::actionZoomOut(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionZoomOut"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // Glass circle
        p.drawEllipse(QRectF(4 * scale, 4 * scale, 12 * scale, 12 * scale));
        // Handle
        p.drawLine(QPointF(14.5 * scale, 14.5 * scale), QPointF(20 * scale, 20 * scale));

        // Minus
        p.drawLine(QPointF(7 * scale, 10 * scale), QPointF(13 * scale, 10 * scale));
    });
}

QIcon ThemeIcons::actionZoomFit(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionZoomFit"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // 4 corner brackets
        // Top-left
        p.drawLine(QPointF(4 * scale, 9 * scale), QPointF(4 * scale, 4 * scale));
        p.drawLine(QPointF(4 * scale, 4 * scale), QPointF(9 * scale, 4 * scale));

        // Top-right
        p.drawLine(QPointF(15 * scale, 4 * scale), QPointF(20 * scale, 4 * scale));
        p.drawLine(QPointF(20 * scale, 4 * scale), QPointF(20 * scale, 9 * scale));

        // Bottom-left
        p.drawLine(QPointF(4 * scale, 15 * scale), QPointF(4 * scale, 20 * scale));
        p.drawLine(QPointF(4 * scale, 20 * scale), QPointF(9 * scale, 20 * scale));

        // Bottom-right
        p.drawLine(QPointF(15 * scale, 20 * scale), QPointF(20 * scale, 20 * scale));
        p.drawLine(QPointF(20 * scale, 20 * scale), QPointF(20 * scale, 15 * scale));

        // Center dot
        p.setBrush(color);
        p.drawEllipse(QRectF(10.5 * scale, 10.5 * scale, 3 * scale, 3 * scale));
    });
}

QIcon ThemeIcons::actionGrid(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionGrid"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.6 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        p.drawRoundedRect(QRectF(4 * scale, 4 * scale, 16 * scale, 16 * scale), 2 * scale, 2 * scale);
        // Vertical grid lines
        p.drawLine(QPointF(9.3 * scale, 4 * scale), QPointF(9.3 * scale, 20 * scale));
        p.drawLine(QPointF(14.7 * scale, 4 * scale), QPointF(14.7 * scale, 20 * scale));
        // Horizontal grid lines
        p.drawLine(QPointF(4 * scale, 9.3 * scale), QPointF(20 * scale, 9.3 * scale));
        p.drawLine(QPointF(4 * scale, 14.7 * scale), QPointF(20 * scale, 14.7 * scale));
    });
}

QIcon ThemeIcons::actionSnap(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionSnap"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        // Horseshoe magnet
        QPainterPath magnet;
        magnet.moveTo(6 * scale, 7 * scale);
        magnet.lineTo(6 * scale, 14 * scale);
        magnet.arcTo(QRectF(6 * scale, 8 * scale, 12 * scale, 12 * scale), 180, -180);
        magnet.lineTo(18 * scale, 7 * scale);
        p.drawPath(magnet);

        // North pole cap
        p.fillRect(QRectF(4.5 * scale, 4 * scale, 3.5 * scale, 3.5 * scale), QColor(240, 70, 70));
        // South pole cap
        p.fillRect(QRectF(16 * scale, 4 * scale, 3.5 * scale, 3.5 * scale), QColor(50, 130, 240));
    });
}

QIcon ThemeIcons::actionFlipH(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionFlipH"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(120, 130, 150), 1.5 * scale, Qt::DashLine));
        p.drawLine(QPointF(12 * scale, 3 * scale), QPointF(12 * scale, 21 * scale));

        p.setPen(QPen(color, 1.8 * scale));
        // Left triangle
        QPolygonF t1;
        t1 << QPointF(10 * scale, 6 * scale) << QPointF(3 * scale, 12 * scale) << QPointF(10 * scale, 18 * scale);
        p.setBrush(QColor(color.red(), color.green(), color.blue(), 100));
        p.drawPolygon(t1);

        // Right triangle
        QPolygonF t2;
        t2 << QPointF(14 * scale, 6 * scale) << QPointF(21 * scale, 12 * scale) << QPointF(14 * scale, 18 * scale);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(t2);
    });
}

QIcon ThemeIcons::actionFlipV(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionFlipV"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(120, 130, 150), 1.5 * scale, Qt::DashLine));
        p.drawLine(QPointF(3 * scale, 12 * scale), QPointF(21 * scale, 12 * scale));

        p.setPen(QPen(color, 1.8 * scale));
        // Top triangle
        QPolygonF t1;
        t1 << QPointF(6 * scale, 10 * scale) << QPointF(12 * scale, 3 * scale) << QPointF(18 * scale, 10 * scale);
        p.setBrush(QColor(color.red(), color.green(), color.blue(), 100));
        p.drawPolygon(t1);

        // Bottom triangle
        QPolygonF t2;
        t2 << QPointF(6 * scale, 14 * scale) << QPointF(12 * scale, 21 * scale) << QPointF(18 * scale, 14 * scale);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(t2);
    });
}

QIcon ThemeIcons::actionRotateLeft(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionRotateLeft"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        // 3/4 de circulo (270 graus), abrindo para a direita
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(4 * scale, 4 * scale, 16 * scale, 16 * scale),
                  45 * 16, 270 * 16);
        // Ponta da seta no topo (girando anti-horario)
        QPolygonF tip;
        tip << QPointF(12 * scale, 1.5 * scale)
            << QPointF(15.5 * scale, 6 * scale)
            << QPointF(8.5 * scale, 6 * scale);
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPolygon(tip);
    });
}

QIcon ThemeIcons::actionRotateRight(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionRotateRight"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(4 * scale, 4 * scale, 16 * scale, 16 * scale),
                  45 * 16, 270 * 16);
        // Ponta da seta na base (girando horario)
        QPolygonF tip;
        tip << QPointF(12 * scale, 22.5 * scale)
            << QPointF(15.5 * scale, 18 * scale)
            << QPointF(8.5 * scale, 18 * scale);
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPolygon(tip);
    });
}

QIcon ThemeIcons::actionAlignLeft(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionAlignLeft"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(43, 120, 228), 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(4 * scale, 3 * scale), QPointF(4 * scale, 21 * scale));

        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(7 * scale, 6 * scale, 13 * scale, 4 * scale), 1 * scale, 1 * scale);
        p.drawRoundedRect(QRectF(7 * scale, 14 * scale, 8 * scale, 4 * scale), 1 * scale, 1 * scale);
    });
}

QIcon ThemeIcons::actionAlignCenter(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionAlignCenter"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(43, 120, 228), 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(12 * scale, 3 * scale), QPointF(12 * scale, 21 * scale));

        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(5 * scale, 6 * scale, 14 * scale, 4 * scale), 1 * scale, 1 * scale);
        p.drawRoundedRect(QRectF(8 * scale, 14 * scale, 8 * scale, 4 * scale), 1 * scale, 1 * scale);
    });
}

QIcon ThemeIcons::actionAlignRight(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionAlignRight"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(43, 120, 228), 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(20 * scale, 3 * scale), QPointF(20 * scale, 21 * scale));

        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(4 * scale, 6 * scale, 13 * scale, 4 * scale), 1 * scale, 1 * scale);
        p.drawRoundedRect(QRectF(9 * scale, 14 * scale, 8 * scale, 4 * scale), 1 * scale, 1 * scale);
    });
}

QIcon ThemeIcons::actionAlignTop(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionAlignTop"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(43, 120, 228), 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(3 * scale, 4 * scale), QPointF(21 * scale, 4 * scale));

        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(6 * scale, 7 * scale, 4 * scale, 13 * scale), 1 * scale, 1 * scale);
        p.drawRoundedRect(QRectF(14 * scale, 7 * scale, 4 * scale, 8 * scale), 1 * scale, 1 * scale);
    });
}

QIcon ThemeIcons::actionAlignMiddle(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionAlignMiddle"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(43, 120, 228), 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(3 * scale, 12 * scale), QPointF(21 * scale, 12 * scale));

        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(6 * scale, 5 * scale, 4 * scale, 14 * scale), 1 * scale, 1 * scale);
        p.drawRoundedRect(QRectF(14 * scale, 8 * scale, 4 * scale, 8 * scale), 1 * scale, 1 * scale);
    });
}

QIcon ThemeIcons::actionAlignBottom(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionAlignBottom"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(43, 120, 228), 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(3 * scale, 20 * scale), QPointF(21 * scale, 20 * scale));

        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(6 * scale, 4 * scale, 4 * scale, 13 * scale), 1 * scale, 1 * scale);
        p.drawRoundedRect(QRectF(14 * scale, 9 * scale, 4 * scale, 8 * scale), 1 * scale, 1 * scale);
    });
}

QIcon ThemeIcons::actionDistributeH(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionDistributeH"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(43, 120, 228), 1.8 * scale, Qt::SolidLine));
        p.drawLine(QPointF(3 * scale, 4 * scale), QPointF(3 * scale, 20 * scale));
        p.drawLine(QPointF(21 * scale, 4 * scale), QPointF(21 * scale, 20 * scale));

        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(8 * scale, 6 * scale, 3 * scale, 12 * scale), 1 * scale, 1 * scale);
        p.drawRoundedRect(QRectF(14 * scale, 6 * scale, 3 * scale, 12 * scale), 1 * scale, 1 * scale);
    });
}

QIcon ThemeIcons::actionDistributeV(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionDistributeV"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(QColor(43, 120, 228), 1.8 * scale, Qt::SolidLine));
        p.drawLine(QPointF(4 * scale, 3 * scale), QPointF(20 * scale, 3 * scale));
        p.drawLine(QPointF(4 * scale, 21 * scale), QPointF(20 * scale, 21 * scale));

        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(6 * scale, 8 * scale, 12 * scale, 3 * scale), 1 * scale, 1 * scale);
        p.drawRoundedRect(QRectF(6 * scale, 14 * scale, 12 * scale, 3 * scale), 1 * scale, 1 * scale);
    });
}

QIcon ThemeIcons::actionSettings(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionSettings"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        p.drawEllipse(QPointF(12 * scale, 12 * scale), 4.5 * scale, 4.5 * scale);

        // 6 gear cogs
        for (int i = 0; i < 6; ++i) {
            const double angle = i * (M_PI / 3.0);
            const qreal x1 = 12 * scale + std::cos(angle) * (6.5 * scale);
            const qreal y1 = 12 * scale + std::sin(angle) * (6.5 * scale);
            const qreal x2 = 12 * scale + std::cos(angle) * (9.5 * scale);
            const qreal y2 = 12 * scale + std::sin(angle) * (9.5 * scale);
            p.drawLine(QPointF(x1, y1), QPointF(x2, y2));
        }
    });
}

QIcon ThemeIcons::actionAbout(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionAbout"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        p.drawEllipse(QRectF(4 * scale, 4 * scale, 16 * scale, 16 * scale));

        // 'i' dot
        p.setBrush(color);
        p.drawEllipse(QRectF(11 * scale, 7.5 * scale, 2 * scale, 2 * scale));

        // 'i' stem
        p.drawLine(QPointF(12 * scale, 11 * scale), QPointF(12 * scale, 16 * scale));
    });
}

QIcon ThemeIcons::actionCheck(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionCheck"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 2.4 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        QPainterPath check;
        check.moveTo(5 * scale, 12 * scale);
        check.lineTo(10 * scale, 17 * scale);
        check.lineTo(19 * scale, 7 * scale);
        p.drawPath(check);
    });
}

QIcon ThemeIcons::actionCancel(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionCancel"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        p.drawLine(QPointF(6 * scale, 6 * scale), QPointF(18 * scale, 18 * scale));
        p.drawLine(QPointF(18 * scale, 6 * scale), QPointF(6 * scale, 18 * scale));
    });
}

QIcon ThemeIcons::toolMarquee(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolMarquee"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.6 * scale, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(4 * scale, 5 * scale, 16 * scale, 14 * scale));
        // Alças dos cantos
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        for (const QPointF& c : {QPointF(4, 5), QPointF(20, 5), QPointF(4, 19), QPointF(20, 19)})
            p.drawRect(QRectF((c.x() - 1.4) * scale, (c.y() - 1.4) * scale,
                              2.8 * scale, 2.8 * scale));
    });
}

QIcon ThemeIcons::toolLasso(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolLasso"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        // Laço livre: anel irregular tracejado com nós âncora (distinto do
        // rectângulo tracejado do Marquee).
        p.setPen(QPen(color, 1.6 * scale, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        QPainterPath loop;
        loop.moveTo(6 * scale, 7 * scale);
        loop.cubicTo(4 * scale, 3 * scale, 12 * scale, 2 * scale, 16 * scale, 4 * scale);
        loop.cubicTo(21 * scale, 6 * scale, 21 * scale, 11 * scale, 17 * scale, 14 * scale);
        loop.cubicTo(14 * scale, 20 * scale, 7 * scale, 21 * scale, 4 * scale, 17 * scale);
        loop.cubicTo(2 * scale, 13 * scale, 3 * scale, 9 * scale, 6 * scale, 7 * scale);
        p.drawPath(loop);
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        for (const QPointF& c : {QPointF(6, 7), QPointF(16, 4), QPointF(17, 14), QPointF(4, 17)})
            p.drawRect(QRectF((c.x() - 1.4) * scale, (c.y() - 1.4) * scale,
                              2.8 * scale, 2.8 * scale));
    });
}

QIcon ThemeIcons::toolGradient(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolGradient"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        QLinearGradient g(QPointF(4 * scale, 0), QPointF(20 * scale, 0));
        QColor tint = color;
        g.setColorAt(0.0, tint);
        tint.setAlpha(25);
        g.setColorAt(1.0, tint);
        p.setPen(QPen(QColor(color.red(), color.green(), color.blue(), 160), 1.0 * scale));
        p.setBrush(QBrush(g));
        p.drawRect(QRectF(4 * scale, 5 * scale, 16 * scale, 14 * scale));
        // Seta de direção
        p.setPen(QPen(color, 1.6 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(8 * scale, 19.5 * scale), QPointF(16 * scale, 19.5 * scale));
        p.drawLine(QPointF(16 * scale, 19.5 * scale), QPointF(13.5 * scale, 17.5 * scale));
        p.drawLine(QPointF(16 * scale, 19.5 * scale), QPointF(13.5 * scale, 21.5 * scale));
    });
}

QIcon ThemeIcons::toolRetouch(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolRetouch"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setBrush(Qt::NoBrush);
        for (int i = 0; i < 3; ++i) {
            QColor c = color;
            c.setAlpha(i == 0 ? 230 : (i == 1 ? 150 : 90));
            p.setPen(QPen(c, 1.6 * scale));
            p.drawEllipse(QPointF(12 * scale, 12 * scale),
                          (4 + i * 3.2) * scale, (4 + i * 3.2) * scale);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(QPointF(12 * scale, 12 * scale), 1.6 * scale, 1.6 * scale);
    });
}

QIcon ThemeIcons::toolPen(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolPen"), color, [color](QPainter& p, int s) {
        const qreal k = s / 24.0;
        // Corpo da caneta (diagonal) + bico.
        p.setPen(QPen(color, 1.6 * k, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(16 * k, 4 * k), QPointF(7 * k, 13 * k));
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        // Bico (triângulo para baixo).
        const QPointF tip(5 * k, 15 * k);
        p.drawPolygon(QPolygonF() << QPointF(7 * k, 13 * k) << QPointF(5 * k, 15 * k)
                                  << QPointF(9 * k, 12 * k));
        // Ponto do bico.
        p.setBrush(Qt::white);
        p.drawEllipse(QRectF(4.2 * k, 14.2 * k, 1.8 * k, 1.8 * k));
    });
}

QIcon ThemeIcons::toolHealing(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolHealing"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        // Círculo de reparo + cruz
        p.setPen(QPen(color, 1.6 * scale));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(12 * scale, 12 * scale), 8 * scale, 8 * scale);
        p.setPen(QPen(color, 2.4 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(12 * scale, 7.5 * scale), QPointF(12 * scale, 16.5 * scale));
        p.drawLine(QPointF(7.5 * scale, 12 * scale), QPointF(16.5 * scale, 12 * scale));
    });
}

QIcon ThemeIcons::toolVectorNodes(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolVectorNodes"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        // Curva Bezier estilizada com nós âncora
        p.setPen(QPen(color, 1.6 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        QPainterPath curve;
        curve.moveTo(4 * scale, 18 * scale);
        curve.cubicTo(6 * scale, 6 * scale, 18 * scale, 6 * scale, 20 * scale, 18 * scale);
        p.drawPath(curve);

        // Pontos de ancoragem (nós)
        p.setPen(QPen(QColor(20, 20, 20), 1.0 * scale));
        p.setBrush(QColor(60, 160, 255));
        p.drawRect(QRectF(2.5 * scale, 16.5 * scale, 3.5 * scale, 3.5 * scale));
        p.drawRect(QRectF(18.0 * scale, 16.5 * scale, 3.5 * scale, 3.5 * scale));
        p.drawRect(QRectF(10.25 * scale, 7.25 * scale, 3.5 * scale, 3.5 * scale));
    });
}

QIcon ThemeIcons::toolQuickSelect(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolQuickSelect"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        // Pincel sobre círculo tracejado (seleção por pincel edge-aware).
        p.setPen(QPen(color, 1.6 * scale, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(11 * scale, 13 * scale), 7 * scale, 7 * scale);
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(15 * scale, 10 * scale), QPointF(20 * scale, 4 * scale));
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPolygon(QPolygonF() << QPointF(15 * scale, 10 * scale)
                                  << QPointF(13 * scale, 13 * scale)
                                  << QPointF(17 * scale, 12 * scale));
    });
}

QIcon ThemeIcons::toolHand(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolHand"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.6 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        QPainterPath hand;
        hand.moveTo(8 * scale, 21 * scale);
        hand.lineTo(8 * scale, 11 * scale);
        hand.cubicTo(8 * scale, 9 * scale, 10 * scale, 9 * scale, 10 * scale, 11 * scale);
        hand.lineTo(10 * scale, 6 * scale);
        hand.cubicTo(10 * scale, 4 * scale, 12 * scale, 4 * scale, 12 * scale, 6 * scale);
        hand.lineTo(12 * scale, 10 * scale);
        hand.lineTo(12 * scale, 5 * scale);
        hand.cubicTo(12 * scale, 3 * scale, 14 * scale, 3 * scale, 14 * scale, 5 * scale);
        hand.lineTo(14 * scale, 10 * scale);
        hand.lineTo(14 * scale, 6 * scale);
        hand.cubicTo(14 * scale, 4 * scale, 16 * scale, 4 * scale, 16 * scale, 6 * scale);
        hand.lineTo(16 * scale, 12 * scale);
        hand.cubicTo(17.5 * scale, 10 * scale, 19 * scale, 11 * scale, 19 * scale, 13 * scale);
        hand.cubicTo(19 * scale, 18 * scale, 16 * scale, 21 * scale, 12 * scale, 21 * scale);
        hand.closeSubpath();
        p.drawPath(hand);
    });
}

QIcon ThemeIcons::toolZoom(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolZoom"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(10 * scale, 10 * scale), 6.5 * scale, 6.5 * scale);
        p.drawLine(QPointF(15 * scale, 15 * scale), QPointF(21 * scale, 21 * scale));
        p.drawLine(QPointF(10 * scale, 7 * scale), QPointF(10 * scale, 13 * scale));
        p.drawLine(QPointF(7 * scale, 10 * scale), QPointF(13 * scale, 10 * scale));
    });
}

QIcon ThemeIcons::toolTypeMask(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolTypeMask"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        // Rectângulo tracejado com um T dentro (texto como seleção).
        p.setPen(QPen(color, 1.5 * scale, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(3 * scale, 5 * scale, 18 * scale, 14 * scale));
        p.setPen(QPen(color, 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(8 * scale, 9 * scale), QPointF(16 * scale, 9 * scale));
        p.drawLine(QPointF(12 * scale, 9 * scale), QPointF(12 * scale, 16 * scale));
    });
}

QIcon ThemeIcons::toolFrame(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolFrame"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.6 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(4 * scale, 5 * scale, 16 * scale, 14 * scale));
        p.setPen(QPen(color, 1.3 * scale));
        p.drawLine(QPointF(4 * scale, 5 * scale), QPointF(20 * scale, 19 * scale));
        p.drawLine(QPointF(20 * scale, 5 * scale), QPointF(4 * scale, 19 * scale));
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(QPointF(8.5 * scale, 9 * scale), 1.4 * scale, 1.4 * scale);
    });
}

QIcon ThemeIcons::toolHistoryBrush(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolHistoryBrush"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.6 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(3 * scale, 3 * scale, 13 * scale, 13 * scale), 40 * 16, 290 * 16);
        p.drawLine(QPointF(9.5 * scale, 9.5 * scale), QPointF(9.5 * scale, 5 * scale));
        p.drawLine(QPointF(9.5 * scale, 9.5 * scale), QPointF(13 * scale, 11 * scale));
        p.drawLine(QPointF(20 * scale, 4 * scale), QPointF(13 * scale, 13 * scale));
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(QPointF(12.5 * scale, 15.5 * scale), 1.6 * scale, 1.6 * scale);
    });
}

QIcon ThemeIcons::toolLiquify(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("toolLiquify"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.4 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        for (int i = 0; i <= 4; ++i) {
            const qreal gx = (4 + i * 4) * scale;
            QPainterPath wave;
            wave.moveTo(gx, 4 * scale);
            wave.cubicTo(gx + 3 * scale, 8 * scale, gx - 3 * scale, 13 * scale, gx, 20 * scale);
            p.drawPath(wave);
            const qreal gy = (4 + i * 4) * scale;
            QPainterPath waveH;
            waveH.moveTo(4 * scale, gy);
            waveH.cubicTo(8 * scale, gy + 3 * scale, 13 * scale, gy - 3 * scale, 20 * scale, gy);
            p.drawPath(waveH);
        }
    });
}

// ============================================================================
// Clipboard & Edit
// ============================================================================

QIcon ThemeIcons::actionCopy(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionCopy"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Front sheet
        p.drawRoundedRect(QRectF(9 * scale, 8 * scale, 11 * scale, 13 * scale), 2 * scale, 2 * scale);

        // Back sheet (L-shape so it doesn't overlap the front interior)
        QPainterPath back;
        back.moveTo(6 * scale, 16 * scale);
        back.lineTo(5 * scale, 16 * scale);
        back.quadTo(4 * scale, 16 * scale, 4 * scale, 15 * scale);
        back.lineTo(4 * scale, 5 * scale);
        back.quadTo(4 * scale, 3.5 * scale, 5.5 * scale, 3.5 * scale);
        back.lineTo(14.5 * scale, 3.5 * scale);
        back.quadTo(16 * scale, 3.5 * scale, 16 * scale, 5 * scale);
        back.lineTo(16 * scale, 5.5 * scale);
        p.drawPath(back);
    });
}

QIcon ThemeIcons::actionCut(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionCut"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Handles
        p.drawEllipse(QPointF(6.5 * scale, 17.5 * scale), 2.5 * scale, 2.5 * scale);
        p.drawEllipse(QPointF(17.5 * scale, 17.5 * scale), 2.5 * scale, 2.5 * scale);

        // Crossing blades
        p.drawLine(QPointF(8.3 * scale, 15.7 * scale), QPointF(16.5 * scale, 4 * scale));
        p.drawLine(QPointF(15.7 * scale, 15.7 * scale), QPointF(7.5 * scale, 4 * scale));
    });
}

QIcon ThemeIcons::actionPaste(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionPaste"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Clipboard body
        p.drawRoundedRect(QRectF(5 * scale, 5 * scale, 14 * scale, 16 * scale), 2 * scale, 2 * scale);

        // Top clip
        p.setBrush(color);
        p.drawRoundedRect(QRectF(9 * scale, 3 * scale, 6 * scale, 3.5 * scale), 1.2 * scale, 1.2 * scale);

        // Content lines
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(8.5 * scale, 11.5 * scale), QPointF(15.5 * scale, 11.5 * scale));
        p.drawLine(QPointF(8.5 * scale, 15.5 * scale), QPointF(13.5 * scale, 15.5 * scale));
    });
}

QIcon ThemeIcons::actionPasteInto(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionPasteInto"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Outer frame with open top-left corner for arrow
        QPainterPath frame;
        frame.moveTo(11 * scale, 4.5 * scale);
        frame.lineTo(18 * scale, 4.5 * scale);
        frame.quadTo(19.5 * scale, 4.5 * scale, 19.5 * scale, 6 * scale);
        frame.lineTo(19.5 * scale, 18 * scale);
        frame.quadTo(19.5 * scale, 19.5 * scale, 18 * scale, 19.5 * scale);
        frame.lineTo(6 * scale, 19.5 * scale);
        frame.quadTo(4.5 * scale, 19.5 * scale, 4.5 * scale, 18 * scale);
        frame.lineTo(4.5 * scale, 11 * scale);
        p.drawPath(frame);

        // Inner dashed target box
        p.setPen(QPen(color, 1.4 * scale, Qt::DashLine, Qt::RoundCap));
        p.drawRect(QRectF(10 * scale, 10 * scale, 6.5 * scale, 6.5 * scale));

        // Inward diagonal arrow
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(QPointF(4 * scale, 4 * scale), QPointF(12.5 * scale, 12.5 * scale));
        p.drawLine(QPointF(8.5 * scale, 12.5 * scale), QPointF(12.5 * scale, 12.5 * scale));
        p.drawLine(QPointF(12.5 * scale, 8.5 * scale), QPointF(12.5 * scale, 12.5 * scale));
    });
}

// ============================================================================
// Selection & Masking
// ============================================================================

QIcon ThemeIcons::actionSelectAll(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionSelectAll"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::DashLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(4 * scale, 4 * scale, 16 * scale, 16 * scale));

        QColor fill = color;
        fill.setAlpha(190);
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawRoundedRect(QRectF(7.5 * scale, 7.5 * scale, 9 * scale, 9 * scale), 1.2 * scale, 1.2 * scale);
    });
}

QIcon ThemeIcons::actionDeselect(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionDeselect"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.7 * scale, Qt::DashLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(4.5 * scale, 4.5 * scale, 15 * scale, 15 * scale));

        // Diagonal slash
        p.setPen(QPen(color, 2.0 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(4 * scale, 20 * scale), QPointF(20 * scale, 4 * scale));
    });
}

QIcon ThemeIcons::actionInvertSelection(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionInvertSelection"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(4 * scale, 4 * scale, 16 * scale, 16 * scale), 2 * scale, 2 * scale);

        // Filled top-left triangle representing inverted region
        QPainterPath tri;
        tri.moveTo(4 * scale, 20 * scale);
        tri.lineTo(4 * scale, 4 * scale);
        tri.lineTo(20 * scale, 4 * scale);
        tri.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPath(tri);
    });
}

QIcon ThemeIcons::actionFillSelection(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionFillSelection"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.7 * scale, Qt::DashLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(4 * scale, 4 * scale, 16 * scale, 16 * scale));

        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRect(QRectF(6.5 * scale, 6.5 * scale, 11 * scale, 11 * scale));
    });
}

QIcon ThemeIcons::actionStrokeSelection(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionStrokeSelection"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        // Bold solid outer stroke
        p.setPen(QPen(color, 2.4 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(4.5 * scale, 4.5 * scale, 15 * scale, 15 * scale));

        // Inner dashed selection guide
        p.setPen(QPen(color, 1.3 * scale, Qt::DashLine, Qt::RoundCap));
        p.drawRect(QRectF(8 * scale, 8 * scale, 8 * scale, 8 * scale));
    });
}

QIcon ThemeIcons::actionClearSelection(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionClearSelection"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.7 * scale, Qt::DashLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(4 * scale, 4 * scale, 16 * scale, 16 * scale));

        // Inner X
        p.setPen(QPen(color, 1.9 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(8.5 * scale, 8.5 * scale), QPointF(15.5 * scale, 15.5 * scale));
        p.drawLine(QPointF(15.5 * scale, 8.5 * scale), QPointF(8.5 * scale, 15.5 * scale));
    });
}

QIcon ThemeIcons::actionMask(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionMask"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        QPainterPath path;
        path.setFillRule(Qt::OddEvenFill);
        path.addRoundedRect(QRectF(3.5 * scale, 5 * scale, 17 * scale, 14 * scale), 2.5 * scale, 2.5 * scale);
        path.addEllipse(QPointF(12 * scale, 12 * scale), 4.2 * scale, 4.2 * scale);

        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPath(path);
    });
}

QIcon ThemeIcons::actionRefineEdge(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionRefineEdge"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        // Soft dashed outer halo
        QColor soft = color;
        soft.setAlpha(150);
        p.setPen(QPen(soft, 1.5 * scale, Qt::DashLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(11 * scale, 11.5 * scale), 7.5 * scale, 7.5 * scale);

        // Crisp inner contour
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawEllipse(QPointF(11 * scale, 11.5 * scale), 4.2 * scale, 4.2 * scale);

        // Small wand/brush accent at bottom-right
        p.drawLine(QPointF(16 * scale, 16.5 * scale), QPointF(20.5 * scale, 21 * scale));
    });
}

QIcon ThemeIcons::actionColorRange(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionColorRange"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        // Three stepped tonal/color circles inside a selection ring
        p.setPen(QPen(color, 1.5 * scale, Qt::DashLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(12 * scale, 12 * scale), 9 * scale, 9 * scale);

        p.setPen(QPen(color, 1.5 * scale, Qt::SolidLine));
        p.setBrush(color);
        p.drawEllipse(QPointF(12 * scale, 8.2 * scale), 2.5 * scale, 2.5 * scale);

        QColor mid = color;
        mid.setAlpha(150);
        p.setBrush(mid);
        p.drawEllipse(QPointF(8.5 * scale, 14.2 * scale), 2.5 * scale, 2.5 * scale);

        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(15.5 * scale, 14.2 * scale), 2.5 * scale, 2.5 * scale);
    });
}

QIcon ThemeIcons::actionModifySelection(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionModifySelection"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        // Dashed selection rect
        p.setPen(QPen(color, 1.6 * scale, Qt::DashLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(5.5 * scale, 5.5 * scale, 13 * scale, 13 * scale));

        // Outward expansion arrows at top-right & bottom-left
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(QPointF(15 * scale, 9 * scale), QPointF(20.5 * scale, 3.5 * scale));
        p.drawLine(QPointF(17 * scale, 3.5 * scale), QPointF(20.5 * scale, 3.5 * scale));
        p.drawLine(QPointF(20.5 * scale, 7 * scale), QPointF(20.5 * scale, 3.5 * scale));

        p.drawLine(QPointF(9 * scale, 15 * scale), QPointF(3.5 * scale, 20.5 * scale));
        p.drawLine(QPointF(3.5 * scale, 17 * scale), QPointF(3.5 * scale, 20.5 * scale));
        p.drawLine(QPointF(7 * scale, 20.5 * scale), QPointF(3.5 * scale, 20.5 * scale));
    });
}

// ============================================================================
// Layer Ordering & Merge
// ============================================================================

QIcon ThemeIcons::actionBringToFront(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionBringToFront"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Top boundary bar
        p.drawLine(QPointF(4 * scale, 4 * scale), QPointF(20 * scale, 4 * scale));

        // Upward arrow to top bar
        p.drawLine(QPointF(12 * scale, 19.5 * scale), QPointF(12 * scale, 7.5 * scale));
        p.drawLine(QPointF(8 * scale, 11.5 * scale), QPointF(12 * scale, 7.5 * scale));
        p.drawLine(QPointF(16 * scale, 11.5 * scale), QPointF(12 * scale, 7.5 * scale));

        // Lower layer hints
        QColor dim = color;
        dim.setAlpha(140);
        p.setPen(QPen(dim, 1.6 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(5 * scale, 15.5 * scale), QPointF(8.5 * scale, 15.5 * scale));
        p.drawLine(QPointF(15.5 * scale, 15.5 * scale), QPointF(19 * scale, 15.5 * scale));
    });
}

QIcon ThemeIcons::actionSendToBack(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionSendToBack"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Bottom boundary bar
        p.drawLine(QPointF(4 * scale, 20 * scale), QPointF(20 * scale, 20 * scale));

        // Downward arrow to bottom bar
        p.drawLine(QPointF(12 * scale, 4.5 * scale), QPointF(12 * scale, 16.5 * scale));
        p.drawLine(QPointF(8 * scale, 12.5 * scale), QPointF(12 * scale, 16.5 * scale));
        p.drawLine(QPointF(16 * scale, 12.5 * scale), QPointF(12 * scale, 16.5 * scale));

        // Upper layer hints
        QColor dim = color;
        dim.setAlpha(140);
        p.setPen(QPen(dim, 1.6 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(5 * scale, 8.5 * scale), QPointF(8.5 * scale, 8.5 * scale));
        p.drawLine(QPointF(15.5 * scale, 8.5 * scale), QPointF(19 * scale, 8.5 * scale));
    });
}

QIcon ThemeIcons::actionBringForward(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionBringForward"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Front highlighted square (top-left)
        p.setBrush(color);
        p.drawRoundedRect(QRectF(4 * scale, 4 * scale, 10.5 * scale, 10.5 * scale), 1.8 * scale, 1.8 * scale);

        // Back square (bottom-right)
        p.setBrush(Qt::NoBrush);
        QPainterPath back;
        back.moveTo(16.5 * scale, 9.5 * scale);
        back.lineTo(18.5 * scale, 9.5 * scale);
        back.quadTo(20 * scale, 9.5 * scale, 20 * scale, 11 * scale);
        back.lineTo(20 * scale, 18.5 * scale);
        back.quadTo(20 * scale, 20 * scale, 18.5 * scale, 20 * scale);
        back.lineTo(11 * scale, 20 * scale);
        back.quadTo(9.5 * scale, 20 * scale, 9.5 * scale, 18.5 * scale);
        back.lineTo(9.5 * scale, 16.5 * scale);
        p.drawPath(back);
    });
}

QIcon ThemeIcons::actionSendBackward(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionSendBackward"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Front stroked square (top-left)
        p.drawRoundedRect(QRectF(4 * scale, 4 * scale, 10.5 * scale, 10.5 * scale), 1.8 * scale, 1.8 * scale);

        // Back filled square (bottom-right L-region)
        QPainterPath back;
        back.moveTo(16.5 * scale, 9.5 * scale);
        back.lineTo(18.5 * scale, 9.5 * scale);
        back.quadTo(20 * scale, 9.5 * scale, 20 * scale, 11 * scale);
        back.lineTo(20 * scale, 18.5 * scale);
        back.quadTo(20 * scale, 20 * scale, 18.5 * scale, 20 * scale);
        back.lineTo(11 * scale, 20 * scale);
        back.quadTo(9.5 * scale, 20 * scale, 9.5 * scale, 18.5 * scale);
        back.lineTo(9.5 * scale, 16.5 * scale);
        back.lineTo(14.5 * scale, 16.5 * scale);
        back.quadTo(16.5 * scale, 16.5 * scale, 16.5 * scale, 14.5 * scale);
        back.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPath(back);
    });
}

QIcon ThemeIcons::actionMergeLayers(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionMergeLayers"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Top two converging paths
        p.drawLine(QPointF(5 * scale, 5 * scale), QPointF(12 * scale, 11 * scale));
        p.drawLine(QPointF(19 * scale, 5 * scale), QPointF(12 * scale, 11 * scale));

        // Downward stem + arrowhead
        p.drawLine(QPointF(12 * scale, 11 * scale), QPointF(12 * scale, 16.5 * scale));
        p.drawLine(QPointF(9 * scale, 13.5 * scale), QPointF(12 * scale, 16.5 * scale));
        p.drawLine(QPointF(15 * scale, 13.5 * scale), QPointF(12 * scale, 16.5 * scale));

        // Merged bottom layer bar
        p.setPen(QPen(color, 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(4 * scale, 19.5 * scale), QPointF(20 * scale, 19.5 * scale));
    });
}

QIcon ThemeIcons::actionFlatten(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionFlatten"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Downward press arrow
        p.drawLine(QPointF(12 * scale, 3.5 * scale), QPointF(12 * scale, 12.5 * scale));
        p.drawLine(QPointF(8.5 * scale, 9 * scale), QPointF(12 * scale, 12.5 * scale));
        p.drawLine(QPointF(15.5 * scale, 9 * scale), QPointF(12 * scale, 12.5 * scale));

        // Compressed layer stack at bottom
        p.drawLine(QPointF(5 * scale, 16 * scale), QPointF(19 * scale, 16 * scale));
        p.setPen(QPen(color, 2.2 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(4 * scale, 19.5 * scale), QPointF(20 * scale, 19.5 * scale));
    });
}

// ============================================================================
// Canvas & Image Ops
// ============================================================================

QIcon ThemeIcons::actionImageSize(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionImageSize"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Outer image frame
        p.drawRoundedRect(QRectF(3.5 * scale, 4.5 * scale, 17 * scale, 15 * scale), 2 * scale, 2 * scale);

        // Diagonal resize double-arrow
        p.drawLine(QPointF(7.5 * scale, 16.5 * scale), QPointF(16.5 * scale, 7.5 * scale));
        p.drawLine(QPointF(12.5 * scale, 7.5 * scale), QPointF(16.5 * scale, 7.5 * scale));
        p.drawLine(QPointF(16.5 * scale, 11.5 * scale), QPointF(16.5 * scale, 7.5 * scale));
        p.drawLine(QPointF(7.5 * scale, 12.5 * scale), QPointF(7.5 * scale, 16.5 * scale));
        p.drawLine(QPointF(11.5 * scale, 16.5 * scale), QPointF(7.5 * scale, 16.5 * scale));
    });
}

QIcon ThemeIcons::actionCanvasSize(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionCanvasSize"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.7 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Inner canvas rect
        p.drawRect(QRectF(8 * scale, 8 * scale, 8 * scale, 8 * scale));

        // 4 outward cardinal arrows
        // Top
        p.drawLine(QPointF(12 * scale, 6 * scale), QPointF(12 * scale, 2.5 * scale));
        p.drawLine(QPointF(10 * scale, 4.5 * scale), QPointF(12 * scale, 2.5 * scale));
        p.drawLine(QPointF(14 * scale, 4.5 * scale), QPointF(12 * scale, 2.5 * scale));
        // Bottom
        p.drawLine(QPointF(12 * scale, 18 * scale), QPointF(12 * scale, 21.5 * scale));
        p.drawLine(QPointF(10 * scale, 19.5 * scale), QPointF(12 * scale, 21.5 * scale));
        p.drawLine(QPointF(14 * scale, 19.5 * scale), QPointF(12 * scale, 21.5 * scale));
        // Left
        p.drawLine(QPointF(6 * scale, 12 * scale), QPointF(2.5 * scale, 12 * scale));
        p.drawLine(QPointF(4.5 * scale, 10 * scale), QPointF(2.5 * scale, 12 * scale));
        p.drawLine(QPointF(4.5 * scale, 14 * scale), QPointF(2.5 * scale, 12 * scale));
        // Right
        p.drawLine(QPointF(18 * scale, 12 * scale), QPointF(21.5 * scale, 12 * scale));
        p.drawLine(QPointF(19.5 * scale, 10 * scale), QPointF(21.5 * scale, 12 * scale));
        p.drawLine(QPointF(19.5 * scale, 14 * scale), QPointF(21.5 * scale, 12 * scale));
    });
}

QIcon ThemeIcons::actionTrim(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionTrim"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        // Inner trimmed bounds
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(7.5 * scale, 7.5 * scale, 9 * scale, 9 * scale));

        // 4 inward trim arrows
        p.drawLine(QPointF(2.5 * scale, 12 * scale), QPointF(6 * scale, 12 * scale));
        p.drawLine(QPointF(4.5 * scale, 10.2 * scale), QPointF(6 * scale, 12 * scale));
        p.drawLine(QPointF(4.5 * scale, 13.8 * scale), QPointF(6 * scale, 12 * scale));

        p.drawLine(QPointF(21.5 * scale, 12 * scale), QPointF(18 * scale, 12 * scale));
        p.drawLine(QPointF(19.5 * scale, 10.2 * scale), QPointF(18 * scale, 12 * scale));
        p.drawLine(QPointF(19.5 * scale, 13.8 * scale), QPointF(18 * scale, 12 * scale));

        p.drawLine(QPointF(12 * scale, 2.5 * scale), QPointF(12 * scale, 6 * scale));
        p.drawLine(QPointF(10.2 * scale, 4.5 * scale), QPointF(12 * scale, 6 * scale));
        p.drawLine(QPointF(13.8 * scale, 4.5 * scale), QPointF(12 * scale, 6 * scale));

        p.drawLine(QPointF(12 * scale, 21.5 * scale), QPointF(12 * scale, 18 * scale));
        p.drawLine(QPointF(10.2 * scale, 19.5 * scale), QPointF(12 * scale, 18 * scale));
        p.drawLine(QPointF(13.8 * scale, 19.5 * scale), QPointF(12 * scale, 18 * scale));
    });
}

QIcon ThemeIcons::actionRulers(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionRulers"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // L-shaped ruler
        QPainterPath lbar;
        lbar.moveTo(4 * scale, 20 * scale);
        lbar.lineTo(4 * scale, 4 * scale);
        lbar.lineTo(20 * scale, 4 * scale);
        p.drawPath(lbar);

        // Tick marks along top and left
        p.setPen(QPen(color, 1.5 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(8 * scale, 4 * scale), QPointF(8 * scale, 7 * scale));
        p.drawLine(QPointF(12 * scale, 4 * scale), QPointF(12 * scale, 8 * scale));
        p.drawLine(QPointF(16 * scale, 4 * scale), QPointF(16 * scale, 7 * scale));

        p.drawLine(QPointF(4 * scale, 8 * scale), QPointF(7 * scale, 8 * scale));
        p.drawLine(QPointF(4 * scale, 12 * scale), QPointF(8 * scale, 12 * scale));
        p.drawLine(QPointF(4 * scale, 16 * scale), QPointF(7 * scale, 16 * scale));
    });
}

QIcon ThemeIcons::actionGuides(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionGuides"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        QColor frame = color;
        frame.setAlpha(150);
        p.setPen(QPen(frame, 1.5 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(4 * scale, 4 * scale, 16 * scale, 16 * scale), 2 * scale, 2 * scale);

        // Guide crosshair lines
        p.setPen(QPen(color, 1.6 * scale, Qt::DashLine, Qt::RoundCap));
        p.drawLine(QPointF(10 * scale, 3 * scale), QPointF(10 * scale, 21 * scale));
        p.drawLine(QPointF(3 * scale, 14 * scale), QPointF(21 * scale, 14 * scale));
    });
}

QIcon ThemeIcons::actionSafeZones(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionSafeZones"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        // Outer frame
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(3.5 * scale, 5 * scale, 17 * scale, 14 * scale), 2 * scale, 2 * scale);

        // Inner safe zone dashed rect
        p.setPen(QPen(color, 1.5 * scale, Qt::DashLine, Qt::RoundCap));
        p.drawRect(QRectF(6.5 * scale, 8 * scale, 11 * scale, 8 * scale));
    });
}

// ============================================================================
// AI, Mockup & Effects
// ============================================================================

QIcon ThemeIcons::actionSparklesAi(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionSparklesAi"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(Qt::NoPen);
        p.setBrush(color);

        auto drawSparkle = [&](qreal cx, qreal cy, qreal r) {
            const qreal ir = r * 0.28;
            QPainterPath star;
            star.moveTo(cx * scale, (cy - r) * scale);
            star.quadTo((cx + ir) * scale, (cy - ir) * scale, (cx + r) * scale, cy * scale);
            star.quadTo((cx + ir) * scale, (cy + ir) * scale, cx * scale, (cy + r) * scale);
            star.quadTo((cx - ir) * scale, (cy + ir) * scale, (cx - r) * scale, cy * scale);
            star.quadTo((cx - ir) * scale, (cy - ir) * scale, cx * scale, (cy - r) * scale);
            star.closeSubpath();
            p.drawPath(star);
        };

        drawSparkle(10.0, 12.0, 7.2);
        drawSparkle(18.0, 6.0, 3.2);
        drawSparkle(17.5, 17.5, 2.2);
    });
}

QIcon ThemeIcons::actionMagicQuick(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionMagicQuick"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.4 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(color);

        QPainterPath bolt;
        bolt.moveTo(13.5 * scale, 3 * scale);
        bolt.lineTo(6 * scale, 13 * scale);
        bolt.lineTo(11.5 * scale, 13 * scale);
        bolt.lineTo(10.5 * scale, 21 * scale);
        bolt.lineTo(18 * scale, 11 * scale);
        bolt.lineTo(12.5 * scale, 11 * scale);
        bolt.closeSubpath();
        p.drawPath(bolt);
    });
}

QIcon ThemeIcons::actionMockup(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionMockup"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Isometric 3D cube/mockup frame
        QPainterPath hex;
        hex.moveTo(12 * scale, 3.5 * scale);
        hex.lineTo(19.5 * scale, 7.8 * scale);
        hex.lineTo(19.5 * scale, 16.2 * scale);
        hex.lineTo(12 * scale, 20.5 * scale);
        hex.lineTo(4.5 * scale, 16.2 * scale);
        hex.lineTo(4.5 * scale, 7.8 * scale);
        hex.closeSubpath();
        p.drawPath(hex);

        // Inner Y edges
        p.drawLine(QPointF(12 * scale, 12 * scale), QPointF(12 * scale, 20.5 * scale));
        p.drawLine(QPointF(12 * scale, 12 * scale), QPointF(4.5 * scale, 7.8 * scale));
        p.drawLine(QPointF(12 * scale, 12 * scale), QPointF(19.5 * scale, 7.8 * scale));
    });
}

QIcon ThemeIcons::actionAdjustments(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionAdjustments"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(12 * scale, 12 * scale), 8 * scale, 8 * scale);

        // Half-filled contrast semicircle (right half)
        QPainterPath half;
        half.moveTo(12 * scale, 4 * scale);
        half.arcTo(QRectF(4 * scale, 4 * scale, 16 * scale, 16 * scale), 90, -180);
        half.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPath(half);
    });
}

QIcon ThemeIcons::actionEffectsFx(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionEffectsFx"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 2.0 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Stylized 'f'
        QPainterPath f;
        f.moveTo(10.5 * scale, 6 * scale);
        f.quadTo(7.5 * scale, 5.5 * scale, 7.5 * scale, 8.5 * scale);
        f.lineTo(7.5 * scale, 18 * scale);
        p.drawPath(f);
        p.drawLine(QPointF(5 * scale, 11.5 * scale), QPointF(10 * scale, 11.5 * scale));

        // Stylized 'x'
        p.drawLine(QPointF(13 * scale, 11 * scale), QPointF(19 * scale, 18 * scale));
        p.drawLine(QPointF(19 * scale, 11 * scale), QPointF(13 * scale, 18 * scale));
    });
}

QIcon ThemeIcons::actionSliders(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionSliders"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap));

        auto drawSlider = [&](qreal y, qreal knobX) {
            p.setBrush(Qt::NoBrush);
            p.drawLine(QPointF(4 * scale, y * scale), QPointF((knobX - 2.4) * scale, y * scale));
            p.drawLine(QPointF((knobX + 2.4) * scale, y * scale), QPointF(20 * scale, y * scale));
            p.setBrush(color);
            p.drawEllipse(QPointF(knobX * scale, y * scale), 2.1 * scale, 2.1 * scale);
        };

        drawSlider(6.5, 9.0);
        drawSlider(12.0, 15.0);
        drawSlider(17.5, 10.5);
    });
}

// ============================================================================
// Panels, Tabs & Productivity
// ============================================================================

QIcon ThemeIcons::actionLayers(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionLayers"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.7 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Top diamond
        QPolygonF top;
        top << QPointF(12 * scale, 4 * scale) << QPointF(20 * scale, 8 * scale)
            << QPointF(12 * scale, 12 * scale) << QPointF(4 * scale, 8 * scale);
        p.drawPolygon(top);

        // Middle chevron
        QPainterPath mid;
        mid.moveTo(4 * scale, 12 * scale);
        mid.lineTo(12 * scale, 16 * scale);
        mid.lineTo(20 * scale, 12 * scale);
        p.drawPath(mid);

        // Bottom chevron
        QPainterPath bot;
        bot.moveTo(4 * scale, 16 * scale);
        bot.lineTo(12 * scale, 20 * scale);
        bot.lineTo(20 * scale, 16 * scale);
        p.drawPath(bot);
    });
}

QIcon ThemeIcons::actionInspector(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionInspector"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Window frame with right inspector sidebar
        p.drawRoundedRect(QRectF(3.5 * scale, 4.5 * scale, 17 * scale, 15 * scale), 2 * scale, 2 * scale);
        p.drawLine(QPointF(13.5 * scale, 4.5 * scale), QPointF(13.5 * scale, 19.5 * scale));

        // Property lines in right pane
        p.setPen(QPen(color, 1.5 * scale, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(15.5 * scale, 8.5 * scale), QPointF(18.5 * scale, 8.5 * scale));
        p.drawLine(QPointF(15.5 * scale, 12 * scale), QPointF(18.5 * scale, 12 * scale));
        p.drawLine(QPointF(15.5 * scale, 15.5 * scale), QPointF(18.5 * scale, 15.5 * scale));
    });
}

QIcon ThemeIcons::actionNavigator(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionNavigator"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(12 * scale, 12 * scale), 8.5 * scale, 8.5 * scale);

        // Compass needle diamond
        QPolygonF needle;
        needle << QPointF(15.8 * scale, 8.2 * scale)
               << QPointF(13.6 * scale, 13.6 * scale)
               << QPointF(8.2 * scale, 15.8 * scale)
               << QPointF(10.4 * scale, 10.4 * scale);
        p.setBrush(color);
        p.drawPolygon(needle);
    });
}

QIcon ThemeIcons::actionSwatches(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionSwatches"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.6 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

        p.setBrush(color);
        p.drawRoundedRect(QRectF(4.5 * scale, 4.5 * scale, 6.2 * scale, 6.2 * scale), 1.4 * scale, 1.4 * scale);

        QColor mid = color;
        mid.setAlpha(130);
        p.setBrush(mid);
        p.drawRoundedRect(QRectF(13.3 * scale, 4.5 * scale, 6.2 * scale, 6.2 * scale), 1.4 * scale, 1.4 * scale);
        p.drawRoundedRect(QRectF(4.5 * scale, 13.3 * scale, 6.2 * scale, 6.2 * scale), 1.4 * scale, 1.4 * scale);

        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(13.3 * scale, 13.3 * scale, 6.2 * scale, 6.2 * scale), 1.4 * scale, 1.4 * scale);
    });
}

QIcon ThemeIcons::actionCommandPalette(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionCommandPalette"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        p.drawRoundedRect(QRectF(3.5 * scale, 5 * scale, 17 * scale, 14 * scale), 2.2 * scale, 2.2 * scale);

        // >_ prompt
        p.drawLine(QPointF(7 * scale, 9.5 * scale), QPointF(10.5 * scale, 12 * scale));
        p.drawLine(QPointF(10.5 * scale, 12 * scale), QPointF(7 * scale, 14.5 * scale));
        p.drawLine(QPointF(12.5 * scale, 15 * scale), QPointF(17 * scale, 15 * scale));
    });
}

QIcon ThemeIcons::actionKeyboard(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionKeyboard"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(3 * scale, 6 * scale, 18 * scale, 12 * scale), 2 * scale, 2 * scale);

        // Key dots + spacebar
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        for (qreal x : {6.2, 9.4, 12.6, 15.8}) {
            p.drawRect(QRectF(x * scale, 9.2 * scale, 1.8 * scale, 1.8 * scale));
        }
        for (qreal x : {6.2, 15.8}) {
            p.drawRect(QRectF(x * scale, 13.5 * scale, 1.8 * scale, 1.8 * scale));
        }
        p.drawRect(QRectF(9.4 * scale, 13.7 * scale, 5.2 * scale, 1.6 * scale));
    });
}

QIcon ThemeIcons::actionLayerComps(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionLayerComps"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.7 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Front snapshot frame
        p.drawRoundedRect(QRectF(4 * scale, 7.5 * scale, 13 * scale, 12.5 * scale), 2 * scale, 2 * scale);

        // Stacked back card tab
        QPainterPath back;
        back.moveTo(8 * scale, 7.5 * scale);
        back.lineTo(8 * scale, 5.5 * scale);
        back.quadTo(8 * scale, 4 * scale, 9.5 * scale, 4 * scale);
        back.lineTo(18.5 * scale, 4 * scale);
        back.quadTo(20 * scale, 4 * scale, 20 * scale, 5.5 * scale);
        back.lineTo(20 * scale, 14.5 * scale);
        back.quadTo(20 * scale, 16 * scale, 18.5 * scale, 16 * scale);
        back.lineTo(17 * scale, 16 * scale);
        p.drawPath(back);

        // Snapshot lens/circle inside front frame
        p.drawEllipse(QPointF(10.5 * scale, 13.7 * scale), 2.5 * scale, 2.5 * scale);
    });
}

QIcon ThemeIcons::actionWebSlices(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionWebSlices"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(4 * scale, 4 * scale, 16 * scale, 16 * scale), 2 * scale, 2 * scale);

        // Slice grid lines
        p.setPen(QPen(color, 1.5 * scale, Qt::DashLine, Qt::RoundCap));
        p.drawLine(QPointF(11 * scale, 4 * scale), QPointF(11 * scale, 20 * scale));
        p.drawLine(QPointF(4 * scale, 12 * scale), QPointF(20 * scale, 12 * scale));

        // Top-left slice highlight badge
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRect(QRectF(5.5 * scale, 5.5 * scale, 3.5 * scale, 2.5 * scale));
    });
}

QIcon ThemeIcons::actionBatch(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionBatch"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.7 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        // Front document
        p.drawRoundedRect(QRectF(4 * scale, 7 * scale, 12 * scale, 13 * scale), 2 * scale, 2 * scale);

        // Back stacked sheet
        QPainterPath back;
        back.moveTo(8 * scale, 7 * scale);
        back.lineTo(8 * scale, 5 * scale);
        back.quadTo(8 * scale, 3.5 * scale, 9.5 * scale, 3.5 * scale);
        back.lineTo(18.5 * scale, 3.5 * scale);
        back.quadTo(20 * scale, 3.5 * scale, 20 * scale, 5 * scale);
        back.lineTo(20 * scale, 14.5 * scale);
        back.quadTo(20 * scale, 16 * scale, 18.5 * scale, 16 * scale);
        back.lineTo(16 * scale, 16 * scale);
        p.drawPath(back);

        // Play triangle inside front card
        QPolygonF play;
        play << QPointF(8.2 * scale, 10.8 * scale)
             << QPointF(12.8 * scale, 13.5 * scale)
             << QPointF(8.2 * scale, 16.2 * scale);
        p.setBrush(color);
        p.drawPolygon(play);
    });
}

QIcon ThemeIcons::actionHelp(const QColor& requestedColor)
{
    const QColor color = resolveIconColor(requestedColor);
    return cachedIcon(QStringLiteral("actionHelp"), color, [color](QPainter& p, int s) {
        const qreal scale = s / 24.0;
        p.setPen(QPen(color, 1.8 * scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(12 * scale, 12 * scale), 8.5 * scale, 8.5 * scale);

        // Question mark arc + stem
        QPainterPath qm;
        qm.moveTo(9.5 * scale, 9.5 * scale);
        qm.cubicTo(9.5 * scale, 7.2 * scale, 14.5 * scale, 7.2 * scale, 14.5 * scale, 9.8 * scale);
        qm.cubicTo(14.5 * scale, 11.4 * scale, 12 * scale, 11.8 * scale, 12 * scale, 13.6 * scale);
        p.drawPath(qm);

        // Dot
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(QPointF(12 * scale, 16.6 * scale), 1.15 * scale, 1.15 * scale);
    });
}

} // namespace cc
