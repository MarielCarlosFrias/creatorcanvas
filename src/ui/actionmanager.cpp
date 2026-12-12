#include "actionmanager.h"
#include <QFile>
#include <QFileDialog>
#include <QMap>
#include <QMessageBox>
#include <QSettings>

#include <QKeySequence>
#include "localization/i18nservice.h"
#include "themeicons.h"

namespace cc {

const NewShapeDef kNewShapeDefs[8] = {
    {ShapeKind::Triangle,   "triangle",   "Triângulo"},
    {ShapeKind::Diamond,    "diamond",    "Losango"},
    {ShapeKind::Pentagon,   "pentagon",   "Pentágono"},
    {ShapeKind::Hexagon,    "hexagon",    "Hexágono"},
    {ShapeKind::Cross,      "cross",      "Cruz"},
    {ShapeKind::Checkmark,  "checkmark",  "Marca de verificação"},
    {ShapeKind::Cloud,      "cloud",      "Nuvem"},
    {ShapeKind::Explosion,  "explosion",  "Explosão (Burst)"},
};

ActionManager::ActionManager(QObject* parent)
    : QObject(parent)
{
}

void ActionManager::createActions(I18nService* i18n)
{
    // --- Arquivo ---
    newAction = new QAction(this);
    newAction->setIcon(ThemeIcons::actionNewDocument());
    newAction->setShortcut(QKeySequence::New);

    newFromClipboardAction = new QAction(this);
    newFromClipboardAction->setIcon(ThemeIcons::actionNewDocument());
    newFromClipboardAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N));

    duplicateDocumentAction = new QAction(this);
    duplicateDocumentAction->setIcon(ThemeIcons::actionNewDocument());

    openAction = new QAction(this);
    openAction->setIcon(ThemeIcons::actionOpenFolder());
    openAction->setShortcut(QKeySequence::Open);

    saveAction = new QAction(this);
    saveAction->setIcon(ThemeIcons::actionSave());
    saveAction->setShortcut(QKeySequence::Save);

    saveAsAction = new QAction(this);
    saveAsAction->setIcon(ThemeIcons::actionSaveAs());
    saveAsAction->setShortcut(QKeySequence::SaveAs);

    importAction = new QAction(this);
    importAction->setIcon(ThemeIcons::actionImport());
    importAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+I")));

    exportAction = new QAction(this);
    exportAction->setObjectName(QStringLiteral("ActionExport"));
    exportAction->setIcon(ThemeIcons::actionExport());
    exportAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+E")));

    exportDocumentPngAction = new QAction(this);
    exportDocumentPngAction->setObjectName(QStringLiteral("ActionQuickExportDocumentPng"));
    exportDocumentPngAction->setIcon(ThemeIcons::actionExport());
    exportDocumentPngAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+E")));

    exportSocialPackageAction = new QAction(this);
    exportSocialPackageAction->setObjectName(QStringLiteral("ActionExportSocialPackage"));
    exportSocialPackageAction->setIcon(ThemeIcons::actionExport());

    quickExportLayerPngAction = new QAction(this);
    quickExportLayerPngAction->setObjectName(QStringLiteral("ActionQuickExportLayerPng"));
    quickExportLayerPngAction->setIcon(ThemeIcons::actionExport());
    quickExportLayerPngAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+E")));

    batchAction = new QAction(this);
    batchAction->setIcon(ThemeIcons::actionBatch());
    batchAction->setText(i18n->t("common", "menu.file.batch"));
    batchAction->setToolTip(i18n->t("common", "menu.file.batch.tooltip"));

    dataMergeAction = new QAction(this);
    dataMergeAction->setIcon(ThemeIcons::actionBatch());

    workspaceLayoutAction = new QAction(this);
    workspaceLayoutAction->setIcon(ThemeIcons::actionSettings());
    workspaceLayoutAction->setText(i18n->t("common", "menu.workspace.layout"));
    workspaceLayoutAction->setToolTip(i18n->t("common", "menu.workspace.layout.tooltip"));

    macroStartAction = new QAction(this);
    macroStopAction = new QAction(this);
    macroReplayAction = new QAction(this);
    macroClearAction = new QAction(this);
    macroRunScriptAction = new QAction(this);

    newTabAction = new QAction(this);
    newTabAction->setIcon(ThemeIcons::actionNewDocument());
    newTabAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T));
    openInNewTabAction = new QAction(this);
    openInNewTabAction->setIcon(ThemeIcons::actionOpenFolder());
    closeTabAction = new QAction(this);
    closeTabAction->setIcon(ThemeIcons::actionQuit());
    closeTabAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));
    nextTabAction = new QAction(this);
    nextTabAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_PageDown));
    previousTabAction = new QAction(this);
    previousTabAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_PageUp));
    closeOtherTabsAction = new QAction(this);
    closeAllTabsAction = new QAction(this);

    quitAction = new QAction(this);
    quitAction->setIcon(ThemeIcons::actionQuit());

    revealInFolderAction = new QAction(this);
    revealInFolderAction->setIcon(ThemeIcons::actionOpenFolder());

    copyPathAction = new QAction(this);
    copyPathAction->setIcon(ThemeIcons::actionOpenFolder());

    // --- Edição & Histórico ---
    undoAction = new QAction(this);
    undoAction->setIcon(ThemeIcons::actionUndo());
    undoAction->setShortcut(QKeySequence::Undo);
    undoAction->setEnabled(false);

    redoAction = new QAction(this);
    redoAction->setIcon(ThemeIcons::actionRedo());
    redoAction->setShortcut(QKeySequence::Redo);
    redoAction->setEnabled(false);

    // --- Área de transferência ---
    copyAction = new QAction(this);
    copyAction->setIcon(ThemeIcons::actionCopy());
    copyAction->setShortcut(QKeySequence::Copy);   // Ctrl+C

    cutAction = new QAction(this);
    cutAction->setIcon(ThemeIcons::actionCut());
    cutAction->setShortcut(QKeySequence::Cut);     // Ctrl+X

    pasteAction = new QAction(this);
    pasteAction->setIcon(ThemeIcons::actionPaste());
    pasteAction->setShortcut(QKeySequence::Paste); // Ctrl+V

    pasteIntoAction = new QAction(this);
    pasteIntoAction->setIcon(ThemeIcons::actionPasteInto());
    pasteIntoAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));

    copyCanvasImageAction = new QAction(this);
    copyCanvasImageAction->setIcon(ThemeIcons::actionCopy());
    copyCanvasImageAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));

    // --- Zoom & Exibição ---
    zoomInAction = new QAction(this);
    zoomInAction->setIcon(ThemeIcons::actionZoomIn());
    zoomInAction->setShortcut(QKeySequence::ZoomIn);

    zoomOutAction = new QAction(this);
    zoomOutAction->setIcon(ThemeIcons::actionZoomOut());
    zoomOutAction->setShortcut(QKeySequence::ZoomOut);

    zoomFitAction = new QAction(this);
    zoomFitAction->setIcon(ThemeIcons::actionZoomFit());
    zoomFitAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+0")));

    zoomToSelectionAction = new QAction(this);
    zoomToSelectionAction->setIcon(ThemeIcons::actionZoomFit());

    toggleGridAction = new QAction(this);
    toggleGridAction->setObjectName(QStringLiteral("ActionToggleGrid"));
    toggleGridAction->setCheckable(true);
    toggleGridAction->setChecked(false);
    toggleGridAction->setIcon(ThemeIcons::actionGrid());
    toggleGridAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+'")));

    toggleSnapAction = new QAction(this);
    toggleSnapAction->setObjectName(QStringLiteral("ActionToggleSnap"));
    toggleSnapAction->setCheckable(true);
    toggleSnapAction->setChecked(true);
    toggleSnapAction->setIcon(ThemeIcons::actionSnap());

    toggleHistoryAction = new QAction(this);
    toggleHistoryAction->setCheckable(true);
    toggleHistoryAction->setIcon(ThemeIcons::actionHistory());
    toggleHistoryAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+H")));

    toggleRulersAction = new QAction(this);
    toggleRulersAction->setCheckable(true);
    toggleRulersAction->setIcon(ThemeIcons::actionRulers());
    toggleGuidesAction = new QAction(this);
    toggleGuidesAction->setCheckable(true);
    toggleGuidesAction->setChecked(true);
    toggleGuidesAction->setIcon(ThemeIcons::actionGuides());
    newGuideAction = new QAction(this);
    newGuideAction->setIcon(ThemeIcons::actionGuides());
    clearGuidesAction = new QAction(this);
    clearGuidesAction->setIcon(ThemeIcons::actionGuides());
    toggleNavigatorAction = new QAction(this);
    toggleNavigatorAction->setCheckable(true);
    toggleNavigatorAction->setIcon(ThemeIcons::actionNavigator());
    toggleSwatchesAction = new QAction(this);
    toggleSwatchesAction->setCheckable(true);
    toggleSwatchesAction->setIcon(ThemeIcons::actionSwatches());

    toggleToolsBarAction = new QAction(this);
    toggleToolsBarAction->setCheckable(true);
    toggleToolsBarAction->setChecked(true);
    toggleToolsBarAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+B")));

    toggleRightPanelAction = new QAction(this);
    toggleRightPanelAction->setCheckable(true);
    toggleRightPanelAction->setChecked(true);
    toggleRightPanelAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+J")));

    toggleLayersDockAction = new QAction(this);
    toggleChannelsDockAction = new QAction(this);
    channelsSoloAction = new QAction(this);
    channelsOpacityAction = new QAction(this);
    channelsSoloAction->setIcon(ThemeIcons::layerVisibility(true));
    channelsOpacityAction->setIcon(ThemeIcons::actionColorRange());
    toggleLayersDockAction->setCheckable(true);
    toggleLayersDockAction->setChecked(true);
    toggleChannelsDockAction->setCheckable(true);
    toggleLayersDockAction->setIcon(ThemeIcons::actionLayers());

    toggleTextDockAction = new QAction(this);
    toggleTextDockAction->setCheckable(true);
    toggleTextDockAction->setChecked(false);
    toggleTextDockAction->setIcon(ThemeIcons::actionInspector());

    toggleShapeDockAction = new QAction(this);
    toggleShapeDockAction->setCheckable(true);
    toggleShapeDockAction->setChecked(false);
    toggleShapeDockAction->setIcon(ThemeIcons::actionInspector());

    toggleImageDockAction = new QAction(this);
    toggleImageDockAction->setCheckable(true);
    toggleImageDockAction->setChecked(false);
    toggleImageDockAction->setIcon(ThemeIcons::actionInspector());

    // --- Zonas Seguras ---
    auto* safeGroup = new QActionGroup(this);
    safeGroup->setExclusive(true);
    auto makeSafeAction = [this, safeGroup](int /*mode*/) {
        auto* act = new QAction(this);
        act->setCheckable(true);
        safeGroup->addAction(act);
        return act;
    };
    safeNoneAction = makeSafeAction(0);
    safeNoneAction->setChecked(true);
    safeYouTubeAction = makeSafeAction(1);
    safeYouTubeAction->setIcon(ThemeIcons::actionSafeZones());
    safeInstagramAction = makeSafeAction(2);
    safeInstagramAction->setIcon(ThemeIcons::actionSafeZones());
    safeTikTokAction = makeSafeAction(3);
    safeTikTokAction->setIcon(ThemeIcons::actionSafeZones());

    // --- Camadas: Criação ---
    addTextAction = new QAction(this);
    addTextAction->setIcon(ThemeIcons::toolText());
    addTextAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+T")));

    addFillLayerAction = new QAction(this);
    addFillLayerAction->setIcon(ThemeIcons::toolGradient());

    addAdjustmentLayerAction = new QAction(this);
    addAdjustmentLayerAction->setIcon(ThemeIcons::actionAdjustments());
    addAdjustmentLayerAction->setIcon(ThemeIcons::actionHistory());

    addRectAction = new QAction(this);
    addRectAction->setIcon(ThemeIcons::toolShape());
    addRectAction->setShortcut(QKeySequence(QStringLiteral("R")));

    addRoundedRectAction = new QAction(this);
    addRoundedRectAction->setIcon(ThemeIcons::toolShape());

    addEllipseAction = new QAction(this);
    addEllipseAction->setIcon(ThemeIcons::toolShape());
    addEllipseAction->setShortcut(QKeySequence(QStringLiteral("O")));

    addLineAction = new QAction(this);
    addLineAction->setIcon(ThemeIcons::toolShape());
    addLineAction->setShortcut(QKeySequence(QStringLiteral("L")));

    addArrowRightAction = new QAction(this);
    addArrowRightAction->setIcon(ThemeIcons::toolShape());

    addArrowCurvedAction = new QAction(this);
    addArrowCurvedAction->setIcon(ThemeIcons::toolShape());

    addStarAction = new QAction(this);
    addStarAction->setIcon(ThemeIcons::toolShape());

    addBadgeAction = new QAction(this);
    addBadgeAction->setIcon(ThemeIcons::toolShape());

    addSpeechBubbleAction = new QAction(this);
    addSpeechBubbleAction->setIcon(ThemeIcons::toolShape());

    addHeartAction = new QAction(this);
    addHeartAction->setIcon(ThemeIcons::toolShape());

    addNewShapeActions.clear();
    for (int i = 0; i < kNewShapeCount; ++i) {
        auto* act = new QAction(this);
        act->setIcon(ThemeIcons::toolShape());
        addNewShapeActions.append(act);
    }

    // --- Camadas: Alinhamento & Distribuição ---
    alignLeftAction = new QAction(this);
    alignLeftAction->setIcon(ThemeIcons::actionAlignLeft());

    alignCenterXAction = new QAction(this);
    alignCenterXAction->setIcon(ThemeIcons::actionAlignCenter());

    alignRightAction = new QAction(this);
    alignRightAction->setIcon(ThemeIcons::actionAlignRight());

    alignTopAction = new QAction(this);
    alignTopAction->setIcon(ThemeIcons::actionAlignTop());

    alignCenterYAction = new QAction(this);
    alignCenterYAction->setIcon(ThemeIcons::actionAlignMiddle());

    alignBottomAction = new QAction(this);
    alignBottomAction->setIcon(ThemeIcons::actionAlignBottom());

    alignCenterBothAction = new QAction(this);
    alignCenterBothAction->setIcon(ThemeIcons::actionAlignCenter());
    centerOnCanvasAction = new QAction(this);
    centerOnCanvasAction->setIcon(ThemeIcons::actionAlignCenter());

    distributeHAction = new QAction(this);
    distributeHAction->setIcon(ThemeIcons::actionDistributeH());

    distributeVAction = new QAction(this);
    distributeVAction->setIcon(ThemeIcons::actionDistributeV());

    // --- Camadas: Organização ---
    groupAction = new QAction(this);
    groupAction->setIcon(ThemeIcons::layerTypeGroup());
    groupAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_G));

    ungroupAction = new QAction(this);
    ungroupAction->setIcon(ThemeIcons::layerTypeGroup());
    ungroupAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_G));

    mergeSelectedAction = new QAction(this);
    mergeSelectedAction->setIcon(ThemeIcons::actionMergeLayers());
    mergeDownAction = new QAction(this);
    mergeDownAction->setIcon(ThemeIcons::actionMergeLayers());
    mergeVisibleAction = new QAction(this);
    mergeVisibleAction->setIcon(ThemeIcons::actionMergeLayers());
    flattenAction = new QAction(this);
    flattenAction->setIcon(ThemeIcons::actionFlatten());
    duplicateLayerAction = new QAction(this);
    duplicateLayerAction->setIcon(ThemeIcons::actionDuplicate());
    rasterizeLayerAction = new QAction(this);
    rasterizeLayerAction->setIcon(ThemeIcons::layerTypeImage());
    smartConvertAction = new QAction(this);
    smartConvertAction->setIcon(ThemeIcons::layerTypeImage());
    smartResetAction = new QAction(this);
    smartResetAction->setIcon(ThemeIcons::actionUndo());
    textBehindSubjectAction = new QAction(this);

    flipHAction = new QAction(this);
    flipHAction->setIcon(ThemeIcons::actionFlipH());

    flipVAction = new QAction(this);
    flipVAction->setIcon(ThemeIcons::actionFlipV());

    rotateLeftAction = new QAction(this);
    rotateLeftAction->setIcon(ThemeIcons::actionRotateLeft());

    rotateRightAction = new QAction(this);
    rotateRightAction->setIcon(ThemeIcons::actionRotateRight());

    // --- Tela (canvas) ---
    imageSizeAction = new QAction(this);
    imageSizeAction->setIcon(ThemeIcons::actionImageSize());
    canvasSizeAction = new QAction(this);
    canvasSizeAction->setIcon(ThemeIcons::actionCanvasSize());
    trimCanvasAction = new QAction(this);
    trimCanvasAction->setObjectName(QStringLiteral("ActionTrimCanvas"));
    trimCanvasAction->setIcon(ThemeIcons::actionTrim());
    contentAwareScaleAction = new QAction(this);
    contentAwareScaleAction->setIcon(ThemeIcons::actionTrim());
    rotateCanvasCwAction = new QAction(this);
    rotateCanvasCcwAction = new QAction(this);
    rotateCanvas180Action = new QAction(this);

    deleteAction = new QAction(this);
    deleteAction->setIcon(ThemeIcons::actionDelete());
    deleteAction->setShortcut(QKeySequence::Delete);

    lockLayerAction = new QAction(this);
    lockLayerAction->setIcon(ThemeIcons::layerLock(true));
    lockLayerAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+/")));

    createClippingMaskAction = new QAction(this);
    createClippingMaskAction->setIcon(ThemeIcons::iconClipMask());
    createClippingMaskAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+G")));

    releaseClippingMaskAction = new QAction(this);
    releaseClippingMaskAction->setIcon(ThemeIcons::iconClipMask());
    releaseClippingMaskAction->setShortcut(
        QKeySequence(QStringLiteral("Ctrl+Shift+Alt+G")));

    invertMaskAction = new QAction(this);
    invertMaskAction->setIcon(ThemeIcons::actionMask());
    applyMaskAction = new QAction(this);
    applyMaskAction->setIcon(ThemeIcons::actionMask());
    removeMaskAction = new QAction(this);
    removeMaskAction->setIcon(ThemeIcons::actionMask());
    maskToSelectionAction = new QAction(this);
    maskToSelectionAction->setIcon(ThemeIcons::actionMask());
    disableMaskAction = new QAction(this);
    disableMaskAction->setIcon(ThemeIcons::actionMask());
    disableMaskAction->setCheckable(true);
    maskFeatherAction = new QAction(this);
    maskFeatherAction->setIcon(ThemeIcons::actionMask());
    maskDensityAction = new QAction(this);
    maskDensityAction->setIcon(ThemeIcons::actionMask());
    maskFromLayerAlphaAction = new QAction(this);
    maskFromLayerAlphaAction->setIcon(ThemeIcons::actionMask());
    copyStyleAction = new QAction(this);
    pasteStyleAction = new QAction(this);
    editNotesAction = new QAction(this);
    editMaskAction = new QAction(this);
    editMaskAction->setCheckable(true);
    editChannelAction = new QAction(this);
    editChannelAction->setCheckable(true);
    lassoPolygonalAction = new QAction(this);
    lassoPolygonalAction->setCheckable(true);
    lassoFeatherAction = new QAction(this);
    lassoMagneticAction = new QAction(this);
    lassoMagneticAction->setCheckable(true);
    lassoMagneticRadiusAction = new QAction(this);
    marqueeFixedRatioAction = new QAction(this);
    marqueeFixedSizeAction = new QAction(this);
    marqueeFixedClearAction = new QAction(this);
    marqueeNumericAction = new QAction(this);
    viewMaskAction = new QAction(this);
    viewMaskAction->setCheckable(true);
    quickMaskAction = new QAction(this);
    quickMaskAction->setCheckable(true);

    // --- Seleção ---
    selectAllAction = new QAction(this);
    selectAllAction->setIcon(ThemeIcons::actionSelectAll());
    selectAllAction->setShortcut(QKeySequence::SelectAll);

    deselectAction = new QAction(this);
    deselectAction->setIcon(ThemeIcons::actionDeselect());
    deselectAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_D));

    invertSelectionAction = new QAction(this);
    invertSelectionAction->setIcon(ThemeIcons::actionInvertSelection());
    invertSelectionAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I));

    reselectAction = new QAction(this);
    reselectAction->setIcon(ThemeIcons::actionSelectAll());
    reselectAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_D));

    transformSelectionAction = new QAction(this);
    transformSelectionAction->setIcon(ThemeIcons::actionModifySelection());
    rotateSelectionCWAction = new QAction(this);
    rotateSelectionCWAction->setIcon(ThemeIcons::actionRotateRight());
    rotateSelectionCCWAction = new QAction(this);
    rotateSelectionCCWAction->setIcon(ThemeIcons::actionRotateLeft());
    saveSelectionAction = new QAction(this);
    saveSelectionAction->setIcon(ThemeIcons::actionSave());

    selectionOpsAction = new QAction(this);
    selectionOpsAction->setIcon(ThemeIcons::actionModifySelection());
    colorRangeAction = new QAction(this);
    colorRangeAction->setIcon(ThemeIcons::actionColorRange());

    // --- Edição sobre a seleção ativa (menu Editar) ---
    fillSelectionAction = new QAction(this);
    fillSelectionAction->setIcon(ThemeIcons::actionFillSelection());
    contentAwareFillAction = new QAction(this);
    contentAwareFillAction->setIcon(ThemeIcons::actionFillSelection());
    strokeSelectionAction = new QAction(this);
    strokeSelectionAction->setIcon(ThemeIcons::actionStrokeSelection());
    clearSelectionAction = new QAction(this);
    clearSelectionAction->setIcon(ThemeIcons::actionClearSelection());

    // Selecionar Sujeito (IA): mesmo motor do recorte de fundo, mas o
    // resultado é uma seleção de píxeis em vez de descartar o fundo.
    selectSubjectAction = new QAction(this);
    selectSubjectAction->setIcon(ThemeIcons::actionSparklesAi());
    selectSubjectAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+S")));

    modifyActions.clear();
    for (int i = 0; i < 5; ++i) {
        auto* act = new QAction(this);
        act->setIcon(ThemeIcons::actionModifySelection());
        modifyActions.append(act);
    }

    // --- Ferramentas ---
    toolGroup = new QActionGroup(this);
    toolGroup->setExclusive(true);

    auto makeTool = [this](const QIcon& icon, const QKeySequence& shortcut) {
        auto* act = new QAction(this);
        act->setIcon(icon);
        act->setCheckable(true);
        if (!shortcut.isEmpty())
            act->setShortcut(shortcut);
        toolGroup->addAction(act);
        return act;
    };

    toolSelectAction = makeTool(ThemeIcons::toolSelect(), QKeySequence(QStringLiteral("V")));
    toolSelectAction->setChecked(true);
    toolMarqueeAction = makeTool(ThemeIcons::toolMarquee(), QKeySequence(QStringLiteral("M")));
    toolLassoAction = makeTool(ThemeIcons::toolLasso(), QKeySequence(QStringLiteral("Q")));
    toolScissorsAction = makeTool(ThemeIcons::toolScissors(), QKeySequence(QStringLiteral("X")));
    toolWandAction = makeTool(ThemeIcons::toolWand(), QKeySequence(QStringLiteral("W")));
    toolCropAction = makeTool(ThemeIcons::toolCrop(), QKeySequence(QStringLiteral("C")));
    toolPaintAction = makeTool(ThemeIcons::toolPaint(), QKeySequence(QStringLiteral("B")));
    toolGradientAction = makeTool(ThemeIcons::toolGradient(), QKeySequence(QStringLiteral("G")));
    toolFloodAction = makeTool(ThemeIcons::toolFlood(), QKeySequence(QStringLiteral("Shift+G")));
    toolCloneAction = makeTool(ThemeIcons::toolClone(), QKeySequence(QStringLiteral("S")));
    toolRetouchAction = makeTool(ThemeIcons::toolRetouch(), QKeySequence(QStringLiteral("U")));
    toolHealingAction = makeTool(ThemeIcons::toolHealing(), QKeySequence(QStringLiteral("J")));
    toolEyedropperAction = makeTool(ThemeIcons::toolEyedropper(), QKeySequence(QStringLiteral("I")));
    toolPenAction = makeTool(ThemeIcons::toolPen(), QKeySequence(QStringLiteral("P")));
    toolVectorNodesAction = makeTool(ThemeIcons::toolVectorNodes(), QKeySequence(QStringLiteral("A")));
    // Sem atalho por omissão: Q/M/W/B já ocupados (paleta/menu/rail bastam).
    toolQuickSelectAction = makeTool(ThemeIcons::toolQuickSelect(), QKeySequence());
    toolHandAction = makeTool(ThemeIcons::toolHand(), QKeySequence(QStringLiteral("H")));
    toolZoomAction = makeTool(ThemeIcons::toolZoom(), QKeySequence(QStringLiteral("Z")));
    toolHistoryBrushAction = makeTool(ThemeIcons::toolHistoryBrush(), QKeySequence());
    toolLiquifyAction = makeTool(ThemeIcons::toolLiquify(), QKeySequence());
    toolTypeMaskAction = makeTool(ThemeIcons::toolTypeMask(), QKeySequence());
    toolFrameAction = makeTool(ThemeIcons::toolFrame(), QKeySequence());

    // Sub-modos (tipos de pincel / modos de retoque) como ações pesquisáveis:
    // antes só existiam nos combos da barra de opções, invisíveis à paleta.
    auto makeVariantGroup = [this](int count) {
        auto* group = new QActionGroup(this);
        group->setExclusive(true);
        QList<QAction*> list;
        for (int i = 0; i < count; ++i) {
            auto* act = new QAction(this);
            act->setCheckable(true);
            group->addAction(act);
            list.append(act);
        }
        if (!list.isEmpty())
            list.first()->setChecked(true);
        return list;
    };
    paintBrushActions = makeVariantGroup(10); // +Scatter/Texture/ColorReplacement/PatternStamp/MixerBrush
    for (QAction* act : paintBrushActions)
        act->setIcon(ThemeIcons::toolPaint());
    retouchModeActions = makeVariantGroup(6);
    for (QAction* act : retouchModeActions)
        act->setIcon(ThemeIcons::toolRetouch());

    // --- Filtros & IA ---
    removeBgAiAction = new QAction(this);
    removeBgAiAction->setIcon(ThemeIcons::actionSparklesAi());
    removeBgAiQuickAction = new QAction(this);
    removeBgAiQuickAction->setIcon(ThemeIcons::actionMagicQuick());

    mockupAction = new QAction(this);
    mockupAction->setIcon(ThemeIcons::actionMockup());
    mockupAction->setEnabled(false);

    editInMiniPaintAction = new QAction(this);
    editInMiniPaintAction->setIcon(ThemeIcons::actionExport());
    editInMiniPaintAction->setEnabled(false);

    filterActions.clear();
    for (int i = 0; i < 11; ++i) {
        auto* act = new QAction(this);
        act->setIcon(ThemeIcons::actionEffectsFx());
        filterActions.append(act);
    }

    // --- Filtros com parâmetros (Blur / Noise / Distort) ---
    blurGaussianAction = new QAction(this);
    blurGaussianAction->setIcon(ThemeIcons::actionEffectsFx());
    blurMotionAction = new QAction(this);
    blurMotionAction->setIcon(ThemeIcons::actionEffectsFx());
    noiseAddAction = new QAction(this);
    noiseAddAction->setIcon(ThemeIcons::actionEffectsFx());
    distortTwirlAction = new QAction(this);
    distortTwirlAction->setIcon(ThemeIcons::actionEffectsFx());
    distortPinchAction = new QAction(this);
    distortPinchAction->setIcon(ThemeIcons::actionEffectsFx());
    distortRippleAction = new QAction(this);
    distortRippleAction->setIcon(ThemeIcons::actionEffectsFx());

    // Ajustes (submenu Image ▸ Adjustments), na ordem de kAdjustmentTypes
    // do diálogo.
    adjustmentActions.clear();
    for (int i = 0; i < 11; ++i) {
        auto* act = new QAction(this);
        act->setIcon(ThemeIcons::actionAdjustments());
        adjustmentActions.append(act);
    }

    // --- Janela & Ajuda ---
    settingsAction = new QAction(this);
    settingsAction->setObjectName(QStringLiteral("ActionSettings"));
    settingsAction->setIcon(ThemeIcons::actionSettings());
    settingsAction->setShortcut(QKeySequence::Preferences);

    shortcutsAction = new QAction(this);
    shortcutsAction->setIcon(ThemeIcons::actionKeyboard());

    commandPaletteAction = new QAction(this);
    commandPaletteAction->setIcon(ThemeIcons::actionCommandPalette());
    commandPaletteAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+K")));

    quickTourAction = new QAction(this);
    quickTourAction->setIcon(ThemeIcons::actionHelp());

    backgroundsAction = new QAction(this);
    backgroundsAction->setIcon(ThemeIcons::actionNewDocument());
    // Ctrl+B já é da barra de ferramentas (View): conflito de atalho fazia
    // os dois dispararem. Ctrl+Shift+B fica livre.
    backgroundsAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+B")));

    quickReferenceAction = new QAction(this);
    quickReferenceAction->setIcon(ThemeIcons::actionHelp());
    quickReferenceAction->setShortcut(QKeySequence(QStringLiteral("F1")));

    layerCompsAction = new QAction(this);
    layerCompsAction->setIcon(ThemeIcons::actionLayerComps());
    documentCheckpointAction = new QAction(this);
    documentCheckpointAction->setIcon(ThemeIcons::actionSave());
    restoreCheckpointAction = new QAction(this);
    restoreCheckpointAction->setIcon(ThemeIcons::actionUndo());
    webSlicesAction = new QAction(this);
    webSlicesAction->setIcon(ThemeIcons::actionWebSlices());
    simpleWorkspaceAction = new QAction(this);
    simpleWorkspaceAction->setIcon(ThemeIcons::actionSettings());
    accessibilityCheckAction = new QAction(this);
    accessibilityCheckAction->setIcon(ThemeIcons::actionHelp());
    toggleAdvancedModeAction = new QAction(this);
    toggleAdvancedModeAction->setIcon(ThemeIcons::actionSliders());
    refineEdgeAction = new QAction(this);
    refineEdgeAction->setIcon(ThemeIcons::actionRefineEdge());
    toggleAdvancedModeAction->setCheckable(true);

    startScreenAction = new QAction(this);
    startScreenAction->setIcon(ThemeIcons::actionNewDocument());

    sampleProjectsAction = new QAction(this);
    sampleProjectsAction->setIcon(ThemeIcons::actionOpenFolder());

    aboutAction = new QAction(this);
    aboutAction->setIcon(ThemeIcons::actionAbout());

    aboutQtAction = new QAction(this);

    retranslate(i18n);
    registerShortcutActions();

    // Registro simples de ações. Passos com diálogos são re-abertos na
    // reprodução; nenhum parâmetro interno é fingido quando QAction não o expõe.
    for (auto it = m_shortcutActions.cbegin(); it != m_shortcutActions.cend(); ++it) {
        QAction* action = it.value();
        const QString actionName = it.key();
        if (!action || actionName.startsWith(QStringLiteral("macro.")))
            continue;
        connect(action, &QAction::triggered, this, [this, actionName](bool) {
            m_macroRecorder.record(actionName);
        });
    }
    connect(macroStartAction, &QAction::triggered, this, [this](bool) {
        m_macroRecorder.start();
    });
    connect(macroStopAction, &QAction::triggered, this, [this](bool) {
        m_macroRecorder.stop();
    });
    connect(macroClearAction, &QAction::triggered, this, [this](bool) {
        m_macroRecorder.clear();
    });
    connect(macroRunScriptAction, &QAction::triggered, this, [this](bool) {
        QWidget* parentWidget = qobject_cast<QWidget*>(parent());
        const QString path = QFileDialog::getOpenFileName(
            parentWidget, macroRunScriptAction->text(), QString(), m_macroScriptFilter);
        if (path.isEmpty())
            return;

        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            QMessageBox::warning(parentWidget, macroRunScriptAction->text(),
                                 m_macroFailedMessage.arg(macroRunScriptAction->text()));
            return;
        }
        const QByteArray script = file.read(4 * 1024 * 1024 + 1);
        const ScriptRunResult result = Scripting::run(
            script,
            [this](const QString& actionName, const QVariantMap&, QString*) {
                QAction* action = m_shortcutActions.value(actionName, nullptr);
                if (!action || actionName.startsWith(QStringLiteral("macro.")))
                    return false;
                action->trigger();
                return true;
            });
        if (!result.ok) {
            QMessageBox::warning(parentWidget, macroRunScriptAction->text(),
                                 m_macroFailedMessage.arg(result.error));
        }
    });
    connect(macroReplayAction, &QAction::triggered, this, [this](bool) {
        QString error;
        const bool ok = m_macroRecorder.replay(
            [this](const QString& actionName, const QVariantMap&, QString*) {
                QAction* action = m_shortcutActions.value(actionName, nullptr);
                if (!action)
                    return false;
                action->trigger();
                return true;
            }, &error);
        if (!ok) {
            QMessageBox::warning(qobject_cast<QWidget*>(parent()), macroReplayAction->text(),
                                 m_macroFailedMessage.arg(error));
        }
    });

    for (auto it = m_shortcutActions.cbegin(); it != m_shortcutActions.cend(); ++it)
        m_defaultShortcuts.insert(it.key(), it.value()->shortcut());
    loadCustomShortcuts();
}

