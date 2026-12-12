#pragma once

#include <QAction>
#include <QActionGroup>
#include <QList>
#include <QObject>
#include <QString>
#include <QMap>
#include <QKeySequence>
#include <memory>

#include "core/layers/Layer.h"
#include "services/MacroRecorder.h"
#include "services/Scripting.h"

namespace cc {

class I18nService;

struct NewShapeDef {
    ShapeKind kind;
    const char* key;
    const char* fallback;
};

extern const NewShapeDef kNewShapeDefs[8];
constexpr int kNewShapeCount = 8;

class ActionManager final : public QObject {
    Q_OBJECT

public:
    explicit ActionManager(QObject* parent = nullptr);
    ~ActionManager() override = default;

    void createActions(I18nService* i18n);
    void retranslate(I18nService* i18n);
    void refreshIcons();
    void selectToolByName(const QString& name);

    QAction* newAction = nullptr;
    QAction* newFromClipboardAction = nullptr;
    QAction* duplicateDocumentAction = nullptr;
    QAction* openAction = nullptr;
    QAction* saveAction = nullptr;
    QAction* saveAsAction = nullptr;
    QAction* importAction = nullptr;
    QAction* exportAction = nullptr;
    QAction* exportDocumentPngAction = nullptr;
    QAction* exportSocialPackageAction = nullptr;
    QAction* batchAction = nullptr;
    QAction* dataMergeAction = nullptr;
    QAction* workspaceLayoutAction = nullptr;
    QAction* macroStartAction = nullptr;
    QAction* macroStopAction = nullptr;
    QAction* macroReplayAction = nullptr;
    QAction* macroClearAction = nullptr;
    QAction* macroRunScriptAction = nullptr;
    QAction* newTabAction = nullptr;
    QAction* openInNewTabAction = nullptr;
    QAction* closeTabAction = nullptr;
    QAction* nextTabAction = nullptr;
    QAction* previousTabAction = nullptr;
    QAction* closeOtherTabsAction = nullptr;
    QAction* closeAllTabsAction = nullptr;
    QAction* quitAction = nullptr;
    QAction* revealInFolderAction = nullptr;
    QAction* copyPathAction = nullptr;

    QAction* undoAction = nullptr;
    QAction* redoAction = nullptr;

    // Edit ▸ Copiar / Recortar / Colar
    QAction* copyAction = nullptr;
    QAction* cutAction = nullptr;
    QAction* pasteAction = nullptr;
    QAction* pasteIntoAction = nullptr;
    QAction* copyCanvasImageAction = nullptr;

    // Edit ▸ Fill / Stroke / Clear (atuam sobre a seleção de píxeis ativa)
    QAction* fillSelectionAction = nullptr;
    QAction* contentAwareFillAction = nullptr;
    QAction* strokeSelectionAction = nullptr;
    QAction* clearSelectionAction = nullptr;

    QAction* zoomInAction = nullptr;
    QAction* zoomOutAction = nullptr;
    QAction* zoomFitAction = nullptr;
    QAction* zoomToSelectionAction = nullptr;

    QAction* addTextAction = nullptr;
    QAction* addFillLayerAction = nullptr;
    QAction* addAdjustmentLayerAction = nullptr;
    QAction* addRectAction = nullptr;
    QAction* addRoundedRectAction = nullptr;
    QAction* addEllipseAction = nullptr;
    QAction* addLineAction = nullptr;
    QAction* addArrowRightAction = nullptr;
    QAction* addArrowCurvedAction = nullptr;
    QAction* addStarAction = nullptr;
    QAction* addBadgeAction = nullptr;
    QAction* addSpeechBubbleAction = nullptr;
    QAction* addHeartAction = nullptr;

    QAction* alignLeftAction = nullptr;
    QAction* alignCenterXAction = nullptr;
    QAction* alignRightAction = nullptr;
    QAction* alignTopAction = nullptr;
    QAction* alignCenterYAction = nullptr;
    QAction* alignBottomAction = nullptr;
    QAction* alignCenterBothAction = nullptr;
    QAction* centerOnCanvasAction = nullptr;
    QAction* distributeHAction = nullptr;
    QAction* distributeVAction = nullptr;

