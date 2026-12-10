#include "menubuilder.h"

#include "actionmanager.h"
#include "localization/i18nservice.h"

namespace cc {

MenuBuilder::MenuBuilder(QMenuBar* menuBar, ActionManager* actions, QObject* parent)
    : QObject(parent)
    , m_menuBar(menuBar)
    , m_actions(actions)
{
}

void MenuBuilder::buildMenus(I18nService* i18n)
{
    if (!m_menuBar || !m_actions)
        return;

    // --- Arquivo ---
    fileMenu = m_menuBar->addMenu(QString());
    fileMenu->addAction(m_actions->newAction);
    fileMenu->addAction(m_actions->newFromClipboardAction);
    fileMenu->addAction(m_actions->duplicateDocumentAction);
    fileMenu->addAction(m_actions->openAction);
    openRecentMenu = fileMenu->addMenu(QString());
    fileMenu->addAction(m_actions->saveAction);
    fileMenu->addAction(m_actions->saveAsAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_actions->importAction);
    fileMenu->addAction(m_actions->exportAction);
    fileMenu->addAction(m_actions->exportDocumentPngAction);
    fileMenu->addAction(m_actions->exportSocialPackageAction);
    fileMenu->addAction(m_actions->batchAction);
    fileMenu->addAction(m_actions->dataMergeAction);
    fileMenu->addAction(m_actions->webSlicesAction);
    fileMenu->addAction(m_actions->workspaceLayoutAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_actions->revealInFolderAction);
    fileMenu->addAction(m_actions->copyPathAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_actions->quitAction);

    // --- Editar ---
    editMenu = m_menuBar->addMenu(QString());
    editMenu->addAction(m_actions->undoAction);
    editMenu->addAction(m_actions->redoAction);
    editMenu->addSeparator();
    editMenu->addAction(m_actions->copyAction);
    editMenu->addAction(m_actions->cutAction);
    editMenu->addAction(m_actions->pasteAction);
    editMenu->addAction(m_actions->pasteIntoAction);
    editMenu->addAction(m_actions->copyCanvasImageAction);
    editMenu->addSeparator();
    editMenu->addAction(m_actions->fillSelectionAction);
    editMenu->addAction(m_actions->contentAwareFillAction);
    editMenu->addAction(m_actions->strokeSelectionAction);
    editMenu->addAction(m_actions->clearSelectionAction);

    // --- Imagem ---
    imageMenu = m_menuBar->addMenu(QStringLiteral("Image"));
    imageMenu->addAction(m_actions->importAction);
    imageMenu->addAction(m_actions->exportAction);
    imageMenu->addSeparator();
    imageMenu->addAction(m_actions->flipHAction);
    imageMenu->addAction(m_actions->flipVAction);
    imageMenu->addAction(m_actions->rotateLeftAction);
    imageMenu->addAction(m_actions->rotateRightAction);
    imageMenu->addSeparator();
    imageMenu->addAction(m_actions->imageSizeAction);
    imageMenu->addAction(m_actions->canvasSizeAction);
    imageMenu->addAction(m_actions->trimCanvasAction);
    rotateCanvasMenu = imageMenu->addMenu(QString());
    rotateCanvasMenu->addAction(m_actions->rotateCanvasCwAction);
    rotateCanvasMenu->addAction(m_actions->rotateCanvasCcwAction);
    rotateCanvasMenu->addAction(m_actions->rotateCanvas180Action);
    imageMenu->addSeparator();
    imageMenu->addAction(m_actions->removeBgAiAction);
    imageMenu->addAction(m_actions->removeBgAiQuickAction);
    imageMenu->addAction(m_actions->mockupAction);
    imageMenu->addSeparator();
    imageMenu->addAction(m_actions->editInMiniPaintAction);
    adjustmentsMenu = imageMenu->addMenu(QStringLiteral("Adjustments"));
    for (QAction* act : m_actions->adjustmentActions)
        adjustmentsMenu->addAction(act);
    imageMenu->addSeparator();
    imageMenu->addAction(m_actions->mergeSelectedAction);
    imageMenu->addAction(m_actions->mergeVisibleAction);
    imageMenu->addAction(m_actions->flattenAction);

    // --- Filtros ---
    filterMenu = m_menuBar->addMenu(QStringLiteral("Filter"));
    artisticMenu = filterMenu->addMenu(QStringLiteral("Artistic & Color"));
    toneMenu = filterMenu->addMenu(QStringLiteral("Tone & Special Effects"));

    for (int i = 0; i < m_actions->filterActions.size(); ++i) {
        if (i < 8)
            artisticMenu->addAction(m_actions->filterActions[i]);
        else
            toneMenu->addAction(m_actions->filterActions[i]);
    }

    blurMenu = filterMenu->addMenu(QString());
    blurMenu->addAction(m_actions->blurGaussianAction);
    blurMenu->addAction(m_actions->blurMotionAction);
    noiseMenu = filterMenu->addMenu(QString());
    noiseMenu->addAction(m_actions->noiseAddAction);
    distortMenu = filterMenu->addMenu(QString());
    distortMenu->addAction(m_actions->distortTwirlAction);
    distortMenu->addAction(m_actions->distortPinchAction);
    distortMenu->addAction(m_actions->distortRippleAction);

    // --- Seleção ---
    selectMenu = m_menuBar->addMenu(QStringLiteral("Select"));
    selectMenu->addAction(m_actions->selectAllAction);
    selectMenu->addAction(m_actions->deselectAction);
    selectMenu->addAction(m_actions->invertSelectionAction);
    selectMenu->addAction(m_actions->reselectAction);
    selectMenu->addAction(m_actions->transformSelectionAction);
    selectMenu->addAction(m_actions->rotateSelectionCWAction);
    selectMenu->addAction(m_actions->rotateSelectionCCWAction);
    selectMenu->addSeparator();
    selectMenu->addAction(m_actions->saveSelectionAction);
    loadSelectionMenu = selectMenu->addMenu(QString());
    selectMenu->addSeparator();
    selectMenu->addAction(m_actions->lassoPolygonalAction);
    selectMenu->addAction(m_actions->lassoFeatherAction);
    selectMenu->addAction(m_actions->lassoMagneticAction);
    selectMenu->addAction(m_actions->lassoMagneticRadiusAction);
    selectMenu->addSeparator();
    // Marquee geometry constraints + numeric rect/ellipse
    selectMenu->addAction(m_actions->marqueeFixedRatioAction);
    selectMenu->addAction(m_actions->marqueeFixedSizeAction);
    selectMenu->addAction(m_actions->marqueeFixedClearAction);
    selectMenu->addAction(m_actions->marqueeNumericAction);
    selectMenu->addSeparator();
    selectMenu->addAction(m_actions->selectionOpsAction);

    modifyMenu = selectMenu->addMenu(QStringLiteral("Modify"));
    for (QAction* act : m_actions->modifyActions) {
        modifyMenu->addAction(act);
    }
    selectMenu->addAction(m_actions->colorRangeAction);
    selectMenu->addSeparator();
    selectMenu->addAction(m_actions->selectSubjectAction);
    selectMenu->addAction(m_actions->refineEdgeAction);

    // --- Camada ---
    layerMenu = m_menuBar->addMenu(QString());
    layerMenu->addAction(m_actions->backgroundsAction);
    layerMenu->addAction(m_actions->addTextAction);
    layerMenu->addAction(m_actions->addFillLayerAction);
    layerMenu->addAction(m_actions->addAdjustmentLayerAction);

    addShapeMenu = layerMenu->addMenu(QString());
    addShapeMenu->addAction(m_actions->addRectAction);
    addShapeMenu->addAction(m_actions->addRoundedRectAction);
    addShapeMenu->addAction(m_actions->addEllipseAction);
    addShapeMenu->addAction(m_actions->addLineAction);
    addShapeMenu->addAction(m_actions->addArrowRightAction);
    addShapeMenu->addAction(m_actions->addArrowCurvedAction);
    addShapeMenu->addAction(m_actions->addStarAction);
    addShapeMenu->addAction(m_actions->addBadgeAction);
    addShapeMenu->addAction(m_actions->addSpeechBubbleAction);
    addShapeMenu->addAction(m_actions->addHeartAction);
    addShapeMenu->addSeparator();
    for (QAction* act : m_actions->addNewShapeActions) {
        addShapeMenu->addAction(act);
    }

    alignMenu = layerMenu->addMenu(QString());
    alignMenu->addAction(m_actions->alignLeftAction);
    alignMenu->addAction(m_actions->alignCenterXAction);
    alignMenu->addAction(m_actions->alignRightAction);
    alignMenu->addSeparator();
    alignMenu->addAction(m_actions->alignTopAction);
    alignMenu->addAction(m_actions->alignCenterYAction);
    alignMenu->addAction(m_actions->alignBottomAction);
    alignMenu->addSeparator();
    alignMenu->addAction(m_actions->alignCenterBothAction);
    alignMenu->addAction(m_actions->centerOnCanvasAction);
    alignMenu->addSeparator();
    alignMenu->addAction(m_actions->distributeHAction);
    alignMenu->addAction(m_actions->distributeVAction);

    layerMenu->addSeparator();
    layerMenu->addAction(m_actions->groupAction);
    layerMenu->addAction(m_actions->ungroupAction);
    layerMenu->addSeparator();
    layerMenu->addAction(m_actions->mergeSelectedAction);
    layerMenu->addAction(m_actions->mergeDownAction);
    layerMenu->addAction(m_actions->mergeVisibleAction);
    layerMenu->addAction(m_actions->flattenAction);
    layerMenu->addSeparator();
    layerMenu->addAction(m_actions->layerCompsAction);
    layerMenu->addAction(m_actions->documentCheckpointAction);
    layerMenu->addAction(m_actions->restoreCheckpointAction);
    layerMenu->addSeparator();
    layerMenu->addAction(m_actions->textBehindSubjectAction);
    layerMenu->addSeparator();
    layerMenu->addAction(m_actions->lockLayerAction);
    layerMenu->addAction(m_actions->createClippingMaskAction);
    layerMenu->addAction(m_actions->releaseClippingMaskAction);
    layerMenu->addSeparator();
    // Máscara de camada (alphaMask): inverter / aplicar / remover / extrair.
    layerMenu->addAction(m_actions->invertMaskAction);
    layerMenu->addAction(m_actions->applyMaskAction);
    layerMenu->addAction(m_actions->removeMaskAction);
    layerMenu->addAction(m_actions->maskToSelectionAction);
    layerMenu->addAction(m_actions->disableMaskAction);
    layerMenu->addAction(m_actions->editMaskAction);
    layerMenu->addAction(m_actions->viewMaskAction);
    layerMenu->addAction(m_actions->editChannelAction);
    layerMenu->addAction(m_actions->maskFeatherAction);
    layerMenu->addAction(m_actions->maskDensityAction);
    layerMenu->addAction(m_actions->maskFromLayerAlphaAction);
    layerMenu->addSeparator();
    // Copiar/colar estilo de camada (blend, opacidade, efeitos...)
    layerMenu->addAction(m_actions->copyStyleAction);
    layerMenu->addAction(m_actions->pasteStyleAction);
    layerMenu->addSeparator();
    layerMenu->addAction(m_actions->editNotesAction);
    layerMenu->addSeparator();
    layerMenu->addAction(m_actions->duplicateLayerAction);
    layerMenu->addAction(m_actions->rasterizeLayerAction);
    layerMenu->addSeparator();
    // Exportação rápida da camada: antes só existia no menu de contexto.
    layerMenu->addAction(m_actions->quickExportLayerPngAction);
    layerMenu->addSeparator();
    layerMenu->addAction(m_actions->deleteAction);

    // --- Exibir ---
    viewMenu = m_menuBar->addMenu(QString());
    viewMenu->addAction(m_actions->zoomInAction);
    viewMenu->addAction(m_actions->zoomOutAction);
    viewMenu->addAction(m_actions->zoomFitAction);
    viewMenu->addAction(m_actions->zoomToSelectionAction);
    viewMenu->addSeparator();
    viewMenu->addAction(m_actions->quickMaskAction);
    viewMenu->addSeparator();
    viewMenu->addAction(m_actions->channelsSoloAction);
    viewMenu->addAction(m_actions->channelsOpacityAction);
    viewMenu->addSeparator();
    viewMenu->addAction(m_actions->toggleGridAction);
    viewMenu->addAction(m_actions->toggleSnapAction);
    viewMenu->addAction(m_actions->toggleRulersAction);
    viewMenu->addAction(m_actions->toggleHistoryAction);
    guidesMenu = viewMenu->addMenu(QString());
    guidesMenu->addAction(m_actions->toggleGuidesAction);
    guidesMenu->addAction(m_actions->newGuideAction);
    guidesMenu->addAction(m_actions->clearGuidesAction);
    viewMenu->addSeparator();

    safeZoneMenu = viewMenu->addMenu(QString());
    safeZoneMenu->addAction(m_actions->safeNoneAction);
    safeZoneMenu->addAction(m_actions->safeYouTubeAction);
    safeZoneMenu->addAction(m_actions->safeInstagramAction);
    safeZoneMenu->addAction(m_actions->safeTikTokAction);
    viewMenu->addSeparator();
    viewMenu->addAction(m_actions->accessibilityCheckAction);

    panelsMenu = viewMenu->addMenu(QString());
    panelsMenu->addAction(m_actions->simpleWorkspaceAction);
    panelsMenu->addAction(m_actions->toggleToolsBarAction);
    panelsMenu->addAction(m_actions->toggleRightPanelAction);
    panelsMenu->addSeparator();
    panelsMenu->addAction(m_actions->toggleLayersDockAction);
    panelsMenu->addAction(m_actions->toggleChannelsDockAction);
    panelsMenu->addAction(m_actions->toggleTextDockAction);
    panelsMenu->addAction(m_actions->toggleShapeDockAction);
    panelsMenu->addAction(m_actions->toggleImageDockAction);
    panelsMenu->addAction(m_actions->toggleNavigatorAction);
    panelsMenu->addAction(m_actions->toggleSwatchesAction);

    // --- Ferramentas ---
    toolsMenu = m_menuBar->addMenu(QString());
    selectionToolsMenu = toolsMenu->addMenu(QString());
    selectionToolsMenu->addAction(m_actions->toolSelectAction);
    selectionToolsMenu->addAction(m_actions->toolMarqueeAction);
    selectionToolsMenu->addAction(m_actions->toolLassoAction);
    selectionToolsMenu->addAction(m_actions->toolScissorsAction);
    selectionToolsMenu->addAction(m_actions->toolWandAction);
    selectionToolsMenu->addAction(m_actions->toolCropAction);

    retouchToolsMenu = toolsMenu->addMenu(QString());
    retouchToolsMenu->addAction(m_actions->toolPaintAction);
    retouchToolsMenu->addAction(m_actions->toolGradientAction);
    retouchToolsMenu->addAction(m_actions->toolFloodAction);
    retouchToolsMenu->addAction(m_actions->toolCloneAction);
    retouchToolsMenu->addAction(m_actions->toolRetouchAction);
    retouchToolsMenu->addAction(m_actions->toolHealingAction);
    retouchToolsMenu->addAction(m_actions->toolEyedropperAction);

    createToolsMenu = toolsMenu->addMenu(QString());
    createToolsMenu->addAction(m_actions->addTextAction);
    createToolsMenu->addAction(m_actions->toolPenAction);
    createToolsMenu->addAction(m_actions->toolVectorNodesAction);
    createToolsMenu->addAction(m_actions->addRectAction);

    toolsMenu->addSeparator();
    toolsMenu->addAction(m_actions->macroStartAction);
    toolsMenu->addAction(m_actions->macroStopAction);
    toolsMenu->addAction(m_actions->macroReplayAction);
    toolsMenu->addAction(m_actions->macroClearAction);
    toolsMenu->addAction(m_actions->macroRunScriptAction);

    // --- Janela ---
    windowMenu = m_menuBar->addMenu(QStringLiteral("Window"));
    windowMenu->addSeparator();
    windowMenu->addAction(m_actions->newTabAction);
    windowMenu->addAction(m_actions->openInNewTabAction);
    windowMenu->addAction(m_actions->closeTabAction);
    windowMenu->addAction(m_actions->nextTabAction);
    windowMenu->addAction(m_actions->previousTabAction);
    windowMenu->addAction(m_actions->closeOtherTabsAction);
    windowMenu->addAction(m_actions->closeAllTabsAction);
    windowMenu->addSeparator();
    windowMenu->addAction(m_actions->toggleAdvancedModeAction);
    windowMenu->addAction(m_actions->toggleLayersDockAction);
    windowMenu->addAction(m_actions->toggleTextDockAction);
    windowMenu->addAction(m_actions->toggleShapeDockAction);
    windowMenu->addAction(m_actions->toggleImageDockAction);
    windowMenu->addAction(m_actions->toggleNavigatorAction);
    windowMenu->addAction(m_actions->toggleSwatchesAction);
    windowMenu->addAction(m_actions->toggleHistoryAction);

    // --- Configurações & Ajuda ---
    settingsMenu = m_menuBar->addMenu(QString());
    settingsMenu->addAction(m_actions->settingsAction);
    settingsMenu->addAction(m_actions->shortcutsAction);

    helpMenu = m_menuBar->addMenu(QString());
    helpMenu->addAction(m_actions->commandPaletteAction);
    helpMenu->addAction(m_actions->quickReferenceAction);
    helpMenu->addAction(m_actions->quickTourAction);
    helpMenu->addAction(m_actions->startScreenAction);
    helpMenu->addAction(m_actions->sampleProjectsAction);
    helpMenu->addSeparator();
    helpMenu->addAction(m_actions->aboutAction);
    helpMenu->addAction(m_actions->aboutQtAction);

    retranslate(i18n);
}

void MenuBuilder::retranslate(I18nService* i18n)
{
    if (!i18n)
        return;

    if (fileMenu)
        fileMenu->setTitle(i18n->t("common", "menu.file"));
    if (openRecentMenu)
        openRecentMenu->setTitle(i18n->t("common", "menu.file.openRecent"));
    if (editMenu)
        editMenu->setTitle(i18n->t("common", "menu.edit"));
    if (imageMenu)
        imageMenu->setTitle(i18n->t("common", "menu.image"));
    if (rotateCanvasMenu)
        rotateCanvasMenu->setTitle(i18n->t("common", "menu.image.rotateCanvas"));
    if (filterMenu)
        filterMenu->setTitle(i18n->t("common", "menu.filter"));
    if (artisticMenu)
        artisticMenu->setTitle(i18n->t("editor", "filters.artistic"));
    if (toneMenu)
        toneMenu->setTitle(i18n->t("editor", "filters.tone"));
    if (blurMenu)
        blurMenu->setTitle(i18n->t("editor", "filters.blurMenu"));
    if (noiseMenu)
        noiseMenu->setTitle(i18n->t("editor", "filters.noiseMenu"));
    if (distortMenu)
        distortMenu->setTitle(i18n->t("editor", "filters.distortMenu"));
    if (selectMenu)
        selectMenu->setTitle(i18n->t("common", "menu.select"));
    if (modifyMenu)
        modifyMenu->setTitle(i18n->t("editor", "selection.modify.title"));
    if (loadSelectionMenu)
        loadSelectionMenu->setTitle(i18n->t("editor", "selection.loadMenu"));
    if (layerMenu)
        layerMenu->setTitle(i18n->t("common", "menu.layer"));
    if (addShapeMenu)
        addShapeMenu->setTitle(i18n->t("common", "menu.layer.addShape"));
    if (alignMenu)
        alignMenu->setTitle(i18n->t("common", "menu.layer.align"));
    if (viewMenu)
        viewMenu->setTitle(i18n->t("common", "menu.view"));
    if (safeZoneMenu)
        safeZoneMenu->setTitle(i18n->t("common", "menu.view.safeZones"));
    if (panelsMenu)
        panelsMenu->setTitle(i18n->t("common", "menu.view.panels"));
    if (guidesMenu)
        guidesMenu->setTitle(i18n->t("editor", "guides.title"));
    if (toolsMenu)
        toolsMenu->setTitle(i18n->t("editor", "tools.title"));
    if (selectionToolsMenu)
        selectionToolsMenu->setTitle(i18n->t("common", "menu.tools.selection"));
    if (retouchToolsMenu)
        retouchToolsMenu->setTitle(i18n->t("common", "menu.tools.retouch"));
    if (createToolsMenu)
        createToolsMenu->setTitle(i18n->t("common", "menu.tools.create"));
    if (windowMenu)
        windowMenu->setTitle(i18n->t("common", "menu.window"));
    if (settingsMenu)
        settingsMenu->setTitle(i18n->t("common", "menu.settings"));
    if (helpMenu)
        helpMenu->setTitle(i18n->t("common", "menu.help"));
}

} // namespace cc
