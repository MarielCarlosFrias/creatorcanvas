#pragma once

#include <QMainWindow>
#include <QList>
#include <QPointF>
#include <QString>
#include <QVector>

#include <memory>
#include <optional>
#include <functional>

#include "core/Document.h"
#include "core/history/CommandStack.h"
#include "core/document/NewDocumentSpec.h"
#include "core/geometry/LayerAlignment.h"
#include "services/presetstore.h"
#include "services/textstylestore.h"
#include "services/LayerClipboard.h"
#include "services/autosaveservice.h"
#include "services/recentfiles.h"
#include "tools/CanvasTool.h"
#include "ui/idlecoach.h"

class QCloseEvent;
class QResizeEvent;
class QShowEvent;
class QDockWidget;
class QLabel;
class QMenu;
class QAction;
class QActionGroup;
class QStackedWidget;
class QToolBar;
class QScrollArea;
class QTabBar;
class QComboBox;
class QCheckBox;
class QPushButton;
class QSlider;
class QLabel;
class QFrame;
class QToolButton;
class QTimer;
class QProgressBar;
class QThread;

namespace cc {

class TransformBar;

class I18nService;
class SettingsService;
class DocumentController;
class CanvasView;
class LayersPanel;
class TextInspector;
class ShapeInspector;
class ImageInspector;
class FrameInspector;
class HistoryPanel;
class NavigatorPanel;
class SwatchPanel;
class StartScreen;
class ToolOptionsBar;
class ActionManager;
class CommandPalette;
class MenuBuilder;
class OnboardingPanel;
class OnboardingTour;
class ShortcutDialog;
class SettingsDialog;
struct ExportSettings;
class ExportCoordinator;
class PackBrowser;
class DockVisibilityPolicy;

/// Aba de documento aberta na janela principal. O conteúdo vivo é persistido
/// num slot (.creatorcanvas real ou temporário) para permitir trocar de aba
/// sem perder trabalho não guardado.
struct DocumentTab {
    QString title;
    QString filePath;   // vazio para documentos novos não guardados
    QString slotPath;   // ficheiro real ou temporário que contém o estado da aba
    bool tempSlot = false;
    bool modified = false;
};

class MainWindow final : public QMainWindow
{
    Q_OBJECT
public:
    /// suppressStartupInteractions=true é usado por `--smoke-test` e
    /// `--ui-snapshot`: sem isso o diálogo de recuperação (ou "alterações
    /// não salvas") abre modal e trava qualquer execução headless, e o
    /// autosave deixa um recovery falso que quebra a execução seguinte.
    explicit MainWindow(SettingsService* settings,
                        I18nService* i18n,
                        QWidget* parent = nullptr,
                        bool suppressStartupInteractions = false);
    ~MainWindow() override;

    /// Ferramenta de desenvolvimento (--ui-snapshot): seleciona a
    /// ferramenta pelo nome usando a mesma action da UI.
    void selectToolByName(const QString& name);

    /// Documento actualmente aberto (nullptr antes de abrir/criar um).
    Document* document() const { return m_document; }

    /// Selecciona uma camada (como se o utilizador clicasse na lista).
    void selectLayer(const cc::LayerId& id);

    /// Registo de ações (command palette + atalhos + menus).
    ActionManager* actions() const { return m_actions; }

    /// Ferramenta de desenvolvimento (--ui-snapshot): cria um documento demo
    /// para o canvas não ficar vazio nas capturas.
    void createDemoDocumentForSnapshot();

    /// Em janelas estreitas, esconde rótulos longos e encolhe sliders para
    /// a barra de opções não ficar cortada (o conteúdo é rolável, mas
    /// esconder os rótulos evita rolagem na maioria dos casos).
    void applyToolOptionsCompact(bool compact);

