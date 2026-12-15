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
    exportMenu = fileMenu->addMenu(QString());
    exportMenu->addAction(m_actions->exportAction);
    exportMenu->addAction(m_actions->exportDocumentPngAction);
    exportMenu->addAction(m_actions->exportSocialPackageAction);
    exportMenu->addAction(m_actions->batchAction);
    exportMenu->addAction(m_actions->dataMergeAction);
    exportMenu->addAction(m_actions->webSlicesAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_actions->workspaceLayoutAction);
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
    imageMenu->addAction(m_actions->flipHAction);
    imageMenu->addAction(m_actions->flipVAction);
    imageMenu->addAction(m_actions->rotateLeftAction);
    imageMenu->addAction(m_actions->rotateRightAction);
    imageMenu->addSeparator();
    imageMenu->addAction(m_actions->imageSizeAction);
    imageMenu->addAction(m_actions->canvasSizeAction);
    imageMenu->addAction(m_actions->trimCanvasAction);
    imageMenu->addAction(m_actions->contentAwareScaleAction);
    rotateCanvasMenu = imageMenu->addMenu(QString());
    rotateCanvasMenu->addAction(m_actions->rotateCanvasCwAction);
    rotateCanvasMenu->addAction(m_actions->rotateCanvasCcwAction);
    rotateCanvasMenu->addAction(m_actions->rotateCanvas180Action);
    imageMenu->addSeparator();
    imageMenu->addAction(m_actions->removeBgAiAction);
    imageMenu->addAction(m_actions->removeBgAiQuickAction);
    imageMenu->addAction(m_actions->mockupAction);
    imageMenu->addSeparator();
    adjustmentsMenu = imageMenu->addMenu(QStringLiteral("Adjustments"));
    for (QAction* act : m_actions->adjustmentActions)
        adjustmentsMenu->addAction(act);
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
    filterMenu->addSeparator();
    filterMenu->addAction(m_actions->toolLiquifyAction);

    // --- Seleção ---
    selectMenu = m_menuBar->addMenu(QStringLiteral("Select"));
    selectMenu->addAction(m_actions->selectAllAction);
    selectMenu->addAction(m_actions->deselectAction);
    selectMenu->addAction(m_actions->invertSelectionAction);
    selectMenu->addAction(m_actions->reselectAction);
    selectMenu->addSeparator();
    selectMenu->addAction(m_actions->saveSelectionAction);
    loadSelectionMenu = selectMenu->addMenu(QString());
    selectMenu->addSeparator();
    selectMenu->addAction(m_actions->selectSubjectAction);
    selectMenu->addAction(m_actions->refineEdgeAction);
    selectMenu->addAction(m_actions->colorRangeAction);
    selectMenu->addSeparator();
    // Modificar: ops de forma da seleção (expandir, suavizar, transformar…)
    modifyMenu = selectMenu->addMenu(QStringLiteral("Modify"));
    for (QAction* act : m_actions->modifyActions) {
        modifyMenu->addAction(act);
    }
    modifyMenu->addSeparator();
    modifyMenu->addAction(m_actions->selectionOpsAction);
    modifyMenu->addAction(m_actions->transformSelectionAction);
    modifyMenu->addAction(m_actions->rotateSelectionCWAction);
    modifyMenu->addAction(m_actions->rotateSelectionCCWAction);
    selectMenu->addSeparator();
    // Laço: modos + ajustes finos num sítio só.
    selectLassoMenu = selectMenu->addMenu(QString());
    selectLassoMenu->addAction(m_actions->lassoPolygonalAction);
    selectLassoMenu->addAction(m_actions->lassoMagneticAction);
    selectLassoMenu->addSeparator();
    selectLassoMenu->addAction(m_actions->lassoFeatherAction);
    selectLassoMenu->addAction(m_actions->lassoMagneticRadiusAction);
    // Marquee: geometria fixa + seleção numérica.
    selectMarqueeMenu = selectMenu->addMenu(QString());
    selectMarqueeMenu->addAction(m_actions->marqueeFixedRatioAction);
    selectMarqueeMenu->addAction(m_actions->marqueeFixedSizeAction);
    selectMarqueeMenu->addAction(m_actions->marqueeFixedClearAction);
    selectMarqueeMenu->addSeparator();
    selectMarqueeMenu->addAction(m_actions->marqueeNumericAction);

    // --- Camada ---
    // Organizado por tarefa (antes: ~38 itens soltos numa pilha só):
    //   Nova ▸ · Duplicar · Organizar ▸ · Máscara ▸ · Mesclar ▸ ·
    //   Rasterizar · Estilo · Versões ▸ · Notas · Exportar PNG · Excluir
    layerMenu = m_menuBar->addMenu(QString());

    newLayerMenu = layerMenu->addMenu(QString());
    newLayerMenu->addAction(m_actions->backgroundsAction);
    newLayerMenu->addAction(m_actions->addTextAction);
    newLayerMenu->addAction(m_actions->addFillLayerAction);
    newLayerMenu->addAction(m_actions->addAdjustmentLayerAction);
    newLayerMenu->addSeparator();
    addShapeMenu = newLayerMenu->addMenu(QString());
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
    layerMenu->addAction(m_actions->duplicateLayerAction);
    layerMenu->addSeparator();

    arrangeMenu = layerMenu->addMenu(QString());
    arrangeMenu->addAction(m_actions->groupAction);
    arrangeMenu->addAction(m_actions->ungroupAction);
    arrangeMenu->addSeparator();
    alignMenu = arrangeMenu->addMenu(QString());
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
    arrangeMenu->addSeparator();
    arrangeMenu->addAction(m_actions->textBehindSubjectAction);
    arrangeMenu->addAction(m_actions->lockLayerAction);

    layerMaskMenu = layerMenu->addMenu(QString());
    layerMaskMenu->addAction(m_actions->createClippingMaskAction);
    layerMaskMenu->addAction(m_actions->releaseClippingMaskAction);
    layerMaskMenu->addSeparator();
    // Máscara de camada (alphaMask): inverter / aplicar / remover / extrair.
    layerMaskMenu->addAction(m_actions->invertMaskAction);
    layerMaskMenu->addAction(m_actions->applyMaskAction);
    layerMaskMenu->addAction(m_actions->removeMaskAction);
    layerMaskMenu->addAction(m_actions->maskToSelectionAction);
    layerMaskMenu->addAction(m_actions->disableMaskAction);
    layerMaskMenu->addSeparator();
    layerMaskMenu->addAction(m_actions->editMaskAction);
    layerMaskMenu->addAction(m_actions->viewMaskAction);
    layerMaskMenu->addAction(m_actions->editChannelAction);
    layerMaskMenu->addSeparator();
    layerMaskMenu->addAction(m_actions->maskFeatherAction);
    layerMaskMenu->addAction(m_actions->maskDensityAction);
    layerMaskMenu->addAction(m_actions->maskFromLayerAlphaAction);
    layerMenu->addSeparator();

    mergeMenu = layerMenu->addMenu(QString());
    mergeMenu->addAction(m_actions->mergeSelectedAction);
    mergeMenu->addAction(m_actions->mergeDownAction);
    mergeMenu->addAction(m_actions->mergeVisibleAction);
    mergeMenu->addSeparator();
    mergeMenu->addAction(m_actions->flattenAction);
    smartObjectMenu = layerMenu->addMenu(QString());
    smartObjectMenu->addAction(m_actions->smartConvertAction);
    smartObjectMenu->addAction(m_actions->smartEditAction);
    smartObjectMenu->addAction(m_actions->smartUpdateAction);
    smartObjectMenu->addAction(m_actions->smartResetAction);
    layerMenu->addAction(m_actions->rasterizeLayerAction);
    layerMenu->addSeparator();

    // Copiar/colar estilo de camada (blend, opacidade, efeitos...)
    layerMenu->addAction(m_actions->copyStyleAction);
    layerMenu->addAction(m_actions->pasteStyleAction);
    layerMenu->addSeparator();

    versionsMenu = layerMenu->addMenu(QString());
    versionsMenu->addAction(m_actions->layerCompsAction);
    versionsMenu->addAction(m_actions->documentCheckpointAction);
    versionsMenu->addAction(m_actions->restoreCheckpointAction);
    layerMenu->addAction(m_actions->editNotesAction);
    layerMenu->addSeparator();
    // Exportação rápida da camada: antes só existia no menu de contexto.
    layerMenu->addAction(m_actions->quickExportLayerPngAction);
    layerMenu->addSeparator();
    layerMenu->addAction(m_actions->deleteAction);

    // --- Exibir ---
    viewMenu = m_menuBar->addMenu(QString());
    zoomMenu = viewMenu->addMenu(QString());
    zoomMenu->addAction(m_actions->zoomInAction);
    zoomMenu->addAction(m_actions->zoomOutAction);
    zoomMenu->addAction(m_actions->zoomFitAction);
    zoomMenu->addAction(m_actions->zoomToSelectionAction);
    zoomMenu->addSeparator();
    zoomMenu->addAction(m_actions->toolHandAction);
    zoomMenu->addAction(m_actions->toolZoomAction);
    viewMenu->addSeparator();
    viewMenu->addAction(m_actions->quickMaskAction);
    viewChannelsMenu = viewMenu->addMenu(QString());
    viewChannelsMenu->addAction(m_actions->channelsSoloAction);
    viewChannelsMenu->addAction(m_actions->channelsOpacityAction);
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
    selectionToolsMenu->addAction(m_actions->toolQuickSelectAction);
    selectionToolsMenu->addAction(m_actions->toolTypeMaskAction);
    selectionToolsMenu->addAction(m_actions->toolCropAction);

    retouchToolsMenu = toolsMenu->addMenu(QString());
    retouchToolsMenu->addAction(m_actions->toolPaintAction);
    retouchToolsMenu->addAction(m_actions->toolGradientAction);
    retouchToolsMenu->addAction(m_actions->toolFloodAction);
    retouchToolsMenu->addAction(m_actions->toolCloneAction);
    retouchToolsMenu->addAction(m_actions->toolRetouchAction);
    retouchToolsMenu->addAction(m_actions->toolHealingAction);
    retouchToolsMenu->addAction(m_actions->toolEyedropperAction);
    retouchToolsMenu->addAction(m_actions->toolHistoryBrushAction);
    retouchToolsMenu->addAction(m_actions->toolLiquifyAction);
    retouchToolsMenu->addSeparator();
    brushTypeMenu = retouchToolsMenu->addMenu(QString());
    for (QAction* act : m_actions->paintBrushActions)
        brushTypeMenu->addAction(act);
    retouchModeMenu = retouchToolsMenu->addMenu(QString());
    for (QAction* act : m_actions->retouchModeActions)
        retouchModeMenu->addAction(act);

    createToolsMenu = toolsMenu->addMenu(QString());
    createToolsMenu->addAction(m_actions->addTextAction);
    createToolsMenu->addAction(m_actions->toolPenAction);
    createToolsMenu->addAction(m_actions->toolVectorNodesAction);
    createToolsMenu->addAction(m_actions->addRectAction);
    createToolsMenu->addAction(m_actions->toolFrameAction);

    macrosMenu = toolsMenu->addMenu(QString());
    macrosMenu->addAction(m_actions->macroStartAction);
    macrosMenu->addAction(m_actions->macroStopAction);
    macrosMenu->addAction(m_actions->macroReplayAction);
    macrosMenu->addAction(m_actions->macroClearAction);
    macrosMenu->addSeparator();
    macrosMenu->addAction(m_actions->macroRunScriptAction);

    // --- Janela ---
    windowMenu = m_menuBar->addMenu(QStringLiteral("Window"));
    windowMenu->addAction(m_actions->newTabAction);
    windowMenu->addAction(m_actions->openInNewTabAction);
    windowMenu->addAction(m_actions->closeTabAction);
    windowMenu->addAction(m_actions->nextTabAction);
    windowMenu->addAction(m_actions->previousTabAction);
    windowMenu->addAction(m_actions->closeOtherTabsAction);
    windowMenu->addAction(m_actions->closeAllTabsAction);
    windowMenu->addSeparator();
    windowMenu->addAction(m_actions->toggleAdvancedModeAction);
    // Toggles de painéis: só em Exibir > Painéis (duplicar aqui confundia).

    // --- Configurações & Ajuda ---
    settingsMenu = m_menuBar->addMenu(QString());
    settingsMenu->addAction(m_actions->settingsAction);
    settingsMenu->addAction(m_actions->shortcutsAction);
    settingsMenu->addSeparator();
    settingsMenu->addAction(m_actions->aboutQtAction);

    helpMenu = m_menuBar->addMenu(QString());
    helpMenu->addAction(m_actions->commandPaletteAction);
    helpMenu->addAction(m_actions->quickReferenceAction);
    helpMenu->addAction(m_actions->quickTourAction);
    helpMenu->addAction(m_actions->startScreenAction);
    helpMenu->addAction(m_actions->sampleProjectsAction);
    helpMenu->addSeparator();
    helpMenu->addAction(m_actions->aboutAction);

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
    if (exportMenu)
        exportMenu->setTitle(i18n->t("common", "menu.file.exportSub"));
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
    if (selectLassoMenu)
        selectLassoMenu->setTitle(i18n->t("common", "menu.select.lassoSub"));
    if (selectMarqueeMenu)
        selectMarqueeMenu->setTitle(i18n->t("common", "menu.select.marqueeSub"));
    if (layerMenu)
        layerMenu->setTitle(i18n->t("common", "menu.layer"));
    if (addShapeMenu)
        addShapeMenu->setTitle(i18n->t("common", "menu.layer.addShape"));
    if (alignMenu)
        alignMenu->setTitle(i18n->t("common", "menu.layer.align"));
    if (newLayerMenu)
        newLayerMenu->setTitle(i18n->t("common", "menu.layer.newSub"));
    if (arrangeMenu)
        arrangeMenu->setTitle(i18n->t("common", "menu.layer.arrange"));
    if (layerMaskMenu)
        layerMaskMenu->setTitle(i18n->t("common", "menu.layer.maskSub"));
    if (mergeMenu)
        mergeMenu->setTitle(i18n->t("common", "menu.layer.mergeSub"));
    if (smartObjectMenu)
        smartObjectMenu->setTitle(i18n->t("common", "menu.layer.smartSub"));
    if (versionsMenu)
        versionsMenu->setTitle(i18n->t("common", "menu.layer.versions"));
    if (viewMenu)
        viewMenu->setTitle(i18n->t("common", "menu.view"));
    if (safeZoneMenu)
        safeZoneMenu->setTitle(i18n->t("common", "menu.view.safeZones"));
    if (panelsMenu)
        panelsMenu->setTitle(i18n->t("common", "menu.view.panels"));
    if (guidesMenu)
        guidesMenu->setTitle(i18n->t("editor", "guides.title"));
    if (zoomMenu)
        zoomMenu->setTitle(i18n->t("common", "menu.view.zoomSub"));
    if (viewChannelsMenu)
        viewChannelsMenu->setTitle(i18n->t("common", "menu.view.channelsSub"));
    if (toolsMenu)
        toolsMenu->setTitle(i18n->t("editor", "tools.title"));
    if (selectionToolsMenu)
        selectionToolsMenu->setTitle(i18n->t("common", "menu.tools.selection"));
    if (retouchToolsMenu)
        retouchToolsMenu->setTitle(i18n->t("common", "menu.tools.retouch"));
    if (createToolsMenu)
        createToolsMenu->setTitle(i18n->t("common", "menu.tools.create"));
    if (macrosMenu)
        macrosMenu->setTitle(i18n->t("common", "menu.tools.macros"));
    if (brushTypeMenu)
        brushTypeMenu->setTitle(i18n->t("common", "menu.tools.brushType"));
    if (retouchModeMenu)
        retouchModeMenu->setTitle(i18n->t("common", "menu.tools.retouchMode"));
    if (windowMenu)
        windowMenu->setTitle(i18n->t("common", "menu.window"));
    if (settingsMenu)
        settingsMenu->setTitle(i18n->t("common", "menu.settings"));
    if (helpMenu)
        helpMenu->setTitle(i18n->t("common", "menu.help"));
}

} // namespace cc
