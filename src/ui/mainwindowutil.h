#pragma once

#include <QImage>
#include <QString>

class QAction;
class QWidget;

namespace cc {

class Document;

/// Helpers outrora anónimos em mainwindow.cpp, agora partilhados e testáveis.
QString withPngSuffix(QString path);
QImage generateThumbnail(const Document& doc);
void warnDuplicateShortcuts(const QWidget* window);

/// Decisões puras do layout responsivo, extraídas de MainWindow::updateResponsiveLayout
/// para poderem ser testadas sem construir widgets.
struct ResponsivePlan {
    bool ultraCompact = false;
    int dockWidth = 0;
    bool tabbedOnboarding = false;
    bool minimalStatus = false;
    bool narrowTools = false;
    int verticalIconSize = 0;
    int compactIconSize = 0;
    int quickIconSize = 0;
    bool compactToolOptions = false;
};

ResponsivePlan computeResponsivePlan(int width, int height);

} // namespace cc