    void openFromPath(const QString& path);
    // Abas de documentos (vários ambientes de trabalho na mesma janela).
    void newTab();
    void openInNewTab();
    void closeCurrentTab();
    void closeTabAt(int index);
    void switchToTab(int index);
    void nextTab();
    void previousTab();
    void closeOtherTabs();
    void closeAllTabs();

protected:
    void closeEvent(QCloseEvent*) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent*) override;
    void changeEvent(QEvent*) override;
    void showEvent(QShowEvent*) override;

private:
    void createDefaultDocument();
    void connectDocumentSignals();
    void syncDisableMaskChecked(const LayerId& id);
    void buildCentralWidget();
    void buildLayersDock();
    void buildSidePanels();
    void buildActions();
    void connectActionSignals();
    void buildToolBars();
    void buildMenus();
    void buildStatusBar();
    void showStartScreen();
    void enterEditor();
    void attachDocument(std::unique_ptr<Document> doc, const QString& filePath = QString());
    int addDocumentTab(const QString& title, const QString& filePath);
    bool restoreOpenTabs();
    void saveOpenTabs();
    void updateDocTabsUi();
    void syncCurrentTabChrome();   // barra + flags, sem renderizar thumbnails
    QString docTabTitle(const DocumentTab& tab) const;
    bool saveCurrentTabToSlot();
    void startFromPreset(const NewDocumentSpec& spec);
    void startFromTemplate(int templateKind);
    void newDocument();
    /// Cria um documento novo com a imagem atual do clipboard do sistema.
    void newDocumentFromClipboard();
    /// Duplica o documento atual em memória (sem gravar) como uma cópia sem título.
    void duplicateDocument();
    void importImageViaDialog();
    void importImage(const QString& filePath);
    void exportImage();
    /// Gera um pacote com formatos prontos para redes sociais.
    void exportSocialPackage();
    /// Codifica/grava uma imagem já composta fora da thread da interface.
    void startRasterExport(const ExportSettings& settings, const QString& path,
                           std::function<void(const QString&)> failureFallback = {});
    void showExportProgress(const QString& message);
    void completeExport(bool success, const QString& path, const QString& error);
    void setExportActionsEnabled(bool enabled);
    void openBatchDialog();
    void openWorkspaceLayoutDialog();
    void openCommandPalette();
    void quickExportSelectedLayerPng();
    void updateCanvasEmptyHint();
    void positionCanvasEmptyHint();
    void showBeginnerTipsBar();
    void showToolHint(CanvasTool tool);
    void buildOnboardingDock();
    void updateOnboarding();
    void checkAccessibility();
    void startOnboardingTour();
    void markExported();
    void openPackBrowser();
    void openQuickReference();
    /// Janelas de consulta (atalhos, referencia) reutilizaveis.
    void openShortcutsDialog();
    /// Confirmação curta e não-modal (tosta) para acções concluídas.
    void showToast(const QString& text, int msec = 2500);
    /// Tosta com botao DESFAZER (accoes destrutivas, 6 s por omissao).
    void showUndoToast(const QString& text, int msec = 6000);
    void applyPackItem(const QString& resource, const QSize& naturalSize);
    /// Texto i18n do namespace "editor" com recaída quando não há serviço.
    QString i18nText(const QString& key, const QString& fallback) const;
    /// Pasta inicial dos diálogos de exportação: a última usada, senão a do
    /// projecto, senão a home. Evita caçar a pasta em cada exportação.
    QString initialExportDir(const QString& suggestedDir = QString()) const;
    bool processBatchFile(const QString& inputPath, const QString& outputPath,
                          const QStringList& operations, const QSize& resizeSize,
                          bool keepAspectRatio, const QByteArray& outputFormat,
                          int outputQuality, bool overwrite,
                          QString* errorMessage = nullptr);
    void quickExportLayerPng(const LayerId& id);
    void quickExportDocumentPng();
    void quickExportDocumentPngViaDialog();
    void flipLayer(bool horizontal);
    void rotateLayer(double degrees);
    void addText();
    void addShape(ShapeKind kind);
    using AlignTarget = cc::AlignTarget;
    void alignSelectedLayer(AlignTarget target);
    void alignMultipleLayers(AlignTarget target);
    /// Centra a camada selecionada no meio do canvas (um passo de undo).
    void centerSelectedLayerOnCanvas();
    void distributeHorizontally();
    void distributeVertically();
    void groupSelectedLayers();
    void ungroupSelectedLayer();
    void mergeSelectedLayers();
    void mergeVisibleLayers();
    void flattenDocument();
    void duplicateSelectedLayer();
    void mergeDownSelectedLayer();
    void rasterizeSelectedLayer();
    void addAdjustmentLayer(cc::AdjustmentType type);
    void textBehindSubject();
    void deleteSelectedLayer();