    QAction* groupAction = nullptr;
    QAction* ungroupAction = nullptr;
    QAction* mergeSelectedAction = nullptr;
    QAction* mergeDownAction = nullptr;
    QAction* mergeVisibleAction = nullptr;
    QAction* flattenAction = nullptr;
    QAction* duplicateLayerAction = nullptr;
    QAction* rasterizeLayerAction = nullptr;
    QAction* smartConvertAction = nullptr;
    QAction* smartResetAction = nullptr;
    QAction* smartEditAction = nullptr;
    QAction* smartUpdateAction = nullptr;

    QAction* textBehindSubjectAction = nullptr;
    QAction* flipHAction = nullptr;
    QAction* flipVAction = nullptr;
    QAction* rotateLeftAction = nullptr;
    QAction* rotateRightAction = nullptr;

    // Image ▸ Image Size / Canvas Size / Rotate Canvas
    QAction* imageSizeAction = nullptr;
    QAction* canvasSizeAction = nullptr;
    QAction* trimCanvasAction = nullptr;
    QAction* contentAwareScaleAction = nullptr;
    QAction* rotateCanvasCwAction = nullptr;
    QAction* rotateCanvasCcwAction = nullptr;
    QAction* rotateCanvas180Action = nullptr;

    QAction* deleteAction = nullptr;
    // Exportação rápida da camada selecionada (menu Camada + atalho).
    QAction* quickExportLayerPngAction = nullptr;
    QAction* lockLayerAction = nullptr;
    QAction* createClippingMaskAction = nullptr;
    QAction* releaseClippingMaskAction = nullptr;
    QAction* invertMaskAction = nullptr;
    QAction* applyMaskAction = nullptr;
    QAction* removeMaskAction = nullptr;
    QAction* maskToSelectionAction = nullptr;
    QAction* disableMaskAction = nullptr;
    QAction* maskFeatherAction = nullptr;
    QAction* maskDensityAction = nullptr;
    QAction* maskFromLayerAlphaAction = nullptr;
    QAction* copyStyleAction = nullptr;
    QAction* pasteStyleAction = nullptr;
    QAction* editNotesAction = nullptr;
    QAction* editMaskAction = nullptr;
    QAction* viewMaskAction = nullptr;
    QAction* quickMaskAction = nullptr;
    QAction* editChannelAction = nullptr;
    QAction* marqueeFixedRatioAction = nullptr;
    QAction* marqueeFixedSizeAction = nullptr;
    QAction* marqueeFixedClearAction = nullptr;
    QAction* marqueeNumericAction = nullptr;
    QAction* selectAllAction = nullptr;
    QAction* deselectAction = nullptr;
    QAction* invertSelectionAction = nullptr;
    QAction* reselectAction = nullptr;
    QAction* transformSelectionAction = nullptr;
    QAction* rotateSelectionCWAction = nullptr;
    QAction* rotateSelectionCCWAction = nullptr;
    QAction* saveSelectionAction = nullptr;
    QAction* selectionOpsAction = nullptr;
    QAction* colorRangeAction = nullptr;
    QAction* selectSubjectAction = nullptr;

    QAction* toolSelectAction = nullptr;
    QAction* toolCropAction = nullptr;
    QAction* toolScissorsAction = nullptr;
    QAction* toolWandAction = nullptr;
    QAction* toolCloneAction = nullptr;
    QAction* toolPaintAction = nullptr;
    QAction* toolFloodAction = nullptr;
    QAction* toolEyedropperAction = nullptr;
    QAction* toolPenAction = nullptr;
    QAction* toolVectorNodesAction = nullptr;
    QAction* toolQuickSelectAction = nullptr;
    QAction* toolHandAction = nullptr;
    QAction* toolZoomAction = nullptr;
    QAction* toolHistoryBrushAction = nullptr;
    QAction* toolLiquifyAction = nullptr;
    QAction* toolTypeMaskAction = nullptr;
    QAction* toolFrameAction = nullptr;
    QAction* toolRetouchAction = nullptr;
    QAction* toolHealingAction = nullptr;

    QAction* removeBgAiAction = nullptr;
    QAction* removeBgAiQuickAction = nullptr;
    QAction* mockupAction = nullptr;

    QList<QAction*> addNewShapeActions;
    QList<QAction*> modifyActions;
    QActionGroup* toolGroup = nullptr;
    QAction* toolMarqueeAction = nullptr;
    QAction* toolLassoAction = nullptr;
    QAction* lassoPolygonalAction = nullptr;
    QAction* lassoFeatherAction = nullptr;
    QAction* lassoMagneticAction = nullptr;
    QAction* lassoMagneticRadiusAction = nullptr;
    QAction* toolGradientAction = nullptr;

