#include "mainwindowutil.h"

#include "core/Document.h"
#include "rendering/CanvasRenderer.h"
#include "ui/designtokens.h"

#include <QAction>
#include <QHash>
#include <QPainter>
#include <QWidget>

namespace cc {

QString withPngSuffix(QString path)
{
    if (!path.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive))
        path += QStringLiteral(".png");
    return path;
}

QImage generateThumbnail(const Document& doc)
{
    if (doc.width() <= 0 || doc.height() <= 0)
        return {};

    constexpr int maxThumbW = 320;
    constexpr int maxThumbH = 180;
    const double scale = qMin(static_cast<double>(maxThumbW) / doc.width(),
                              static_cast<double>(maxThumbH) / doc.height());
    const int thumbW = qMax(1, static_cast<int>(std::round(doc.width() * scale)));
    const int thumbH = qMax(1, static_cast<int>(std::round(doc.height() * scale)));

    QImage thumb(thumbW, thumbH, QImage::Format_ARGB32_Premultiplied);
    thumb.fill(Qt::transparent);
    {
        QPainter p(&thumb);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        QTransform t;
        t.scale(scale, scale);
        RenderOptions opt;
        opt.drawCheckerboard = false;
        opt.canvasBorder = Qt::transparent;
        renderDocument(doc, &p, t, opt);
    }
    return thumb;
}

void warnDuplicateShortcuts(const QWidget* window)
{
    if (!window)
        return;
    QHash<QString, QAction*> seen;
    for (QAction* action : window->findChildren<QAction*>()) {
        if (!action || action->shortcut().isEmpty())
            continue;
        const QString key = action->shortcut().toString(QKeySequence::PortableText);
        if (key.isEmpty())
            continue;
        if (seen.contains(key) && seen.value(key) != action) {
            qWarning() << "[Shortcuts] atalho ambíguo" << key
                       << "em" << seen.value(key)->text()
                       << "e" << action->text();
        } else {
            seen.insert(key, action);
        }
    }
}

ResponsivePlan computeResponsivePlan(int width, int height)
{
    ResponsivePlan plan;
    // The application minimum window width is 800 px, so the XS breakpoint
    // is not reachable in practice. Treat the 800 px layout as compact too.
    plan.ultraCompact = width <= Design::UltraCompactWidth;
    plan.dockWidth = Design::dockWidth(width);
    plan.tabbedOnboarding = plan.ultraCompact || height < 760;
    plan.minimalStatus = width < 1100 || height < 680;
    plan.narrowTools = width < Design::BreakSM
                       || (height < 760 && width < 1300);
    plan.verticalIconSize = height < 800
                               ? qBound(16, height / 40, 20)
                               : Design::iconSize(width);
    plan.compactIconSize = qBound(18, Design::iconSize(width) - 2, 24);
    plan.quickIconSize = qBound(18, Design::iconSize(width), 24);
    plan.compactToolOptions = width < 1100;
    return plan;
}

} // namespace cc