void ActionManager::retranslate(I18nService* i18n)
{
    if (!i18n)
        return;

    // --- Arquivo ---
    newAction->setText(i18n->t("common", "menu.file.new"));
    newAction->setToolTip(newAction->text() + QStringLiteral(" (Ctrl+N)"));
    newFromClipboardAction->setText(i18n->t("common", "menu.file.newFromClipboard"));
    newFromClipboardAction->setToolTip(newFromClipboardAction->text() + QStringLiteral(" (Ctrl+Shift+N)"));
    duplicateDocumentAction->setText(i18n->t("common", "menu.file.duplicateDocument"));
    duplicateDocumentAction->setToolTip(i18n->t("common", "menu.file.duplicateDocument.tooltip"));

    openAction->setText(i18n->t("common", "menu.file.open"));
    openAction->setToolTip(openAction->text() + QStringLiteral(" (Ctrl+O)"));

    saveAction->setText(i18n->t("common", "menu.file.save"));
    saveAction->setToolTip(saveAction->text() + QStringLiteral(" (Ctrl+S)"));

    saveAsAction->setText(i18n->t("common", "menu.file.saveAs"));

    importAction->setText(i18n->t("common", "menu.file.import"));
    importAction->setToolTip(importAction->text() + QStringLiteral(" (Ctrl+I)"));

    exportAction->setText(i18n->t("common", "menu.file.export"));
    exportAction->setToolTip(exportAction->text() + QStringLiteral(" (Ctrl+E)"));
    exportDocumentPngAction->setText(i18n->t("editor", "export.quickPng"));
    exportDocumentPngAction->setToolTip(i18n->t("editor", "export.quickPng.tooltip"));
    if (exportSocialPackageAction) {
        exportSocialPackageAction->setText(i18n->t("common", "menu.file.socialExport"));
        exportSocialPackageAction->setToolTip(i18n->t("common", "menu.file.socialExport.tooltip"));
    }
    quickExportLayerPngAction->setText(i18n->t("editor", "hints.layerQuickExport"));
    quickExportLayerPngAction->setToolTip(i18n->t("common", "panel.quickExportPng.tooltip"));

    batchAction->setText(i18n->t("common", "menu.file.batch"));
    batchAction->setToolTip(i18n->t("common", "menu.file.batch.tooltip"));
    dataMergeAction->setText(i18n->t("common", "menu.file.dataMerge"));
    dataMergeAction->setToolTip(i18n->t("common", "menu.file.dataMerge"));

    macroStartAction->setText(i18n->t("common", "macro.start"));
    macroStartAction->setToolTip(i18n->t("common", "macro.start.tooltip"));
    macroStopAction->setText(i18n->t("common", "macro.stop"));
    macroStopAction->setToolTip(i18n->t("common", "macro.stop.tooltip"));
    macroReplayAction->setText(i18n->t("common", "macro.replay"));
    macroReplayAction->setToolTip(i18n->t("common", "macro.replay.tooltip"));
    macroClearAction->setText(i18n->t("common", "macro.clear"));
    macroClearAction->setToolTip(i18n->t("common", "macro.clear.tooltip"));
    macroRunScriptAction->setText(i18n->t("common", "macro.runScript"));
    macroRunScriptAction->setToolTip(i18n->t("common", "macro.runScript.tooltip"));
    m_macroFailedMessage = i18n->t("common", "macro.failed");
    m_macroScriptFilter = i18n->t("common", "macro.scriptFilter");

    quitAction->setText(i18n->t("common", "menu.file.quit"));
    revealInFolderAction->setText(i18n->t("common", "menu.file.revealInFolder"));
    revealInFolderAction->setToolTip(i18n->t("common", "menu.file.revealInFolder.tooltip"));
    copyPathAction->setText(i18n->t("common", "menu.file.copyPath"));
    copyPathAction->setToolTip(i18n->t("common", "menu.file.copyPath.tooltip"));
    newTabAction->setText(i18n->t("common", "menu.window.newTab"));
    newTabAction->setToolTip(newTabAction->text() + QStringLiteral(" (Ctrl+Shift+T)"));
    openInNewTabAction->setText(i18n->t("common", "menu.window.openInNewTab"));
    closeTabAction->setText(i18n->t("common", "menu.window.closeTab"));
    closeTabAction->setToolTip(closeTabAction->text() + QStringLiteral(" (Ctrl+W)"));
    nextTabAction->setText(i18n->t("common", "menu.window.nextTab"));
    nextTabAction->setToolTip(nextTabAction->text() + QStringLiteral(" (Ctrl+PgDown)"));
    previousTabAction->setText(i18n->t("common", "menu.window.previousTab"));
    previousTabAction->setToolTip(previousTabAction->text() + QStringLiteral(" (Ctrl+PgUp)"));
    closeOtherTabsAction->setText(i18n->t("common", "menu.window.closeOtherTabs"));
    closeAllTabsAction->setText(i18n->t("common", "menu.window.closeAllTabs"));

    // --- Edição ---
    undoAction->setText(i18n->t("common", "menu.edit.undo"));
    undoAction->setToolTip(undoAction->text() + QStringLiteral(" (Ctrl+Z)"));

    redoAction->setText(i18n->t("common", "menu.edit.redo"));
    redoAction->setToolTip(redoAction->text() + QStringLiteral(" (Ctrl+Y)"));

    copyAction->setText(i18n->t("common", "menu.edit.copy"));
    copyAction->setToolTip(copyAction->text() + QStringLiteral(" (Ctrl+C)"));
    cutAction->setText(i18n->t("common", "menu.edit.cut"));
    cutAction->setToolTip(cutAction->text() + QStringLiteral(" (Ctrl+X)"));
    pasteAction->setText(i18n->t("common", "menu.edit.paste"));
    pasteAction->setToolTip(pasteAction->text() + QStringLiteral(" (Ctrl+V)"));
    pasteIntoAction->setText(i18n->t("common", "menu.edit.pasteInto"));
    pasteIntoAction->setToolTip(pasteIntoAction->text() + QStringLiteral(" (Ctrl+Shift+V)"));
    copyCanvasImageAction->setText(i18n->t("common", "menu.edit.copyImage"));
    copyCanvasImageAction->setToolTip(copyCanvasImageAction->text() + QStringLiteral(" (Ctrl+Shift+C)"));

    fillSelectionAction->setText(i18n->t("common", "menu.edit.fill"));
    if (contentAwareFillAction) {
        contentAwareFillAction->setText(i18n->t("common", "menu.edit.contentAwareFill"));
        contentAwareFillAction->setToolTip(i18n->t("common", "menu.edit.contentAwareFill.tooltip"));
    }
    strokeSelectionAction->setText(i18n->t("common", "menu.edit.stroke"));
    clearSelectionAction->setText(i18n->t("common", "menu.edit.clear"));
    clearSelectionAction->setToolTip(i18n->t("common", "menu.edit.clear.tooltip"));

    // --- Zoom ---
    const QString zInText = i18n->t("common", "action.zoomIn");
    zoomInAction->setText(zInText);
    zoomInAction->setToolTip(zInText + QStringLiteral(" (Ctrl++)"));

    const QString zOutText = i18n->t("common", "action.zoomOut");
    zoomOutAction->setText(zOutText);
    zoomOutAction->setToolTip(zOutText + QStringLiteral(" (Ctrl+-)"));

    const QString zFitText = i18n->t("common", "action.zoomFit");
    zoomFitAction->setText(zFitText);
    zoomFitAction->setToolTip(zFitText + QStringLiteral(" (Ctrl+0)"));
    zoomToSelectionAction->setText(i18n->t("common", "action.zoomToSelection"));
    zoomToSelectionAction->setToolTip(i18n->t("common", "action.zoomToSelection.tooltip"));

    toggleGridAction->setText(i18n->t("common", "menu.view.showGrid"));
    toggleGridAction->setToolTip(toggleGridAction->text() + QStringLiteral(" (Ctrl+')"));

    toggleSnapAction->setText(i18n->t("common", "menu.view.snapToGrid"));

    toggleHistoryAction->setText(i18n->t("common", "menu.view.history"));
    toggleHistoryAction->setToolTip(toggleHistoryAction->text() + QStringLiteral(" (Ctrl+H)"));

    toggleRulersAction->setText(i18n->t("common", "menu.view.rulers"));
    toggleGuidesAction->setText(i18n->t("editor", "guides.show"));
    newGuideAction->setText(i18n->t("editor", "guides.new"));
    clearGuidesAction->setText(i18n->t("editor", "guides.clear"));
    toggleNavigatorAction->setText(i18n->t("common", "menu.view.panels.navigator"));
    toggleSwatchesAction->setText(i18n->t("common", "menu.view.panels.swatches"));

    toggleToolsBarAction->setText(i18n->t("common", "menu.view.toggleToolsBar"));
    toggleToolsBarAction->setToolTip(toggleToolsBarAction->text() + QStringLiteral(" (Ctrl+B)"));

    toggleRightPanelAction->setText(i18n->t("common", "menu.view.toggleRightPanel"));
    toggleRightPanelAction->setToolTip(toggleRightPanelAction->text() + QStringLiteral(" (Ctrl+J)"));

    toggleLayersDockAction->setText(i18n->t("common", "panel.layers"));
    if (toggleChannelsDockAction)
        toggleChannelsDockAction->setText(i18n->t("common", "panel.channels"));
    if (channelsSoloAction)
        channelsSoloAction->setText(i18n->t("common", "action.channelsSolo"));
    if (channelsOpacityAction)
        channelsOpacityAction->setText(i18n->t("common", "action.channelsChannelOpacity"));
    toggleTextDockAction->setText(i18n->t("editor", "text.title"));
    toggleShapeDockAction->setText(i18n->t("editor", "shape.title"));
    toggleImageDockAction->setText(i18n->t("common", "panel.image"));

    // --- Zonas Seguras ---
    safeNoneAction->setText(i18n->t("common", "menu.view.safe.none"));
    safeYouTubeAction->setText(i18n->t("common", "menu.view.safe.youtube"));
    safeInstagramAction->setText(i18n->t("common", "menu.view.safe.instagram"));
    safeTikTokAction->setText(i18n->t("common", "menu.view.safe.tiktok"));

    // --- Camadas: Criação ---
    addTextAction->setText(i18n->t("common", "menu.layer.addText"));
    addTextAction->setToolTip(QStringLiteral("%1 (Ctrl+T)").arg(addTextAction->text()));

    addFillLayerAction->setText(i18n->t("editor", "layer.newFillLayer"));
    addAdjustmentLayerAction->setText(i18n->t("editor", "layer.newAdjustmentLayer"));

    addRectAction->setText(i18n->t("common", "menu.layer.shape.rect"));
    addRectAction->setToolTip(QStringLiteral("%1 (R)").arg(addRectAction->text()));

    addRoundedRectAction->setText(i18n->t("common", "menu.layer.shape.roundedRect"));
    addEllipseAction->setText(i18n->t("common", "menu.layer.shape.ellipse"));
    addLineAction->setText(i18n->t("common", "menu.layer.shape.line"));
    addArrowRightAction->setText(i18n->t("common", "menu.layer.shape.arrowRight"));
    addArrowCurvedAction->setText(i18n->t("common", "menu.layer.shape.arrowCurved"));
    addStarAction->setText(i18n->t("common", "menu.layer.shape.star"));
    addBadgeAction->setText(i18n->t("common", "menu.layer.shape.badge"));
    addSpeechBubbleAction->setText(i18n->t("common", "menu.layer.shape.speechBubble"));
    addHeartAction->setText(i18n->t("common", "menu.layer.shape.heart"));

    for (int i = 0; i < addNewShapeActions.size() && i < kNewShapeCount; ++i) {
        addNewShapeActions[i]->setText(
            i18n->t("editor", QStringLiteral("shape.kind.%1")
                                  .arg(QLatin1String(kNewShapeDefs[i].key))));
    }

    // --- Alinhamento ---
    alignLeftAction->setText(i18n->t("common", "menu.layer.align.left"));
    alignCenterXAction->setText(i18n->t("common", "menu.layer.align.centerX"));
    alignRightAction->setText(i18n->t("common", "menu.layer.align.right"));
    alignTopAction->setText(i18n->t("common", "menu.layer.align.top"));
    alignCenterYAction->setText(i18n->t("common", "menu.layer.align.centerY"));
    alignBottomAction->setText(i18n->t("common", "menu.layer.align.bottom"));
    alignCenterBothAction->setText(i18n->t("common", "menu.layer.align.centerBoth"));
    centerOnCanvasAction->setText(i18n->t("common", "action.centerOnCanvas"));
    centerOnCanvasAction->setToolTip(i18n->t("common", "action.centerOnCanvas.tooltip"));
    distributeHAction->setText(i18n->t("common", "menu.layer.distribute.horizontal"));
    distributeVAction->setText(i18n->t("common", "menu.layer.distribute.vertical"));

    // --- Operações de Camadas ---
    groupAction->setText(i18n->t("common", "menu.layer.group"));
    ungroupAction->setText(i18n->t("common", "menu.layer.ungroup"));
    mergeSelectedAction->setText(i18n->t("common", "action.mergeSelected"));
    mergeDownAction->setText(i18n->t("common", "action.mergeDown"));
    mergeVisibleAction->setText(i18n->t("common", "action.mergeVisible"));
    flattenAction->setText(i18n->t("common", "action.flatten"));
    duplicateLayerAction->setText(i18n->t("common", "action.duplicateLayer"));
    rasterizeLayerAction->setText(i18n->t("common", "action.rasterizeLayer"));
    smartConvertAction->setText(i18n->t("common", "menu.layer.smartConvert"));
    smartResetAction->setText(i18n->t("common", "menu.layer.smartReset"));
    textBehindSubjectAction->setText(i18n->t("common", "action.textBehindSubject"));

    flipHAction->setText(i18n->t("common", "menu.layer.flipH"));
    flipVAction->setText(i18n->t("common", "menu.layer.flipV"));

    imageSizeAction->setText(i18n->t("common", "menu.image.imageSize"));
    canvasSizeAction->setText(i18n->t("common", "menu.image.canvasSize"));
    trimCanvasAction->setText(i18n->t("common", "menu.image.trimCanvas"));
    contentAwareScaleAction->setText(i18n->t("common", "menu.image.contentAwareScale"));
    rotateCanvasCwAction->setText(i18n->t("common", "menu.image.rotateCw"));
    rotateCanvasCcwAction->setText(i18n->t("common", "menu.image.rotateCcw"));
    rotateCanvas180Action->setText(i18n->t("common", "menu.image.rotate180"));
    rotateLeftAction->setText(i18n->t("common", "menu.layer.rotateLeft"));
    rotateRightAction->setText(i18n->t("common", "menu.layer.rotateRight"));
    deleteAction->setText(i18n->t("common", "menu.layer.delete"));
    lockLayerAction->setText(i18n->t("common", "action.toggleLayerLock"));
    lockLayerAction->setToolTip(lockLayerAction->text() + QStringLiteral(" (Ctrl+/)"));
    createClippingMaskAction->setText(i18n->t("common", "action.createClippingMask"));
    createClippingMaskAction->setToolTip(createClippingMaskAction->text()
                                         + QStringLiteral(" (Ctrl+Alt+G)"));
    releaseClippingMaskAction->setText(i18n->t("common", "action.releaseClippingMask"));
    invertMaskAction->setText(i18n->t("common", "action.invertMask"));
    invertMaskAction->setToolTip(i18n->t("common", "action.invertMaskTooltip"));
    applyMaskAction->setText(i18n->t("common", "action.applyMask"));
    applyMaskAction->setToolTip(i18n->t("common", "action.applyMaskTooltip"));
    removeMaskAction->setText(i18n->t("common", "action.removeMask"));
    maskToSelectionAction->setText(i18n->t("common", "action.maskToSelection"));
    disableMaskAction->setText(i18n->t("common", "action.disableMask"));
    maskFeatherAction->setText(i18n->t("common", "action.maskFeather"));
    maskDensityAction->setText(i18n->t("common", "action.maskDensity"));
    maskFromLayerAlphaAction->setText(i18n->t("common", "action.maskFromLayerAlpha"));
    copyStyleAction->setText(i18n->t("common", "action.copyStyle"));
    pasteStyleAction->setText(i18n->t("common", "action.pasteStyle"));
    editNotesAction->setText(i18n->t("common", "action.editNotes"));
    editMaskAction->setText(i18n->t("common", "action.editMask"));
    editChannelAction->setText(i18n->t("common", "action.editChannel"));
    if (lassoPolygonalAction) lassoPolygonalAction->setText(i18n->t("common", "selection.lassoPolygonal"));
    if (lassoFeatherAction) lassoFeatherAction->setText(i18n->t("common", "selection.lassoFeather"));
    if (lassoMagneticAction) lassoMagneticAction->setText(i18n->t("common", "selection.lassoMagnetic"));
    if (lassoMagneticRadiusAction) lassoMagneticRadiusAction->setText(i18n->t("common", "selection.lassoMagneticRadius"));
    marqueeFixedRatioAction->setText(i18n->t("common", "selection.marqueeFixedRatio"));
    marqueeFixedSizeAction->setText(i18n->t("common", "selection.marqueeFixedSize"));
    marqueeFixedClearAction->setText(i18n->t("common", "selection.marqueeFixedClear"));
    marqueeNumericAction->setText(i18n->t("common", "selection.marqueeNumeric"));
    viewMaskAction->setText(i18n->t("common", "action.viewMask"));
    quickMaskAction->setText(i18n->t("common", "action.quickMask"));
    releaseClippingMaskAction->setToolTip(releaseClippingMaskAction->text()
                                         + QStringLiteral(" (Ctrl+Shift+Alt+G)"));

    // --- Seleção ---
    selectAllAction->setText(i18n->t("common", "action.selectAll"));
    deselectAction->setText(i18n->t("editor", "selection.deselect"));
    invertSelectionAction->setText(i18n->t("editor", "selection.invert"));
    reselectAction->setText(i18n->t("editor", "selection.reselect"));
    reselectAction->setToolTip(reselectAction->text() + QStringLiteral(" (Ctrl+Shift+D)"));
    transformSelectionAction->setText(i18n->t("common", "action.transformSelection"));
    rotateSelectionCWAction->setText(i18n->t("common", "action.rotateSelectionCW"));
    rotateSelectionCCWAction->setText(i18n->t("common", "action.rotateSelectionCCW"));
    saveSelectionAction->setText(i18n->t("editor", "selection.save"));
    selectionOpsAction->setText(i18n->t("editor", "selection.operations"));
    selectionOpsAction->setToolTip(i18n->t("editor", "selection.operationsTooltip"));
    colorRangeAction->setText(i18n->t("editor", "selection.colorRange.title"));
    selectSubjectAction->setText(i18n->t("editor", "selection.subjectAi"));
    selectSubjectAction->setToolTip(i18n->t("editor", "selection.subjectAiTooltip"));

    static const char* const modifyKeys[] = {
        "selection.modify.expand", "selection.modify.contract",
        "selection.modify.border", "selection.modify.smooth",
        "selection.modify.feather",
    };
    for (int i = 0; i < modifyActions.size() && i < 5; ++i) {
        modifyActions[i]->setText(i18n->t("editor", QString::fromLatin1(modifyKeys[i])));
    }

    // --- Ferramentas e Dicas ---
    auto setToolHint = [i18n](QAction* act, const char* key, const QString& shortcut) {
        if (!act) return;
        const QString name = i18n->t("editor", QString::fromLatin1(key));
        act->setText(name);
        act->setToolTip(QStringLiteral("%1 (%2)").arg(name, shortcut));
    };

    setToolHint(toolSelectAction,     "tools.select",     QStringLiteral("V"));
    setToolHint(toolMarqueeAction,    "tools.marquee",    QStringLiteral("M"));
    setToolHint(toolLassoAction,      "tools.lasso",      QStringLiteral("Q"));
    if (lassoMagneticAction) lassoMagneticAction->setIcon(ThemeIcons::toolWand());
    if (lassoMagneticRadiusAction) lassoMagneticRadiusAction->setIcon(ThemeIcons::actionModifySelection());
    setToolHint(toolScissorsAction,   "tools.scissors",   QStringLiteral("X"));
    setToolHint(toolWandAction,       "tools.wand",       QStringLiteral("W"));
    setToolHint(toolCropAction,       "tools.crop",       QStringLiteral("C"));
    setToolHint(toolPaintAction,      "tools.paintName",  QStringLiteral("B"));
    setToolHint(toolGradientAction,   "tools.gradient",   QStringLiteral("G"));
    setToolHint(toolFloodAction,      "tools.floodName",  QStringLiteral("Shift+G"));
    setToolHint(toolCloneAction,      "tools.clone",      QStringLiteral("S"));
    setToolHint(toolRetouchAction,    "tools.retouch",    QStringLiteral("U"));
    setToolHint(toolHealingAction,    "tools.healing",    QStringLiteral("J"));
    setToolHint(toolPenAction,        "tools.pen",        QStringLiteral("P"));
    setToolHint(toolVectorNodesAction, "tools.vectorNodes", QStringLiteral("A"));
    setToolHint(toolHandAction, "tools.hand", QStringLiteral("H"));
    setToolHint(toolZoomAction, "tools.zoom", QStringLiteral("Z"));
    if (toolHistoryBrushAction) {
        const QString hbName = i18n->t("editor", "tools.historyBrush");
        toolHistoryBrushAction->setText(hbName);
        toolHistoryBrushAction->setToolTip(hbName);
    }
    if (toolFrameAction) {
        const QString frName = i18n->t("editor", "tools.frame");
        toolFrameAction->setText(frName);
        toolFrameAction->setToolTip(frName);
    }
    if (toolTypeMaskAction) {
        const QString tmName = i18n->t("editor", "tools.typeMask");
        toolTypeMaskAction->setText(tmName);
        toolTypeMaskAction->setToolTip(tmName);
    }
    if (toolLiquifyAction) {
        const QString lqName = i18n->t("editor", "tools.liquify");
        toolLiquifyAction->setText(lqName);
        toolLiquifyAction->setToolTip(lqName);
    }
    if (toolQuickSelectAction) {
        const QString qsName = i18n->t("editor", "tools.quickSelect");
        toolQuickSelectAction->setText(qsName);
        toolQuickSelectAction->setToolTip(qsName);
    }

    static const char* const kBrushKeys[] = {
        "tools.paint.brush", "tools.paint.pencil", "tools.paint.highlighter",
        "tools.paint.airbrush", "tools.paint.eraser", "tools.paint.scatter",
        "tools.paint.texture", "tools.paint.colorReplacement",
        "tools.paint.patternStamp", "tools.paint.mixerBrush",
    };
    for (int i = 0; i < paintBrushActions.size() && i < 10; ++i) {
        const QString name = i18n->t("editor", QLatin1String(kBrushKeys[i]));
        paintBrushActions.at(i)->setText(name);
        paintBrushActions.at(i)->setToolTip(name);
    }
    static const char* const kRetouchKeys[] = {
        "tools.retouch.blur", "tools.retouch.sharpen", "tools.retouch.smudge",
        "tools.retouch.dodge", "tools.retouch.burn", "tools.retouch.sponge",
    };
    for (int i = 0; i < retouchModeActions.size() && i < 6; ++i) {
        const QString name = i18n->t("editor", QLatin1String(kRetouchKeys[i]));
        retouchModeActions.at(i)->setText(name);
        retouchModeActions.at(i)->setToolTip(name);
    }

    const QString eyedropperText = i18n->t("editor", "tools.eyedropper");
    toolEyedropperAction->setText(eyedropperText);
    toolEyedropperAction->setToolTip(QStringLiteral("%1 (I)").arg(eyedropperText));

    // --- IA & Filtros ---
    removeBgAiAction->setText(i18n->t("editor", "ai.removeBackground"));
    removeBgAiQuickAction->setText(i18n->t("editor", "ai.quickRemoveBackground"));
    mockupAction->setText(i18n->t("editor", "ai.mockup"));

    editInMiniPaintAction->setText(i18n->t("editor", "menu.image.editInMiniPaint"));
    editInMiniPaintAction->setToolTip(i18n->t("editor", "menu.image.editInMiniPaint.tooltip"));

    static const char* const filterKeys[] = {
        "filters.grayscale", "filters.sepia", "filters.vintage",
        "filters.highContrast", "filters.vividPop", "filters.cyberpunk",
        "filters.goldenHour", "filters.cinemaNoir", "filters.invert",
        "filters.posterize", "filters.threshold",
    };
    for (int i = 0; i < filterActions.size() && i < 11; ++i) {
        filterActions[i]->setText(i18n->t("editor", QString::fromLatin1(filterKeys[i])));
    }

    blurGaussianAction->setText(i18n->t("editor", "filters.blurGaussian"));
    blurMotionAction->setText(i18n->t("editor", "filters.blurMotion"));
    noiseAddAction->setText(i18n->t("editor", "filters.noiseAdd"));
    distortTwirlAction->setText(i18n->t("editor", "filters.distortTwirl"));
    distortPinchAction->setText(i18n->t("editor", "filters.distortPinch"));
    distortRippleAction->setText(i18n->t("editor", "filters.distortRipple"));

    static const char* const adjustmentKeys[] = {
        "adjustments.brightnessContrast", "adjustments.hueSaturation",
        "adjustments.shadowsHighlights", "adjustments.vignette",
        "adjustments.invert", "adjustments.posterize", "adjustments.threshold",
        "adjustments.levels", "adjustments.curves", "adjustments.channelMixer",
        "adjustments.gradientMap",
    };
    for (int i = 0; i < adjustmentActions.size() && i < 11; ++i) {
        adjustmentActions[i]->setText(i18n->t("editor", QString::fromLatin1(adjustmentKeys[i])));
    }

    // --- Janela, Ajuda & Configurações ---
    settingsAction->setText(i18n->t("common", "menu.settings.open"));
    shortcutsAction->setText(i18n->t("common", "menu.settings.shortcuts"));
    commandPaletteAction->setText(i18n->t("editor", "commandPalette.menu"));
    commandPaletteAction->setToolTip(i18n->t("editor", "commandPalette.tip"));
    quickTourAction->setText(i18n->t("editor", "tour.title"));
    quickTourAction->setToolTip(i18n->t("editor", "tour.restartHint"));
    backgroundsAction->setText(i18n->t("editor", "pack.action.browse"));
    backgroundsAction->setToolTip(i18n->t("editor", "pack.action.browse.tooltip"));
    quickReferenceAction->setText(i18n->t("editor", "quickRef.menu"));
    quickReferenceAction->setToolTip(i18n->t("editor", "quickRef.menuTooltip"));
    layerCompsAction->setText(i18n->t("editor", "comps.menuOpen"));
    if (documentCheckpointAction) {
        documentCheckpointAction->setText(i18n->t("common", "menu.layer.documentCheckpoint"));
        documentCheckpointAction->setToolTip(i18n->t("common", "menu.layer.documentCheckpoint.tooltip"));
    }
    if (restoreCheckpointAction) {
        restoreCheckpointAction->setText(i18n->t("common", "menu.layer.restoreCheckpoint"));
        restoreCheckpointAction->setToolTip(i18n->t("common", "menu.layer.restoreCheckpoint.tooltip"));
    }
    if (simpleWorkspaceAction) {
        simpleWorkspaceAction->setText(i18n->t("common", "menu.view.simpleWorkspace"));
        simpleWorkspaceAction->setToolTip(i18n->t("common", "menu.view.simpleWorkspace.tooltip"));
    }
    if (accessibilityCheckAction) {
        accessibilityCheckAction->setText(i18n->t("common", "menu.view.accessibilityCheck"));
        accessibilityCheckAction->setToolTip(i18n->t("common", "menu.view.accessibilityCheck.tooltip"));
    }
    toggleAdvancedModeAction->setText(i18n->t("editor", "advancedMode.menu"));
    refineEdgeAction->setText(i18n->t("editor", "refineEdge.menuOpen"));
    toggleAdvancedModeAction->setToolTip(i18n->t("editor", "advancedMode.tip"));
    webSlicesAction->setText(i18n->t("editor", "webSlices.menuOpen"));
    startScreenAction->setText(i18n->t("common", "start.screenAction"));
    sampleProjectsAction->setText(i18n->t("common", "menu.help.sampleProjects"));
    aboutAction->setText(i18n->t("common", "menu.help.about"));
    aboutQtAction->setText(i18n->t("common", "menu.help.aboutQt"));
}