    QList<QAction*> filterActions;
    /// Submenus Filter ▸ Blur / Noise / Distort (filtros com diálogo de parâmetros)
    QAction* blurGaussianAction = nullptr;
    QAction* blurMotionAction = nullptr;
    QAction* noiseAddAction = nullptr;
    QAction* distortTwirlAction = nullptr;
    QAction* distortPinchAction = nullptr;
    QAction* distortRippleAction = nullptr;
    /// Ações do submenu Image ▸ Adjustments (na ordem de kAdjustmentTypes).
    QList<QAction*> adjustmentActions;
    /// Sub-modos de pincel/retoque como ações (menu Ferramentas + paleta):
    /// 5 tipos de pincel e 6 modos de retoque, grupos exclusivos próprios
    /// (não entram no toolGroup das CanvasTools).
    QList<QAction*> paintBrushActions;
    QList<QAction*> retouchModeActions;

    QAction* settingsAction = nullptr;
    QAction* shortcutsAction = nullptr;
    QAction* commandPaletteAction = nullptr;
    QAction* quickTourAction = nullptr;
    QAction* backgroundsAction = nullptr;
    QAction* quickReferenceAction = nullptr;
    QAction* layerCompsAction = nullptr;
    QAction* documentCheckpointAction = nullptr;
    QAction* restoreCheckpointAction = nullptr;
    QAction* toggleAdvancedModeAction = nullptr;
    QAction* simpleWorkspaceAction = nullptr;
    QAction* accessibilityCheckAction = nullptr;
    QAction* refineEdgeAction = nullptr;
    QAction* webSlicesAction = nullptr;
    QAction* startScreenAction = nullptr;
    QAction* sampleProjectsAction = nullptr;
    QAction* aboutAction = nullptr;
    QAction* aboutQtAction = nullptr;

    QAction* toggleGridAction = nullptr;
    QAction* toggleSnapAction = nullptr;
    QAction* toggleHistoryAction = nullptr;
    QAction* toggleRulersAction = nullptr;
    QAction* toggleGuidesAction = nullptr;
    QAction* newGuideAction = nullptr;
    QAction* clearGuidesAction = nullptr;
    QAction* toggleNavigatorAction = nullptr;
    QAction* toggleSwatchesAction = nullptr;
    QAction* toggleToolsBarAction = nullptr;
    QAction* toggleRightPanelAction = nullptr;
    QAction* toggleLayersDockAction = nullptr;
    QAction* toggleChannelsDockAction = nullptr;
    QAction* channelsSoloAction = nullptr;
    QAction* channelsOpacityAction = nullptr;
    QAction* toggleTextDockAction = nullptr;
    QAction* toggleShapeDockAction = nullptr;
    QAction* toggleImageDockAction = nullptr;

    QAction* safeNoneAction = nullptr;
    QAction* safeYouTubeAction = nullptr;
    QAction* safeInstagramAction = nullptr;
    QAction* safeTikTokAction = nullptr;

    /// Todas as acções criadas, na ordem de criação (igual à dos
    /// menus). Base da paleta de comandos: as acções são filhas do
    /// ActionManager, pelo que basta enumerá-las.
    QVector<QAction*> allActions() const;

    /// Id estável de uma acção no registo de atalhos (vazio se não constar).
    QString actionId(const QAction* action) const;
    QString actionText(const QString& actionId) const;

    /// Look up a registered action by its ActionManager id (command palette
    /// key, e.g. "layer.invertMask"). Returns nullptr when unknown.
    QAction* shortcutAction(const QString& id) const { return m_shortcutActions.value(id); }

    QMap<QString, QKeySequence> getAllShortcuts() const;
    bool setShortcut(const QString& actionName, const QKeySequence& key);
    QKeySequence getShortcut(const QString& actionName) const;
    QKeySequence defaultShortcut(const QString& actionName) const;
    bool resetShortcut(const QString& actionName);
    void resetAllShortcuts();

private:
    void registerShortcutActions();
    void loadCustomShortcuts();
    void persistShortcut(const QString& id, const QKeySequence& key) const;

    QMap<QString, QAction*> m_shortcutActions;
    QMap<QString, QKeySequence> m_defaultShortcuts;
    MacroRecorder m_macroRecorder;
    QString m_macroFailedMessage;
    QString m_macroScriptFilter;
};

} // namespace cc