    /// Cria (true) ou libera (false) a máscara de recorte da camada
    /// selecionada — equivale ao botão de recorte do painel de camadas.
    void setSelectedLayerClipped(bool clipped);
    bool saveDocument();
    bool saveDocumentAs();
    void openDocument();
    /// Abre no gestor de ficheiros a pasta do projeto atual (ou da última exportação).
    void revealCurrentInFolder();
    /// Copia o caminho do projeto atual (ou última exportação) para o clipboard.
    void copyCurrentPath();
    void openSampleProjects();
    void refreshRecentMenu();
    bool confirmDiscardUnsavedChanges();
    bool confirmDiscardAllUnsavedChanges(bool* discardUnsaved = nullptr);
    void openSettings();
    /// Ajusta o zoom e centra o viewport na camada selecionada ou na seleção ativa.
    void zoomToSelection();
    /// Aplica uma edição da barra de transformação numérica (um passo de
    /// histórico, fundível durante o arrasto do spin).
    void onTransformEdited(const cc::LayerId& id, cc::AffineTransform oldTransform,
                           cc::AffineTransform newTransform);
    /// Abre o painel de composições de camadas (guardar/aplicar estado).
    /// Abre o painel Refine Edge sobre a selecção activa (modo avançado).

    void openRefineEdge();
    void openLayerComps();
    void createDocumentCheckpoint();
    void restoreDocumentCheckpoint();
    /// Abre o painel de fatias de exportação web.
    void openWebSlices();
    /// Abre o diálogo de ajustes para a camada de imagem selecionada.
    /// `type` escolhe a página inicial (brilho/contraste, curvas, …).
    void openAdjustments(cc::AdjustmentType type);
    void checkForRecoveryFile();
    void updateWindowTitle();
    void retranslateUi();
    void restoreWindowLayout();
    void updateSelectionMenuEnabled();
    void refreshContextualActions();
    void recordHistorySnapshot();
    void reselectSelection();
    void openTransformSelectionDialog();
    void rotateActiveSelection(double degrees);
    void saveCurrentSelection();
    void rebuildLoadSelectionMenu();
    void fillSelectionWithColor(const QColor& color);
    /// Reconstrói píxeis selecionados com inpainting local; um undo.
    void contentAwareFillSelection();
    void strokeSelectionWithColor(const QColor& color, double widthPx);
    void clearSelectionPixels();
    /// Reconstrói pixels selecionados com inpainting local; um undo.
    void copySelectedLayers();
    /// Copia o documento inteiro como imagem PNG transparente para o clipboard do sistema.
    void copyCanvasAsImage();
    void cutSelectedLayer();
    bool pasteFromClipboard();
    void pasteIntoSelection();
    void openImageSizeDialog();
    void openCanvasSizeDialog();
    void trimCanvasToContent();
    void openSmartFilterDialog(cc::AdjustmentType type);
    void rotateCanvas(double degrees);
    void newGuide();
    /// Aplica um filtro de píxeis à camada de imagem ativa (com undo e
    /// respeita a seleção ativa e os locks). |fn| recebe o bitmap original.
    void applyImageFilterToActiveLayer(const std::function<QImage(const QImage&)>& fn,
                                       const QString& commandName);
    /// Substitui o bitmap da camada de imagem ativa com undo (um passo).
    bool commitActiveLayerBitmap(const QImage& newImage, const QString& commandName,
                                 const LayerId& layerId = {});
    quint64 m_filterGeneration = 0;
    bool m_filterInFlight = false;
    bool windowFitsOnScreen() const;
    void updateZoomLabel();
    void updatePositionLabel(const QPointF& documentPos);
    void updateResponsiveLayout();
    void applySimpleWorkspace();
    void updateTransformBarVisibility();
    bool isEditorVisible() const;