void ActionManager::selectToolByName(const QString& name)
{
    QAction* target = nullptr;
    if (name == QLatin1String("select"))          target = toolSelectAction;
    else if (name == QLatin1String("marquee"))    target = toolMarqueeAction;
    else if (name == QLatin1String("lasso"))      target = toolLassoAction;
    else if (name == QLatin1String("crop"))       target = toolCropAction;
    else if (name == QLatin1String("scissors"))   target = toolScissorsAction;
    else if (name == QLatin1String("wand"))       target = toolWandAction;
    else if (name == QLatin1String("clone"))      target = toolCloneAction;
    else if (name == QLatin1String("paint"))      target = toolPaintAction;
    else if (name == QLatin1String("gradient"))   target = toolGradientAction;
    else if (name == QLatin1String("flood"))      target = toolFloodAction;
    else if (name == QLatin1String("retouch"))    target = toolRetouchAction;
    else if (name == QLatin1String("healing"))    target = toolHealingAction;
    else if (name == QLatin1String("eyedropper")) target = toolEyedropperAction;
    else if (name == QLatin1String("pen"))       target = toolPenAction;
    else if (name == QLatin1String("vectornodes")) target = toolVectorNodesAction;
    if (target)
        target->trigger();
}

QString ActionManager::actionText(const QString& actionId) const
{
    QAction* action = m_shortcutActions.value(actionId, nullptr);
    if (action && !action->text().isEmpty())
        return action->text();
    return actionId;
}

