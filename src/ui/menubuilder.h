#pragma once

#include <QMenu>
#include <QMenuBar>
#include <QObject>

namespace cc {

class ActionManager;
class I18nService;

/// Constrói e gerencia a barra de menus principal do CreatorCanvas.
/// Desacopla a hierarquia e re-tradução dos títulos de menus da MainWindow.
class MenuBuilder final : public QObject {
    Q_OBJECT
public:
    MenuBuilder(QMenuBar* menuBar, ActionManager* actions, QObject* parent = nullptr);
    ~MenuBuilder() override = default;

    void buildMenus(I18nService* i18n);
    void retranslate(I18nService* i18n);

    // Menus principais e submenus
    QMenu* fileMenu = nullptr;
    QMenu* openRecentMenu = nullptr;
    QMenu* exportMenu = nullptr;
    QMenu* editMenu = nullptr;
    QMenu* imageMenu = nullptr;
    QMenu* adjustmentsMenu = nullptr;
    QMenu* rotateCanvasMenu = nullptr;
    QMenu* filterMenu = nullptr;
    QMenu* artisticMenu = nullptr;
    QMenu* toneMenu = nullptr;
    QMenu* blurMenu = nullptr;
    QMenu* noiseMenu = nullptr;
    QMenu* distortMenu = nullptr;
    QMenu* selectMenu = nullptr;
    QMenu* modifyMenu = nullptr;
    QMenu* loadSelectionMenu = nullptr;
    QMenu* selectLassoMenu = nullptr;
    QMenu* selectMarqueeMenu = nullptr;
    QMenu* layerMenu = nullptr;
    QMenu* newLayerMenu = nullptr;
    QMenu* arrangeMenu = nullptr;
    QMenu* layerMaskMenu = nullptr;
    QMenu* mergeMenu = nullptr;
    QMenu* smartObjectMenu = nullptr;
    QMenu* versionsMenu = nullptr;
    QMenu* addShapeMenu = nullptr;
    QMenu* alignMenu = nullptr;
    QMenu* viewMenu = nullptr;
    QMenu* safeZoneMenu = nullptr;
    QMenu* panelsMenu = nullptr;
    QMenu* guidesMenu = nullptr;
    QMenu* zoomMenu = nullptr;
    QMenu* viewChannelsMenu = nullptr;
    QMenu* toolsMenu = nullptr;
    QMenu* selectionToolsMenu = nullptr;
    QMenu* retouchToolsMenu = nullptr;
    QMenu* createToolsMenu = nullptr;
    QMenu* macrosMenu = nullptr;
    QMenu* brushTypeMenu = nullptr;
    QMenu* retouchModeMenu = nullptr;
    QMenu* windowMenu = nullptr;
    QMenu* settingsMenu = nullptr;
    QMenu* helpMenu = nullptr;

private:
    QMenuBar* m_menuBar = nullptr;
    ActionManager* m_actions = nullptr;
};

} // namespace cc