    SettingsService* m_settings = nullptr;
    I18nService* m_i18n = nullptr;
    std::unique_ptr<PresetStore> m_presetStore;
    std::unique_ptr<TextStyleStore> m_textStyleStore;
    std::unique_ptr<RecentFiles> m_recentFiles;
    std::unique_ptr<CommandStack> m_history;
    std::unique_ptr<DocumentController> m_docController;
    std::unique_ptr<AutosaveService> m_autosave;
    QString m_configDir;

    Document* m_document = nullptr;
    QStackedWidget* m_centralStack = nullptr;
    QTabBar* m_docTabs = nullptr;
    QVector<DocumentTab> m_docTabsData;
    int m_currentTab = -1;
    bool m_switchingTabs = false;
    StartScreen* m_startScreen = nullptr;
    CanvasView* m_canvas = nullptr;
    LayersPanel* m_layersPanel = nullptr;
    TextInspector* m_textInspector = nullptr;
    ShapeInspector* m_shapeInspector = nullptr;
    FrameInspector* m_frameInspector = nullptr;
    QDockWidget* m_frameDock = nullptr;
    ImageInspector* m_imageInspector = nullptr;
    HistoryPanel* m_historyPanel = nullptr;
    QDockWidget* m_layersDock = nullptr;
    QDockWidget* m_channelsDock = nullptr;
    class ChannelsPanel* m_channelsPanel = nullptr;
    QDockWidget* m_textDock = nullptr;
    QDockWidget* m_shapeDock = nullptr;
    QDockWidget* m_imageDock = nullptr;
    QDockWidget* m_historyDock = nullptr;
    QDockWidget* m_navigatorDock = nullptr;
    QDockWidget* m_swatchesDock = nullptr;
    NavigatorPanel* m_navigatorPanel = nullptr;
    SwatchPanel* m_swatchesPanel = nullptr;
    LayerId m_selectedId;
    QString m_currentFilePath;
    bool m_overwriteExisting = false;
    /// Sugestão de caminho para o próximo "Salvar Como" (ex.: origem de uma
    /// recuperação aberta como cópia) — pré-preenche o diálogo.
    QString m_suggestedSavePath;
    bool m_modified = false;

    ActionManager* m_actions = nullptr;
    // Paleta de comandos: instância única reaberta (destroyed limpa o ponteiro).
    cc::CommandPalette* m_commandPalette = nullptr;

    // Ajuda a iniciantes: dica centrada quando o documento não tem camadas
    // e barra de dicas dispensável no topo do editor.
    QLabel* m_canvasEmptyHint = nullptr;
    QFrame* m_tipsBar = nullptr;

    // Primeiros passos: painel com quatro objectivos que se marcam sozinhos.
    QDockWidget* m_onboardingDock = nullptr;
    cc::OnboardingPanel* m_onboardingPanel = nullptr;
    bool m_onboardingTabified = false;
    cc::PackBrowser* m_packBrowser = nullptr;
    /// Janela de consulta de atalhos (reutilizavel, nao modal).
    QPointer<ShortcutDialog> m_shortcutsDialog;
    /// Preferências reutilizáveis: Aplicar permite pré-visualizar sem fechar.
    QPointer<SettingsDialog> m_settingsDialog;
    std::unique_ptr<cc::OnboardingTour> m_tour;
    /// Sugestão proativa quando o utilizador fica parado no editor.
    std::unique_ptr<cc::IdleCoach> m_idleCoach;
    bool m_hasExported = false;
    bool m_onboardingDismissed = false;
    bool m_tourScheduled = false;
    QLabel* m_tipsBarLabel = nullptr;
    QToolButton* m_tipsBarClose = nullptr;
    MenuBuilder* m_menuBuilder = nullptr;