QMap<QString, QKeySequence> ActionManager::getAllShortcuts() const
{
    QMap<QString, QKeySequence> shortcuts;

    for (auto it = m_shortcutActions.cbegin(); it != m_shortcutActions.cend(); ++it) {
        if (it.value())
            shortcuts.insert(it.key(), it.value()->shortcut());
    }

    return shortcuts;
}

bool ActionManager::setShortcut(const QString& actionId, const QKeySequence& key)
{
    QAction* action = m_shortcutActions.value(actionId, nullptr);
    if (!action)
        return false;
    action->setShortcut(key);
    persistShortcut(actionId, key);
    return true;
}

QKeySequence ActionManager::getShortcut(const QString& actionId) const
{
    QAction* action = m_shortcutActions.value(actionId, nullptr);
    return action ? action->shortcut() : QKeySequence();
}

QKeySequence ActionManager::defaultShortcut(const QString& actionId) const
{
    return m_defaultShortcuts.value(actionId);
}

bool ActionManager::resetShortcut(const QString& actionId)
{
    QAction* action = m_shortcutActions.value(actionId, nullptr);
    if (!action)
        return false;
    const QKeySequence shortcut = m_defaultShortcuts.value(actionId);
    action->setShortcut(shortcut);
    persistShortcut(actionId, shortcut);
    return true;
}