    QAction* m_newAction = nullptr;
    QAction* m_newFromClipboardAction = nullptr;
    QAction* m_duplicateDocumentAction = nullptr;
    QAction* m_openAction = nullptr;
    QAction* m_saveAction = nullptr;
    QAction* m_saveAsAction = nullptr;
    QAction* m_importAction = nullptr;
    QAction* m_exportAction = nullptr;
    QAction* m_quitAction = nullptr;
    QAction* m_revealInFolderAction = nullptr;
    QAction* m_copyPathAction = nullptr;
    QAction* m_undoAction = nullptr;
    QAction* m_redoAction = nullptr;
    QAction* m_addTextAction = nullptr;
    QAction* m_addFillLayerAction = nullptr;
    QAction* m_addAdjustmentLayerAction = nullptr;
    QMenu* m_addShapeMenu = nullptr;
    QMenu* m_imageMenu = nullptr;
    QMenu* m_selectMenu = nullptr;
    QMenu* m_filterMenu = nullptr;
    QMenu* m_windowMenu = nullptr;
    QAction* m_addRectAction = nullptr;
    QAction* m_addRoundedRectAction = nullptr;
    QAction* m_addEllipseAction = nullptr;
    QAction* m_addLineAction = nullptr;
    QAction* m_addArrowRightAction = nullptr;
    QAction* m_addArrowCurvedAction = nullptr;
    QAction* m_addStarAction = nullptr;
    QAction* m_addBadgeAction = nullptr;
    QAction* m_addSpeechBubbleAction = nullptr;
    QAction* m_addHeartAction = nullptr;    // Shape Power Pack: ações data-driven do submenu de formas
    QList<QAction*> m_addNewShapeActions;
    QMenu* m_alignMenu = nullptr;
    QAction* m_alignLeftAction = nullptr;
    QAction* m_alignCenterXAction = nullptr;
    QAction* m_alignRightAction = nullptr;
    QAction* m_alignTopAction = nullptr;
    QAction* m_alignCenterYAction = nullptr;
    QAction* m_alignBottomAction = nullptr;
    QAction* m_alignCenterBothAction = nullptr;
    QAction* m_centerOnCanvasAction = nullptr;
    QAction* m_distributeHAction = nullptr;
    QAction* m_distributeVAction = nullptr;
    QAction* m_groupAction = nullptr;
    QAction* m_ungroupAction = nullptr;
    QAction* m_mergeSelectedAction = nullptr;
    QAction* m_mergeDownAction = nullptr;
    QAction* m_mergeVisibleAction = nullptr;
    QAction* m_flattenAction = nullptr;
    QAction* m_duplicateLayerAction = nullptr;
    QAction* m_rasterizeLayerAction = nullptr;
    QAction* m_smartConvertAction = nullptr;
    QAction* m_contentAwareScaleAction = nullptr;
    QAction* m_smartResetAction = nullptr;
    QAction* m_smartEditAction = nullptr;
    QAction* m_smartUpdateAction = nullptr;
    QAction* m_textBehindSubjectAction = nullptr;
    QAction* m_toggleGridAction = nullptr;
    QAction* m_toggleSnapAction = nullptr;
    QAction* m_toggleHistoryAction = nullptr;
    QAction* m_toggleRulersAction = nullptr;
    QAction* m_toggleGuidesAction = nullptr;
    QAction* m_newGuideAction = nullptr;
    QAction* m_clearGuidesAction = nullptr;
    QAction* m_toggleNavigatorAction = nullptr;
    QAction* m_toggleSwatchesAction = nullptr;
    QMenu* m_guidesMenu = nullptr;
    QAction* m_toggleToolsBarAction = nullptr;
    QAction* m_toggleRightPanelAction = nullptr;
    QAction* m_toggleLayersDockAction = nullptr;
    QAction* m_toggleChannelsDockAction = nullptr;
    QAction* m_toggleTextDockAction = nullptr;
    QAction* m_toggleShapeDockAction = nullptr;
    QAction* m_toggleImageDockAction = nullptr;
    QAction* m_flipHAction = nullptr;
    QAction* m_flipVAction = nullptr;
    QAction* m_rotateLeftAction = nullptr;
    QAction* m_rotateRightAction = nullptr;
    QAction* m_deleteAction = nullptr;
    QAction* m_lockLayerAction = nullptr;
    QAction* m_createClippingMaskAction = nullptr;
    QAction* m_releaseClippingMaskAction = nullptr;
    QAction* m_selectAllAction = nullptr;
    QAction* m_settingsAction = nullptr;
    QAction* m_startScreenAction = nullptr;
    QAction* m_aboutAction = nullptr;
    QAction* m_aboutQtAction = nullptr;
    QAction* m_removeBgAiAction = nullptr;
    QAction* m_removeBgAiQuickAction = nullptr;
    QAction* m_mockupAction = nullptr;

    QMenu* m_fileMenu = nullptr;
    QMenu* m_openRecentMenu = nullptr;
    QMenu* m_editMenu = nullptr;
    QMenu* m_layerMenu = nullptr;
    QMenu* m_viewMenu = nullptr;
    QMenu* m_panelsMenu = nullptr;
    QMenu* m_safeZoneMenu = nullptr;
    QAction* m_safeNoneAction = nullptr;
    QAction* m_safeYouTubeAction = nullptr;
    QAction* m_safeInstagramAction = nullptr;
    QAction* m_safeTikTokAction = nullptr;
    QMenu* m_settingsMenu = nullptr;
    QMenu* m_helpMenu = nullptr;

    QAction* m_zoomInAction = nullptr;
    QAction* m_zoomOutAction = nullptr;
    QAction* m_zoomFitAction = nullptr;
    QAction* m_zoomToSelectionAction = nullptr;
    QAction* m_newTabAction = nullptr;
    QAction* m_openInNewTabAction = nullptr;
    QAction* m_closeTabAction = nullptr;
    QAction* m_nextTabAction = nullptr;
    QAction* m_previousTabAction = nullptr;
    QAction* m_closeOtherTabsAction = nullptr;
    QAction* m_closeAllTabsAction = nullptr;

    // Ferramentas da barra de ferramentas e opções de ferramentas
    QToolBar* m_quickToolBar = nullptr;
    QToolBar* m_toolsBar = nullptr;
    /// Barra horizontal compacta (mesmas actions) usada em janelas estreitas.
    QToolBar* m_toolsBarCompact = nullptr;
    QToolBar* m_toolOptionsBar = nullptr;
    QActionGroup* m_toolGroup = nullptr;
    QAction* m_toolSelectAction = nullptr;
    QAction* m_toolCropAction = nullptr;
    QAction* m_toolScissorsAction = nullptr;
    QAction* m_toolWandAction = nullptr;
    QAction* m_toolCloneAction = nullptr;
    QAction* m_toolPaintAction = nullptr;
    QAction* m_toolFloodAction = nullptr;
    QAction* m_toolEyedropperAction = nullptr;
    QAction* m_toolPenAction = nullptr;
    QAction* m_toolVectorNodesAction = nullptr;
    QAction* m_toolMarqueeAction = nullptr;
    QAction* m_toolLassoAction = nullptr;
    QAction* m_toolQuickSelectAction = nullptr;
    QAction* m_toolHandAction = nullptr;
    QAction* m_toolZoomAction = nullptr;
    QAction* m_toolHistoryBrushAction = nullptr;
    QAction* m_toolLiquifyAction = nullptr;
    QAction* m_toolTypeMaskAction = nullptr;
    QAction* m_toolFrameAction = nullptr;
    QVector<LayerId> m_historySnapshots;
    QAction* m_toolGradientAction = nullptr;
    QAction* m_toolRetouchAction = nullptr;
    QAction* m_toolHealingAction = nullptr;
    QMenu* m_toolsMenu = nullptr;
    // Menus de filtro (títulos e ações re-traduzidos em retranslateUi)
    QMenu* m_artisticMenu = nullptr;
    QMenu* m_toneMenu = nullptr;
    QList<QAction*> m_filterActions;
    // Ações do menu Seleção (re-traduzidas em retranslateUi)
    QAction* m_deselectAction = nullptr;
    QAction* m_invertSelectionAction = nullptr;
    QAction* m_reselectAction = nullptr;
    QAction* m_saveSelectionAction = nullptr;
    QMenu* m_loadSelectionMenu = nullptr;
    // Ações do menu Editar sobre a seleção ativa
    QAction* m_fillSelectionAction = nullptr;
    QAction* m_strokeSelectionAction = nullptr;
    QAction* m_clearSelectionAction = nullptr;
    QAction* m_copyAction = nullptr;
    QAction* m_copyCanvasImageAction = nullptr;
    QAction* m_cutAction = nullptr;
    QAction* m_pasteAction = nullptr;
    QAction* m_pasteIntoAction = nullptr;
    QAction* m_canvasSizeAction = nullptr;
    QAction* m_trimCanvasAction = nullptr;
    QAction* m_rotateCanvasCwAction = nullptr;
    QAction* m_rotateCanvasCcwAction = nullptr;
    QAction* m_rotateCanvas180Action = nullptr;
    QMenu* m_rotateCanvasMenu = nullptr;
    QAction* m_blurGaussianAction = nullptr;
    QAction* m_blurMotionAction = nullptr;
    QAction* m_noiseAddAction = nullptr;
    QAction* m_distortTwirlAction = nullptr;
    QAction* m_distortPinchAction = nullptr;
    QAction* m_distortRippleAction = nullptr;
    /// Clipboard interno de camadas e respetivos assets.
    cc::LayerClipboard m_layerClipboard;