void ActionManager::resetAllShortcuts()
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("shortcuts"));
    settings.remove(QString());
    settings.endGroup();
    settings.sync();

    for (auto it = m_shortcutActions.cbegin(); it != m_shortcutActions.cend(); ++it) {
        if (it.value())
            it.value()->setShortcut(m_defaultShortcuts.value(it.key()));
    }
}

void ActionManager::registerShortcutActions()
{
    m_shortcutActions.clear();
    const auto add = [this](const char* id, QAction* action) {
        if (action)
            m_shortcutActions.insert(QLatin1String(id), action);
    };
    add("file.new", newAction); add("file.newFromClipboard", newFromClipboardAction); add("file.duplicateDocument", duplicateDocumentAction); add("file.open", openAction); add("file.save", saveAction);
    add("file.saveAs", saveAsAction); add("file.import", importAction); add("file.export", exportAction);
    add("file.batch", batchAction); add("file.dataMerge", dataMergeAction); add("file.exportPng", exportDocumentPngAction); add("file.exportSocialPackage", exportSocialPackageAction); add("file.revealInFolder", revealInFolderAction); add("file.copyPath", copyPathAction); add("file.quit", quitAction);
    add("layer.quickExportPng", quickExportLayerPngAction);
    add("edit.undo", undoAction); add("edit.redo", redoAction);
    add("edit.copy", copyAction); add("edit.cut", cutAction);
    add("edit.paste", pasteAction); add("edit.pasteInto", pasteIntoAction);
    add("edit.copyImage", copyCanvasImageAction);
    add("view.zoomIn", zoomInAction); add("view.zoomOut", zoomOutAction); add("view.zoomFit", zoomFitAction); add("view.zoomToSelection", zoomToSelectionAction);
    add("view.grid", toggleGridAction); add("view.snap", toggleSnapAction); add("view.history", toggleHistoryAction);
    add("view.rulers", toggleRulersAction); add("view.guides", toggleGuidesAction);
    add("view.newGuide", newGuideAction); add("view.clearGuides", clearGuidesAction);
    add("panel.navigator", toggleNavigatorAction); add("panel.swatches", toggleSwatchesAction);
    add("view.toolsBar", toggleToolsBarAction); add("view.rightPanel", toggleRightPanelAction);
    add("panel.layers", toggleLayersDockAction); add("panel.text", toggleTextDockAction);
    add("panel.channels", toggleChannelsDockAction);
    add("channels.solo", channelsSoloAction); add("channels.channelOpacity", channelsOpacityAction);
    add("panel.shape", toggleShapeDockAction); add("panel.image", toggleImageDockAction);
    add("layer.addText", addTextAction); add("layer.addFill", addFillLayerAction);
    add("layer.addAdjustment", addAdjustmentLayerAction); add("shape.rectangle", addRectAction);
    add("shape.roundedRectangle", addRoundedRectAction); add("shape.ellipse", addEllipseAction);
    add("shape.line", addLineAction); add("shape.arrow", addArrowRightAction); add("shape.curvedArrow", addArrowCurvedAction);
    add("shape.star", addStarAction); add("shape.badge", addBadgeAction); add("shape.speechBubble", addSpeechBubbleAction);
    add("shape.heart", addHeartAction); add("align.left", alignLeftAction); add("align.centerX", alignCenterXAction);
    add("align.right", alignRightAction); add("align.top", alignTopAction); add("align.centerY", alignCenterYAction);
    add("align.bottom", alignBottomAction); add("align.centerBoth", alignCenterBothAction); add("layer.centerOnCanvas", centerOnCanvasAction);
    add("align.distributeH", distributeHAction); add("align.distributeV", distributeVAction);
    add("layer.group", groupAction); add("layer.ungroup", ungroupAction); add("layer.mergeSelected", mergeSelectedAction);
    add("layer.mergeDown", mergeDownAction); add("layer.mergeVisible", mergeVisibleAction);
    add("layer.flatten", flattenAction); add("layer.duplicate", duplicateLayerAction);
    add("layer.rasterize", rasterizeLayerAction); add("layer.textBehind", textBehindSubjectAction);
    add("layer.smartConvert", smartConvertAction); add("layer.smartReset", smartResetAction);
    add("transform.flipH", flipHAction); add("transform.flipV", flipVAction); add("transform.rotateLeft", rotateLeftAction);
    add("transform.rotateRight", rotateRightAction);
    add("image.imageSize", imageSizeAction); add("image.canvasSize", canvasSizeAction);
    add("image.trimCanvas", trimCanvasAction);
    add("image.contentAwareScale", contentAwareScaleAction);
    add("image.rotateCanvasCw", rotateCanvasCwAction);
    add("image.rotateCanvasCcw", rotateCanvasCcwAction); add("image.rotateCanvas180", rotateCanvas180Action);
    add("layer.delete", deleteAction); add("layer.lock", lockLayerAction);
    add("layer.createClippingMask", createClippingMaskAction); add("layer.releaseClippingMask", releaseClippingMaskAction);
    add("layer.invertMask", invertMaskAction); add("layer.applyMask", applyMaskAction);
    add("layer.removeMask", removeMaskAction); add("layer.maskToSelection", maskToSelectionAction);
    add("layer.disableMask", disableMaskAction);
    add("layer.maskFeather", maskFeatherAction); add("layer.maskDensity", maskDensityAction);
    add("layer.maskFromLayerAlpha", maskFromLayerAlphaAction);
    add("layer.copyStyle", copyStyleAction); add("layer.pasteStyle", pasteStyleAction);
    add("layer.editNotes", editNotesAction);
    add("layer.editMask", editMaskAction); add("layer.viewMask", viewMaskAction);
    add("view.quickMask", quickMaskAction); add("layer.editChannel", editChannelAction);
    add("select.all", selectAllAction); add("select.none", deselectAction); add("select.invert", invertSelectionAction);
    add("select.reselect", reselectAction); add("select.transform", transformSelectionAction);
    add("select.rotateSelectionCW", rotateSelectionCWAction); add("select.rotateSelectionCCW", rotateSelectionCCWAction);
    add("select.saveSelection", saveSelectionAction);
    add("edit.fill", fillSelectionAction); add("edit.contentAwareFill", contentAwareFillAction); add("edit.stroke", strokeSelectionAction); add("edit.clear", clearSelectionAction);
    add("select.operations", selectionOpsAction); add("select.colorRange", colorRangeAction);
    add("select.subjectAi", selectSubjectAction);
    add("select.marqueeFixedRatio", marqueeFixedRatioAction);
    add("select.marqueeFixedSize", marqueeFixedSizeAction);
    add("select.marqueeFixedClear", marqueeFixedClearAction);
    add("select.marqueeNumeric", marqueeNumericAction);
    add("tool.select", toolSelectAction); add("tool.marquee", toolMarqueeAction); add("tool.crop", toolCropAction);
    add("tool.lasso", toolLassoAction); add("select.lassoPolygonal", lassoPolygonalAction);
    add("select.lassoFeather", lassoFeatherAction);
    add("select.lassoMagnetic", lassoMagneticAction);
    add("select.lassoMagneticRadius", lassoMagneticRadiusAction);
    add("tool.scissors", toolScissorsAction); add("tool.wand", toolWandAction); add("tool.clone", toolCloneAction);
    add("tool.paint", toolPaintAction); add("tool.gradient", toolGradientAction); add("tool.flood", toolFloodAction);
    add("tool.eyedropper", toolEyedropperAction); add("tool.pen", toolPenAction);
    add("tool.vectorNodes", toolVectorNodesAction); add("tool.retouch", toolRetouchAction); add("tool.healing", toolHealingAction);
    add("tool.quickSelect", toolQuickSelectAction); add("tool.hand", toolHandAction); add("tool.zoom", toolZoomAction);
    add("tool.historyBrush", toolHistoryBrushAction); add("tool.liquify", toolLiquifyAction);
    add("tool.typeMask", toolTypeMaskAction);
    add("tool.frame", toolFrameAction);
    static const char* const kBrushIds[] = {
        "tool.paint.brush", "tool.paint.pencil", "tool.paint.highlighter",
        "tool.paint.airbrush", "tool.paint.eraser", "tool.paint.scatter",
        "tool.paint.texture", "tool.paint.colorReplacement",
        "tool.paint.patternStamp", "tool.paint.mixerBrush",
    };
    for (int i = 0; i < paintBrushActions.size() && i < 10; ++i)
        add(kBrushIds[i], paintBrushActions.at(i));
    static const char* const kRetouchIds[] = {
        "tool.retouch.blur", "tool.retouch.sharpen", "tool.retouch.smudge",
        "tool.retouch.dodge", "tool.retouch.burn", "tool.retouch.sponge",
    };
    for (int i = 0; i < retouchModeActions.size() && i < 6; ++i)
        add(kRetouchIds[i], retouchModeActions.at(i));
    static const char* const adjustmentRegistry[] = {
        "adjustments.brightnessContrast", "adjustments.hueSaturation",
        "adjustments.shadowsHighlights", "adjustments.vignette",
        "adjustments.invert", "adjustments.posterize", "adjustments.threshold",
        "adjustments.levels", "adjustments.curves", "adjustments.channelMixer",
        "adjustments.gradientMap",
    };
    for (int i = 0; i < adjustmentActions.size() && i < 11; ++i)
        add(adjustmentRegistry[i], adjustmentActions[i]);
    add("filter.blurGaussian", blurGaussianAction); add("filter.blurMotion", blurMotionAction);
    add("filter.noiseAdd", noiseAddAction);
    add("filter.distortTwirl", distortTwirlAction); add("filter.distortPinch", distortPinchAction);
    add("filter.distortRipple", distortRippleAction);
    add("ai.removeBackground", removeBgAiAction); add("ai.quickRemoveBackground", removeBgAiQuickAction);
    add("ai.mockup", mockupAction); add("image.editInMiniPaint", editInMiniPaintAction); add("settings.open", settingsAction); add("settings.shortcuts", shortcutsAction);
    add("help.startScreen", startScreenAction); add("help.about", aboutAction); add("help.aboutQt", aboutQtAction);
    add("help.commandPalette", commandPaletteAction);
    add("help.quickTour", quickTourAction);
    add("layer.backgrounds", backgroundsAction);
    add("help.quickReference", quickReferenceAction);

    // Acções que ficavam de fora do registo (e portanto sem atalho
    // configurável nem pesquisa): formas extra, filtros artísticos/tonais,
    // Select ▸ Modify, zonas seguras e utilitários de janela/projeto.
    static const char* const newShapeRegistry[] = {
        "shape.triangle", "shape.diamond", "shape.pentagon", "shape.hexagon",
        "shape.cross", "shape.checkmark", "shape.cloud", "shape.explosion",
    };
    for (int i = 0; i < addNewShapeActions.size() && i < 8; ++i)
        add(newShapeRegistry[i], addNewShapeActions[i]);

    static const char* const artisticFilterRegistry[] = {
        "filter.grayscale", "filter.sepia", "filter.vintage",
        "filter.highContrast", "filter.vividPop", "filter.cyberpunk",
        "filter.goldenHour", "filter.cinemaNoir", "filter.invert",
        "filter.posterize", "filter.threshold",
    };
    for (int i = 0; i < filterActions.size() && i < 11; ++i)
        add(artisticFilterRegistry[i], filterActions[i]);

    static const char* const modifyRegistry[] = {
        "select.modify.expand", "select.modify.contract",
        "select.modify.border", "select.modify.smooth", "select.modify.feather",
    };
    for (int i = 0; i < modifyActions.size() && i < 5; ++i)
        add(modifyRegistry[i], modifyActions[i]);

    add("view.safeNone", safeNoneAction); add("view.safeYouTube", safeYouTubeAction);
    add("view.safeInstagram", safeInstagramAction); add("view.safeTikTok", safeTikTokAction);
    add("window.workspaceLayout", workspaceLayoutAction);
    add("macro.start", macroStartAction); add("macro.stop", macroStopAction);
    add("macro.replay", macroReplayAction); add("macro.clear", macroClearAction);
    add("macro.runScript", macroRunScriptAction);
    add("window.newTab", newTabAction); add("window.openInNewTab", openInNewTabAction);
    add("window.closeTab", closeTabAction); add("window.nextTab", nextTabAction); add("window.previousTab", previousTabAction); add("window.closeOtherTabs", closeOtherTabsAction); add("window.closeAllTabs", closeAllTabsAction);
    add("layer.layerComps", layerCompsAction);
    add("layer.documentCheckpoint", documentCheckpointAction); add("layer.restoreCheckpoint", restoreCheckpointAction);
    add("layer.webSlices", webSlicesAction);
    add("view.simpleWorkspace", simpleWorkspaceAction); add("view.accessibilityCheck", accessibilityCheckAction); add("window.advancedMode", toggleAdvancedModeAction);
    add("select.refineEdge", refineEdgeAction);
    add("help.sampleProjects", sampleProjectsAction);
}