    /// Estilo de camada copiado (layer.copyStyle / layer.pasteStyle).
    struct LayerStyleSnapshot {
        BlendMode blendMode = BlendMode::Normal;
        float opacity = 1.0F;
        float fillOpacity = 1.0F;
        BlendIf blendIf;
        ImageEffects imageEffects;
        bool hasImageEffects = false; // source layer was Image; paste applies
        // Shape styles (source/paste on Shape layers)
        bool hasShape = false;
        QColor shapeFill{Qt::white};
        Gradient shapeGradient;
        QColor shapeStroke{Qt::transparent};
        double shapeStrokeWidth = 0.0;
        double shapeCornerRadius = 0.0;
        ShapeShadow shapeShadow;
        ShapeKind shapeKind = ShapeKind::Rectangle;
        int shapeStarPoints = 5;
        double shapeStarInnerRatio = 0.42;
        // Text styles (source/paste on Text layers)
        bool hasText = false;
        QColor textColor{17, 17, 17};
        bool textBold = false;
        bool textItalic = false;
        bool textUnderline = false;
        QString textFontFamily = QStringLiteral("Sans Serif");
        double textSizePt = 48.0;
        double textLetterSpacingPx = 0.0;
        double textLineHeightMult = 1.0;
        TextAlignment textAlign = TextAlignment::Center;
        TextEffects textEffects;
    };
    std::optional<LayerStyleSnapshot> m_styleClipboard;
    /// Identifica a imagem que NÓS colocámos no clipboard do sistema; se
    /// outra aplicação a substituir, o snapshot interno deixa de ter prioridade.
    qint64 m_systemClipboardImageKey = 0;
    QMenu* m_modifyMenu = nullptr;
    QList<QAction*> m_modifyActions;
    QAction* m_colorRangeAction = nullptr;
    QAction* m_selectSubjectAction = nullptr;
    QList<QAction*> m_adjustmentActions;
    QAction* m_layerCompsAction = nullptr;
    QAction* m_webSlicesAction = nullptr;
    QAction* m_toggleAdvancedModeAction = nullptr;
    QAction* m_refineEdgeAction = nullptr;
    QAction* m_selectionOpsAction = nullptr;
    QMenu* m_selectionToolsMenu = nullptr;
    QMenu* m_retouchToolsMenu = nullptr;
    QMenu* m_createToolsMenu = nullptr;

    ToolOptionsBar* m_toolOptionsBarWidget = nullptr;
    TransformBar* m_transformBar = nullptr;
    QAction* m_transformBarAction = nullptr;
    QToolBar* m_transformToolBar = nullptr;

    QToolButton* m_zoomButton = nullptr;
    QLabel* m_savedStateLabel = nullptr;
    QLabel* m_docInfoLabel = nullptr; // chip "1280 × 720 · 16:9" (critique F4)
    QLabel* m_statusMsgLabel = nullptr; // label interna de mensagens da status bar
    QString m_statusFullText;
    QString m_persistentStatusText;
    QToolButton* m_statusClearBtn = nullptr;
    void showPersistentStatus(const QString& msg);
    void elideStatusMessage();
    void captureStatusMsgLabel();
    bool m_tipsAutoDismissWired = false;
    // Tosta de confirmação (chip próprio na barra de estado).
    QLabel* m_toastLabel = nullptr;
    QToolButton* m_toastUndo = nullptr;
    QTimer m_toastTimer;
    /// Autosave por aba quando há várias abas abertas: grava o documento ativo
    /// no slot da aba (o autosave global continua ativo para o documento único).
    QTimer m_tabAutosaveTimer;
    QHash<QString, QPair<QDateTime, QIcon>> m_tabThumbnailCache;
    QLabel* m_positionLabel = nullptr;
    QLabel* m_versionLabel = nullptr;
    QLabel* m_languageLabel = nullptr;
    QProgressBar* m_exportProgressBar = nullptr;
    QLabel* m_exportProgressLabel = nullptr;
    std::unique_ptr<ExportCoordinator> m_exportCoordinator;
    bool m_exportInProgress = false;
    bool m_closeAfterExport = false;
    bool m_exportActionWasEnabled = true;
    bool m_quickDocumentActionWasEnabled = true;
    bool m_quickLayerActionWasEnabled = true;
    std::function<void(const QString&)> m_exportFailureFallback;
    /// Últimas opções de saída usadas nesta sessão (nunca inclui escopo/ID).
    std::unique_ptr<ExportSettings> m_lastExportSettings;

    double m_currentZoom = 1.0;
    QPointF m_lastCursorPos;

    // Responsividade: docks auto-ocultados em janelas estreitas, com o
    // estado escolhido pelo usuário guardado para ser restaurado.
    bool m_suppressStartupInteractions = false;
    bool m_updatingResponsiveLayout = false;

    /// Modo avançado (View ▸ Modo Avançado, persistido). Esconde/exibe as
    /// ferramentas profissionais em toda a UI. Os diálogos leem-no ao serem
    /// construídos — são modais, por isso não precisam de sinal.
    bool advancedMode() const { return m_advancedMode; }

    /// Aplica o modo avançado actual à UI (chamado ao alternar e no arranque).
    void applyAdvancedMode();

private:
    bool m_advancedMode = false;
    std::unique_ptr<DockVisibilityPolicy> m_dockVisibility;
};

} // namespace cc