QVector<QAction*> ActionManager::allActions() const
{
    return findChildren<QAction*>().toVector();
}

QString ActionManager::actionId(const QAction* action) const
{
    if (!action)
        return QString();
    for (auto it = m_shortcutActions.cbegin(); it != m_shortcutActions.cend(); ++it) {
        if (it.value() == action)
            return it.key();
    }
    return QString();
}

void ActionManager::loadCustomShortcuts()
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("shortcuts"));
    for (auto it = m_shortcutActions.cbegin(); it != m_shortcutActions.cend(); ++it) {
        if (settings.contains(it.key()) && it.value()) {
            const QString portable = settings.value(it.key()).toString();
            it.value()->setShortcut(QKeySequence::fromString(portable, QKeySequence::PortableText));
        }
    }
    settings.endGroup();
}

void ActionManager::refreshIcons()
{
    auto setIf = [](QAction* act, const QIcon& icon) {
        if (act)
            act->setIcon(icon);
    };

    // Arquivo & Abas
    setIf(newAction, ThemeIcons::actionNewDocument());
    setIf(newFromClipboardAction, ThemeIcons::actionNewDocument());
    setIf(duplicateDocumentAction, ThemeIcons::actionNewDocument());
    setIf(openAction, ThemeIcons::actionOpenFolder());
    setIf(saveAction, ThemeIcons::actionSave());
    setIf(saveAsAction, ThemeIcons::actionSaveAs());
    setIf(importAction, ThemeIcons::actionImport());
    setIf(exportAction, ThemeIcons::actionExport());
    setIf(exportDocumentPngAction, ThemeIcons::actionExport());
    setIf(exportSocialPackageAction, ThemeIcons::actionExport());
    setIf(quickExportLayerPngAction, ThemeIcons::actionExport());
    setIf(batchAction, ThemeIcons::actionBatch());
    setIf(workspaceLayoutAction, ThemeIcons::actionSettings());
    setIf(newTabAction, ThemeIcons::actionNewDocument());
    setIf(openInNewTabAction, ThemeIcons::actionOpenFolder());
    setIf(closeTabAction, ThemeIcons::actionQuit());
    setIf(quitAction, ThemeIcons::actionQuit());
    setIf(revealInFolderAction, ThemeIcons::actionOpenFolder());
    setIf(copyPathAction, ThemeIcons::actionOpenFolder());

    // Edição & Visualização
    setIf(undoAction, ThemeIcons::actionUndo());
    setIf(redoAction, ThemeIcons::actionRedo());
    setIf(copyAction, ThemeIcons::actionCopy());
    setIf(cutAction, ThemeIcons::actionCut());
    setIf(pasteAction, ThemeIcons::actionPaste());
    setIf(pasteIntoAction, ThemeIcons::actionPasteInto());
    setIf(copyCanvasImageAction, ThemeIcons::actionCopy());
    setIf(zoomInAction, ThemeIcons::actionZoomIn());
    setIf(zoomOutAction, ThemeIcons::actionZoomOut());
    setIf(zoomFitAction, ThemeIcons::actionZoomFit());
    setIf(zoomToSelectionAction, ThemeIcons::actionZoomFit());
    setIf(toggleGridAction, ThemeIcons::actionGrid());
    setIf(toggleSnapAction, ThemeIcons::actionSnap());
    setIf(toggleHistoryAction, ThemeIcons::actionHistory());
    setIf(toggleRulersAction, ThemeIcons::actionRulers());
    setIf(toggleGuidesAction, ThemeIcons::actionGuides());
    setIf(newGuideAction, ThemeIcons::actionGuides());
    setIf(clearGuidesAction, ThemeIcons::actionGuides());
    setIf(toggleNavigatorAction, ThemeIcons::actionNavigator());
    setIf(toggleSwatchesAction, ThemeIcons::actionSwatches());
    setIf(toggleLayersDockAction, ThemeIcons::actionLayers());
    setIf(channelsSoloAction, ThemeIcons::layerVisibility(true));
    setIf(channelsOpacityAction, ThemeIcons::actionColorRange());
    setIf(toggleTextDockAction, ThemeIcons::actionInspector());
    setIf(toggleShapeDockAction, ThemeIcons::actionInspector());
    setIf(toggleImageDockAction, ThemeIcons::actionInspector());
    setIf(safeYouTubeAction, ThemeIcons::actionSafeZones());
    setIf(safeInstagramAction, ThemeIcons::actionSafeZones());
    setIf(safeTikTokAction, ThemeIcons::actionSafeZones());

    // Camadas & Formas
    setIf(addTextAction, ThemeIcons::toolText());
    setIf(addFillLayerAction, ThemeIcons::toolGradient());
    setIf(addAdjustmentLayerAction, ThemeIcons::actionAdjustments());
    setIf(addRectAction, ThemeIcons::toolShape());
    setIf(addRoundedRectAction, ThemeIcons::toolShape());
    setIf(addEllipseAction, ThemeIcons::toolShape());
    setIf(addLineAction, ThemeIcons::toolShape());
    setIf(addArrowRightAction, ThemeIcons::toolShape());
    setIf(addArrowCurvedAction, ThemeIcons::toolShape());
    setIf(addStarAction, ThemeIcons::toolShape());
    setIf(addBadgeAction, ThemeIcons::toolShape());
    setIf(addSpeechBubbleAction, ThemeIcons::toolShape());
    setIf(addHeartAction, ThemeIcons::toolShape());
    for (QAction* act : addNewShapeActions)
        setIf(act, ThemeIcons::toolShape());

    // Alinhamento & Distribuição
    setIf(alignLeftAction, ThemeIcons::actionAlignLeft());
    setIf(alignCenterXAction, ThemeIcons::actionAlignCenter());
    setIf(alignRightAction, ThemeIcons::actionAlignRight());
    setIf(alignTopAction, ThemeIcons::actionAlignTop());
    setIf(alignCenterYAction, ThemeIcons::actionAlignMiddle());
    setIf(alignBottomAction, ThemeIcons::actionAlignBottom());
    setIf(alignCenterBothAction, ThemeIcons::actionAlignCenter());
    setIf(centerOnCanvasAction, ThemeIcons::actionAlignCenter());
    setIf(distributeHAction, ThemeIcons::actionDistributeH());
    setIf(distributeVAction, ThemeIcons::actionDistributeV());

    // Estrutura & Transformação
    setIf(groupAction, ThemeIcons::layerTypeGroup());
    setIf(ungroupAction, ThemeIcons::layerTypeGroup());
    setIf(mergeSelectedAction, ThemeIcons::actionMergeLayers());
    setIf(mergeDownAction, ThemeIcons::actionMergeLayers());
    setIf(mergeVisibleAction, ThemeIcons::actionMergeLayers());
    setIf(flattenAction, ThemeIcons::actionFlatten());
    setIf(duplicateLayerAction, ThemeIcons::actionDuplicate());
    setIf(rasterizeLayerAction, ThemeIcons::layerTypeImage());
    setIf(flipHAction, ThemeIcons::actionFlipH());
    setIf(flipVAction, ThemeIcons::actionFlipV());
    setIf(rotateLeftAction, ThemeIcons::actionRotateLeft());
    setIf(rotateRightAction, ThemeIcons::actionRotateRight());
    setIf(imageSizeAction, ThemeIcons::actionImageSize());
    setIf(canvasSizeAction, ThemeIcons::actionCanvasSize());
    setIf(trimCanvasAction, ThemeIcons::actionTrim());
    setIf(deleteAction, ThemeIcons::actionDelete());
    setIf(createClippingMaskAction, ThemeIcons::iconClipMask());
    setIf(releaseClippingMaskAction, ThemeIcons::iconClipMask());

    // Seleção & Ferramentas
    setIf(selectAllAction, ThemeIcons::actionSelectAll());
    setIf(deselectAction, ThemeIcons::actionDeselect());
    setIf(invertSelectionAction, ThemeIcons::actionInvertSelection());
    setIf(reselectAction, ThemeIcons::actionSelectAll());
    setIf(transformSelectionAction, ThemeIcons::actionModifySelection());
    setIf(rotateSelectionCWAction, ThemeIcons::actionRotateRight());
    setIf(rotateSelectionCCWAction, ThemeIcons::actionRotateLeft());
    setIf(saveSelectionAction, ThemeIcons::actionSave());
    setIf(selectionOpsAction, ThemeIcons::actionModifySelection());
    setIf(colorRangeAction, ThemeIcons::actionColorRange());
    setIf(fillSelectionAction, ThemeIcons::actionFillSelection());
    setIf(contentAwareFillAction, ThemeIcons::actionFillSelection());
    setIf(strokeSelectionAction, ThemeIcons::actionStrokeSelection());
    setIf(clearSelectionAction, ThemeIcons::actionClearSelection());
    setIf(refineEdgeAction, ThemeIcons::actionRefineEdge());
    for (QAction* act : modifyActions)
        setIf(act, ThemeIcons::actionModifySelection());
    setIf(selectSubjectAction, ThemeIcons::actionSparklesAi());
    setIf(removeBgAiAction, ThemeIcons::actionSparklesAi());
    setIf(removeBgAiQuickAction, ThemeIcons::actionMagicQuick());
    setIf(mockupAction, ThemeIcons::actionMockup());
    for (QAction* act : filterActions)
        setIf(act, ThemeIcons::actionEffectsFx());
    setIf(blurGaussianAction, ThemeIcons::actionEffectsFx());
    setIf(blurMotionAction, ThemeIcons::actionEffectsFx());
    setIf(noiseAddAction, ThemeIcons::actionEffectsFx());
    setIf(distortTwirlAction, ThemeIcons::actionEffectsFx());
    setIf(distortPinchAction, ThemeIcons::actionEffectsFx());
    setIf(distortRippleAction, ThemeIcons::actionEffectsFx());
    for (QAction* act : adjustmentActions)
        setIf(act, ThemeIcons::actionAdjustments());
    setIf(toolSelectAction, ThemeIcons::toolSelect());
    setIf(toolMarqueeAction, ThemeIcons::toolMarquee());
    setIf(toolLassoAction, ThemeIcons::toolLasso());
    setIf(toolScissorsAction, ThemeIcons::toolScissors());
    setIf(toolWandAction, ThemeIcons::toolWand());
    setIf(toolCropAction, ThemeIcons::toolCrop());
    setIf(toolPaintAction, ThemeIcons::toolPaint());
    setIf(toolGradientAction, ThemeIcons::toolGradient());
    setIf(toolFloodAction, ThemeIcons::toolFlood());
    setIf(toolCloneAction, ThemeIcons::toolClone());
    setIf(toolRetouchAction, ThemeIcons::toolRetouch());
    setIf(toolHealingAction, ThemeIcons::toolHealing());
    setIf(toolEyedropperAction, ThemeIcons::toolEyedropper());
    setIf(toolPenAction, ThemeIcons::toolPen());
    setIf(toolVectorNodesAction, ThemeIcons::toolVectorNodes());
    setIf(editInMiniPaintAction, ThemeIcons::actionExport());

    // Sistema & Ajuda
    setIf(settingsAction, ThemeIcons::actionSettings());
    setIf(shortcutsAction, ThemeIcons::actionKeyboard());
    setIf(commandPaletteAction, ThemeIcons::actionCommandPalette());
    setIf(quickTourAction, ThemeIcons::actionHelp());
    setIf(quickReferenceAction, ThemeIcons::actionHelp());
    setIf(layerCompsAction, ThemeIcons::actionLayerComps());
    setIf(documentCheckpointAction, ThemeIcons::actionSave());
    setIf(restoreCheckpointAction, ThemeIcons::actionUndo());
    setIf(webSlicesAction, ThemeIcons::actionWebSlices());
    setIf(simpleWorkspaceAction, ThemeIcons::actionSettings());
    setIf(accessibilityCheckAction, ThemeIcons::actionHelp());
    setIf(toggleAdvancedModeAction, ThemeIcons::actionSliders());
    setIf(backgroundsAction, ThemeIcons::actionNewDocument());
    setIf(startScreenAction, ThemeIcons::actionNewDocument());
    setIf(sampleProjectsAction, ThemeIcons::actionOpenFolder());
    setIf(aboutAction, ThemeIcons::actionAbout());
}

void ActionManager::persistShortcut(const QString& id, const QKeySequence& key) const
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("shortcuts"));
    settings.setValue(id, key.toString(QKeySequence::PortableText));
    settings.endGroup();
    settings.sync();
}

} // namespace cc
