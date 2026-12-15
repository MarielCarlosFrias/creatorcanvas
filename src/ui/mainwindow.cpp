#include "mainwindow.h"

#include "core/document/NewDocumentSpec.h"
#include "datamergedialog.h"
#include "core/color/IccProfiles.h"
#include "core/DocumentController.h"
#include "core/selection/SelectionEngine.h"
#include "core/selection/SelectionOperations.h"
#include "core/image/ImageProcessing.h"
#include "tools/MarqueeTool.h"
#include "core/image/ImageLimits.h"
#include "core/templates/TemplateFactory.h"
#include "core/history/DocumentCommands.h"
#include "core/commands/AdjustmentLayerCommands.h"
#include "core/commands/DocumentCheckpointCommands.h"
#include "core/commands/ImageSizeCommands.h"
#include "core/commands/SmartFilterCommands.h"
#include "core/commands/SelectionCommands.h"
#include "core/commands/LayerPropertyCommands.h"
#include "core/layers/Layer.h"
#include "core/serialization/ProjectFile.h"
#include "imageio/ImageImporter.h"
#include "imageio/DocumentExporter.h"
#include "imageio/SvgExporter.h"
#include "services/LayerOperations.h"
#include "services/accessibilitychecker.h"
#include "services/SelectionTransform.h"
#include "services/ImageResizer.h"
#include "services/BatchProcessor.h"
#include "rendering/CanvasRenderer.h"
#include "localization/i18nservice.h"
#include "ui/adjustmentsdialog.h"
#include "ui/transformbar.h"
#include "ui/layercompsdialog.h"
#include "ui/refineedgedialog.h"
#include "ui/webslicesdialog.h"
#include "ui/canvasview.h"
#include "ui/commandpalette.h"
#include "ui/quickreferencedialog.h"
#include "ui/onboardingpanel.h"
#include "ui/onboardingtour.h"
#include "ui/packbrowser.h"
#include "services/packstore.h"
#include "ui/exportdialog.h"
#include "ui/exportcoordinator.h"
#include "ui/mainwindowutil.h"
#include "ui/batchcoordinator.h"
#include "ui/channelspanel.h"
#include "ui/layerspanel.h"
#include "ui/newdocumentdialog.h"
#include "ui/settingsdialog.h"
#include "ui/startscreen.h"
#include "services/autosaveservice.h"
#include "services/recentfiles.h"
#include "services/settingsservice.h"
#include "ui/textinspector.h"
#include "ui/shapeinspector.h"
#include "ui/frameinspector.h"
#include "ui/imageinspector.h"
#include "ui/historypanel.h"
#include "ui/designtokens.h"
#include "ui/recoverydialog.h"
#include "ui/themeicons.h"
#include "ui/tooloptionsbar.h"
#include "ui/transformselectiondialog.h"
#include "ui/imagesizedialog.h"
#include "ui/smartfilterdialog.h"
#include "ui/actionmanager.h"
#include "ui/navigatorpanel.h"
#include "ui/swatchpanel.h"
#include "ui/batchdialog.h"
#include "ui/shortcutdialog.h"
#include "ui/workspacelayout.h"
#include "ui/menubuilder.h"
#include "ui/toolslotbutton.h"
#include "ui/responsivelayoutmetrics.h"
#include "ui/dockvisibilitypolicy.h"

#include <QActionGroup>
#include <QApplication>
#include <QGuiApplication>
#include <QClipboard>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QCursor>
#include <QDesktopServices>
#include <QTemporaryFile>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <numeric>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QProgressDialog>
#include <QProgressBar>
#include <QEventLoop>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QSlider>
#include <QShortcut>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStackedWidget>
#include <QToolBar>
#include <QToolButton>
#include <QStyle>
#include <QScrollArea>
#include <QTabWidget>
#include <QTabBar>
#include <QThread>
#include <QTimer>

#include <QVariant>
#include <functional>

namespace cc {
namespace {




} // namespace

MainWindow::~MainWindow()
{
    // Docks emitem visibilityChanged ao serem destruídos/ocultados; as
    // lambdas capturam "this" cru e acessariam membros já destruídos
    // (UBSan: "mainwindow.cpp: member access ... does not point to an
    // object of type 'MainWindow'"). Desconectar aqui é o ponto seguro.
    for (QDockWidget* dock : {m_layersDock, m_textDock, m_shapeDock,
                              m_imageDock, m_historyDock,
                              m_navigatorDock, m_swatchesDock}) {
        if (dock)
            dock->disconnect(this);
    }
    if (m_canvas)
        m_canvas->disconnect(this);
    if (m_startScreen)
        m_startScreen->disconnect(this);
}

MainWindow::MainWindow(SettingsService* settings, I18nService* i18n,
                       QWidget* parent, bool suppressStartupInteractions)
    : QMainWindow(parent)
    , m_settings(settings)
    , m_i18n(i18n)
{
    m_dockVisibility = std::make_unique<DockVisibilityPolicy>();
    m_exportCoordinator = std::make_unique<ExportCoordinator>(this);
    // Allow compact laptop windows while keeping enough room for the canvas
    // and the docked properties panels.
    setMinimumSize(800, 520);
    resize(1280, 800);
    setWindowIcon(ThemeIcons::appIcon());

    const QString configDir =
        QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    m_presetStore =
        std::make_unique<PresetStore>(configDir + QStringLiteral("/presets.json"));
    m_textStyleStore = std::make_unique<cc::TextStyleStore>(configDir + QStringLiteral("/text_styles.json"));
    m_history = std::make_unique<CommandStack>(
        m_settings ? m_settings->historyLimit() : 100,
        m_settings ? qint64(m_settings->historyMemoryBudgetMb()) * 1024 * 1024
                   : CommandStack::kDefaultByteBudget);
    // A pilha mede snapshots dos comandos; os bitmaps vivem no AssetStore —
    // o probe fecha a conta (só a MainWindow conhece o documento).
    m_history->setAssetFootprintProbe(
        [this](const QSet<LayerId>& ids) -> qint64 {
            if (!m_document)
                return 0;
            qint64 bytes = 0;
            for (const LayerId& id : ids)
                bytes += m_document->assets().approximateBytes(id);
            return bytes;
        });
    // GC de assets: quando comandos saem da pilha (limite, redo invalidado,
    // clear), os bitmaps que SÓ eles sustentavam são removidos do store,
    // desde que nenhuma camada atual os referencie. Sem isto, cada filtro
    // destrutivo/pincel deixava uma cópia inteira da imagem gravada para
    // sempre no arquivo salvo.
    connect(m_history.get(), &CommandStack::assetsOrphaned, this,
            [this](const QSet<QUuid>& orphanedIds) {
                if (orphanedIds.isEmpty() || !m_document)
                    return;
                const QSet<LayerId> referenced = m_document->referencedAssetIds();
                for (const auto& id : orphanedIds) {
                    if (!referenced.contains(id))
                        m_document->assets().remove(id);
                }
            });
    if (m_settings) {
        connect(m_settings, &SettingsService::changed, this, [this] {
            if (m_settings && m_history)
                m_history->setLimit(m_settings->historyLimit());
            // Modo avançado alterado nas Settings aplica-se de imediato, e o
            // item de menu correspondente reflecte o novo estado.
            const bool advanced = m_settings->advancedModeEnabled();
            if (advanced != m_advancedMode) {
                m_advancedMode = advanced;
                if (m_toggleAdvancedModeAction)
                    m_toggleAdvancedModeAction->setChecked(advanced);
                applyAdvancedMode();
            }
            if (m_history && m_settings) {
                // Orçamento de memória do histórico (0 = sem limite).
                const qint64 budget =
                    qint64(m_settings->historyMemoryBudgetMb()) * 1024 * 1024;
                if (budget != m_history->byteBudget())
                    m_history->setByteBudget(budget);
            }
            // Ajustes e menu Vista partilham o mesmo estado. Aplicar no
            // diálogo não modal reflete-se imediatamente no canvas actual.
            if (m_canvas) {
                m_canvas->setShowGrid(m_settings->showGridByDefault());
                m_canvas->setSnapToGrid(m_settings->snapToGridByDefault());
            }
            if (m_toggleGridAction)
                m_toggleGridAction->setChecked(m_settings->showGridByDefault());
            if (m_toggleSnapAction)
                m_toggleSnapAction->setChecked(m_settings->snapToGridByDefault());
        });
    }

    m_suppressStartupInteractions = suppressStartupInteractions;
    m_tabAutosaveTimer.setInterval(qMax(1, m_settings ? m_settings->autosaveIntervalMinutes() : 5) * 60 * 1000);
    connect(&m_tabAutosaveTimer, &QTimer::timeout, this, [this] {
        if (m_docTabsData.size() > 1 && m_document)
            saveCurrentTabToSlot();
        saveOpenTabs();
    });
    m_tabAutosaveTimer.start();
    const QString recoveryPath =
        configDir + QStringLiteral("/autosave/recovery.creatorcanvas");
    if (!m_suppressStartupInteractions)
        m_autosave = std::make_unique<AutosaveService>(m_settings, recoveryPath, this);
    m_recentFiles = std::make_unique<RecentFiles>(
        configDir + QStringLiteral("/recent.json"));

    m_docController = std::make_unique<DocumentController>(this);
    if (m_autosave) {
        m_autosave->setDocumentController(m_docController.get());
        m_docController->registerObserver(m_autosave.get());
    }

    buildCentralWidget();
    buildLayersDock();
    buildSidePanels();
    // Primeiros passos + tutorial guiado (só fazem sentido com o editor).
    buildOnboardingDock();
    m_tour = std::make_unique<cc::OnboardingTour>(m_i18n, m_settings, this, this);
    m_idleCoach = std::make_unique<cc::IdleCoach>(nullptr, m_i18n, this, this);
    if (m_idleCoach) {
        connect(m_idleCoach.get(), &cc::IdleCoach::hint, this, [this](const QString& text) {
            if (m_idleCoach && !text.isEmpty())
                statusBar()->showMessage(text, 8000);
        });
    }
    // Navigator e Swatches só existem depois de buildSidePanels(); regista-os
    // agora na política responsiva (a chamada anterior tinha nullptr nestes dois).
    if (m_dockVisibility) {
        m_dockVisibility->setDocks(m_layersDock, m_textDock, m_shapeDock,
                                   m_imageDock, m_historyDock,
                                   m_navigatorDock, m_swatchesDock,
                                   m_channelsDock, m_frameDock);
    }

    m_docController->registerObserver(m_canvas);
    m_docController->registerObserver(m_layersPanel);
    m_docController->registerObserver(m_textInspector);
    m_docController->registerObserver(m_shapeInspector);
    m_docController->registerObserver(m_imageInspector);
    m_docController->registerObserver(m_frameInspector);

    if (!restoreOpenTabs())
        createDefaultDocument();

    connect(m_docController.get(), &DocumentController::documentModifiedChanged, this, [this](bool mod) {
        m_modified = mod;
        if (m_currentTab >= 0 && m_currentTab < m_docTabsData.size())
            m_docTabsData[m_currentTab].modified = mod;
        updateWindowTitle();
        syncCurrentTabChrome();
    });

    connectDocumentSignals();
    buildActions();
    buildToolBars();
    buildMenus();
    if (m_settings && m_canvas) {
        m_canvas->setShowGrid(m_settings->showGridByDefault());
        m_canvas->setSnapToGrid(m_settings->snapToGridByDefault());
        if (m_toggleGridAction)
            m_toggleGridAction->setChecked(m_settings->showGridByDefault());
        if (m_toggleSnapAction)
            m_toggleSnapAction->setChecked(m_settings->snapToGridByDefault());
    }
    buildStatusBar();
    updateWindowTitle();

    // Modo avançado: estado inicial vindo das settings.
    m_advancedMode = m_settings ? m_settings->advancedModeEnabled() : false;
    m_hasExported = m_settings && m_settings->hasExported();
    m_onboardingDismissed = m_settings && m_settings->onboardingDismissed();
    if (m_toggleAdvancedModeAction)
        m_toggleAdvancedModeAction->setChecked(m_advancedMode);
    applyAdvancedMode();

    connect(m_history.get(), &CommandStack::stateChanged, this, [this] {
        if (m_transformBar && m_document && !m_selectedId.isNull())
            m_transformBar->setLayer(*m_document, m_selectedId);
        const bool clean = m_history->isClean();
        m_modified = !clean;
        if (m_currentTab >= 0 && m_currentTab < m_docTabsData.size())
            m_docTabsData[m_currentTab].modified = m_modified;
        if (m_docController)
            m_docController->setModified(m_modified);
        updateWindowTitle();
        syncCurrentTabChrome();
    });

    if (m_i18n)
        connect(m_i18n, &I18nService::languageChanged,
                this, &MainWindow::retranslateUi);
    retranslateUi();
    restoreWindowLayout();

    if (!m_suppressStartupInteractions)
        checkForRecoveryFile();
    else
        qInfo() << "[MainWindow] interações de startup suprimidas (modo automatizado)";
}

void MainWindow::restoreWindowLayout()
{
    if (m_suppressStartupInteractions || !m_settings)
        return;

    const QByteArray geometry = m_settings->windowGeometry();
    const QByteArray state = m_settings->windowState();

    bool restored = false;
    if (!geometry.isEmpty())
        restored = restoreGeometry(geometry);
    if (!state.isEmpty())
        restored = restoreState(state) || restored;

    // Restaurar apenas se o layout couber em alguma tela disponível.
    // Caso contrário (monitor removido, coordenadas inválidas, etc.) usamos
    // o layout padrão seguro do tamanho mínimo da aplicação.
    if (!restored || !windowFitsOnScreen()) {
        restoreGeometry(QByteArray());
        restoreState(QByteArray());
        resize(Design::EditorMinWidth, Design::EditorMinHeight);
    }
}

bool MainWindow::windowFitsOnScreen() const
{
    const QRect rect = geometry();
    if (rect.isNull() || rect.isEmpty())
        return false;
    for (QScreen* screen : QGuiApplication::screens()) {
        const QRect available = screen->availableGeometry();
        if (!available.intersected(rect).isEmpty())
            return true;
    }
    return false;
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (m_exportInProgress) {
        // Sair da aplicação pararia a fila/event loop e podia interromper a
        // gravação. Adiamos apenas o fecho; o documento já está composto e
        // o worker continua independente dos widgets.
        m_closeAfterExport = true;
        event->ignore();
        showExportProgress(i18nText("export.progress.closePending",
                                    "Finishing export before closing…"));
        return;
    }

    const int originalCurrent = m_currentTab;
    bool discardUnsaved = false;
    if (!confirmDiscardAllUnsavedChanges(&discardUnsaved)) {
        event->ignore();
        return;
    }

    // Persistir o workspace do usuário (geometria + estado dos docks/
    // barras de ferramentas) para restaurar na próxima abertura. Nunca
    // gravamos em modo suprimido (testes/capturas automatizadas).
    if (!m_suppressStartupInteractions && m_settings) {
        m_settings->setWindowGeometry(saveGeometry());
        m_settings->setWindowState(saveState());
    }

    if (discardUnsaved) {
        // Discard também remove snapshots de sessão, para não restaurar no
        // próximo arranque alterações que o usuário acabou de descartar.
        for (const DocumentTab& tab : m_docTabsData) {
            if (tab.tempSlot && !tab.slotPath.isEmpty()
                && (tab.filePath.isEmpty()
                    || QFileInfo(tab.slotPath).absoluteFilePath()
                        != QFileInfo(tab.filePath).absoluteFilePath()))
                QFile::remove(tab.slotPath);
        }
        if (m_settings) {
            m_settings->setCustomValue(QStringLiteral("tabs/open"), QVariantList());
            m_settings->setCustomValue(QStringLiteral("tabs/current"), 0);
        }
    } else {
        if (m_currentTab != originalCurrent
            && originalCurrent >= 0 && originalCurrent < m_docTabsData.size())
            switchToTab(originalCurrent);
        // Snapshot actual + inactivas + paths; restauração na próxima sessão.
        if (m_currentTab >= 0 && m_currentTab < m_docTabsData.size())
            saveCurrentTabToSlot();
        saveOpenTabs();
    }
    event->accept();
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);

    updateResponsiveLayout();
    positionCanvasEmptyHint();
}

void MainWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        if (m_actions)
            m_actions->refreshIcons();
    }
}

void MainWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);

    // A primeira apresentação pode acontecer depois de entrar no editor
    // (o --ui-snapshot faz exactamente isso): as dicas e o painel de
    // primeiros passos têm de ser reavaliados aqui.
    updateCanvasEmptyHint();
    updateOnboarding();
    positionCanvasEmptyHint();
}

bool MainWindow::isEditorVisible() const
{
    return m_centralStack && m_canvas
           && m_centralStack->currentWidget() == m_canvas;
}

void MainWindow::updateResponsiveLayout()
{
    // Mostrar/ocultar barras e docks pode causar outro resize no QMainWindow.
    // Uma única atualização já calcula todo o estado, portanto evita recursão
    // e oscilações visuais durante o redimensionamento.
    if (m_updatingResponsiveLayout)
        return;
    m_updatingResponsiveLayout = true;

    updateTransformBarVisibility();

    const bool editorVisible = isEditorVisible();
    if (!editorVisible) {
        m_updatingResponsiveLayout = false;
        return;
    }

    // Cálculo puro e testável em mainwindowutil; aqui só aplicamos o plano.
    const ResponsivePlan plan = computeResponsivePlan(width(), height());
    ResponsiveLayout::setDockMinimumWidths(
        {m_layersDock, m_textDock, m_shapeDock, m_imageDock, m_historyDock,
         m_channelsDock, m_navigatorDock, m_swatchesDock, m_frameDock},
        plan.dockWidth, plan.ultraCompact);

    // In the narrowest layout a tabified stack of inspectors consumes the
    // canvas; the policy preserves each dock's visibility for restoration.
    if (m_dockVisibility)
        m_dockVisibility->apply(plan.ultraCompact);

    // Dois docks verticais não cabem em janelas baixas: o painel de primeiros
    // passos ficava por cima da lista de camadas. Nesses tamanhos partilham
    // um separador; em ecrãs com espaço voltam a aparecer em simultâneo.
    const bool currentlyTabbed = m_onboardingDock && m_layersDock
        && tabifiedDockWidgets(m_layersDock).contains(m_onboardingDock);
    if (m_onboardingDock && m_layersDock
        && plan.tabbedOnboarding != currentlyTabbed) {
        const bool onboardingVisible = !m_onboardingDock->isHidden();
        if (plan.tabbedOnboarding) {
            // tabify mantém a PRIMEIRA dock corrente: Layers à frente,
            // onboarding na tab atrás, sem raise (critique F3).
            tabifyDockWidget(m_layersDock, m_onboardingDock);
            if (onboardingVisible) {
                // raise() síncrono durante o layout não pega (dock ainda
                // escondida): ativa a tab Layers quando a fila assentar.
                QMetaObject::invokeMethod(this, [this] {
                    if (m_onboardingDock && m_layersDock && m_onboardingDock->isVisible())
                        m_layersDock->raise();
                }, Qt::QueuedConnection);
            }
        } else {
            addDockWidget(Qt::RightDockWidgetArea, m_onboardingDock);
        }
    }
    m_onboardingTabified = m_onboardingDock && m_layersDock
        && tabifiedDockWidgets(m_layersDock).contains(m_onboardingDock);

    // Em larguras de portátil, estes dois chips consomem espaço útil e
    // empurram as mensagens de estado. Zoom e posição continuam sempre.
    if (m_languageLabel)
        m_languageLabel->setVisible(!plan.minimalStatus);
    if (m_versionLabel)
        m_versionLabel->setVisible(!plan.minimalStatus);

    const bool toolsEnabled = !m_toggleToolsBarAction
                              || m_toggleToolsBarAction->isChecked();
    if (m_quickToolBar)
        m_quickToolBar->setVisible(true);
    if (m_toolsBar) {
        // Rail vertical mantém-se até ao layout ultra-compacto: rodar
        // 90° a meio (geografia nova + faixa extra) custava canvas (F17).
        m_toolsBar->setVisible(!plan.ultraCompact && toolsEnabled);
        if (m_toolsBarCompact)
            m_toolsBarCompact->setVisible(plan.ultraCompact && toolsEnabled);
        m_toolsBar->setIconSize(QSize(plan.verticalIconSize, plan.verticalIconSize));
        if (m_toolsBarCompact)
            m_toolsBarCompact->setIconSize(QSize(plan.compactIconSize, plan.compactIconSize));
    }
    if (m_quickToolBar)
        m_quickToolBar->setIconSize(QSize(plan.quickIconSize, plan.quickIconSize));

    applyToolOptionsCompact(plan.compactToolOptions);
    // A barra de opções fica sempre visível no editor: a página 0 (Select)
    // mostra as sugestões da ferramenta de contexto inteligente, que são o
    // ponto de partida mais útil para quem abre o programa.
    const bool hasToolOptions = m_toolOptionsBarWidget != nullptr;
    if (m_toolOptionsBarWidget)
        m_toolOptionsBarWidget->setVisible(hasToolOptions);
    if (m_toolOptionsBar) {
        m_toolOptionsBar->setVisible(toolsEnabled && hasToolOptions);
    }
    if (m_transformToolBar) {
        m_transformToolBar->setVisible(toolsEnabled && m_transformBarAction
                                       && m_transformBarAction->isVisible());
    }
    // NOTA: o CanvasView cuida do próprio resize (re-ajusta em modo fit,
    // preserva o zoom manual). Antes um fitToViewport() aqui zerava o zoom
    // do usuário a cada redimensionamento de janela.
    m_updatingResponsiveLayout = false;
}

void MainWindow::updateTransformBarVisibility()
{
    if (!m_transformBar)
        return;
    const bool show = m_canvas
        && m_canvas->currentTool() == CanvasTool::Select
        && !m_selectedId.isNull();
    if (m_transformBarAction)
        m_transformBarAction->setVisible(show);
    else
        m_transformBar->setVisible(show);
}

void MainWindow::attachDocument(std::unique_ptr<Document> doc, const QString& filePath)
{
    m_selectedId = LayerId();
    m_currentFilePath = filePath;
    m_modified = false;
    // Resultados assíncronos de um documento anterior nunca podem ser
    // aplicados ao novo documento.
    ++m_filterGeneration;
    m_filterInFlight = false;
    // Proveniência para o sidecar do autosave (de que projeto veio).
    if (m_autosave)
        m_autosave->setSourcePath(filePath);
    if (m_history)
        m_history->clear();

    if (m_docController) {
        // Ponto único central: notifica todos os observadores (Canvas, LayersPanel, todos os Inspetores, Autosave)
        m_docController->setDocument(std::move(doc), filePath);
        m_document = m_docController->currentDocument();
    }
    if (m_navigatorPanel)
        m_navigatorPanel->setDocument(m_document);
    connectDocumentSignals();
    updateOnboarding();

    // Aba atual do documento: cria a primeira aba ou atualiza path/título.
    if (m_currentTab < 0 || m_currentTab >= m_docTabsData.size())
        addDocumentTab(filePath.isEmpty() ? QStringLiteral("Untitled")
                                          : QFileInfo(filePath).fileName(),
                       filePath);
    else {
        DocumentTab& tab = m_docTabsData[m_currentTab];
        tab.filePath = filePath;
        if (!filePath.isEmpty())
            tab.title = QFileInfo(filePath).fileName();
        else if (tab.title.isEmpty())
            tab.title = QStringLiteral("Untitled");
        // slotPath é um snapshot de sessão, nunca o projeto original.
        tab.modified = m_modified;
    }
    updateDocTabsUi();

    // Tutorial guiado: uma única vez, depois da interface assentar. Só no
    // arranque interactivo (--smoke-test/--ui-snapshot passam sem ele).
    if (!m_suppressStartupInteractions && m_settings && !m_settings->tourCompleted()
        && !m_tourScheduled) {
        m_tourScheduled = true;
        QTimer::singleShot(900, this, &MainWindow::startOnboardingTour);
    }
}

void MainWindow::createDefaultDocument()
{
    NewDocumentSpec spec;
    spec.backgroundColor = QColor(Qt::white);
    auto doc = createDocument(spec);
    if (doc)
        attachDocument(std::move(doc));
}

int MainWindow::addDocumentTab(const QString& title, const QString& filePath)
{
    DocumentTab tab;
    tab.title = title.isEmpty() ? QStringLiteral("Untitled") : title;
    tab.filePath = filePath;
    tab.slotPath = QString();   // snapshot temporário só é criado ao persistir
    tab.tempSlot = true;       // slotPath nunca aponta para filePath
    tab.modified = false;
    m_docTabsData.push_back(tab);
    m_currentTab = m_docTabsData.size() - 1;
    if (m_docTabs) {
        m_docTabs->blockSignals(true);
        m_docTabs->addTab(docTabTitle(tab));
        m_docTabs->setCurrentIndex(m_currentTab);
        m_docTabs->blockSignals(false);
    }
    updateDocTabsUi();
    return m_currentTab;
}

QString MainWindow::docTabTitle(const DocumentTab& tab) const
{
    return tab.modified ? tab.title + QStringLiteral(" *") : tab.title;
}

void MainWindow::syncCurrentTabChrome()
{
    if (m_currentTab < 0 || m_currentTab >= m_docTabsData.size())
        return;
    if (m_docTabs) {
        const bool wasBlocked = m_docTabs->blockSignals(true);
        m_docTabs->setTabText(m_currentTab, docTabTitle(m_docTabsData[m_currentTab]));
        m_docTabs->blockSignals(wasBlocked);
    }
    saveOpenTabs();
}

void MainWindow::updateDocTabsUi()
{
    if (!m_docTabs)
        return;
    m_docTabs->blockSignals(true);
    while (m_docTabs->count() < m_docTabsData.size())
        m_docTabs->addTab(QString());
    while (m_docTabs->count() > m_docTabsData.size())
        m_docTabs->removeTab(m_docTabs->count() - 1);
    for (int i = 0; i < m_docTabsData.size() && i < m_docTabs->count(); ++i) {
        m_docTabs->setTabText(i, docTabTitle(m_docTabsData[i]));
        m_docTabs->setTabToolTip(i, m_docTabsData[i].filePath.isEmpty()
                                     ? m_docTabsData[i].title
                                     : m_docTabsData[i].filePath);
        QIcon tabIcon;
        if (i == m_currentTab && m_document) {
            const QImage thumb = generateThumbnail(*m_document);
            if (!thumb.isNull())
                tabIcon = QIcon(QPixmap::fromImage(thumb.scaled(24, 24, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        } else if (!m_docTabsData[i].slotPath.isEmpty()) {
            const QString slotPath = m_docTabsData[i].slotPath;
            const QFileInfo slotInfo(slotPath);
            const QString cacheKey = slotInfo.absoluteFilePath();
            const QDateTime modified = slotInfo.lastModified();
            auto cached = m_tabThumbnailCache.find(cacheKey);
            if (cached != m_tabThumbnailCache.end() && cached->first == modified
                && !cached->second.isNull()) {
                tabIcon = cached->second;
            } else {
                const QImage thumb = loadProjectThumbnail(slotPath);
                if (!thumb.isNull())
                    tabIcon = QIcon(QPixmap::fromImage(thumb.scaled(24, 24, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
                m_tabThumbnailCache.insert(cacheKey, QPair<QDateTime, QIcon>(modified, tabIcon));
            }
        }
        if (!tabIcon.isNull())
            m_docTabs->setTabIcon(i, tabIcon);
    }
    if (m_currentTab >= 0 && m_currentTab < m_docTabs->count())
        m_docTabs->setCurrentIndex(m_currentTab);
    m_docTabs->blockSignals(false);
    m_docTabs->setVisible(isEditorVisible() && m_docTabsData.size() > 0);
    saveOpenTabs();
    if (m_closeTabAction)
        m_closeTabAction->setEnabled(m_docTabsData.size() > 0);
    if (m_nextTabAction)
        m_nextTabAction->setEnabled(m_docTabsData.size() > 1);
    if (m_previousTabAction)
        m_previousTabAction->setEnabled(m_docTabsData.size() > 1);
}

bool MainWindow::saveCurrentTabToSlot()
{
    if (!m_document || m_currentTab < 0 || m_currentTab >= m_docTabsData.size())
        return false;
    DocumentTab& tab = m_docTabsData[m_currentTab];
    // Migração de sessões antigas + invariante de segurança: snapshot de aba
    // jamais pode regravar o projeto original implicitamente.
    if (!tab.filePath.isEmpty()
        && !tab.slotPath.isEmpty()
        && QFileInfo(tab.slotPath).absoluteFilePath()
               == QFileInfo(tab.filePath).absoluteFilePath()) {
        tab.slotPath.clear();
        tab.tempSlot = true;
    }
    if (tab.slotPath.isEmpty()) {
        tab.slotPath = QDir::tempPath() + QStringLiteral("/CreatorCanvas-tab-")
                       + QUuid::createUuid().toString(QUuid::WithoutBraces)
                       + QStringLiteral(".creatorcanvas");
        tab.tempSlot = true;
    }
    QString error;
    const QImage thumb = generateThumbnail(*m_document);
    if (!cc::saveDocument(*m_document, tab.slotPath, &error, &thumb)) {
        qWarning() << "[Tabs] failed to persist tab slot" << tab.slotPath << error;
        return false;
    }
    tab.modified = m_modified;
    updateDocTabsUi();
    return true;
}

void MainWindow::switchToTab(int index)
{
    if (m_switchingTabs || index < 0 || index >= m_docTabsData.size() || index == m_currentTab)
        return;

    const bool hasCurrentTab = m_currentTab >= 0 && m_currentTab < m_docTabsData.size();
    if (hasCurrentTab && !saveCurrentTabToSlot()) {
        updateDocTabsUi();   // restaura o QTabBar para a aba realmente ativa
        return;
    }

    const DocumentTab target = m_docTabsData[index];
    if (target.slotPath.isEmpty()) {
        updateDocTabsUi();
        return;
    }

    QString error;
    auto doc = cc::loadDocument(target.slotPath, &error);
    if (!doc) {
        showToast(error.isEmpty() ? i18nText("tabs.loadFailed", "Could not reopen this tab.") : error, 4000);
        updateDocTabsUi();   // restaura o QTabBar para a aba realmente ativa
        return;
    }

    m_switchingTabs = true;
    m_currentTab = index;
    attachDocument(std::move(doc), target.filePath);
    if (index >= 0 && index < m_docTabsData.size()) {
        DocumentTab& tab = m_docTabsData[index];
        tab.slotPath = target.slotPath;
        tab.tempSlot = target.tempSlot;
        tab.modified = target.modified;
        if (!target.title.isEmpty())
            tab.title = target.title;
    }
    m_modified = target.modified;
    if (m_docController)
        m_docController->setModified(m_modified);
    m_switchingTabs = false;

    if (m_autosave)
        m_autosave->discardRecovery();
    updateWindowTitle();
    enterEditor();
    updateDocTabsUi();
}

void MainWindow::newTab()
{
    saveCurrentTabToSlot();
    NewDocumentSpec spec;
    spec.backgroundColor = QColor(Qt::white);
    auto doc = createDocument(spec);
    if (!doc)
        return;   // dimensões por omissão são válidas; não substituir aba activa
    addDocumentTab(QStringLiteral("Untitled"), QString());
    attachDocument(std::move(doc));
    enterEditor();
    updateWindowTitle();
}

void MainWindow::openInNewTab()
{
    if (!m_i18n)
        return;
    const QString path = QFileDialog::getOpenFileName(
        this, m_i18n->t("common", "dialog.open.title"), QString(),
        QStringLiteral("CreatorCanvas (*.creatorcanvas)"));
    if (path.isEmpty())
        return;
    QString error;
    auto doc = cc::loadDocument(path, &error);
    if (!doc) {
        QMessageBox::warning(this, m_i18n->t("common", "dialog.openError.title"), error);
        return;
    }
    saveCurrentTabToSlot();
    addDocumentTab(QFileInfo(path).fileName(), path);
    attachDocument(std::move(doc), path);
    if (m_recentFiles)
        m_recentFiles->push(path);
    enterEditor();
    updateWindowTitle();
}

void MainWindow::closeTabAt(int index)
{
    if (index < 0 || index >= m_docTabsData.size())
        return;

    const bool closingCurrent = index == m_currentTab;
    const bool tabModified = closingCurrent ? m_modified : m_docTabsData[index].modified;
    if (tabModified) {
        if (!closingCurrent) {
            // Save/checkpoint a aba actual e carrega a aba inativa a confirmar.
            switchToTab(index);
        }
        if (!confirmDiscardUnsavedChanges())
            return;   // Cancel preserva; Save já guardou; Discard descarta
    }

    // closeTabAt pode ter sido chamado sobre uma aba inativa modificada;
    // depois de switchToTab, o índice já é o da aba ativa.
    const bool removingCurrent = index == m_currentTab;
    const DocumentTab tab = m_docTabsData[index];
    if (!tab.slotPath.isEmpty())
        m_tabThumbnailCache.remove(QFileInfo(tab.slotPath).absoluteFilePath());
    if (tab.tempSlot && !tab.slotPath.isEmpty()) {
        const QString sessionPath = QFileInfo(tab.slotPath).absoluteFilePath();
        const QString originalPath = tab.filePath.isEmpty()
            ? QString() : QFileInfo(tab.filePath).absoluteFilePath();
        if (sessionPath != originalPath)
            QFile::remove(tab.slotPath);   // nunca apaga o projeto original
    }

    m_docTabsData.remove(index);
    if (m_docTabs) {
        m_docTabs->blockSignals(true);
        m_docTabs->removeTab(index);
        m_docTabs->blockSignals(false);
    }

    if (m_docTabsData.isEmpty()) {
        m_currentTab = -1;
        newTab();
        return;
    }

    if (removingCurrent) {
        const int next = qMin(index, m_docTabsData.size() - 1);
        m_currentTab = -1;   // força switchToTab e evita early-return por igualdade
        switchToTab(next);
    } else {
        if (index < m_currentTab)
            --m_currentTab;
        m_currentTab = qBound(0, m_currentTab, m_docTabsData.size() - 1);
        updateDocTabsUi();
    }
}

bool MainWindow::restoreOpenTabs()
{
    if (!m_settings)
        return false;
    const QVariantList raw = m_settings->customValue(QStringLiteral("tabs/open"), QVariantList()).toList();
    if (raw.isEmpty())
        return false;
    int savedCurrent = m_settings->customValue(QStringLiteral("tabs/current"), 0).toInt();
    QVector<DocumentTab> tabs;
    for (const QVariant& item : raw) {
        const QVariantMap map = item.toMap();
        DocumentTab tab;
        tab.title = map.value(QStringLiteral("title")).toString();
        tab.filePath = map.value(QStringLiteral("filePath")).toString();
        tab.slotPath = map.value(QStringLiteral("slotPath")).toString();
        tab.tempSlot = map.value(QStringLiteral("tempSlot")).toBool();
        tab.modified = map.value(QStringLiteral("modified")).toBool();
        if (!tab.slotPath.isEmpty())
            tabs.push_back(tab);
    }
    if (tabs.isEmpty())
        return false;
    m_docTabsData = tabs;
    m_currentTab = qBound(0, savedCurrent, tabs.size() - 1);
    if (m_docTabs) {
        m_docTabs->blockSignals(true);
        for (const DocumentTab& tab : tabs)
            m_docTabs->addTab(docTabTitle(tab));
        m_docTabs->setCurrentIndex(m_currentTab);
        m_docTabs->blockSignals(false);
    }
    updateDocTabsUi();
    const DocumentTab current = m_docTabsData[m_currentTab];
    if (current.slotPath.isEmpty() || !QFileInfo::exists(current.slotPath))
        return false;
    QString error;
    auto doc = cc::loadDocument(current.slotPath, &error);
    if (!doc)
        return false;
    m_switchingTabs = true;
    attachDocument(std::move(doc), current.filePath);
    if (m_currentTab >= 0 && m_currentTab < m_docTabsData.size()) {
        DocumentTab& tab = m_docTabsData[m_currentTab];
        tab.slotPath = current.slotPath;
        tab.tempSlot = current.tempSlot;
        tab.modified = current.modified;
        if (!current.title.isEmpty())
            tab.title = current.title;
    }
    m_modified = current.modified;
    if (m_docController)
        m_docController->setModified(m_modified);
    m_switchingTabs = false;
    return true;
}

void MainWindow::saveOpenTabs()
{
    if (!m_settings)
        return;
    QVariantList raw;
    for (const DocumentTab& tab : m_docTabsData) {
        if (tab.slotPath.isEmpty())
            continue;
        QVariantMap map;
        map.insert(QStringLiteral("title"), tab.title);
        map.insert(QStringLiteral("filePath"), tab.filePath);
        map.insert(QStringLiteral("slotPath"), tab.slotPath);
        map.insert(QStringLiteral("tempSlot"), tab.tempSlot);
        map.insert(QStringLiteral("modified"), tab.modified);
        raw.push_back(map);
    }
    m_settings->setCustomValue(QStringLiteral("tabs/open"), raw);
    m_settings->setCustomValue(QStringLiteral("tabs/current"), m_currentTab);
}

void MainWindow::closeCurrentTab() { closeTabAt(m_currentTab); }
void MainWindow::nextTab() { if (m_docTabsData.size() > 1) switchToTab((m_currentTab + 1) % m_docTabsData.size()); }
void MainWindow::previousTab() { if (m_docTabsData.size() > 1) switchToTab((m_currentTab + m_docTabsData.size() - 1) % m_docTabsData.size()); }

void MainWindow::closeOtherTabs()
{
    if (m_currentTab < 0 || m_currentTab >= m_docTabsData.size()) return;
    const int originalSize = m_docTabsData.size();
    const int originalKeep = m_currentTab;
    for (int i = originalSize - 1; i >= 0; --i) {
        if (i != originalKeep)
            closeTabAt(i);
    }
    if (m_docTabsData.isEmpty()) {
        newTab();
    } else {
        // Depois de remover índices superiores/inferiores, a única aba
        // conservada é a que ficou; restaurá-la explicitamente se preciso.
        if (m_currentTab < 0 || m_currentTab >= m_docTabsData.size()) {
            m_currentTab = -1;
            switchToTab(0);
        }
        updateDocTabsUi();
    }
}

void MainWindow::closeAllTabs()
{
    for (int i = m_docTabsData.size() - 1; i >= 0; --i)
        closeTabAt(i);
    if (m_docTabsData.isEmpty())
        newTab();
}

void MainWindow::syncDisableMaskChecked(const LayerId& id)
{
    if (id != m_selectedId || !m_actions || !m_actions->disableMaskAction)
        return;
    Layer* layer = m_document ? m_document->findLayer(id) : nullptr;
    m_actions->disableMaskAction->setChecked(layer ? !layer->maskEnabled : false);
}

void MainWindow::connectDocumentSignals()
{
    if (!m_document || !m_canvas)
        return;
    connect(m_document, &Document::structureChanged,
            m_canvas, qOverload<>(&QWidget::update), Qt::UniqueConnection);
    // M2: undo/redo destrói camadas — sem esta poda, m_selectedId ficava
    // pendurado e deleteSelectedLayer crashava (A1) no comando seguinte.
    // (UniqueConnection não é permitido com lambda; attachDocument troca de
    // Document a cada chamada e as conexões antigas morrem com o objeto.)
    connect(m_document, &Document::structureChanged,
            this, [this]() {
                if (!m_selectedId.isNull()
                    && m_document && !m_document->findLayer(m_selectedId)) {
                    m_selectedId = LayerId();
                }
                if (m_canvas)
                    m_canvas->pruneSelection();
                updateSelectionMenuEnabled();
                updateCanvasEmptyHint();
                updateOnboarding();
            });
    // Snapshots do Pincel de Histórico: pertencem ao documento (assets dele).
    m_historySnapshots.clear();
    if (m_canvas && m_settings) {
        const QStringList saved = m_settings->customValue(
            QStringLiteral("colorSamplers"), QStringList()).toStringList();
        QVector<QPointF> points;
        for (const QString& entry : saved) {
            const QStringList xy = entry.split(QLatin1Char(','));
            if (xy.size() == 2) {
                bool okX = false, okY = false;
                const double px = xy.at(0).toDouble(&okX);
                const double py = xy.at(1).toDouble(&okY);
                if (okX && okY)
                    points.append(QPointF(px, py));
            }
        }
        m_canvas->setColorSamplers(points);
    }
    if (m_canvas)
        m_canvas->setHistorySnapshots(m_historySnapshots);
    if (m_history) {
        disconnect(m_history.get(), &CommandStack::stateChanged, this, nullptr);
        connect(m_history.get(), &CommandStack::stateChanged, this, [this]() {
            recordHistorySnapshot();
        });
    }
    connect(m_document, &Document::layerPropertyChanged,
            m_canvas, qOverload<>(&QWidget::update), Qt::UniqueConnection);
    connect(m_document, &Document::layerPropertyChanged,
            this, &MainWindow::syncDisableMaskChecked, Qt::UniqueConnection);
    // Canvas Size / Rotate Canvas mudam as dimensões do documento: o canvas
    // guarda o tamanho em cache, por isso precisa de o reler explicitamente.
    connect(m_document, &Document::canvasSizeChanged,
            m_canvas, &CanvasView::refreshDocumentGeometry, Qt::UniqueConnection);
    if (m_channelsPanel) {
        m_channelsPanel->setDocument(m_document);
        connect(m_document, &Document::structureChanged,
                m_channelsPanel, &ChannelsPanel::refresh, Qt::UniqueConnection);
    }
    if (m_layersPanel) {
        connect(m_document, &Document::structureChanged,
                m_layersPanel, &LayersPanel::refresh, Qt::UniqueConnection);
        connect(m_document, &Document::layerPropertyChanged,
                m_layersPanel, &LayersPanel::refreshProperties, Qt::UniqueConnection);
    }
}

void MainWindow::buildCentralWidget()
{
    m_startScreen = new StartScreen(m_i18n, m_presetStore.get(),
                                    m_recentFiles.get(), this);
    m_canvas = new CanvasView(this);
    m_canvas->setI18n(m_i18n);
    m_canvas->setHistory(m_history.get());

    // Dica de canvas vazio: rótulo transparente aos eventos do rato, centrado
    // sobre a viewport, visível só enquanto o documento não tiver camadas.
    m_canvasEmptyHint = new QLabel(m_canvas);
    m_canvasEmptyHint->setObjectName(QStringLiteral("CanvasEmptyHint"));
    m_canvasEmptyHint->setAlignment(Qt::AlignCenter);
    m_canvasEmptyHint->setWordWrap(true);
    m_canvasEmptyHint->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_canvasEmptyHint->hide();

    // Barra de dicas para iniciantes (dispensável, persistida em settings).
    m_tipsBar = new QFrame(this);
    m_tipsBar->setObjectName(QStringLiteral("TipsBar"));
    auto* tipsLayout = new QHBoxLayout(m_tipsBar);
    tipsLayout->setContentsMargins(10, 6, 8, 6);
    m_tipsBarLabel = new QLabel(m_tipsBar);
    m_tipsBarLabel->setWordWrap(true);
    tipsLayout->addWidget(m_tipsBarLabel, 1);
    m_tipsBarClose = new QToolButton(m_tipsBar);
    m_tipsBarClose->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_tipsBarClose->setAutoRaise(true);
    tipsLayout->addWidget(m_tipsBarClose);
    connect(m_tipsBarClose, &QToolButton::clicked, this, [this] {
        if (m_settings)
            m_settings->setHintsBarDismissed(true);
        if (m_tipsBar)
            m_tipsBar->hide();
    });
    m_tipsBar->hide();

    m_transformBar = new TransformBar(this);
    m_transformBar->setObjectName(QStringLiteral("NumericTransformBar"));
    m_transformBar->setI18n(m_i18n);

    m_centralStack = new QStackedWidget(this);
    m_centralStack->addWidget(m_startScreen); // page 0: start
    m_centralStack->addWidget(m_canvas);      // page 1: editor

    // Barra de abas de documentos (vários ambientes na mesma janela).
    m_docTabs = new QTabBar(this);
    m_docTabs->setObjectName(QStringLiteral("DocumentTabs"));
    m_docTabs->setDocumentMode(true);
    m_docTabs->setTabsClosable(true);
    m_docTabs->setExpanding(false);
    m_docTabs->setMovable(true);
    m_docTabs->hide();
    connect(m_docTabs, &QTabBar::currentChanged, this, &MainWindow::switchToTab);
    connect(m_docTabs, &QTabBar::tabCloseRequested, this, &MainWindow::closeTabAt);
    connect(m_docTabs, &QTabBar::tabMoved, this, [this](int from, int to) {
        if (from < 0 || from >= m_docTabsData.size()
            || to < 0 || to >= m_docTabsData.size() || from == to)
            return;
        m_docTabsData.move(from, to);
        if (m_currentTab == from) {
            m_currentTab = to;
        } else if (from < m_currentTab && to >= m_currentTab) {
            --m_currentTab;
        } else if (from > m_currentTab && to <= m_currentTab) {
            ++m_currentTab;
        }
        saveOpenTabs();
    });

    connect(m_startScreen, &StartScreen::createRequested,
            this, &MainWindow::startFromPreset);
    connect(m_startScreen, &StartScreen::customCreateRequested,
            this, &MainWindow::newDocument);
    connect(m_startScreen, &StartScreen::openRequested,
            this, &MainWindow::openDocument);
    connect(m_startScreen, &StartScreen::recentActivated,
            this, &MainWindow::openFromPath);
    connect(m_startScreen, &StartScreen::templateRequested,
            this, &MainWindow::startFromTemplate);
    connect(m_startScreen, &StartScreen::backgroundsRequested,
            this, &MainWindow::openPackBrowser);
    // Estado vazio do ecrã inicial: atalhos directos para iniciantes.
    connect(m_startScreen, &StartScreen::shortcutsRequested, this,
            &MainWindow::openShortcutsDialog);
    connect(m_startScreen, &StartScreen::sampleProjectsRequested, this,
            &MainWindow::openSampleProjects);

    connect(m_canvas, &CanvasView::zoomChanged, this,
            [this](double zoom) {
                m_currentZoom = zoom;
                updateZoomLabel();
            });
    connect(m_canvas, &CanvasView::cursorMoved,
            this, &MainWindow::updatePositionLabel);
    connect(m_canvas, &CanvasView::fileDropped,
            this, &MainWindow::importImage);
    connect(m_canvas, &CanvasView::duplicateRequested, this,
            [this](const LayerId& id) {
                if (m_history && m_document)
                    m_history->execute(
                        std::make_unique<DuplicateLayerCommand>(*m_document, id));
            });
    connect(m_canvas, &CanvasView::deleteRequested,
            this, &MainWindow::deleteSelectedLayer);
    connect(m_canvas, &CanvasView::clearPixelSelectionRequested,
            this, &MainWindow::clearSelectionPixels);
    connect(m_canvas, &CanvasView::pasteRequested,
            this, &MainWindow::pasteFromClipboard);
    connect(m_transformBar, &TransformBar::transformEdited,
            this, &MainWindow::onTransformEdited);

    connect(m_canvas, &CanvasView::selectionChanged, this,
            [this](const LayerId& id) {
                m_selectedId = id;
                updateOnboarding();
                // Camada de texto selecionada: dizer que o duplo clique edita.
                if (m_i18n && m_document && !id.isNull()) {
                    if (const Layer* layer = m_document->findLayer(id)) {
                        if (layer->type() == LayerType::Text)
                            statusBar()->showMessage(
                                m_i18n->t("editor", "hints.doubleClickToEditText"), 4000);
                    }
                }
                if (m_layersPanel)
                    m_layersPanel->setSelectedLayer(id);
                if (m_textInspector)
                    m_textInspector->setSelectedLayer(id);
                if (m_shapeInspector)
                    m_shapeInspector->setSelectedLayer(id);
                if (m_imageInspector)
                    m_imageInspector->setSelectedLayer(id);
                if (m_frameInspector)
                    m_frameInspector->setSelectedLayer(id);
                if (m_textBehindSubjectAction)
                    m_textBehindSubjectAction->setEnabled(false);
                const Layer* selected = m_document ? m_document->findLayer(id) : nullptr;
                // Gate: o GRUPO de docks está visível? (isVisible() no dock
                // tabificado é falso quando ele não é a aba da frente — com
                // esse gate o raise nunca disparava e ficava a aba errada.)
                auto groupVisible = [](QDockWidget* dock) {
                    if (!dock) return false;
                    if (dock->isVisible())
                        return true;
                    // Dock tabificado não-frontal: o pai é o contentor do
                    // grupo (não a janela) e está visível se o grupo está.
                    QWidget* parent = dock->parentWidget();
                    return parent && parent != dock->window() && parent->isVisible();
                };
                if (selected) {
                    // O inspetor contextual vive no split superior e não esconde
                    // as Camadas (split inferior), então pode alternar sozinho.
                    if (selected->type() == LayerType::Text && groupVisible(m_textDock))
                        m_textDock->raise();
                    else if (selected->type() == LayerType::Shape && groupVisible(m_shapeDock))
                        m_shapeDock->raise();
                    else if (selected->type() == LayerType::Image && groupVisible(m_imageDock))
                        m_imageDock->raise();
                    else if (selected->type() == LayerType::Frame && groupVisible(m_frameDock))
                        m_frameDock->raise();
                } else if (groupVisible(m_imageDock)) {
                    // Sem seleção: o inspetor útil por omissão é o de Imagem,
                    // não o de Texto vazio (critique F7).
                    m_imageDock->raise();
                }
                const bool imageSelected = selected && selected->type() == LayerType::Image;
                if (m_smartConvertAction || m_smartResetAction) {
                    const bool isSmart = imageSelected
                        && static_cast<const ImageLayer*>(selected)->smartSourceAssetId.has_value();
                    if (m_smartConvertAction)
                        m_smartConvertAction->setEnabled(imageSelected && !isSmart);
                    if (m_smartEditAction)
                        m_smartEditAction->setEnabled(isSmart);
                    if (m_smartUpdateAction) {
                        const bool isCopy = imageSelected
                            && static_cast<const ImageLayer*>(selected)->smartOwnerId.has_value();
                        m_smartUpdateAction->setEnabled(isCopy);
                    }
                    if (m_smartResetAction) {
                        bool canReset = false;
                        if (isSmart) {
                            const LayerId src = *static_cast<const ImageLayer*>(selected)->smartSourceAssetId;
                            canReset = m_document->assets().find(src) != nullptr;
                        }
                        m_smartResetAction->setEnabled(canReset);
                    }
                }
                if (m_toolOptionsBarWidget) {
                    m_toolOptionsBarWidget->setSelectAiEnabled(imageSelected);
                    refreshContextualActions();
                }
                if (m_removeBgAiAction) m_removeBgAiAction->setEnabled(imageSelected);
                if (m_removeBgAiQuickAction) m_removeBgAiQuickAction->setEnabled(imageSelected);
                for (QAction* act : m_adjustmentActions) {
                    if (act) act->setEnabled(imageSelected);
                }
                if (m_transformBar && m_document)
                    m_transformBar->setLayer(*m_document, id);
                updateTransformBarVisibility();
                updateResponsiveLayout();
                if (m_selectSubjectAction) m_selectSubjectAction->setEnabled(imageSelected);
                if (m_mockupAction) m_mockupAction->setEnabled(imageSelected);
                bool canMergeDown = false;
                if (m_document && selected && selected->type() != LayerType::Background) {
                    GroupLayer* p = m_document->parentOf(id);
                    if (p) {
                        const int idx = m_document->indexOf(id);
                        if (idx > 0 && idx < static_cast<int>(p->children.size())) {
                            const Layer* below = p->children[static_cast<std::size_t>(idx - 1)].get();
                            canMergeDown = (below && below->type() != LayerType::Background);
                        }
                    }
                }
                if (m_mergeSelectedAction) m_mergeSelectedAction->setEnabled(canMergeDown);
                if (m_mergeDownAction) m_mergeDownAction->setEnabled(canMergeDown);
                if (m_mergeVisibleAction) m_mergeVisibleAction->setEnabled(m_document != nullptr);
                if (m_flattenAction) m_flattenAction->setEnabled(m_document != nullptr);
                if (m_duplicateLayerAction) m_duplicateLayerAction->setEnabled(!id.isNull() && selected != nullptr);
                if (m_rasterizeLayerAction) m_rasterizeLayerAction->setEnabled(
                    selected && selected->type() != LayerType::Image
                    && selected->type() != LayerType::Group
                    && selected->type() != LayerType::Background);

                // NÃO trocar de aba automaticamente ao seleccionar uma
                // camada. O utilizador permanece onde está: se está na aba
                // "Camadas" continua lá, se está na aba "Texto" continua lá.
                // Só muda se ele próprio carregar noutra aba.
                // (Antes, clicar numa camada de texto saltava para a aba
                // "Texto" e tirava o utilizador do painel de camadas.)
            });
    connect(m_canvas, &CanvasView::multiSelectionChanged, this,
            [this](const QList<LayerId>& ids) {
                if (m_layersPanel)
                    m_layersPanel->setSelectedLayers(ids);
                if (m_textBehindSubjectAction) {
                    int textCount = 0;
                    int imageCount = 0;
                    bool sameParent = ids.size() == 2;
                    GroupLayer* parent = nullptr;
                    if (m_document && sameParent) {
                        parent = m_document->parentOf(ids.first());
                        sameParent = parent && parent == m_document->parentOf(ids.last());
                    }
                    if (m_document && sameParent) {
                        for (const LayerId& id : ids) {
                            const Layer* layer = m_document->findLayer(id);
                            if (!layer) continue;
                            textCount += layer->type() == LayerType::Text;
                            imageCount += layer->type() == LayerType::Image;
                        }
                    }
                    m_textBehindSubjectAction->setEnabled(textCount == 1 && imageCount == 1);
                    if (m_mockupAction)
                        m_mockupAction->setEnabled(imageCount >= 2);

                    bool mergeable = ids.size() >= 2 && m_document;
                    GroupLayer* mergeParent = mergeable ? m_document->parentOf(ids.first()) : nullptr;
                    for (const LayerId& id : ids) {
                        const Layer* layer = m_document ? m_document->findLayer(id) : nullptr;
                        if (!layer || layer->type() == LayerType::Background
                            || m_document->parentOf(id) != mergeParent) {
                            mergeable = false;
                            break;
                        }
                    }
                    if (m_mergeSelectedAction)
                        m_mergeSelectedAction->setEnabled(mergeable);
                    if (m_mergeDownAction)
                        m_mergeDownAction->setEnabled(ids.size() == 1 && m_document != nullptr);
                    if (m_mergeVisibleAction)
                        m_mergeVisibleAction->setEnabled(m_document != nullptr);
                    if (m_flattenAction)
                        m_flattenAction->setEnabled(m_document != nullptr);
                    if (m_duplicateLayerAction)
                        m_duplicateLayerAction->setEnabled(!ids.isEmpty());
                    if (m_rasterizeLayerAction && !ids.isEmpty()) {
                        const Layer* l = m_document ? m_document->findLayer(ids.last()) : nullptr;
                        m_rasterizeLayerAction->setEnabled(
                            l && l->type() != LayerType::Image
                            && l->type() != LayerType::Group
                            && l->type() != LayerType::Background);
                    }
                }
            });
    connect(m_canvas, &CanvasView::transformCommitted, this,
            [this](const LayerId& id, const AffineTransform& oldValue,
                   const AffineTransform& newValue) {
                if (m_history && m_document)
                    m_history->execute(std::make_unique<SetLayerTransformCommand>(
                        *m_document, id, oldValue, newValue));
            });
    connect(m_canvas, &CanvasView::textCommitted, this,
            [this](const LayerId& id, const QString& oldValue,
                   const QString& newValue) {
                if (m_history && m_document)
                    m_history->execute(std::make_unique<LayerPropertyCommand<QString>>(
                        *m_document, id, QStringLiteral("layer.text"),
                        &Document::setLayerTextContent, oldValue, newValue));
            });
    connect(m_canvas, &CanvasView::textBoxCommitted, this,
            [this](const LayerId& id, const QSizeF& oldValue, const QSizeF& newValue) {
                if (m_history && m_document)
                    m_history->execute(std::make_unique<SetLayerTextBoxCommand>(
                        *m_document, id, oldValue, newValue));
            });
    connect(m_canvas, &CanvasView::statusMessageRequested, this,
            [this](const QString& message) {
                statusBar()->showMessage(message, 3000);
            });
    connect(m_canvas, &CanvasView::toolChanged, this,
            [this](CanvasTool tool) {
                if (m_toolOptionsBarWidget)
                    m_toolOptionsBarWidget->setCurrentTool(tool);
                updateTransformBarVisibility();
                updateResponsiveLayout();
                // Trocar de ferramenta NÃO deve mexer no zoom do canvas
                // (era um dos comportamentos mais confusos do app).
                if (m_toolGroup) {
                    switch (tool) {
                    case CanvasTool::Select:
                        if (m_toolSelectAction) m_toolSelectAction->setChecked(true);
                        break;
                    case CanvasTool::Crop:
                        if (m_toolCropAction) m_toolCropAction->setChecked(true);
                        break;
                    case CanvasTool::Scissors:
                        if (m_toolScissorsAction) m_toolScissorsAction->setChecked(true);
                        break;
                    case CanvasTool::MagicWand:
                        if (m_toolWandAction) m_toolWandAction->setChecked(true);
                        break;
                    case CanvasTool::CloneStamp:
                        if (m_toolCloneAction) m_toolCloneAction->setChecked(true);
                        break;
                    case CanvasTool::Paint:
                        if (m_toolPaintAction) m_toolPaintAction->setChecked(true);
                        break;
                    case CanvasTool::FloodFill:
                        if (m_toolFloodAction) m_toolFloodAction->setChecked(true);
                        break;
                    case CanvasTool::Eyedropper:
                        if (m_toolEyedropperAction) m_toolEyedropperAction->setChecked(true);
                        break;
                    case CanvasTool::Marquee:
                        if (m_toolMarqueeAction) m_toolMarqueeAction->setChecked(true);
                        break;
                    case CanvasTool::Lasso:
                        if (m_toolLassoAction) m_toolLassoAction->setChecked(true);
                        break;
                    case CanvasTool::QuickSelection:
                        if (m_toolQuickSelectAction) m_toolQuickSelectAction->setChecked(true);
                        break;
                    case CanvasTool::Hand:
                        if (m_toolHandAction) m_toolHandAction->setChecked(true);
                        break;
                    case CanvasTool::Zoom:
                        if (m_toolZoomAction) m_toolZoomAction->setChecked(true);
                        break;
                    case CanvasTool::HistoryBrush:
                        if (m_toolHistoryBrushAction) m_toolHistoryBrushAction->setChecked(true);
                        break;
                    case CanvasTool::Liquify:
                        if (m_toolLiquifyAction) m_toolLiquifyAction->setChecked(true);
                        break;
                    case CanvasTool::TypeMask:
                        if (m_toolTypeMaskAction) m_toolTypeMaskAction->setChecked(true);
                        break;
                    case CanvasTool::Frame:
                        if (m_toolFrameAction) m_toolFrameAction->setChecked(true);
                        break;
                    case CanvasTool::Gradient:
                        if (m_toolGradientAction) m_toolGradientAction->setChecked(true);
                        break;
                    case CanvasTool::Retouch:
                        if (m_toolRetouchAction) m_toolRetouchAction->setChecked(true);
                        break;
                    case CanvasTool::Healing:
                        if (m_toolHealingAction) m_toolHealingAction->setChecked(true);
                        break;
                    case CanvasTool::Vector:
                        if (m_toolPenAction) m_toolPenAction->setChecked(true);
                        break;
                    case CanvasTool::VectorNodes:
                        if (m_toolVectorNodesAction) m_toolVectorNodesAction->setChecked(true);
                        break;
                    }
                }
                // Dica de utilização da ferramenta: quem muda de ferramenta
                // fica a saber o que ela faz sem abrir a ajuda.
                showToolHint(tool);
            });

    connect(m_canvas, &CanvasView::colorSamplersChanged, this, [this]() {
        if (!m_settings || !m_canvas) return;
        QStringList parts;
        for (const QPointF& p : m_canvas->colorSamplers())
            parts.append(QStringLiteral("%1,%2").arg(p.x(), 0, 'f', 1).arg(p.y(), 0, 'f', 1));
        m_settings->setCustomValue(QStringLiteral("colorSamplers"), parts);
    });
    connect(m_canvas, &CanvasView::colorPicked, this, [this](const QColor& color) {
        if (!color.isValid())
            return;
        if (m_toolOptionsBarWidget)
            m_toolOptionsBarWidget->setPaintColor(color);
        else if (m_canvas)
            m_canvas->setPaintColor(color);

        // If a TextLayer or ShapeLayer is selected, update its color
        if (m_document && !m_selectedId.isNull()) {
            if (auto* layer = m_document->findLayer(m_selectedId)) {
                if (layer->type() == LayerType::Text) {
                    if (m_history) {
                        m_history->execute(std::make_unique<SetTextColorCommand>(
                            *m_document, m_selectedId, QStringLiteral("text.color"),
                            &Document::setLayerTextColor, static_cast<TextLayer*>(layer)->color, color));
                    } else {
                        m_document->setLayerTextColor(m_selectedId, color);
                    }
                    if (m_textInspector) m_textInspector->refresh();
                } else if (layer->type() == LayerType::Shape) {
                    if (m_history) {
                        m_history->execute(std::make_unique<SetShapeFillCommand>(
                            *m_document, m_selectedId, QStringLiteral("shape.fill"),
                            &Document::setShapeFill, static_cast<ShapeLayer*>(layer)->fill, color));
                    } else {
                        m_document->setShapeFill(m_selectedId, color);
                    }
                } else if (layer->type() == LayerType::Image) {
                    if (m_imageInspector) {
                        // Passa a cor para o Chroma Key, mas NÃO troca de
                        // ferramenta sozinho: mudar de ferramenta sem o
                        // usuário pedir era desorientador.
                        m_imageInspector->setChromaKeyColor(color);
                    }
                }
            }
        }

        const QString msg = m_i18n
            ? m_i18n->t("editor", "canvas.status.colorPicked",
                        {color.name(), color.red(), color.green(), color.blue()})
            : QStringLiteral("Color picked: %1 (R:%2 G:%3 B:%4)")
                  .arg(color.name()).arg(color.red())
                  .arg(color.green()).arg(color.blue());
        statusBar()->showMessage(msg, 3000);
    });

    // A barra de dicas fica por cima da stack (ecrã inicial + editor)
    // dentro de um contentor próprio, para não depender de layouts alheios.
    auto* centralHost = new QWidget(this);
    auto* centralHostLayout = new QVBoxLayout(centralHost);
    centralHostLayout->setContentsMargins(0, 0, 0, 0);
    centralHostLayout->setSpacing(0);
    centralHostLayout->addWidget(m_docTabs);
    centralHostLayout->addWidget(m_tipsBar);
    centralHostLayout->addWidget(m_centralStack, 1);
    setCentralWidget(centralHost);
}

void MainWindow::buildLayersDock()
{
    m_layersPanel = new LayersPanel(m_i18n, m_history.get(), this);
    m_layersDock = new QDockWidget(QString(), this);
    m_layersDock->setObjectName(QStringLiteral("LayersDock"));
    m_layersDock->setMinimumWidth(Design::dockWidth(width()));
    m_layersDock->setWidget(m_layersPanel);
    m_layersDock->setFeatures(QDockWidget::DockWidgetMovable
                              | QDockWidget::DockWidgetFloatable);
    addDockWidget(Qt::RightDockWidgetArea, m_layersDock);
    m_layersDock->hide();

    // --- Channels panel (composite/RGB/A/Mask + saved selections) ---
    m_channelsPanel = new ChannelsPanel(m_i18n, this);
    m_channelsDock = new QDockWidget(QString(), this);
    m_channelsDock->setObjectName(QStringLiteral("ChannelsDock"));
    m_channelsDock->setMinimumWidth(Design::dockWidth(width()) / 2);
    m_channelsDock->setWidget(m_channelsPanel);
    m_channelsDock->setFeatures(QDockWidget::DockWidgetMovable
                                | QDockWidget::DockWidgetFloatable);
    addDockWidget(Qt::RightDockWidgetArea, m_channelsDock);
    m_channelsDock->hide();

    connect(m_channelsPanel, &ChannelsPanel::channelSelected, this,
            [this](ChannelView view) {
        if (!m_canvas) return;
        m_canvas->setChannelView(view);
        if (m_actions) {
            if (m_actions->viewMaskAction)
                m_actions->viewMaskAction->setChecked(view == ChannelView::Mask);
            if (m_actions->quickMaskAction)
                m_actions->quickMaskAction->setChecked(
                    view == ChannelView::Mask && m_canvas->paintIntoMask());
        }
    });
    connect(m_channelsPanel, &ChannelsPanel::channelVisibilityToggled, this,
            [this](ChannelView channel, bool visible) {
        if (m_canvas) m_canvas->setChannelVisible(channel, visible);
    });
    connect(m_channelsPanel, &ChannelsPanel::savedSelectionRequested, this,
            [this](const QUuid& id) {
        if (!m_document) return;
        // restore saved selection (replace); reuse saved space + mask
        const SavedSelection* saved = nullptr;
        for (const auto& s : m_document->savedSelections()) {
            if (s.id == id) { saved = &s; break; }
        }
        if (!saved) return;
        executeSetPixelSelection(*m_document, m_history.get(), saved->mask,
                                 QStringLiteral("selection.load"), saved->space);
    });

    connect(m_layersPanel, &LayersPanel::selectionRequested, this,
            [this](const LayerId& id) {
                m_selectedId = id;
                m_canvas->setSelectedLayer(id);
            });
    connect(m_layersPanel, &LayersPanel::multiSelectionRequested, this,
            [this](const QList<LayerId>& ids) {
                if (ids.isEmpty()) return;
                m_selectedId = ids.last();
                m_canvas->setMultiSelection(ids);
            });
    connect(m_layersPanel, &LayersPanel::deleteRequested,
            this, &MainWindow::deleteSelectedLayer);
    connect(m_layersPanel, &LayersPanel::duplicateRequested, this,
            [this](const LayerId& id) {
                if (m_history && m_document)
                    m_history->execute(
                        std::make_unique<DuplicateLayerCommand>(*m_document, id));
            });
    connect(m_layersPanel, &LayersPanel::quickExportRequested,
            this, &MainWindow::quickExportLayerPng);
    connect(m_layersPanel, &LayersPanel::addTextRequested, this, [this] {
        if (m_addTextAction) m_addTextAction->trigger();
    });
    connect(m_layersPanel, &LayersPanel::addShapeRequested, this, [this] {
        if (m_addRectAction) m_addRectAction->trigger();
    });
    connect(m_layersPanel, &LayersPanel::addAdjustmentRequested,
            this, &MainWindow::addAdjustmentLayer);
    connect(m_layersPanel, &LayersPanel::mergeRequested, this, &MainWindow::mergeSelectedLayers);
    connect(m_layersPanel, &LayersPanel::flattenRequested, this, &MainWindow::flattenDocument);
    // Explica ao utilizador quando uma máscara de recorte é recusada.
    connect(m_layersPanel, &LayersPanel::clippingRejected, this, [this](const QString& reason) {
        statusBar()->showMessage(reason, 6000);
    });

    m_textInspector = new TextInspector(m_i18n, m_document, m_history.get(), this);
    if (m_textInspector && m_textStyleStore)
        m_textInspector->setStyleStore(m_textStyleStore.get());
    if (m_textInspector) {
        connect(m_textInspector, &TextInspector::requestTool, this,
                [this](CanvasTool tool) {
                    // A inspecto GUI pede uma ferramenta (ex.: caneta para
                    // desenhar o caminho do texto) — trata pela mesma
                    // Acção que o menu usaria.
                    if (m_actions)
                        m_actions->selectToolByName(
                            tool == CanvasTool::Vector ? QStringLiteral("pen")
                                                       : QStringLiteral("select"));
                });
    }
    m_textDock = new QDockWidget(QString(), this);
    m_textDock->setObjectName(QStringLiteral("TextDock"));
    m_textDock->setMinimumWidth(Design::dockWidth(width()));
    m_textDock->setWidget(m_textInspector);
    m_textDock->setFeatures(QDockWidget::DockWidgetMovable
                            | QDockWidget::DockWidgetFloatable);
    addDockWidget(Qt::RightDockWidgetArea, m_textDock);
    m_textDock->hide();

    // Cria o inspetor de formas e tabifica junto ao inspetor de texto na barra lateral direita
    m_shapeInspector = new ShapeInspector(m_i18n, m_document, m_history.get(), this);
    m_shapeDock = new QDockWidget(QString(), this);
    m_shapeDock->setObjectName(QStringLiteral("ShapeDock"));
    m_shapeDock->setMinimumWidth(Design::dockWidth(width()));
    m_shapeDock->setWidget(m_shapeInspector);
    m_shapeDock->setFeatures(QDockWidget::DockWidgetMovable
                             | QDockWidget::DockWidgetFloatable);
    addDockWidget(Qt::RightDockWidgetArea, m_shapeDock);
    m_shapeDock->hide();

    // Cria o inspetor de imagens e tabifica junto aos outros inspetores na barra lateral direita
    m_imageInspector = new ImageInspector(m_i18n, m_document, m_history.get(), this);
    m_imageDock = new QDockWidget(QString(), this);
    m_imageDock->setObjectName(QStringLiteral("ImageDock"));
    m_imageDock->setMinimumWidth(Design::dockWidth(width()));
    m_imageDock->setWidget(m_imageInspector);
    m_imageDock->setFeatures(QDockWidget::DockWidgetMovable
                             | QDockWidget::DockWidgetFloatable);
    addDockWidget(Qt::RightDockWidgetArea, m_imageDock);
    m_imageDock->hide();

    // Cria o inspetor de quadros e tabifica junto aos outros inspetores
    m_frameInspector = new FrameInspector(m_i18n, m_document, m_history.get(), this);
    m_frameDock = new QDockWidget(QString(), this);
    m_frameDock->setObjectName(QStringLiteral("FrameDock"));
    m_frameDock->setMinimumWidth(Design::dockWidth(width()));
    m_frameDock->setWidget(m_frameInspector);
    m_frameDock->setFeatures(QDockWidget::DockWidgetMovable
                             | QDockWidget::DockWidgetFloatable);
    addDockWidget(Qt::RightDockWidgetArea, m_frameDock);
    m_frameDock->hide();

    // Mockup: the inspector owns the logo/settings; CanvasView owns the
    // direct four-corner interaction on top of the artwork.
    connect(m_imageInspector, &ImageInspector::mockupPlacementRequested,
            m_canvas, &CanvasView::beginMockupPlacement);
    connect(m_imageInspector, &ImageInspector::eyedropperRequested, this, [this] {
        if (m_canvas) m_canvas->setTool(CanvasTool::Eyedropper);
        if (m_toolEyedropperAction) m_toolEyedropperAction->setChecked(true);
        statusBar()->showMessage(QStringLiteral("Pipeta ativada: Clique sobre o fundo verde na imagem para capturar a cor exata."), 5000);
    });
    connect(m_imageInspector, &ImageInspector::imagePreviewReady,
            m_canvas, &CanvasView::setImagePreview);
    connect(m_imageInspector, &ImageInspector::imagePreviewCleared,
            m_canvas, &CanvasView::clearImagePreview);
    connect(m_imageInspector, &ImageInspector::canvasUpdateRequested,
            m_canvas, qOverload<>(&QWidget::update));
    connect(m_canvas, &CanvasView::mockupAreaSelected,
            m_imageInspector, &ImageInspector::setMockupArea);
    connect(m_canvas, &CanvasView::mockupPlacementCancelled,
            m_imageInspector, &ImageInspector::clearPendingMockup);
    connect(m_imageInspector, &ImageInspector::layerSelectedChanged,
            m_canvas, &CanvasView::setSelectedLayer);

    // Cria o painel de Histórico (Undo/Redo visual estilo Photoshop)
    m_historyPanel = new HistoryPanel(m_i18n, m_history.get(), this);
    m_historyDock = new QDockWidget(QString(), this);
    m_historyDock->setObjectName(QStringLiteral("HistoryDock"));
    m_historyDock->setMinimumWidth(Design::dockWidth(width()));
    m_historyDock->setWidget(m_historyPanel);
    m_historyDock->setFeatures(QDockWidget::DockWidgetMovable
                              | QDockWidget::DockWidgetFloatable);
    addDockWidget(Qt::RightDockWidgetArea, m_historyDock);
    m_historyDock->hide();

    if (m_dockVisibility)
        m_dockVisibility->setDocks(m_layersDock, m_textDock, m_shapeDock,
                                   m_imageDock, m_historyDock,
                                   m_navigatorDock, m_swatchesDock,
                                   m_channelsDock, m_frameDock);

    // Divide o painel direito verticalmente: Inspetores contextuais em cima
    // (Texto / Forma / Imagem) e Camadas + Histórico sempre visíveis embaixo.
    splitDockWidget(m_textDock, m_layersDock, Qt::Vertical);
    tabifyDockWidget(m_textDock, m_shapeDock);
    tabifyDockWidget(m_textDock, m_imageDock);
    tabifyDockWidget(m_textDock, m_frameDock);
    tabifyDockWidget(m_layersDock, m_historyDock);
    resizeDocks({m_textDock, m_layersDock}, {340, 260}, Qt::Vertical);
    setTabPosition(Qt::RightDockWidgetArea, QTabWidget::North);

    // Tabs de dock: SEM scroll buttons (as setas roubavam ~36 px e faziam as
    // abas parecerem brigar por lugar, com a última cortada); a elisão trata
    // dos casos estreitos e todas as abas continuam clicáveis. As abas de
    // documentos mantêm scroll buttons (podem ser muitas).
    for (QTabBar* tabs : findChildren<QTabBar*>()) {
        if (tabs == m_docTabs)
            continue;
        tabs->setUsesScrollButtons(false);
        tabs->setElideMode(Qt::ElideRight);
    }

    // O CanvasView cuida do próprio resize (re-ajusta em modo fit,
    // preserva o zoom manual). Antes um timer de 150 ms refazia o fit a
    // cada mudança de visibilidade de dock — isso zerava o zoom de quem
    // tinha dado zoom manual e disparava callbacks durante o teardown.

    connect(m_layersDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_toggleLayersDockAction && m_toggleLayersDockAction->isChecked() != visible)
            m_toggleLayersDockAction->setChecked(visible);
    });
    if (m_channelsDock) {
        connect(m_channelsDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
            if (m_toggleChannelsDockAction && m_toggleChannelsDockAction->isChecked() != visible)
                m_toggleChannelsDockAction->setChecked(visible);
        });
    }
    connect(m_textDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_toggleTextDockAction && m_toggleTextDockAction->isChecked() != visible)
            m_toggleTextDockAction->setChecked(visible);
    });
    connect(m_shapeDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_toggleShapeDockAction && m_toggleShapeDockAction->isChecked() != visible)
            m_toggleShapeDockAction->setChecked(visible);
    });
    connect(m_imageDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_toggleImageDockAction && m_toggleImageDockAction->isChecked() != visible)
            m_toggleImageDockAction->setChecked(visible);
    });
    connect(m_historyDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_toggleHistoryAction && m_toggleHistoryAction->isChecked() != visible) {
            m_toggleHistoryAction->setChecked(visible);
        }
    });
}

void MainWindow::buildSidePanels()
{
    // --- Navigator ---
    m_navigatorPanel = new NavigatorPanel(this);
    m_navigatorDock = new QDockWidget(QString(), this);
    m_navigatorDock->setObjectName(QStringLiteral("NavigatorDock"));
    m_navigatorDock->setWidget(m_navigatorPanel);
    m_navigatorDock->setFeatures(QDockWidget::DockWidgetMovable
                                 | QDockWidget::DockWidgetFloatable);
    addDockWidget(Qt::RightDockWidgetArea, m_navigatorDock);
    m_navigatorDock->hide();

    m_navigatorPanel->setViewProvider([this]() {
        if (m_navigatorPanel && m_canvas && m_document)
            m_navigatorPanel->setViewport(m_canvas->zoom(), m_canvas->docToDevice(),
                                          m_canvas->size());
    });
    connect(m_navigatorPanel, &NavigatorPanel::navigateRequested, this,
            [this](const QPointF& docPos) {
                if (m_canvas)
                    m_canvas->centerOn(docPos);
            });
    connect(m_navigatorDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_toggleNavigatorAction && m_toggleNavigatorAction->isChecked() != visible)
            m_toggleNavigatorAction->setChecked(visible);
    });

    // --- Swatches ---
    m_swatchesPanel = new SwatchPanel(this);
    m_swatchesDock = new QDockWidget(QString(), this);
    m_swatchesDock->setObjectName(QStringLiteral("SwatchesDock"));
    m_swatchesDock->setWidget(m_swatchesPanel);
    m_swatchesDock->setFeatures(QDockWidget::DockWidgetMovable
                               | QDockWidget::DockWidgetFloatable);
    addDockWidget(Qt::RightDockWidgetArea, m_swatchesDock);
    m_swatchesDock->hide();

    if (m_toolOptionsBarWidget) {
        m_swatchesPanel->setCurrentColor(m_toolOptionsBarWidget->currentPaintColor());
        connect(m_toolOptionsBarWidget, &ToolOptionsBar::paintColorChanged,
                m_swatchesPanel, &SwatchPanel::setCurrentColor);
    }
    connect(m_swatchesPanel, &SwatchPanel::colorSelected, this, [this](const QColor& color) {
        if (m_toolOptionsBarWidget)
            m_toolOptionsBarWidget->setPaintColor(color);
        statusBar()->showMessage(
            m_i18n ? m_i18n->t("editor", "canvas.status.colorPicked",
                               {color.name(), color.red(), color.green(), color.blue()})
                   : QStringLiteral("Color picked: %1").arg(color.name()),
            2000);
    });
    connect(m_swatchesDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (m_toggleSwatchesAction && m_toggleSwatchesAction->isChecked() != visible)
            m_toggleSwatchesAction->setChecked(visible);
    });
}

void MainWindow::buildActions()
{
    m_actions = new ActionManager(this);
    m_actions->createActions(m_i18n);

    m_newAction = m_actions->newAction;
    m_newFromClipboardAction = m_actions->newFromClipboardAction;
    m_duplicateDocumentAction = m_actions->duplicateDocumentAction;
    m_openAction = m_actions->openAction;
    m_saveAction = m_actions->saveAction;
    m_saveAsAction = m_actions->saveAsAction;
    m_importAction = m_actions->importAction;
    m_exportAction = m_actions->exportAction;
    m_quitAction = m_actions->quitAction;
    m_revealInFolderAction = m_actions->revealInFolderAction;
    m_copyPathAction = m_actions->copyPathAction;
    m_undoAction = m_actions->undoAction;
    m_redoAction = m_actions->redoAction;
    m_zoomInAction = m_actions->zoomInAction;
    m_zoomOutAction = m_actions->zoomOutAction;
    m_zoomFitAction = m_actions->zoomFitAction;
    m_zoomToSelectionAction = m_actions->zoomToSelectionAction;
    m_newTabAction = m_actions->newTabAction;
    m_openInNewTabAction = m_actions->openInNewTabAction;
    m_closeTabAction = m_actions->closeTabAction;
    m_nextTabAction = m_actions->nextTabAction;
    m_previousTabAction = m_actions->previousTabAction;
    m_closeOtherTabsAction = m_actions->closeOtherTabsAction;
    m_closeAllTabsAction = m_actions->closeAllTabsAction;
    m_toggleGridAction = m_actions->toggleGridAction;
    m_toggleRulersAction = m_actions->toggleRulersAction;
    m_toggleGuidesAction = m_actions->toggleGuidesAction;
    m_newGuideAction = m_actions->newGuideAction;
    m_clearGuidesAction = m_actions->clearGuidesAction;
    m_toggleNavigatorAction = m_actions->toggleNavigatorAction;
    m_toggleSwatchesAction = m_actions->toggleSwatchesAction;
    m_toggleSnapAction = m_actions->toggleSnapAction;
    m_toggleHistoryAction = m_actions->toggleHistoryAction;
    m_toggleToolsBarAction = m_actions->toggleToolsBarAction;
    m_toggleRightPanelAction = m_actions->toggleRightPanelAction;
    m_toggleLayersDockAction = m_actions->toggleLayersDockAction;
    m_toggleChannelsDockAction = m_actions->toggleChannelsDockAction;
    m_toggleTextDockAction = m_actions->toggleTextDockAction;
    m_toggleShapeDockAction = m_actions->toggleShapeDockAction;
    m_toggleImageDockAction = m_actions->toggleImageDockAction;
    m_safeNoneAction = m_actions->safeNoneAction;
    m_safeYouTubeAction = m_actions->safeYouTubeAction;
    m_safeInstagramAction = m_actions->safeInstagramAction;
    m_safeTikTokAction = m_actions->safeTikTokAction;
    m_addTextAction = m_actions->addTextAction;
    m_addFillLayerAction = m_actions->addFillLayerAction;
    m_addAdjustmentLayerAction = m_actions->addAdjustmentLayerAction;
    m_addRectAction = m_actions->addRectAction;
    m_addRoundedRectAction = m_actions->addRoundedRectAction;
    m_addEllipseAction = m_actions->addEllipseAction;
    m_addLineAction = m_actions->addLineAction;
    m_addArrowRightAction = m_actions->addArrowRightAction;
    m_addArrowCurvedAction = m_actions->addArrowCurvedAction;
    m_addStarAction = m_actions->addStarAction;
    m_addBadgeAction = m_actions->addBadgeAction;
    m_addSpeechBubbleAction = m_actions->addSpeechBubbleAction;
    m_addHeartAction = m_actions->addHeartAction;
    m_addNewShapeActions = m_actions->addNewShapeActions;
    m_alignLeftAction = m_actions->alignLeftAction;
    m_alignCenterXAction = m_actions->alignCenterXAction;
    m_alignRightAction = m_actions->alignRightAction;
    m_alignTopAction = m_actions->alignTopAction;
    m_alignCenterYAction = m_actions->alignCenterYAction;
    m_alignBottomAction = m_actions->alignBottomAction;
    m_alignCenterBothAction = m_actions->alignCenterBothAction;
    m_centerOnCanvasAction = m_actions->centerOnCanvasAction;
    m_distributeHAction = m_actions->distributeHAction;
    m_distributeVAction = m_actions->distributeVAction;
    m_groupAction = m_actions->groupAction;
    m_ungroupAction = m_actions->ungroupAction;
    m_mergeSelectedAction = m_actions->mergeSelectedAction;
    m_mergeVisibleAction = m_actions->mergeVisibleAction;
    m_flattenAction = m_actions->flattenAction;
    m_textBehindSubjectAction = m_actions->textBehindSubjectAction;
    m_flipHAction = m_actions->flipHAction;
    m_flipVAction = m_actions->flipVAction;
    m_rotateLeftAction = m_actions->rotateLeftAction;
    m_rotateRightAction = m_actions->rotateRightAction;
    m_deleteAction = m_actions->deleteAction;
    m_lockLayerAction = m_actions->lockLayerAction;
    m_createClippingMaskAction = m_actions->createClippingMaskAction;
    m_releaseClippingMaskAction = m_actions->releaseClippingMaskAction;
    m_selectAllAction = m_actions->selectAllAction;
    m_deselectAction = m_actions->deselectAction;
    m_invertSelectionAction = m_actions->invertSelectionAction;
    m_reselectAction = m_actions->reselectAction;
    m_saveSelectionAction = m_actions->saveSelectionAction;
    m_fillSelectionAction = m_actions->fillSelectionAction;
    m_strokeSelectionAction = m_actions->strokeSelectionAction;
    m_clearSelectionAction = m_actions->clearSelectionAction;
    m_copyAction = m_actions->copyAction;
    m_copyCanvasImageAction = m_actions->copyCanvasImageAction;
    m_cutAction = m_actions->cutAction;
    m_pasteAction = m_actions->pasteAction;
    m_pasteIntoAction = m_actions->pasteIntoAction;
    m_canvasSizeAction = m_actions->canvasSizeAction;
    m_trimCanvasAction = m_actions->trimCanvasAction;
    m_contentAwareScaleAction = m_actions->contentAwareScaleAction;
    m_rotateCanvasCwAction = m_actions->rotateCanvasCwAction;
    m_rotateCanvasCcwAction = m_actions->rotateCanvasCcwAction;
    m_rotateCanvas180Action = m_actions->rotateCanvas180Action;
    m_blurGaussianAction = m_actions->blurGaussianAction;
    m_blurMotionAction = m_actions->blurMotionAction;
    m_noiseAddAction = m_actions->noiseAddAction;
    m_distortTwirlAction = m_actions->distortTwirlAction;
    m_distortPinchAction = m_actions->distortPinchAction;
    m_distortRippleAction = m_actions->distortRippleAction;
    m_duplicateLayerAction = m_actions->duplicateLayerAction;
    m_mergeDownAction = m_actions->mergeDownAction;
    m_rasterizeLayerAction = m_actions->rasterizeLayerAction;
    m_smartConvertAction = m_actions->smartConvertAction;
    m_smartResetAction = m_actions->smartResetAction;
    m_smartEditAction = m_actions->smartEditAction;
    m_smartUpdateAction = m_actions->smartUpdateAction;
    m_selectionOpsAction = m_actions->selectionOpsAction;
    m_colorRangeAction = m_actions->colorRangeAction;
    m_selectSubjectAction = m_actions->selectSubjectAction;
    m_modifyActions = m_actions->modifyActions;
    m_toolGroup = m_actions->toolGroup;
    m_toolSelectAction = m_actions->toolSelectAction;
    m_toolCropAction = m_actions->toolCropAction;
    m_toolScissorsAction = m_actions->toolScissorsAction;
    m_toolWandAction = m_actions->toolWandAction;
    m_toolCloneAction = m_actions->toolCloneAction;
    m_toolPaintAction = m_actions->toolPaintAction;
    m_toolFloodAction = m_actions->toolFloodAction;
    m_toolEyedropperAction = m_actions->toolEyedropperAction;
    m_toolPenAction = m_actions->toolPenAction;
    m_toolVectorNodesAction = m_actions->toolVectorNodesAction;
    m_toolMarqueeAction = m_actions->toolMarqueeAction;
    m_toolLassoAction = m_actions->toolLassoAction;
    m_toolQuickSelectAction = m_actions->toolQuickSelectAction;
    m_toolHandAction = m_actions->toolHandAction;
    m_toolZoomAction = m_actions->toolZoomAction;
    m_toolHistoryBrushAction = m_actions->toolHistoryBrushAction;
    m_toolLiquifyAction = m_actions->toolLiquifyAction;
    m_toolTypeMaskAction = m_actions->toolTypeMaskAction;
    m_toolFrameAction = m_actions->toolFrameAction;
    m_toolGradientAction = m_actions->toolGradientAction;
    m_toolRetouchAction = m_actions->toolRetouchAction;
    m_toolHealingAction = m_actions->toolHealingAction;
    m_adjustmentActions = m_actions->adjustmentActions;
    m_layerCompsAction = m_actions->layerCompsAction;
    m_webSlicesAction = m_actions->webSlicesAction;
    m_toggleAdvancedModeAction = m_actions->toggleAdvancedModeAction;
    m_refineEdgeAction = m_actions->refineEdgeAction;
    m_removeBgAiAction = m_actions->removeBgAiAction;
    m_removeBgAiQuickAction = m_actions->removeBgAiQuickAction;
    m_mockupAction = m_actions->mockupAction;
    m_filterActions = m_actions->filterActions;
    m_settingsAction = m_actions->settingsAction;
    m_startScreenAction = m_actions->startScreenAction;
    m_aboutAction = m_actions->aboutAction;
    m_aboutQtAction = m_actions->aboutQtAction;

    connectActionSignals();
}

void MainWindow::connectActionSignals()
{
    // --- Arquivo ---
    connect(m_newAction, &QAction::triggered, this, &MainWindow::newDocument);
    connect(m_newFromClipboardAction, &QAction::triggered, this, &MainWindow::newDocumentFromClipboard);
    connect(m_duplicateDocumentAction, &QAction::triggered, this, &MainWindow::duplicateDocument);
    connect(m_openAction, &QAction::triggered, this, &MainWindow::openDocument);
    connect(m_actions->sampleProjectsAction, &QAction::triggered, this, &MainWindow::openSampleProjects);
    connect(m_saveAction, &QAction::triggered, this, &MainWindow::saveDocument);
    connect(m_saveAsAction, &QAction::triggered, this, &MainWindow::saveDocumentAs);
    connect(m_importAction, &QAction::triggered, this, &MainWindow::importImageViaDialog);
    connect(m_exportAction, &QAction::triggered, this, &MainWindow::exportImage);
    connect(m_actions->exportDocumentPngAction, &QAction::triggered,
            this, &MainWindow::quickExportDocumentPng);
    connect(m_actions->exportSocialPackageAction, &QAction::triggered,
            this, &MainWindow::exportSocialPackage);
    connect(m_actions->quickExportLayerPngAction, &QAction::triggered,
            this, &MainWindow::quickExportSelectedLayerPng);
    connect(m_actions->batchAction, &QAction::triggered, this, &MainWindow::openBatchDialog);
    connect(m_actions->workspaceLayoutAction, &QAction::triggered, this, &MainWindow::openWorkspaceLayoutDialog);
    connect(m_actions->shortcutsAction, &QAction::triggered,
            this, &MainWindow::openShortcutsDialog);
    connect(m_actions->commandPaletteAction, &QAction::triggered,
            this, &MainWindow::openCommandPalette);
    connect(m_actions->quickReferenceAction, &QAction::triggered,
            this, &MainWindow::openQuickReference);
    // Tour rápido: repetir a partir da Ajuda limpa o "já visto".
    connect(m_actions->quickTourAction, &QAction::triggered, this, [this] {
        if (m_settings)
            m_settings->setTourCompleted(false);
        startOnboardingTour();
    });
    connect(m_actions->backgroundsAction, &QAction::triggered,
            this, &MainWindow::openPackBrowser);
    connect(m_quitAction, &QAction::triggered, this, &MainWindow::close);
    connect(m_revealInFolderAction, &QAction::triggered, this, &MainWindow::revealCurrentInFolder);
    connect(m_copyPathAction, &QAction::triggered, this, &MainWindow::copyCurrentPath);

    // --- Edição & Histórico ---
    connect(m_undoAction, &QAction::triggered, this, [this] { if (m_history) m_history->undo(); });
    connect(m_redoAction, &QAction::triggered, this, [this] { if (m_history) m_history->redo(); });
    if (m_history) {
        connect(m_history.get(), &CommandStack::canUndoChanged, m_undoAction, &QAction::setEnabled);
        connect(m_history.get(), &CommandStack::canRedoChanged, m_redoAction, &QAction::setEnabled);
        // O tooltip passa a dizer O QUE sera desfeito/refeito -- sem isso
        // o utilizador nao sabe o que o Ctrl+Z vai fazer.
        connect(m_history.get(), &CommandStack::stateChanged, this, [this] {
            const QString undoName = m_history && m_history->canUndo()
                ? m_history->nextUndoName() : QString();
            const QString redoName = m_history && m_history->canRedo()
                ? m_history->nextRedoName() : QString();
            if (m_undoAction) {
                m_undoAction->setToolTip(undoName.isEmpty()
                    ? i18nText("history.undo", "Undo")
                    : i18nText("history.undoNamed", "Undo: %1").arg(undoName));
            }
            if (m_redoAction) {
                m_redoAction->setToolTip(redoName.isEmpty()
                    ? i18nText("history.redo", "Redo")
                    : i18nText("history.redoNamed", "Redo: %1").arg(redoName));
            }
        });
    }

    // --- Zoom & Visualização ---
    connect(m_zoomInAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->zoomIn(); });
    connect(m_zoomOutAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->zoomOut(); });
    connect(m_zoomFitAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->fitToViewport(); });
    connect(m_zoomToSelectionAction, &QAction::triggered, this, &MainWindow::zoomToSelection);
    connect(m_newTabAction, &QAction::triggered, this, &MainWindow::newTab);
    connect(m_openInNewTabAction, &QAction::triggered, this, &MainWindow::openInNewTab);
    connect(m_closeTabAction, &QAction::triggered, this, &MainWindow::closeCurrentTab);
    connect(m_nextTabAction, &QAction::triggered, this, &MainWindow::nextTab);
    connect(m_previousTabAction, &QAction::triggered, this, &MainWindow::previousTab);
    connect(m_closeOtherTabsAction, &QAction::triggered, this, &MainWindow::closeOtherTabs);
    connect(m_closeAllTabsAction, &QAction::triggered, this, &MainWindow::closeAllTabs);
    connect(m_toggleGridAction, &QAction::triggered, this, [this](bool checked) {
        if (m_canvas) m_canvas->setShowGrid(checked);
        if (m_settings) m_settings->setShowGridByDefault(checked);
    });
    connect(m_toggleSnapAction, &QAction::triggered, this, [this](bool checked) {
        if (m_canvas) m_canvas->setSnapToGrid(checked);
        if (m_settings) m_settings->setSnapToGridByDefault(checked);
    });
    connect(m_toggleRulersAction, &QAction::triggered, this, [this](bool checked) {
        if (m_canvas) m_canvas->setShowRulers(checked);
    });
    connect(m_toggleGuidesAction, &QAction::triggered, this, [this](bool checked) {
        if (m_canvas) m_canvas->setShowGuides(checked);
    });
    connect(m_newGuideAction, &QAction::triggered, this, &MainWindow::newGuide);
    connect(m_clearGuidesAction, &QAction::triggered, this, [this] {
        if (m_document)
            m_document->clearGuides();
    });
    connect(m_toggleNavigatorAction, &QAction::triggered, this, [this](bool checked) {
        if (m_navigatorDock) {
            m_navigatorDock->setVisible(checked);
            if (checked)
                m_navigatorDock->raise();
        }
    });
    connect(m_toggleSwatchesAction, &QAction::triggered, this, [this](bool checked) {
        if (m_swatchesDock) {
            m_swatchesDock->setVisible(checked);
            if (checked)
                m_swatchesDock->raise();
        }
    });
    connect(m_toggleHistoryAction, &QAction::triggered, this, [this](bool checked) {
        if (m_historyDock) {
            m_historyDock->setVisible(checked);
            if (checked) m_historyDock->raise();
        }
    });
    connect(m_toggleToolsBarAction, &QAction::triggered, this, [this](bool checked) {
        Q_UNUSED(checked);
        updateResponsiveLayout();
        QTimer::singleShot(150, this, [this] { if (m_canvas) m_canvas->fitToViewport(); });
    });
    connect(m_toggleRightPanelAction, &QAction::triggered, this, [this](bool checked) {
        const QList<QDockWidget*> panels = {m_layersDock, m_textDock, m_shapeDock,
                                            m_imageDock, m_historyDock, m_channelsDock,
                                            m_navigatorDock, m_swatchesDock, m_frameDock};
        for (auto* panel : panels)
            if (panel) panel->setVisible(checked);
        QTimer::singleShot(150, this, [this] { if (m_canvas) m_canvas->fitToViewport(); });
    });
    connect(m_toggleLayersDockAction, &QAction::triggered, this, [this](bool checked) {
        if (m_layersDock) {
            m_layersDock->setVisible(checked);
            if (checked) m_layersDock->raise();
        }
    });
    if (m_toggleChannelsDockAction) {
        connect(m_toggleChannelsDockAction, &QAction::triggered, this, [this](bool checked) {
            if (m_channelsDock) {
                m_channelsDock->setVisible(checked);
                if (checked) { m_channelsDock->raise(); if (m_channelsPanel) m_channelsPanel->refresh(); }
            }
        });
    }
    connect(m_toggleTextDockAction, &QAction::triggered, this, [this](bool checked) {
        if (m_textDock) {
            m_textDock->setVisible(checked);
            if (checked) m_textDock->raise();
        }
    });
    connect(m_toggleShapeDockAction, &QAction::triggered, this, [this](bool checked) {
        if (m_shapeDock) {
            m_shapeDock->setVisible(checked);
            if (checked) m_shapeDock->raise();
        }
    });
    connect(m_toggleImageDockAction, &QAction::triggered, this, [this](bool checked) {
        if (m_imageDock) {
            m_imageDock->setVisible(checked);
            if (checked) m_imageDock->raise();
        }
    });

    // --- Zonas Seguras ---
    connect(m_safeNoneAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setSafeZoneMode(0); });
    connect(m_safeYouTubeAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setSafeZoneMode(1); });
    connect(m_safeInstagramAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setSafeZoneMode(2); });
    connect(m_safeTikTokAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setSafeZoneMode(3); });

    // --- Camadas: Criação ---
    connect(m_addTextAction, &QAction::triggered, this, &MainWindow::addText);
    connect(m_addRectAction, &QAction::triggered, this, [this] { addShape(ShapeKind::Rectangle); });
    connect(m_addRoundedRectAction, &QAction::triggered, this, [this] { addShape(ShapeKind::RoundedRect); });
    connect(m_addEllipseAction, &QAction::triggered, this, [this] { addShape(ShapeKind::Ellipse); });
    connect(m_addLineAction, &QAction::triggered, this, [this] { addShape(ShapeKind::Line); });
    connect(m_addArrowRightAction, &QAction::triggered, this, [this] { addShape(ShapeKind::ArrowRight); });
    connect(m_addArrowCurvedAction, &QAction::triggered, this, [this] { addShape(ShapeKind::ArrowCurved); });
    connect(m_addStarAction, &QAction::triggered, this, [this] { addShape(ShapeKind::Star); });
    connect(m_addBadgeAction, &QAction::triggered, this, [this] { addShape(ShapeKind::Badge); });
    connect(m_addSpeechBubbleAction, &QAction::triggered, this, [this] { addShape(ShapeKind::SpeechBubble); });
    connect(m_addHeartAction, &QAction::triggered, this, [this] { addShape(ShapeKind::Heart); });

    for (int i = 0; i < m_addNewShapeActions.size() && i < kNewShapeCount; ++i) {
        const ShapeKind kind = kNewShapeDefs[i].kind;
        connect(m_addNewShapeActions[i], &QAction::triggered, this, [this, kind] { addShape(kind); });
    }

    // Camada de Preenchimento
    connect(m_addFillLayerAction, &QAction::triggered, this, [this] {
        if (!m_document) return;
        const QColor chosen = QColorDialog::getColor(
            QColor(61, 126, 255), this,
            m_i18n ? m_i18n->t("editor", "layer.newFillLayer.colorTitle")
                   : QStringLiteral("Fill Layer Color"));
        if (!chosen.isValid()) return;
        auto layer = std::make_unique<FillLayer>();
        layer->name = m_i18n ? m_i18n->t("editor", "layer.newFillLayer.name")
                             : QStringLiteral("Fill Layer");
        layer->kind = FillType::Solid;
        layer->color = chosen;
        if (m_history) {
            m_history->execute(std::make_unique<AddLayerCommand>(
                *m_document, std::move(layer), m_document->rootGroup(), -1));
        } else {
            m_document->addLayer(std::move(layer));
        }
    });

    // Camada de Ajuste
    connect(m_addAdjustmentLayerAction, &QAction::triggered, this, [this] {
        if (!m_document) return;
        QMenu menu(this);
        static const struct { AdjustmentType type; const char* key; const char* fallback; } kAdjustKinds[] = {
            { AdjustmentType::BrightnessContrast, "layer.adjust.brightnessContrast", "Brightness / Contrast" },
            { AdjustmentType::HueSaturation,      "layer.adjust.hueSaturation",      "Hue / Saturation" },
            { AdjustmentType::ColorBalance,       "layer.adjust.colorBalance",       "Color Balance" },
            { AdjustmentType::PhotoFilter,        "layer.adjust.photoFilter",        "Photo Filter" },
            { AdjustmentType::Invert,             "layer.adjust.invert",             "Invert" },
            { AdjustmentType::Posterize,          "layer.adjust.posterize",          "Posterize" },
            { AdjustmentType::Threshold,          "layer.adjust.threshold",          "Threshold" },
            { AdjustmentType::GradientMap,        "layer.adjust.gradientMap",        "Gradient Map" },
        };
        for (const auto& def : kAdjustKinds) {
            QAction* act = menu.addAction(m_i18n
                ? m_i18n->t("editor", QString::fromLatin1(def.key))
                : QString::fromLatin1(def.fallback));
            connect(act, &QAction::triggered, this, [this, type = def.type] {
                addAdjustmentLayer(type);
            });
        }
        menu.exec(QCursor::pos());
    });

    // --- Camadas: Alinhamento & Distribuição ---
    connect(m_alignLeftAction, &QAction::triggered, this, [this] { alignSelectedLayer(AlignTarget::Left); });
    connect(m_alignCenterXAction, &QAction::triggered, this, [this] { alignSelectedLayer(AlignTarget::CenterX); });
    connect(m_alignRightAction, &QAction::triggered, this, [this] { alignSelectedLayer(AlignTarget::Right); });
    connect(m_alignTopAction, &QAction::triggered, this, [this] { alignSelectedLayer(AlignTarget::Top); });
    connect(m_alignCenterYAction, &QAction::triggered, this, [this] { alignSelectedLayer(AlignTarget::CenterY); });
    connect(m_alignBottomAction, &QAction::triggered, this, [this] { alignSelectedLayer(AlignTarget::Bottom); });
    connect(m_alignCenterBothAction, &QAction::triggered, this, [this] { alignSelectedLayer(AlignTarget::CenterBoth); });
    connect(m_centerOnCanvasAction, &QAction::triggered, this, &MainWindow::centerSelectedLayerOnCanvas);
    connect(m_distributeHAction, &QAction::triggered, this, &MainWindow::distributeHorizontally);
    connect(m_distributeVAction, &QAction::triggered, this, &MainWindow::distributeVertically);

    // --- Camadas: Operações ---
    connect(m_groupAction, &QAction::triggered, this, &MainWindow::groupSelectedLayers);
    connect(m_ungroupAction, &QAction::triggered, this, &MainWindow::ungroupSelectedLayer);
    connect(m_mergeSelectedAction, &QAction::triggered, this, &MainWindow::mergeSelectedLayers);
    connect(m_mergeDownAction, &QAction::triggered, this, &MainWindow::mergeDownSelectedLayer);
    connect(m_mergeVisibleAction, &QAction::triggered, this, &MainWindow::mergeVisibleLayers);
    connect(m_flattenAction, &QAction::triggered, this, &MainWindow::flattenDocument);
    connect(m_duplicateLayerAction, &QAction::triggered, this, &MainWindow::duplicateSelectedLayer);
    connect(m_rasterizeLayerAction, &QAction::triggered, this, &MainWindow::rasterizeSelectedLayer);
    connect(m_smartConvertAction, &QAction::triggered, this, [this]() {
        if (!m_document || m_selectedId.isNull())
            return;
        Layer* layer = m_document->findLayer(m_selectedId);
        if (!layer || layer->type() != LayerType::Image)
            return;
        auto* img = static_cast<ImageLayer*>(layer);
        if (img->smartSourceAssetId || img->assetId.isNull())
            return;
        const std::optional<LayerId> oldSource = img->smartSourceAssetId;
        const std::optional<LayerId> source = img->assetId;
        if (m_history) {
            m_history->execute(std::make_unique<LayerPropertyCommand<std::optional<LayerId>>>(
                *m_document, m_selectedId, QStringLiteral("layer.smartConvert"),
                &Document::setLayerSmartSource, oldSource, source));
        } else {
            m_document->setLayerSmartSource(m_selectedId, source);
        }
    });
    connect(m_smartResetAction, &QAction::triggered, this, [this]() {
        if (!m_document || m_selectedId.isNull())
            return;
        Layer* layer = m_document->findLayer(m_selectedId);
        if (!layer || layer->type() != LayerType::Image)
            return;
        auto* img = static_cast<ImageLayer*>(layer);
        if (!img->smartSourceAssetId || img->smartSourceAssetId->isNull())
            return;
        const QImage sourceImg = m_document->assets().decodedImage(*img->smartSourceAssetId);
        if (sourceImg.isNull())
            return;
        if (m_history) {
            m_history->execute(std::make_unique<ModifyImageLayerCommand>(
                *m_document, m_selectedId,
                img->assetId, img->naturalWidth, img->naturalHeight, img->transform,
                *img->smartSourceAssetId, sourceImg.width(), sourceImg.height(), img->transform,
                QStringLiteral("layer.smartReset")));
        } else {
            m_document->setImageLayerAsset(m_selectedId, *img->smartSourceAssetId,
                                           sourceImg.width(), sourceImg.height());
        }
        if (m_canvas) m_canvas->update();
    });
    connect(m_smartEditAction, &QAction::triggered, this, [this]() {
        if (!m_document || m_selectedId.isNull())
            return;
        Layer* layer = m_document->findLayer(m_selectedId);
        if (!layer || layer->type() != LayerType::Image)
            return;
        auto* img = static_cast<ImageLayer*>(layer);
        if (!img->smartSourceAssetId || img->smartSourceAssetId->isNull())
            return;
        // Já existe camada-cópia ligada? Seleciona-a para editar.
        if (img->smartEditLayerId && m_document->findLayer(*img->smartEditLayerId)) {
            selectLayer(*img->smartEditLayerId);
            return;
        }
        const QImage sourceImg = m_document->assets().decodedImage(*img->smartSourceAssetId);
        if (sourceImg.isNull())
            return;
        auto copy = std::make_unique<ImageLayer>();
        copy->assetId = *img->smartSourceAssetId;
        copy->naturalWidth = sourceImg.width();
        copy->naturalHeight = sourceImg.height();
        copy->transform = img->transform;
        copy->smartOwnerId = img->id();
        const QString suffix = m_i18n ? m_i18n->t("editor", "layer.smartSourceCopySuffix")
                                      : QStringLiteral(" (Smart Source)");
        copy->name = img->name + suffix;
        const LayerId copyId = copy->id();
        const LayerId ownerId = img->id();
        if (m_history) {
            auto compound = std::make_unique<CompoundCommand>(QStringLiteral("layer.smartEdit"));
            compound->addCommand(std::make_unique<AddLayerCommand>(*m_document, std::move(copy)));
            compound->addCommand(std::make_unique<LayerPropertyCommand<std::optional<LayerId>>>(
                *m_document, ownerId, QStringLiteral("layer.smartEditLink"),
                &Document::setLayerSmartEditLink,
                std::optional<LayerId>(std::nullopt), std::optional<LayerId>(copyId)));
            m_history->execute(std::move(compound));
        } else {
            m_document->addLayer(std::move(copy));
            m_document->setLayerSmartEditLink(ownerId, copyId);
        }
        selectLayer(copyId);
    });
    connect(m_smartUpdateAction, &QAction::triggered, this, [this]() {
        if (!m_document || m_selectedId.isNull())
            return;
        Layer* layer = m_document->findLayer(m_selectedId);
        if (!layer || layer->type() != LayerType::Image)
            return;
        auto* copyImg = static_cast<ImageLayer*>(layer);
        if (!copyImg->smartOwnerId || copyImg->smartOwnerId->isNull())
            return;
        Layer* ownerLayer = m_document->findLayer(*copyImg->smartOwnerId);
        if (!ownerLayer || ownerLayer->type() != LayerType::Image)
            return;
        auto* owner = static_cast<ImageLayer*>(ownerLayer);
        if (!owner->smartSourceAssetId)
            return;
        const QImage edited = m_document->assets().decodedImage(copyImg->assetId);
        if (edited.isNull() || copyImg->assetId == *owner->smartSourceAssetId)
            return;
        const LayerId newSource = copyImg->assetId;
        if (m_history) {
            auto compound = std::make_unique<CompoundCommand>(QStringLiteral("layer.smartUpdate"));
            compound->addCommand(std::make_unique<ModifyImageLayerCommand>(
                *m_document, owner->id(),
                owner->assetId, owner->naturalWidth, owner->naturalHeight, owner->transform,
                newSource, edited.width(), edited.height(), owner->transform,
                QStringLiteral("layer.smartUpdate")));
            compound->addCommand(std::make_unique<LayerPropertyCommand<std::optional<LayerId>>>(
                *m_document, owner->id(), QStringLiteral("layer.smartUpdateSource"),
                &Document::setLayerSmartSource,
                owner->smartSourceAssetId, std::optional<LayerId>(newSource)));
            m_history->execute(std::move(compound));
        } else {
            m_document->setImageLayerAsset(owner->id(), newSource, edited.width(), edited.height());
            m_document->setLayerSmartSource(owner->id(), newSource);
        }
        if (m_canvas) m_canvas->update();
    });
    connect(m_textBehindSubjectAction, &QAction::triggered, this, &MainWindow::textBehindSubject);
    connect(m_flipHAction, &QAction::triggered, this, [this] { flipLayer(true); });
    connect(m_flipVAction, &QAction::triggered, this, [this] { flipLayer(false); });
    connect(m_rotateLeftAction, &QAction::triggered, this, [this] { rotateLayer(-90.0); });
    connect(m_rotateRightAction, &QAction::triggered, this, [this] { rotateLayer(90.0); });
    connect(m_deleteAction, &QAction::triggered, this, &MainWindow::deleteSelectedLayer);
    connect(m_lockLayerAction, &QAction::triggered, this, [this] {
        if (!m_document || m_selectedId.isNull()) return;
        Layer* l = m_document->findLayer(m_selectedId);
        if (!l) return;
        const bool current = l->locked || l->locks.all;
        const bool newLock = !current;
        if (m_history) {
            m_history->execute(std::make_unique<LayerLockCommand>(
                *m_document, m_selectedId, QStringLiteral("layer.lock"),
                &Document::setLayerLocked, current, newLock));
        } else {
            m_document->setLayerLocked(m_selectedId, newLock);
        }
    });

    connect(m_createClippingMaskAction, &QAction::triggered, this,
            [this] { setSelectedLayerClipped(true); });
    connect(m_releaseClippingMaskAction, &QAction::triggered, this,
            [this] { setSelectedLayerClipped(false); });

    // --- Máscara de camada (alphaMask): inverter / aplicar / remover / extrair ---
    auto selectedImageWithMask = [this]() -> ImageLayer* {
        if (!m_document || m_selectedId.isNull())
            return nullptr;
        Layer* layer = m_document->findLayer(m_selectedId);
        if (!layer || layer->type() != LayerType::Image)
            return nullptr;
        return static_cast<ImageLayer*>(layer);
    };

    connect(m_actions->invertMaskAction, &QAction::triggered, this, [this, selectedImageWithMask] {
        ImageLayer* img = selectedImageWithMask();
        if (!img || img->alphaMask.isNull())
            return;
        const QImage inverted = SelectionOperations::inverted(img->alphaMask);
        const QImage oldMask = img->alphaMask.convertToFormat(QImage::Format_Alpha8);
        if (m_history) {
            m_history->execute(std::make_unique<LayerPropertyCommand<QImage>>(
                *m_document, m_selectedId, QStringLiteral("layer.invertMask"),
                &Document::setLayerAlphaMask, oldMask, inverted));
        } else {
            m_document->invertLayerAlphaMask(m_selectedId);
        }
    });

    connect(m_actions->removeMaskAction, &QAction::triggered, this, [this, selectedImageWithMask] {
        ImageLayer* img = selectedImageWithMask();
        if (!img || img->alphaMask.isNull())
            return;
        const QImage oldMask = img->alphaMask.convertToFormat(QImage::Format_Alpha8);
        if (m_history) {
            m_history->execute(std::make_unique<LayerPropertyCommand<QImage>>(
                *m_document, m_selectedId, QStringLiteral("layer.removeMask"),
                &Document::setLayerAlphaMask, oldMask, QImage()));
        } else {
            m_document->removeLayerAlphaMask(m_selectedId);
        }
    });

    connect(m_actions->maskFeatherAction, &QAction::triggered, this, [this, selectedImageWithMask] {
        ImageLayer* img = selectedImageWithMask();
        if (!img || img->alphaMask.isNull())
            return;
        // Snapshot ANTES do QInputDialog (loop de eventos aninhado: a camada
        // pode ser apagada por undo/async enquanto o diálogo está aberto).
        const LayerId id = img->id();
        const QImage oldMask = img->alphaMask.convertToFormat(QImage::Format_Alpha8);
        bool ok = false;
        const double r = QInputDialog::getDouble(
            this,
            m_i18n ? m_i18n->t("common", "action.maskFeather") : QStringLiteral("Feather Mask"),
            m_i18n ? m_i18n->t("editor", "selection.modify.radius") : QStringLiteral("Radius (px):"),
            4.0, 0.0, 200.0, 1, &ok);
        if (!ok || r <= 0.0)
            return;
        if (!m_document || !m_document->findLayer(id))
            return;
        const QImage feathered = SelectionEngine::feather(oldMask, static_cast<float>(r));
        if (m_history) {
            m_history->execute(std::make_unique<LayerPropertyCommand<QImage>>(
                *m_document, id, QStringLiteral("layer.maskFeather"),
                &Document::setLayerAlphaMask, oldMask, feathered));
        } else {
            m_document->setLayerAlphaMask(id, feathered);
        }
    });

    connect(m_actions->maskDensityAction, &QAction::triggered, this, [this, selectedImageWithMask] {
        ImageLayer* img = selectedImageWithMask();
        if (!img || img->alphaMask.isNull())
            return;
        // Snapshot antes do QInputDialog (pode correr undo dentro do diálogo).
        const LayerId id = img->id();
        const QImage oldMask = img->alphaMask.convertToFormat(QImage::Format_Alpha8);
        bool ok = false;
        const double percent = QInputDialog::getDouble(
            this,
            m_i18n ? m_i18n->t("common", "action.maskDensity") : QStringLiteral("Mask Density"),
            m_i18n ? m_i18n->t("editor", "layer.maskDensityPercent") : QStringLiteral("Density (%):"),
            100.0, 0.0, 100.0, 1, &ok);
        if (!ok)
            return;
        if (!m_document || !m_document->findLayer(id))
            return;
        QImage density = oldMask;
        const int numerator = static_cast<int>(percent + 0.5);
        for (int y = 0; y < density.height(); ++y) {
            uchar* row = density.scanLine(y);
            for (int x = 0; x < density.width(); ++x)
                row[x] = static_cast<uchar>(int(row[x]) * numerator / 100);
        }
        if (m_history) {
            m_history->execute(std::make_unique<LayerPropertyCommand<QImage>>(
                *m_document, id, QStringLiteral("layer.maskDensity"),
                &Document::setLayerAlphaMask, oldMask, density));
        } else {
            m_document->setLayerAlphaMask(id, density);
        }
    });

    connect(m_actions->maskFromLayerAlphaAction, &QAction::triggered, this, [this, selectedImageWithMask] {
        ImageLayer* img = selectedImageWithMask();
        if (!img)
            return;
        if (!SelectionOperations::canEditPixels(*m_document, m_selectedId))
            return;
        const QImage pixels = m_document->assets().decodedImage(img->assetId);
        if (pixels.isNull())
            return;
        const QImage source = pixels.convertToFormat(QImage::Format_ARGB32);
        QImage mask(source.size(), QImage::Format_Alpha8);
        mask.fill(0);
        for (int y = 0; y < source.height(); ++y) {
            const QRgb* srcLine = reinterpret_cast<const QRgb*>(source.constScanLine(y));
            uchar* dstLine = mask.scanLine(y);
            for (int x = 0; x < source.width(); ++x)
                dstLine[x] = static_cast<uchar>(qAlpha(srcLine[x]));
        }
        const QImage oldMask = img->alphaMask.isNull()
            ? QImage() : img->alphaMask.convertToFormat(QImage::Format_Alpha8);
        if (m_history) {
            m_history->execute(std::make_unique<LayerPropertyCommand<QImage>>(
                *m_document, m_selectedId, QStringLiteral("layer.maskFromLayerAlpha"),
                &Document::setLayerAlphaMask, oldMask, mask));
        } else {
            m_document->setLayerAlphaMask(m_selectedId, mask);
        }
    });

    connect(m_actions->applyMaskAction, &QAction::triggered, this, [this, selectedImageWithMask] {
        ImageLayer* img = selectedImageWithMask();
        if (!img || img->alphaMask.isNull())
            return;
        if (!SelectionOperations::canEditPixels(*m_document, m_selectedId))
            return;
        const QImage pixels = m_document->assets().decodedImage(img->assetId);
        if (pixels.isNull())
            return;
        const QImage mask = img->alphaMask.convertToFormat(QImage::Format_Alpha8);
        if (mask.size() != pixels.size())
            return; // only full-size layer masks can be baked safely

        QImage baked = pixels.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < baked.height(); ++y) {
            QRgb* line = reinterpret_cast<QRgb*>(baked.scanLine(y));
            const uchar* maskLine = mask.constScanLine(y);
            for (int x = 0; x < baked.width(); ++x) {
                const QRgb px = line[x];
                const int a = qAlpha(px) * int(maskLine[x]) / 255;
                line[x] = qRgba(qRed(px), qGreen(px), qBlue(px), a);
            }
        }

        QString format = QStringLiteral("png");
        if (const Asset* asset = m_document->assets().find(img->assetId)) {
            if (!asset->format.isEmpty())
                format = asset->format;
        }
        const LayerId newAssetId = m_document->assets().addImage(baked, format);
        if (newAssetId.isNull())
            return;

        const LayerId oldAssetId = img->assetId;
        const int oldW = img->naturalWidth;
        const int oldH = img->naturalHeight;
        const QImage oldMask = img->alphaMask.convertToFormat(QImage::Format_Alpha8);

        if (m_history) {
            auto compound = std::make_unique<CompoundCommand>(QStringLiteral("layer.applyMask"));
            compound->addCommand(std::make_unique<SetLayerImageAssetCommand>(
                *m_document, m_selectedId, oldAssetId, oldW, oldH,
                newAssetId, oldW, oldH));
            compound->addCommand(std::make_unique<LayerPropertyCommand<QImage>>(
                *m_document, m_selectedId, QStringLiteral("layer.applyMask.mask"),
                &Document::setLayerAlphaMask, oldMask, QImage()));
            m_history->execute(std::move(compound));
        } else {
            m_document->setImageLayerAsset(m_selectedId, newAssetId, oldW, oldH);
            m_document->setLayerAlphaMask(m_selectedId, QImage());
        }
    });

    connect(m_actions->disableMaskAction, &QAction::triggered, this, [this] {
        if (!m_document || m_selectedId.isNull())
            return;
        Layer* layer = m_document->findLayer(m_selectedId);
        if (!layer)
            return;
        const bool enabled = layer->maskEnabled;
        if (m_history) {
            m_history->execute(std::make_unique<LayerPropertyCommand<bool>>(
                *m_document, m_selectedId, QStringLiteral("layer.disableMask"),
                &Document::setLayerMaskEnabled, enabled, !enabled));
        } else {
            m_document->setLayerMaskEnabled(m_selectedId, !enabled);
        }
        // checked mirrors "mask disabled": checked == !maskEnabled
        m_actions->disableMaskAction->setChecked(enabled /* checked iff disabled */);
    });

    connect(m_actions->editNotesAction, &QAction::triggered, this, [this] {
        if (!m_document || m_selectedId.isNull())
            return;
        Layer* layer = m_document->findLayer(m_selectedId);
        if (!layer)
            return;
        bool ok = false;
        const QString notes = QInputDialog::getMultiLineText(
            this,
            m_i18n ? m_i18n->t("common", "action.editNotes") : QStringLiteral("Edit Layer Notes"),
            m_i18n ? m_i18n->t("editor", "layer.notesPrompt") : QStringLiteral("Notes:"),
            layer->notes, &ok);
        if (!ok || notes == layer->notes)
            return;
        if (m_history) {
            m_history->execute(std::make_unique<LayerPropertyCommand<QString>>(
                *m_document, m_selectedId, QStringLiteral("layer.editNotes"),
                &Document::setLayerNotes, layer->notes, notes));
        } else {
            m_document->setLayerNotes(m_selectedId, notes);
        }
    });

    // ---- Paint into mask / view mask / quick mask ----
    auto syncMaskModes = [this]() {
        if (!m_actions || !m_canvas) return;
        if (m_toolOptionsBarWidget) {
            m_toolOptionsBarWidget->setPaintTargetMode(
                m_canvas->paintIntoMask() ? 2
                    : (m_canvas->paintChannel() != PaintChannel::None ? 1 : 0));
        }
        const bool paint = m_canvas->paintIntoMask();
        const bool view = m_canvas->maskView();
        if (m_actions->editMaskAction) m_actions->editMaskAction->setChecked(paint);
        if (m_actions->viewMaskAction) m_actions->viewMaskAction->setChecked(view);
        if (m_actions->quickMaskAction) m_actions->quickMaskAction->setChecked(paint && view);
        if (m_actions->editChannelAction)
            m_actions->editChannelAction->setChecked(m_canvas->paintChannel() != PaintChannel::None);
        if (m_channelsPanel) m_channelsPanel->setCurrentChannel(m_canvas->channelView());
    };

    connect(m_actions->editMaskAction, &QAction::triggered, this, [this, syncMaskModes](bool checked) {
        if (!m_canvas) return;
        m_canvas->setPaintIntoMask(checked);
        if (checked) m_canvas->setPaintChannel(PaintChannel::None); // mask painting wins
        m_canvas->setTool(checked ? CanvasTool::Paint : CanvasTool::Select);
        syncMaskModes();
    });
    auto paintChannelForView = [](ChannelView view) -> PaintChannel {
        switch (view) {
        case ChannelView::Red:   return PaintChannel::Red;
        case ChannelView::Green: return PaintChannel::Green;
        case ChannelView::Blue:  return PaintChannel::Blue;
        case ChannelView::Alpha: return PaintChannel::Alpha;
        default: return PaintChannel::None;   // Mask handled by editMask; Composite has no channel
        }
    };

    connect(m_actions->editChannelAction, &QAction::triggered, this,
            [this, syncMaskModes, paintChannelForView](bool checked) {
        if (!m_canvas) return;
        PaintChannel ch = PaintChannel::None;
        if (checked) {
            ch = paintChannelForView(m_canvas->channelView());
            if (ch == PaintChannel::None) {
                // no individual channel selected; pick Red + view Red
                ch = PaintChannel::Red;
                m_canvas->setChannelView(ChannelView::Red);
            }
            m_canvas->setPaintIntoMask(false);   // color-channel painting
        }
        m_canvas->setPaintChannel(ch);
        m_canvas->setTool(checked ? CanvasTool::Paint : CanvasTool::Select);
        syncMaskModes();
    });

    connect(m_actions->viewMaskAction, &QAction::triggered, this, [this, syncMaskModes](bool checked) {
        if (!m_canvas) return;
        m_canvas->setMaskView(checked);
        syncMaskModes();
    });
    connect(m_actions->quickMaskAction, &QAction::triggered, this, [this, syncMaskModes](bool checked) {
        if (!m_canvas) return;
        // Photoshop Quick Mask: paint on a viewed mask with the brush;
        // toggling returns to normal editing.
        if (checked) m_canvas->setPaintChannel(PaintChannel::None);
        Layer* quickLayer = m_document && !m_selectedId.isNull()
            ? m_document->findLayer(m_selectedId) : nullptr;
        auto* quickImg = quickLayer && quickLayer->type() == LayerType::Image
            ? static_cast<ImageLayer*>(quickLayer) : nullptr;

        if (checked && quickImg) {
            // SEED: with no existing mask and an active selection, convert
            // current selection -> mask (selected=revealed, rest concealed).
            if (quickImg->alphaMask.isNull() && m_document
                && !m_document->pixelSelection().isNull()) {
                QImage seededMask = SelectionOperations::selectionMaskInLayerSpace(
                    *m_document, *quickImg, m_document->pixelSelection(),
                    m_document->pixelSelectionSpace());
                if (!seededMask.isNull()) {
                    QSize maskSize(quickImg->naturalWidth, quickImg->naturalHeight);
                    const QImage pixels = m_document->assets().decodedImage(quickImg->assetId);
                    if (!pixels.isNull() && pixels.size().isValid())
                        maskSize = pixels.size();
                    if (seededMask.size() == maskSize) {
                        if (m_history) {
                            m_history->execute(std::make_unique<LayerPropertyCommand<QImage>>(
                                *m_document, m_selectedId, QStringLiteral("layer.editMask"),
                                &Document::setLayerAlphaMask, QImage(), seededMask));
                        } else {
                            m_document->setLayerAlphaMask(m_selectedId, seededMask);
                        }
                    }
                }
            }
        } else if (!checked && quickImg && !quickImg->alphaMask.isNull() && m_actions
                   && m_actions->maskToSelectionAction) {
            // CONVERT: on exit, convert current mask back to a pixel selection
            // (mask itself stays; mask-to-selection is separate from
            // removing it; Photoshop restores prior selection in pure
            // temporary mode - we keep this honest minimal variant).
            m_actions->maskToSelectionAction->trigger();
        }

        m_canvas->setPaintIntoMask(checked);
        m_canvas->setMaskView(checked);
        m_canvas->setTool(checked ? CanvasTool::Paint : CanvasTool::Select);
        syncMaskModes();
    });

    connect(m_actions->copyStyleAction, &QAction::triggered, this, [this] {
        if (!m_document || m_selectedId.isNull())
            return;
        Layer* layer = m_document->findLayer(m_selectedId);
        if (!layer)
            return;
        LayerStyleSnapshot snapshot;
        snapshot.blendMode = layer->blendMode;
        snapshot.opacity = layer->opacity();
        snapshot.fillOpacity = layer->fillOpacity();
        snapshot.blendIf = layer->blendIf;
        if (layer->type() == LayerType::Image) {
            const auto* img = static_cast<const ImageLayer*>(layer);
            snapshot.imageEffects = img->effects;
            snapshot.hasImageEffects = true;
        }
        if (layer->type() == LayerType::Shape) {
            const auto* shape = static_cast<const ShapeLayer*>(layer);
            snapshot.hasShape = true;
            snapshot.shapeFill = shape->fill;
            snapshot.shapeGradient = shape->gradient;
            snapshot.shapeStroke = shape->stroke;
            snapshot.shapeStrokeWidth = shape->strokeWidth;
            snapshot.shapeCornerRadius = shape->cornerRadius;
            snapshot.shapeShadow = shape->shadow;
            snapshot.shapeKind = shape->kind;
            snapshot.shapeStarPoints = shape->starPoints;
            snapshot.shapeStarInnerRatio = shape->starInnerRatio;
        }
        if (layer->type() == LayerType::Text) {
            const auto* text = static_cast<const TextLayer*>(layer);
            snapshot.hasText = true;
            snapshot.textColor = text->color;
            snapshot.textBold = text->bold;
            snapshot.textItalic = text->italic;
            snapshot.textUnderline = text->underline;
            snapshot.textFontFamily = text->fontFamily;
            snapshot.textSizePt = text->sizePt;
            snapshot.textLetterSpacingPx = text->letterSpacingPx;
            snapshot.textLineHeightMult = text->lineHeightMult;
            snapshot.textAlign = text->align;
            snapshot.textEffects = text->effects;
        }
        m_styleClipboard = snapshot;
        m_actions->pasteStyleAction->setEnabled(true);
    });

    connect(m_actions->pasteStyleAction, &QAction::triggered, this, [this] {
        if (!m_document || m_selectedId.isNull() || !m_styleClipboard)
            return;
        Layer* layer = m_document->findLayer(m_selectedId);
        if (!layer)
            return;
        const LayerStyleSnapshot style = *m_styleClipboard;
        auto compound = std::make_unique<CompoundCommand>(QStringLiteral("layer.pasteStyle"));
        compound->addCommand(std::make_unique<LayerPropertyCommand<BlendMode>>(
            *m_document, m_selectedId, QStringLiteral("layer.pasteStyle.blendMode"),
            &Document::setLayerBlendMode, layer->blendMode, style.blendMode));
        compound->addCommand(std::make_unique<LayerPropertyCommand<float>>(
            *m_document, m_selectedId, QStringLiteral("layer.pasteStyle.opacity"),
            &Document::setLayerOpacity, layer->opacity(), style.opacity));
        compound->addCommand(std::make_unique<LayerPropertyCommand<float>>(
            *m_document, m_selectedId, QStringLiteral("layer.pasteStyle.fillOpacity"),
            &Document::setLayerFillOpacity, layer->fillOpacity(), style.fillOpacity));
        compound->addCommand(std::make_unique<LayerPropertyCommand<BlendIf>>(
            *m_document, m_selectedId, QStringLiteral("layer.pasteStyle.blendIf"),
            &Document::setLayerBlendIf, layer->blendIf, style.blendIf));
        if (style.hasImageEffects && layer->type() == LayerType::Image) {
            auto* img = static_cast<ImageLayer*>(layer);
            compound->addCommand(std::make_unique<SetLayerImageEffectsCommand>(
                *m_document, m_selectedId, img->effects, style.imageEffects));
        }
        if (style.hasShape && layer->type() == LayerType::Shape) {
            auto* shape = static_cast<ShapeLayer*>(layer);
            auto prop = [&](QString name, auto applyFn, auto oldValue, auto newValue) {
                using T = std::decay_t<decltype(oldValue)>;
                compound->addCommand(std::make_unique<LayerPropertyCommand<T>>(
                    *m_document, m_selectedId, name, applyFn, oldValue, newValue));
            };
            prop(QStringLiteral("layer.pasteStyle.shapeFill"), &Document::setShapeFill, shape->fill, style.shapeFill);
            prop(QStringLiteral("layer.pasteStyle.shapeGradient"), &Document::setShapeGradient, shape->gradient, style.shapeGradient);
            prop(QStringLiteral("layer.pasteStyle.shapeStroke"), &Document::setShapeStroke, shape->stroke, style.shapeStroke);
            prop(QStringLiteral("layer.pasteStyle.shapeStrokeWidth"), &Document::setShapeStrokeWidth, shape->strokeWidth, style.shapeStrokeWidth);
            prop(QStringLiteral("layer.pasteStyle.shapeCornerRadius"), &Document::setShapeCornerRadius, shape->cornerRadius, style.shapeCornerRadius);
            prop(QStringLiteral("layer.pasteStyle.shapeShadow"), &Document::setShapeShadow, shape->shadow, style.shapeShadow);
            prop(QStringLiteral("layer.pasteStyle.shapeKind"), &Document::setShapeKind, shape->kind, style.shapeKind);
            prop(QStringLiteral("layer.pasteStyle.shapeStarPoints"), &Document::setShapeStarPoints, shape->starPoints, style.shapeStarPoints);
            prop(QStringLiteral("layer.pasteStyle.shapeStarInnerRatio"), &Document::setShapeStarInnerRatio, shape->starInnerRatio, style.shapeStarInnerRatio);
        }
        if (style.hasText && layer->type() == LayerType::Text) {
            auto* text = static_cast<TextLayer*>(layer);
            auto prop = [&](QString name, auto applyFn, auto oldValue, auto newValue) {
                using T = std::decay_t<decltype(oldValue)>;
                compound->addCommand(std::make_unique<LayerPropertyCommand<T>>(
                    *m_document, m_selectedId, name, applyFn, oldValue, newValue));
            };
            prop(QStringLiteral("layer.pasteStyle.textColor"), &Document::setLayerTextColor, text->color, style.textColor);
            prop(QStringLiteral("layer.pasteStyle.textBold"), &Document::setLayerTextBold, text->bold, style.textBold);
            prop(QStringLiteral("layer.pasteStyle.textItalic"), &Document::setLayerTextItalic, text->italic, style.textItalic);
            prop(QStringLiteral("layer.pasteStyle.textUnderline"), &Document::setLayerTextUnderline, text->underline, style.textUnderline);
            prop(QStringLiteral("layer.pasteStyle.textFontFamily"), &Document::setLayerFontFamily, text->fontFamily, style.textFontFamily);
            prop(QStringLiteral("layer.pasteStyle.textSize"), &Document::setLayerTextSize, text->sizePt, style.textSizePt);
            prop(QStringLiteral("layer.pasteStyle.textLetterSpacing"), &Document::setLayerLetterSpacing, text->letterSpacingPx, style.textLetterSpacingPx);
            prop(QStringLiteral("layer.pasteStyle.textLineHeight"), &Document::setLayerLineHeight, text->lineHeightMult, style.textLineHeightMult);
            prop(QStringLiteral("layer.pasteStyle.textAlign"), &Document::setLayerTextAlign, text->align, style.textAlign);
            compound->addCommand(std::make_unique<SetLayerTextEffectsCommand>(
                *m_document, m_selectedId, text->effects, style.textEffects));
        }
        if (m_history)
            m_history->execute(std::move(compound));
    });

    connect(m_actions->lassoPolygonalAction, &QAction::triggered, this, [this](bool checked) {
        if (m_canvas) m_canvas->setLassoPolygonal(checked);
        if (m_toolOptionsBarWidget) m_toolOptionsBarWidget->syncLassoControls();
    });
    connect(m_actions->lassoFeatherAction, &QAction::triggered, this, [this] {
        if (!m_canvas) return;
        bool ok=false;
        const int f = QInputDialog::getInt(
            this,
            (m_i18n ? m_i18n->t("editor", "selection.marquee.feather") : QStringLiteral("Feather")),
            (m_i18n ? m_i18n->t("editor", "selection.marquee.featherPx") : QStringLiteral("Feather (px):")),
            0, 0, 50, 1, &ok);
        if (ok) {
            m_canvas->setLassoFeather(f);
            if (m_toolOptionsBarWidget) m_toolOptionsBarWidget->syncLassoControls();
        }
    });
    connect(m_actions->lassoMagneticAction, &QAction::triggered, this, [this](bool checked) {
        if (m_canvas) m_canvas->setLassoMagnetic(checked);
        if (m_toolOptionsBarWidget) m_toolOptionsBarWidget->syncLassoControls();
    });
    connect(m_actions->lassoMagneticRadiusAction, &QAction::triggered, this, [this] {
        if (!m_canvas) return;
        bool ok = false;
        const int r = QInputDialog::getInt(
            this,
            m_i18n ? m_i18n->t("editor", "selection.lasso.magneticRadiusTitle") : QStringLiteral("Magnetic Lasso Radius"),
            m_i18n ? m_i18n->t("editor", "selection.lasso.magneticRadiusPrompt") : QStringLiteral("Snap radius (px):"),
            12, 2, 64, 1, &ok);
        if (ok) {
            m_canvas->setLassoMagneticRadius(r);
            if (m_toolOptionsBarWidget) m_toolOptionsBarWidget->syncLassoControls();
        }
    });

    // ---- Channel solo / opacity (View menu) ----
    connect(m_actions->channelsSoloAction, &QAction::triggered, this, [this] {
        if (!m_canvas) return;
        const ChannelView view = m_canvas->channelView();
        int bit = 0;
        switch (view) {
        case ChannelView::Red:   bit = 1; break;
        case ChannelView::Green: bit = 2; break;
        case ChannelView::Blue:  bit = 4; break;
        case ChannelView::Alpha: bit = 8; break;
        default: break;
        }
        if (bit == 0) {
            statusBar()->showMessage(
                m_i18n ? m_i18n->t("editor", "channels.soloNeedsChannel")
                       : QStringLiteral("Select a Red/Green/Blue/Alpha channel first."), 3000);
            return;
        }
        // Solo: only this channel visible; pressing again restores all.
        const int current = m_canvas->channelVisibilityMask();
        const int next = (current == bit) ? 15 : bit;
        m_canvas->setChannelVisibilityMask(next);
        if (m_channelsPanel) m_channelsPanel->setChannelVisibilityMask(next);
    });
    connect(m_actions->channelsOpacityAction, &QAction::triggered, this, [this] {
        if (!m_canvas) return;
        bool ok = false;
        const int percent = QInputDialog::getInt(
            this,
            m_i18n ? m_i18n->t("editor", "channels.opacityTitle") : QStringLiteral("Channel Opacity"),
            m_i18n ? m_i18n->t("editor", "channels.opacityPrompt") : QStringLiteral("Opacity (%):"),
            m_canvas->channelOpacity(), 0, 100, 1, &ok);
        if (ok) m_canvas->setChannelOpacity(percent);
    });

    // ---- Marquee geometry constraints + numeric ----
    connect(m_actions->marqueeFixedRatioAction, &QAction::triggered, this, [this] {
        if (!m_canvas) return;
        bool ok = false;
        const double ratio = QInputDialog::getDouble(
            this,
            (m_i18n ? m_i18n->t("editor", "selection.marquee.fixedRatioTitle") : QStringLiteral("Fixed Ratio")),
            (m_i18n ? m_i18n->t("editor", "selection.marquee.fixedRatioPrompt") : QStringLiteral("Width / height ratio:")),
            1.0, 0.001, 100.0, 3, &ok);
        if (!ok) return;
        m_canvas->setMarqueeFixedRatio(ratio);
        if (ratio > 0.0) m_canvas->setMarqueeFixedSize(0, 0);
        if (m_toolOptionsBarWidget) m_toolOptionsBarWidget->syncMarqueeControls();
    });
    connect(m_actions->marqueeFixedSizeAction, &QAction::triggered, this, [this] {
        if (!m_canvas) return;
        bool ok = false;
        const double w = QInputDialog::getDouble(this, (m_i18n ? m_i18n->t("editor", "selection.marquee.fixedSizeTitle") : QStringLiteral("Fixed Size")), (m_i18n ? m_i18n->t("editor", "selection.marquee.widthPx") : QStringLiteral("Width (px):")), 100.0, 1.0, 100000.0, 1, &ok);
        if (!ok) return;
        const double h = QInputDialog::getDouble(this, (m_i18n ? m_i18n->t("editor", "selection.marquee.fixedSizeTitle") : QStringLiteral("Fixed Size")), (m_i18n ? m_i18n->t("editor", "selection.marquee.heightPx") : QStringLiteral("Height (px):")), 100.0, 1.0, 100000.0, 1, &ok);
        if (!ok) return;
        m_canvas->setMarqueeFixedSize(w, h);
        m_canvas->setMarqueeFixedRatio(0.0);
        if (m_toolOptionsBarWidget) m_toolOptionsBarWidget->syncMarqueeControls();
    });
    connect(m_actions->marqueeFixedClearAction, &QAction::triggered, this, [this] {
        if (m_canvas) m_canvas->clearMarqueeFixedGeometry();
        if (m_toolOptionsBarWidget) m_toolOptionsBarWidget->syncMarqueeControls();
    });
    connect(m_toolOptionsBarWidget, &ToolOptionsBar::marqueeNumericRequested, this, [this]() {
        if (m_actions && m_actions->marqueeNumericAction)
            m_actions->marqueeNumericAction->trigger();
    });
    connect(m_actions->marqueeNumericAction, &QAction::triggered, this, [this] {
        if (!m_document || !m_canvas) return;
        const int docW = m_document->width();
        const int docH = m_document->height();
        bool ok = false;
        const double x = QInputDialog::getDouble(this, (m_i18n ? m_i18n->t("editor", "selection.marquee.numericTitle") : QStringLiteral("Marquee Numeric")), (m_i18n ? m_i18n->t("editor", "selection.marquee.xPx") : QStringLiteral("X (px):")), 0.0, 0.0, 1e6, 1, &ok); if (!ok) return;
        const double y = QInputDialog::getDouble(this, (m_i18n ? m_i18n->t("editor", "selection.marquee.numericTitle") : QStringLiteral("Marquee Numeric")), (m_i18n ? m_i18n->t("editor", "selection.marquee.yPx") : QStringLiteral("Y (px):")), 0.0, 0.0, 1e6, 1, &ok); if (!ok) return;
        const double w = QInputDialog::getDouble(this, (m_i18n ? m_i18n->t("editor", "selection.marquee.numericTitle") : QStringLiteral("Marquee Numeric")), (m_i18n ? m_i18n->t("editor", "selection.marquee.widthPx") : QStringLiteral("Width (px):")), 100.0, 1.0, 1e6, 1, &ok); if (!ok) return;
        const double h = QInputDialog::getDouble(this, (m_i18n ? m_i18n->t("editor", "selection.marquee.numericTitle") : QStringLiteral("Marquee Numeric")), (m_i18n ? m_i18n->t("editor", "selection.marquee.heightPx") : QStringLiteral("Height (px):")), 100.0, 1.0, 1e6, 1, &ok); if (!ok) return;
        bool ellipse = false;
        if (MarqueeTool* mt = m_canvas->marqueeTool()) ellipse = mt->isEllipse();
        int feather = 0;
        if (MarqueeTool* mt = m_canvas->marqueeTool()) feather = mt->feather();
        QImage selection = ImageProcessing::makeShapeSelection(
            QSize(docW, docH), QRectF(x, y, w, h), ellipse, feather);
        if (selection.isNull()) return;
        // Rect totalmente fora do canvas -> seleção vazia (tudo zero). Antes
        // instalava-se essa máscara ativa e a pintura/fill ficavam bloqueados
        // em silêncio; agora limpa a seleção.
        if (SelectionEngine::boundingBox(selection).isEmpty()) {
            executeSetPixelSelection(*m_document, m_history.get(), QImage(),
                                     QStringLiteral("selection.clear"),
                                     SelectionSpace::Document);
            return;
        }
        executeSetPixelSelection(*m_document, m_history.get(), selection,
                                 QStringLiteral("selection.marqueeNumeric"),
                                 SelectionSpace::Document);
    });

    connect(m_actions->maskToSelectionAction, &QAction::triggered, this, [this, selectedImageWithMask] {
        ImageLayer* img = selectedImageWithMask();
        if (!img || img->alphaMask.isNull())
            return;
        QImage mask = img->alphaMask.convertToFormat(QImage::Format_Alpha8);
        SelectionSpace space;
        const QImage bitmap = m_document->assets().decodedImage(img->assetId);
        if (!bitmap.isNull() && mask.size() == bitmap.size()) {
            space = SelectionSpace::Layer;
        } else if (mask.size() == QSize(m_document->width(), m_document->height())) {
            space = SelectionSpace::Document;
        } else {
            return; // mask size doesn't match layer or canvas; can't map reliably
        }
        executeSetPixelSelection(*m_document, m_history.get(), mask,
                                 QStringLiteral("layer.maskToSelection"), space);
    });

    // --- Seleção de Pixels ---
    connect(m_selectAllAction, &QAction::triggered, this, [this] {
        if (m_document) {
            QImage full(m_document->width(), m_document->height(), QImage::Format_Alpha8);
            full.fill(255);
            executeSetPixelSelection(*m_document, m_history.get(), full,
                                     QStringLiteral("selection.selectAll"));
        }
    });
    connect(m_deselectAction, &QAction::triggered, this, [this] {
        if (m_document && !m_document->pixelSelection().isNull())
            executeSetPixelSelection(*m_document, m_history.get(), QImage(),
                                     QStringLiteral("selection.deselect"));
    });
    connect(m_invertSelectionAction, &QAction::triggered, this, [this] {
        if (!m_document || m_document->pixelSelection().isNull()) return;
        QImage mask = m_document->pixelSelection().convertToFormat(QImage::Format_Alpha8);
        for (int y = 0; y < mask.height(); ++y) {
            uchar* row = mask.scanLine(y);
            for (int x = 0; x < mask.width(); ++x) row[x] = 255 - row[x];
        }
        executeSetPixelSelection(*m_document, m_history.get(), mask,
                                 QStringLiteral("selection.invert"));
    });
    connect(m_reselectAction, &QAction::triggered, this, &MainWindow::reselectSelection);
    connect(m_actions->transformSelectionAction, &QAction::triggered,
            this, &MainWindow::openTransformSelectionDialog);
    connect(m_actions->rotateSelectionCWAction, &QAction::triggered, this, [this] { rotateActiveSelection(90.0); });
    connect(m_actions->rotateSelectionCCWAction, &QAction::triggered, this, [this] { rotateActiveSelection(-90.0); });
    connect(m_saveSelectionAction, &QAction::triggered, this, &MainWindow::saveCurrentSelection);
    // NOTE: m_loadSelectionMenu is created later in buildMenus(); its
    // aboutToShow registration lives there (connecting here would silently
    // see nullptr).
    connect(m_fillSelectionAction, &QAction::triggered, this, [this] {
        const QColor color = m_toolOptionsBarWidget
                                 ? m_toolOptionsBarWidget->currentPaintColor()
                                 : QColor(17, 17, 17);
        fillSelectionWithColor(color);
    });
    if (m_actions->contentAwareFillAction) {
        connect(m_actions->contentAwareFillAction, &QAction::triggered,
                this, &MainWindow::contentAwareFillSelection);
    }
    connect(m_strokeSelectionAction, &QAction::triggered, this, [this] {
        if (!m_document || m_document->pixelSelection().isNull())
            return;
        bool ok = false;
        const double width = QInputDialog::getDouble(
            this,
            m_i18n ? m_i18n->t("editor", "selection.stroke.title")
                   : QStringLiteral("Stroke Selection"),
            m_i18n ? m_i18n->t("editor", "selection.modify.radius")
                   : (m_i18n ? m_i18n->t("editor", "selection.marquee.widthPx") : QStringLiteral("Width (px):")),
            3.0, 1.0, 200.0, 1, &ok);
        if (!ok)
            return;
        const QColor color = m_toolOptionsBarWidget
                                 ? m_toolOptionsBarWidget->currentPaintColor()
                                 : QColor(17, 17, 17);
        strokeSelectionWithColor(color, width);
    });
    connect(m_clearSelectionAction, &QAction::triggered, this,
            &MainWindow::clearSelectionPixels);
    connect(m_copyAction, &QAction::triggered, this, &MainWindow::copySelectedLayers);
    connect(m_copyCanvasImageAction, &QAction::triggered, this, &MainWindow::copyCanvasAsImage);
    connect(m_cutAction, &QAction::triggered, this, &MainWindow::cutSelectedLayer);
    connect(m_pasteAction, &QAction::triggered, this, &MainWindow::pasteFromClipboard);
    connect(m_pasteIntoAction, &QAction::triggered, this, &MainWindow::pasteIntoSelection);
    connect(m_actions->imageSizeAction, &QAction::triggered,
            this, &MainWindow::openImageSizeDialog);
    connect(m_canvasSizeAction, &QAction::triggered, this, &MainWindow::openCanvasSizeDialog);
    connect(m_trimCanvasAction, &QAction::triggered, this, &MainWindow::trimCanvasToContent);
    connect(m_contentAwareScaleAction, &QAction::triggered, this, [this]() {
        if (!m_document || m_selectedId.isNull())
            return;
        Layer* layer = m_document->findLayer(m_selectedId);
        if (!layer || layer->type() != LayerType::Image)
            return;
        auto* img = static_cast<ImageLayer*>(layer);
        const QImage source = m_document->assets().decodedImage(img->assetId);
        if (source.isNull())
            return;
        bool ok = false;
        const int newW = QInputDialog::getInt(
            this,
            m_i18n ? m_i18n->t("common", "menu.image.contentAwareScale") : QStringLiteral("Content-Aware Scale"),
            m_i18n ? m_i18n->t("editor", "selection.marquee.widthPx") : QStringLiteral("Width (px):"),
            source.width(), 1, 100000, 1, &ok);
        if (!ok)
            return;
        const int newH = QInputDialog::getInt(
            this,
            m_i18n ? m_i18n->t("common", "menu.image.contentAwareScale") : QStringLiteral("Content-Aware Scale"),
            m_i18n ? m_i18n->t("editor", "selection.marquee.heightPx") : QStringLiteral("Height (px):"),
            source.height(), 1, 100000, 1, &ok);
        if (!ok || (newW == source.width() && newH == source.height()))
            return;
        const QImage scaled = ImageProcessing::contentAwareScale(source, newW, newH);
        if (scaled.isNull())
            return;
        const LayerId newAssetId = m_document->assets().addImage(scaled);
        if (newAssetId.isNull())
            return;
        if (m_history) {
            m_history->execute(std::make_unique<ModifyImageLayerCommand>(
                *m_document, m_selectedId,
                img->assetId, img->naturalWidth, img->naturalHeight, img->transform,
                newAssetId, scaled.width(), scaled.height(), img->transform,
                QStringLiteral("image.contentAwareScale")));
        } else {
            m_document->setImageLayerAsset(m_selectedId, newAssetId, scaled.width(), scaled.height());
        }
        if (m_canvas) m_canvas->update();
    });
    connect(m_rotateCanvasCwAction, &QAction::triggered, this, [this] { rotateCanvas(90.0); });
    connect(m_rotateCanvasCcwAction, &QAction::triggered, this, [this] { rotateCanvas(-90.0); });
    connect(m_rotateCanvas180Action, &QAction::triggered, this, [this] { rotateCanvas(180.0); });

    // --- Filtros com parâmetros: Smart Filter não destrutivo por omissão ---
    connect(m_blurGaussianAction, &QAction::triggered, this, [this] {
        openSmartFilterDialog(AdjustmentType::Blur);
    });
    connect(m_blurMotionAction, &QAction::triggered, this, [this] {
        openSmartFilterDialog(AdjustmentType::MotionBlur);
    });
    connect(m_noiseAddAction, &QAction::triggered, this, [this] {
        openSmartFilterDialog(AdjustmentType::Noise);
    });
    connect(m_distortTwirlAction, &QAction::triggered, this, [this] {
        openSmartFilterDialog(AdjustmentType::DistortTwirl);
    });
    connect(m_distortPinchAction, &QAction::triggered, this, [this] {
        openSmartFilterDialog(AdjustmentType::Pinch);
    });
    connect(m_distortRippleAction, &QAction::triggered, this, [this] {
        openSmartFilterDialog(AdjustmentType::Ripple);
    });
    connect(m_selectionOpsAction, &QAction::triggered, this, [this] {
        if (m_canvas) m_canvas->openSelectionActionsMenu();
    });

    auto modifySelection = [this](const std::function<QImage(const QImage&)>& op) {
        if (!m_document || m_document->pixelSelection().isNull())
            return;
        const QImage current = m_document->pixelSelection();
        const QImage modified = op(current);
        executeSetPixelSelection(*m_document, m_history.get(), modified,
                                 QStringLiteral("selection.modify"),
                                 m_document->pixelSelectionSpace());
    };
    auto askRadius = [this](const QString& title, double def) -> double {
        bool ok = false;
        const double v = QInputDialog::getDouble(
            this, title,
            m_i18n ? m_i18n->t("editor", "selection.modify.radius")
                   : QStringLiteral("Radius (px):"),
            def, 1.0, 200.0, 1, &ok);
        return ok ? v : -1.0;
    };
    if (m_modifyActions.size() >= 5) {
        connect(m_modifyActions[0], &QAction::triggered, this, [modifySelection, askRadius, this] {
            const double r = askRadius(
                m_i18n ? m_i18n->t("editor", "selection.modify.expand")
                       : QStringLiteral("Expand Selection"), 2.0);
            if (r > 0)
                modifySelection([r](const QImage& s) { return SelectionEngine::expand(s, float(r)); });
        });
        connect(m_modifyActions[1], &QAction::triggered, this, [modifySelection, askRadius, this] {
            const double r = askRadius(
                m_i18n ? m_i18n->t("editor", "selection.modify.contract")
                       : QStringLiteral("Contract Selection"), 2.0);
            if (r > 0)
                modifySelection([r](const QImage& s) { return SelectionEngine::contract(s, float(r)); });
        });
        connect(m_modifyActions[2], &QAction::triggered, this, [modifySelection, askRadius, this] {
            const double r = askRadius(
                m_i18n ? m_i18n->t("editor", "selection.modify.border")
                       : QStringLiteral("Border Selection"), 4.0);
            if (r > 0)
                modifySelection([r](const QImage& s) { return SelectionEngine::border(s, float(r)); });
        });
        connect(m_modifyActions[3], &QAction::triggered, this, [modifySelection, askRadius, this] {
            const double r = askRadius(
                m_i18n ? m_i18n->t("editor", "selection.modify.smooth")
                       : QStringLiteral("Smooth Selection"), 2.0);
            if (r > 0)
                modifySelection([r](const QImage& s) { return SelectionEngine::smooth(s, float(r)); });
        });
        connect(m_modifyActions[4], &QAction::triggered, this, [modifySelection, askRadius, this] {
            const double r = askRadius(
                m_i18n ? m_i18n->t("editor", "selection.modify.feather")
                       : QStringLiteral("Feather Selection"), 5.0);
            if (r > 0)
                modifySelection([r](const QImage& s) { return SelectionEngine::feather(s, float(r)); });
        });
    }

    connect(m_colorRangeAction, &QAction::triggered, this, [this] {
        if (!m_document || m_selectedId.isNull())
            return;
        Layer* layer = m_document->findLayer(m_selectedId);
        if (!layer || layer->type() != LayerType::Image)
            return;

        bool ok = false;
        const double fuzziness = QInputDialog::getDouble(
            this,
            m_i18n ? m_i18n->t("editor", "selection.colorRange.title")
                   : QStringLiteral("Color Range"),
            m_i18n ? m_i18n->t("editor", "selection.colorRange.fuzziness")
                   : QStringLiteral("Fuzziness:"),
            40.0, 0.0, 200.0, 1, &ok);
        if (!ok)
            return;

        const QColor target = m_toolOptionsBarWidget
                                  ? m_toolOptionsBarWidget->currentPaintColor()
                                  : QColor(230, 50, 50);
        const QImage bitmap = m_document->assets().decodedImage(
            static_cast<ImageLayer*>(layer)->assetId);
        if (bitmap.isNull())
            return;

        const QImage mask = SelectionEngine::colorRange(
            bitmap, bitmap.rect(), target, float(fuzziness));
        executeSetPixelSelection(*m_document, m_history.get(), mask,
                                 QStringLiteral("selection.colorRange"));
    });

    // --- Ferramentas da Barra ---
    connect(m_toolSelectAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::Select); });
    connect(m_toolCropAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::Crop); });
    connect(m_toolScissorsAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::Scissors); });
    connect(m_toolWandAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::MagicWand); });
    connect(m_toolCloneAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::CloneStamp); });
    connect(m_toolPaintAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::Paint); });
    connect(m_toolFloodAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::FloodFill); });
    connect(m_toolEyedropperAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::Eyedropper); });
    connect(m_toolPenAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::Vector); });
    connect(m_toolVectorNodesAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::VectorNodes); });
    connect(m_toolMarqueeAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::Marquee); });
    if (m_toolLassoAction)
        connect(m_toolLassoAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::Lasso); });
    if (m_toolQuickSelectAction)
        connect(m_toolQuickSelectAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::QuickSelection); });
    if (m_toolHandAction)
        connect(m_toolHandAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::Hand); });
    if (m_toolZoomAction)
        connect(m_toolZoomAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::Zoom); });
    if (m_toolHistoryBrushAction)
        connect(m_toolHistoryBrushAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::HistoryBrush); });
    if (m_toolLiquifyAction)
        connect(m_toolLiquifyAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::Liquify); });
    if (m_toolTypeMaskAction)
        connect(m_toolTypeMaskAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::TypeMask); });
    if (m_toolFrameAction)
        connect(m_toolFrameAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::Frame); });
    connect(m_canvas, &CanvasView::frameFillRequested, this, [this](const LayerId& frameId) {
        if (!m_document)
            return;
        Layer* layer = m_document->findLayer(frameId);
        if (!layer || layer->type() != LayerType::Frame)
            return;
        const QString path = QFileDialog::getOpenFileName(
            this, QString(), QString(),
            QStringLiteral("Images (*.png *.jpg *.jpeg *.webp *.bmp);;All Files (*)"));
        if (path.isEmpty())
            return;
        const QImage img(path);
        if (img.isNull())
            return;
        const LayerId newAsset = m_document->assets().addImage(img);
        if (newAsset.isNull())
            return;
        const LayerId oldAsset = static_cast<FrameLayer*>(layer)->imageAssetId;
        if (m_history) {
            m_history->execute(std::make_unique<LayerPropertyCommand<LayerId>>(
                *m_document, frameId, QStringLiteral("frame.setImage"),
                &Document::setLayerFrameAsset, oldAsset, newAsset));
        } else {
            m_document->setLayerFrameAsset(frameId, newAsset);
        }
        if (m_canvas) m_canvas->update();
    });
    connect(m_canvas, &CanvasView::typeMaskRequested, this, [this](const QPointF& docPos) {
        if (!m_document)
            return;
        bool ok = false;
        const QString text = QInputDialog::getText(
            this,
            m_i18n ? m_i18n->t("editor", "tools.typeMask") : QStringLiteral("Type Mask"),
            m_i18n ? m_i18n->t("editor", "tools.typeMask.prompt") : QStringLiteral("Text:"),
            QLineEdit::Normal, QString(), &ok);
        if (!ok || text.trimmed().isEmpty())
            return;
        const int size = QInputDialog::getInt(
            this,
            m_i18n ? m_i18n->t("editor", "tools.typeMask") : QStringLiteral("Type Mask"),
            m_i18n ? m_i18n->t("editor", "tools.typeMask.sizePrompt") : QStringLiteral("Font size (px):"),
            72, 6, 600, 1, &ok);
        if (!ok)
            return;
        QImage mask(m_document->width(), m_document->height(), QImage::Format_Alpha8);
        mask.fill(0);
        {
            QPainter painter(&mask);
            QFont font(QStringLiteral("Sans Serif"));
            font.setBold(true);
            font.setPixelSize(size);
            painter.setFont(font);
            painter.setPen(Qt::white);
            const QFontMetrics metrics(font);
            const int tw = metrics.horizontalAdvance(text);
            const int th = metrics.height();
            const int x = qBound(0, qRound(docPos.x()) - tw / 2, std::max(0, mask.width() - tw));
            const int y = qBound(metrics.ascent(), qRound(docPos.y()), mask.height());
            painter.drawText(x, y, text);
            Q_UNUSED(th);
        }
        executeSetPixelSelection(*m_document, m_history.get(), mask,
                                 QStringLiteral("selection.typeMask"),
                                 SelectionSpace::Document);
        if (m_canvas) m_canvas->update();
    });
    connect(m_toolGradientAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::Gradient); });
    connect(m_toolRetouchAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::Retouch); });
    connect(m_toolHealingAction, &QAction::triggered, this, [this] { if (m_canvas) m_canvas->setTool(CanvasTool::Healing); });

    // --- IA & Filtros ---
    connect(m_removeBgAiAction, &QAction::triggered, this, [this] {
        if (m_canvas && m_document && !m_selectedId.isNull())
            m_canvas->openAiBackgroundRemoval(m_selectedId);
    });
    connect(m_removeBgAiQuickAction, &QAction::triggered, this, [this] {
        if (m_canvas && m_document && !m_selectedId.isNull())
            m_canvas->removeBackgroundAiQuick(m_selectedId);
    });

    if (m_actions->simpleWorkspaceAction) {
        connect(m_actions->simpleWorkspaceAction, &QAction::triggered,
                this, &MainWindow::applySimpleWorkspace);
    }
    if (m_actions->accessibilityCheckAction) {
        connect(m_actions->accessibilityCheckAction, &QAction::triggered,
                this, &MainWindow::checkAccessibility);
    }

    // Modo avançado: alterna a exposição das ferramentas profissionais.
    connect(m_toggleAdvancedModeAction, &QAction::triggered, this, [this](bool on) {
        if (m_settings)
            m_settings->setAdvancedModeEnabled(on);
        m_advancedMode = on;
        applyAdvancedMode();
    });

    connect(m_layerCompsAction, &QAction::triggered, this, &MainWindow::openLayerComps);
    connect(m_webSlicesAction, &QAction::triggered, this, &MainWindow::openWebSlices);
    if (m_actions->dataMergeAction) {
        connect(m_actions->dataMergeAction, &QAction::triggered, this, [this] {
            DataMergeDialog dialog(this, m_i18n);
            dialog.exec();
        });
    }

    if (m_actions->documentCheckpointAction) {
        connect(m_actions->documentCheckpointAction, &QAction::triggered,
                this, &MainWindow::createDocumentCheckpoint);
    }
    if (m_actions->restoreCheckpointAction) {
        connect(m_actions->restoreCheckpointAction, &QAction::triggered,
                this, &MainWindow::restoreDocumentCheckpoint);
    }

    // Ajustes (Image ▸ Adjustments): um tipo por ação, na mesma ordem do
    // dialogo.
    static const cc::AdjustmentType kAdjustmentTypes[] = {
        cc::AdjustmentType::BrightnessContrast,
        cc::AdjustmentType::HueSaturation,
        cc::AdjustmentType::ShadowsHighlights,
        cc::AdjustmentType::Vignette,
        cc::AdjustmentType::Invert,
        cc::AdjustmentType::Posterize,
        cc::AdjustmentType::Threshold,
        cc::AdjustmentType::Levels,
        cc::AdjustmentType::Curves,
        cc::AdjustmentType::ChannelMixer,
        cc::AdjustmentType::GradientMap,
    };
    for (int i = 0; i < m_adjustmentActions.size() && i < 11; ++i) {
        connect(m_adjustmentActions[i], &QAction::triggered, this, [this, i]() {
            openAdjustments(kAdjustmentTypes[i]);
        });
    }
    connect(m_refineEdgeAction, &QAction::triggered, this, &MainWindow::openRefineEdge);
    connect(m_selectSubjectAction, &QAction::triggered, this, [this] {
        if (m_canvas && m_document && !m_selectedId.isNull())
            m_canvas->selectSubjectWithAi(m_selectedId);
    });
    connect(m_mockupAction, &QAction::triggered, this, [this] {
        if (m_imageInspector) m_imageInspector->openMockupDialog();
    });


    for (int i = 0; i < m_filterActions.size(); ++i) {
        connect(m_filterActions[i], &QAction::triggered, this, [this, i] {
            if (m_imageInspector) {
                m_imageInspector->applyPreset(i);
                if (m_imageDock && m_imageDock->isVisible())
                    m_imageDock->raise();
            }
        });
    }

    // --- Janela, Ajuda & Preferências ---
    connect(m_settingsAction, &QAction::triggered, this, &MainWindow::openSettings);
    connect(m_startScreenAction, &QAction::triggered, this, [this] {
        if (confirmDiscardUnsavedChanges())
            showStartScreen();
    });
    connect(m_aboutAction, &QAction::triggered, this, [this] {
        if (!m_i18n) return;
        QMessageBox::about(
            this,
            m_i18n->t("common", "menu.help.about"),
            QStringLiteral("<h3>CreatorCanvas %1</h3><p>%2</p>")
                .arg(QApplication::applicationVersion(),
                     m_i18n->t("common", "app.aboutBody").toHtmlEscaped()));
    });
    connect(m_aboutQtAction, &QAction::triggered, this, [this] {
        QMessageBox::aboutQt(this);
    });
}

void MainWindow::buildToolBars()
{
    // Barra de Ferramentas Principal (Lateral Esquerda, estilo profissional com ícones)
    m_toolsBar = new QToolBar(QStringLiteral("Tools"), this);
    m_toolsBar->setObjectName(QStringLiteral("ToolsToolBar"));
    m_toolsBar->setMovable(false);
    m_toolsBar->setFloatable(false);
    m_toolsBar->setOrientation(Qt::Vertical);
    m_toolsBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_toolsBar->setIconSize(QSize(22, 22));
    addToolBar(Qt::LeftToolBarArea, m_toolsBar);

    m_toolSelectAction->setIcon(ThemeIcons::toolSelect());
    m_toolMarqueeAction->setIcon(ThemeIcons::toolMarquee());
    m_toolLassoAction->setIcon(ThemeIcons::toolLasso());
    m_toolCropAction->setIcon(ThemeIcons::toolCrop());
    m_toolScissorsAction->setIcon(ThemeIcons::toolScissors());
    m_toolWandAction->setIcon(ThemeIcons::toolWand());
    m_toolCloneAction->setIcon(ThemeIcons::toolClone());
    m_toolRetouchAction->setIcon(ThemeIcons::toolRetouch());
    m_toolHealingAction->setIcon(ThemeIcons::toolHealing());
    m_toolPaintAction->setIcon(ThemeIcons::toolPaint());
    m_toolGradientAction->setIcon(ThemeIcons::toolGradient());
    m_toolFloodAction->setIcon(ThemeIcons::toolFlood());
    m_toolEyedropperAction->setIcon(ThemeIcons::toolEyedropper());
    m_toolPenAction->setIcon(ThemeIcons::toolPen());
    m_toolVectorNodesAction->setIcon(ThemeIcons::toolVectorNodes());
    m_addTextAction->setIcon(ThemeIcons::toolText());
    m_addRectAction->setIcon(ThemeIcons::toolShape());

    // Agrupadas em 9 slots consolidados estilo Photoshop / Illustrator com suporte
    // a menu flyout via clique longo ou botão direito e triângulo indicador no canto.
    auto populateTools = [this](QToolBar* bar, bool registerShortcuts) {
        auto addSlot = [this, bar](const QList<QAction*>& actions) {
            auto* btn = new ToolSlotButton(actions, bar);
            btn->setI18n(m_i18n);
            btn->setIconSize(bar->iconSize());
            bar->addWidget(btn);
            return btn;
        };

        // Slot 1: Mover & Seleção de Camadas (V)
        addSlot({m_toolSelectAction});

        // Slot 2: Seleção de Pixels (M, Q, X, W) — o Laço estava ausente do
        // rail (só por menu/atalho) e o botão desincronizava ao ativá-lo.
        auto* slot2 = addSlot({m_toolMarqueeAction, m_toolLassoAction,
                               m_toolScissorsAction, m_toolWandAction,
                               m_toolQuickSelectAction, m_toolTypeMaskAction});

        // Slot 3: Corte / Crop (C)
        addSlot({m_toolCropAction});

        bar->addSeparator();

        // Slot 4: Pintura & Preenchimento (B, G, Shift+G)
        auto* slot4 = addSlot({m_toolPaintAction, m_toolGradientAction, m_toolFloodAction});

        // Slot 5: Retoque & Restauração (J, S, U)
        auto* slot5 = addSlot({m_toolHealingAction, m_toolCloneAction, m_toolRetouchAction,
                               m_toolHistoryBrushAction, m_toolLiquifyAction});

        bar->addSeparator();

        // Slot 6: Vetores & Curvas Bézier (P, A)
        auto* slot6 = addSlot({m_toolPenAction, m_toolVectorNodesAction});

        // Slot 7: Texto & Tipografia (Ctrl+T)
        addSlot({m_addTextAction});

        // Slot 8: Formas Geométricas (R, O, L)
        QList<QAction*> shapeActions{m_addRectAction, m_addRoundedRectAction, m_addEllipseAction,
                                     m_addLineAction, m_addArrowRightAction, m_addArrowCurvedAction,
                                     m_addStarAction, m_addBadgeAction, m_addSpeechBubbleAction, m_addHeartAction};
        for (QAction* act : m_addNewShapeActions) {
            if (act)
                shapeActions.append(act);
        }
        addSlot(shapeActions);

        bar->addSeparator();

        // Slot 9: Conta-gotas & Amostrador (I)
        addSlot({m_toolEyedropperAction});

        bar->addSeparator();

        // Slot 10: Navegação da vista (H, Z)
        addSlot({m_toolHandAction, m_toolZoomAction});

        // Atalhos de ciclo de ferramentas (Photoshop style: Shift+M, Shift+B, Shift+J, Shift+P)
        if (registerShortcuts) {
            new QShortcut(QKeySequence(QStringLiteral("Shift+M")), this, [slot2] { slot2->cycleNextAction(); });
            new QShortcut(QKeySequence(QStringLiteral("Shift+B")), this, [slot4] { slot4->cycleNextAction(); });
            new QShortcut(QKeySequence(QStringLiteral("Shift+J")), this, [slot5] { slot5->cycleNextAction(); });
            new QShortcut(QKeySequence(QStringLiteral("Shift+P")), this, [slot6] { slot6->cycleNextAction(); });
        }
    };

    populateTools(m_toolsBar, true);

    // Barra Superior de Ações Rápidas (Novo, Abrir, Salvar, Exportar, Desfazer, Zoom, Grade)
    m_quickToolBar = new QToolBar(QStringLiteral("QuickAccess"), this);
    m_quickToolBar->setObjectName(QStringLiteral("QuickAccessToolBar"));
    m_quickToolBar->setMovable(false);
    m_quickToolBar->setFloatable(false);
    m_quickToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_quickToolBar->setIconSize(QSize(20, 20));
    addToolBar(Qt::TopToolBarArea, m_quickToolBar);

    // Grupos separados: documento | histórico | vista. Sem separadores a
    // barra lê-se como uma sopa de ícones.
    m_quickToolBar->addAction(m_newAction);
    m_quickToolBar->addAction(m_openAction);
    m_quickToolBar->addAction(m_saveAction);
    m_quickToolBar->addAction(m_exportAction);
    m_quickToolBar->addSeparator();
    m_quickToolBar->addAction(m_undoAction);
    m_quickToolBar->addAction(m_redoAction);
    m_quickToolBar->addSeparator();
    m_quickToolBar->addAction(m_zoomOutAction);
    m_quickToolBar->addAction(m_zoomInAction);
    m_quickToolBar->addAction(m_zoomFitAction);
    m_quickToolBar->addSeparator();
    m_quickToolBar->addAction(m_toggleGridAction);
    m_quickToolBar->addAction(m_toggleSnapAction);

    // Barra Superior de Opções de Ferramentas (Tool Options Bar)
    // Barra compacta (horizontal) para janelas estreitas: os MESMOS 9 slots,
    // então o estado "checked" fica sincronizado automaticamente.
    m_toolsBarCompact = new QToolBar(QStringLiteral("ToolsCompact"), this);
    m_toolsBarCompact->setObjectName(QStringLiteral("ToolsCompactToolBar"));
    m_toolsBarCompact->setMovable(false);
    m_toolsBarCompact->setFloatable(false);
    m_toolsBarCompact->setOrientation(Qt::Horizontal);
    m_toolsBarCompact->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_toolsBarCompact->setIconSize(QSize(20, 20));
    populateTools(m_toolsBarCompact, false);
    // Linha própria: em 800–1024 px, juntá-la aos atalhos rápidos fazia os
    // últimos botões desaparecerem sem qualquer indicação de overflow.
    addToolBarBreak(Qt::TopToolBarArea);
    addToolBar(Qt::TopToolBarArea, m_toolsBarCompact);
    m_toolsBarCompact->hide();

    m_toolOptionsBar = new QToolBar(QStringLiteral("ToolOptions"), this);
    m_toolOptionsBar->setObjectName(QStringLiteral("ToolOptionsBar"));
    m_toolOptionsBar->setMovable(false);
    m_toolOptionsBar->setFloatable(false);
    // Linha própria para as opções: sem esta quebra, em janelas estreitas a
    // barra de opções era anexada ao fim da barra compacta e o conteúdo
    // (slider/valor) ficava cortado na borda direita.
    addToolBarBreak(Qt::TopToolBarArea);
    addToolBar(Qt::TopToolBarArea, m_toolOptionsBar);
    m_toolOptionsBarWidget = new ToolOptionsBar(this);
    m_toolOptionsBarWidget->setCanvas(m_canvas);
    m_toolOptionsBarWidget->setI18n(m_i18n);
    m_toolOptionsBarWidget->setSettings(m_settings);
    // Sub-modos como ações (menu/paleta): aplicar + sincronizar o combo.
    // Ordem das ações difere do enum (Scatter=6 vem depois de Eraser=4).
    static const int kBrushEnumForAction[] = {0, 1, 2, 3, 4, 6, 5, 8, 9, 10};
    for (int i = 0; i < m_actions->paintBrushActions.size(); ++i) {
        const int brushEnum = kBrushEnumForAction[qMin(i, 9)];
        connect(m_actions->paintBrushActions.at(i), &QAction::triggered, this,
                [this, brushEnum]() {
                    if (m_canvas) m_canvas->setPaintBrush(brushEnum);
                    if (m_toolOptionsBarWidget) m_toolOptionsBarWidget->syncPaintBrushType(brushEnum);
                });
    }
    for (int i = 0; i < m_actions->retouchModeActions.size(); ++i) {
        connect(m_actions->retouchModeActions.at(i), &QAction::triggered, this,
                [this, i]() {
                    if (m_canvas) m_canvas->setRetouchMode(i);
                    if (m_toolOptionsBarWidget) m_toolOptionsBarWidget->syncRetouchMode(i);
                });
    }
    connect(m_toolOptionsBarWidget, &ToolOptionsBar::paintBrushTypeChosen, this,
            [this](int brushEnum) {
                static const int kActionForBrushEnum[] = {0, 1, 2, 3, 4, 6, 5, 7, 8, 9};
                if (brushEnum >= 0 && brushEnum < 10) {
                    const int idx = kActionForBrushEnum[brushEnum];
                    if (idx >= 0 && idx < m_actions->paintBrushActions.size())
                        m_actions->paintBrushActions.at(idx)->setChecked(true);
                }
            });
    connect(m_toolOptionsBarWidget, &ToolOptionsBar::retouchModeChosen, this,
            [this](int idx) {
                if (idx >= 0 && idx < m_actions->retouchModeActions.size())
                    m_actions->retouchModeActions.at(idx)->setChecked(true);
            });
    // Ferramenta de contexto inteligente: sugestões da página Select →
    // ações que já existem (sem duplicar lógica nova).
    connect(m_toolOptionsBarWidget, &ToolOptionsBar::contextActionRequested,
            this, [this](const QString& id) {
        if (id == QLatin1String("importImage")) {
            if (m_actions && m_actions->importAction) m_actions->importAction->trigger();
        } else if (id == QLatin1String("addText")) {
            if (m_actions && m_actions->addTextAction) m_actions->addTextAction->trigger();
        } else if (id == QLatin1String("invertSelection")) {
            if (m_invertSelectionAction) m_invertSelectionAction->trigger();
        } else if (id == QLatin1String("deselect")) {
            if (m_deselectAction) m_deselectAction->trigger();
        } else if (id == QLatin1String("selectSubject")) {
            if (m_canvas && m_document && !m_selectedId.isNull())
                m_canvas->selectSubjectWithAi(m_selectedId);
        } else if (id == QLatin1String("adjustments")) {
            if (m_imageDock) m_imageDock->raise();
        } else if (id == QLatin1String("editText")) {
            if (m_canvas && !m_selectedId.isNull()) m_canvas->beginTextEdit(m_selectedId);
        } else if (id == QLatin1String("copySelection")) {
            if (m_document && !m_selectedId.isNull())
                SelectionOperations::extractToLayer(*m_document, m_history.get(),
                                                    m_selectedId, /*cut=*/false);
        } else if (id == QLatin1String("quickRemoveBg")) {
            if (m_actions && m_actions->removeBgAiQuickAction) m_actions->removeBgAiQuickAction->trigger();
        } else if (id == QLatin1String("groupLayers")) {
            if (m_groupAction) m_groupAction->trigger();
        } else if (id == QLatin1String("mergeSelected")) {
            if (m_mergeSelectedAction) m_mergeSelectedAction->trigger();
        } else if (id == QLatin1String("textBehindSubject")) {
            if (m_textBehindSubjectAction) m_textBehindSubjectAction->trigger();
        } else if (id == QLatin1String("unlockLayer")) {
            if (m_lockLayerAction) m_lockLayerAction->trigger();
        } else if (id == QLatin1String("maskFromSelection")) {
            if (m_document && !m_selectedId.isNull())
                SelectionOperations::createMaskFromSelection(*m_document, m_history.get(),
                                                             m_selectedId, /*keepInside=*/true);
        }
        if (m_canvas) m_canvas->update();
    });
    m_toolOptionsBar->addWidget(m_toolOptionsBarWidget);
    // Transformação numérica (X/Y/W/H/rotação) da camada selecionada, em
    // linha PRÓPRIA: a partilhar a linha com a barra de opções (que agora
    // inclui a linha de contexto), ficava escondida no overflow da toolbar
    // em janelas estreitas.
    m_transformToolBar = new QToolBar(QStringLiteral("NumericTransform"), this);
    m_transformToolBar->setObjectName(QStringLiteral("NumericTransformToolBar"));
    m_transformToolBar->setMovable(false);
    m_transformToolBar->setFloatable(false);
    addToolBarBreak(Qt::TopToolBarArea);
    addToolBar(Qt::TopToolBarArea, m_transformToolBar);
    m_transformBarAction = m_transformToolBar->addWidget(m_transformBar);
    m_transformBarAction->setObjectName(QStringLiteral("NumericTransformAction"));

    m_quickToolBar->hide();
    m_toolsBar->hide();
    m_toolOptionsBar->hide();
    m_transformToolBar->hide();
}

void MainWindow::buildMenus()
{
    m_menuBuilder = new MenuBuilder(menuBar(), m_actions, this);
    m_menuBuilder->buildMenus(m_i18n);

    m_fileMenu = m_menuBuilder->fileMenu;
    m_openRecentMenu = m_menuBuilder->openRecentMenu;
    m_editMenu = m_menuBuilder->editMenu;
    m_imageMenu = m_menuBuilder->imageMenu;
    m_filterMenu = m_menuBuilder->filterMenu;
    m_artisticMenu = m_menuBuilder->artisticMenu;
    m_toneMenu = m_menuBuilder->toneMenu;
    m_selectMenu = m_menuBuilder->selectMenu;
    m_modifyMenu = m_menuBuilder->modifyMenu;
    m_loadSelectionMenu = m_menuBuilder->loadSelectionMenu;
    if (m_loadSelectionMenu) {
        // Rebuild saved-selection list on open (menu exists only after
        // buildMenus; connecting in connectActionSignals would see nullptr).
        connect(m_loadSelectionMenu, &QMenu::aboutToShow,
                this, &MainWindow::rebuildLoadSelectionMenu, Qt::UniqueConnection);
    }
    m_rotateCanvasMenu = m_menuBuilder->rotateCanvasMenu;
    m_layerMenu = m_menuBuilder->layerMenu;
    m_addShapeMenu = m_menuBuilder->addShapeMenu;
    m_alignMenu = m_menuBuilder->alignMenu;
    m_viewMenu = m_menuBuilder->viewMenu;
    m_safeZoneMenu = m_menuBuilder->safeZoneMenu;
    m_panelsMenu = m_menuBuilder->panelsMenu;
    m_guidesMenu = m_menuBuilder->guidesMenu;
    m_toolsMenu = m_menuBuilder->toolsMenu;
    m_selectionToolsMenu = m_menuBuilder->selectionToolsMenu;
    m_retouchToolsMenu = m_menuBuilder->retouchToolsMenu;
    m_createToolsMenu = m_menuBuilder->createToolsMenu;
    m_windowMenu = m_menuBuilder->windowMenu;
    m_settingsMenu = m_menuBuilder->settingsMenu;
    m_helpMenu = m_menuBuilder->helpMenu;

    if (m_openRecentMenu) {
        connect(m_openRecentMenu, &QMenu::aboutToShow, this, [this] { refreshRecentMenu(); });
    }

    warnDuplicateShortcuts(this);
}

void MainWindow::createDemoDocumentForSnapshot()
{
    createDefaultDocument();
    enterEditor();
}

void MainWindow::selectToolByName(const QString& name)
{
    if (m_actions)
        m_actions->selectToolByName(name);
}

void MainWindow::selectLayer(const cc::LayerId& id)
{
    if (id.isNull())
        return;
    m_selectedId = id;
    if (m_canvas)
        m_canvas->setSelectedLayer(id);
    if (m_layersPanel)
        m_layersPanel->setSelectedLayer(id);
    // Chamadas programáticas podem repetir o ID já selecionado; nesse caso o
    // canvas não emite selectionChanged, mas o contexto ainda precisa sync.
    updateTransformBarVisibility();
    updateResponsiveLayout();
}

void MainWindow::applyToolOptionsCompact(bool compact)
{
    if (m_toolOptionsBarWidget)
        m_toolOptionsBarWidget->applyCompact(compact);
}

void MainWindow::recordHistorySnapshot()
{
    if (!m_document || m_selectedId.isNull() || !m_canvas)
        return;
    const Layer* sel = m_document->findLayer(m_selectedId);
    if (!sel || sel->type() != LayerType::Image)
        return;
    const LayerId assetId = static_cast<const ImageLayer*>(sel)->assetId;
    if (assetId.isNull() || (!m_historySnapshots.isEmpty() && m_historySnapshots.back() == assetId))
        return;
    m_historySnapshots.append(assetId);
    while (m_historySnapshots.size() > 24)
        m_historySnapshots.removeFirst();
    m_canvas->setHistorySnapshots(m_historySnapshots);
    if (m_toolOptionsBarWidget)
        m_toolOptionsBarWidget->syncHistorySnapshots(m_historySnapshots.size());
}

void MainWindow::refreshContextualActions()
{
    recordHistorySnapshot();
    if (!m_toolOptionsBarWidget)
        return;
    ToolOptionsBar::ContextState state;
    state.hasDocument = m_document != nullptr;
    state.hasLayers = state.hasDocument && m_document->rootGroup()
        && !m_document->rootGroup()->children.empty();
    if (state.hasDocument && !m_selectedId.isNull()) {
        if (const Layer* sel = m_document->findLayer(m_selectedId)) {
            switch (sel->type()) {
            case LayerType::Image: state.layerKind = 1; break;
            case LayerType::Text: state.layerKind = 2; break;
            case LayerType::Shape: state.layerKind = 3; break;
            default: state.layerKind = 4; break;
            }
        }
    }
    if (state.hasDocument && m_document->rootGroup()) {
        for (const auto& child : m_document->rootGroup()->children) {
            if (child && child->type() == LayerType::Background) {
                state.hasBackground = true;
                break;
            }
        }
    }
    state.hasPixelSelection = state.hasDocument
        && !m_document->pixelSelection().isNull();
    if (state.hasDocument && m_canvas) {
        const QList<LayerId> multi = m_canvas->selectedLayers();
        state.hasMultipleLayers = multi.size() >= 2;
        // Texto atrás do sujeito: exatamente 1 texto + 1 imagem no mesmo pai
        // (mesma condição que habilita a ação de menu).
        if (multi.size() == 2) {
            GroupLayer* parent = m_document->parentOf(multi.first());
            if (parent && parent == m_document->parentOf(multi.last())) {
                int texts = 0, images = 0;
                for (const LayerId& id : multi) {
                    const Layer* l = m_document->findLayer(id);
                    if (!l) continue;
                    texts += l->type() == LayerType::Text;
                    images += l->type() == LayerType::Image;
                }
                state.textBehindReady = texts == 1 && images == 1;
            }
        }
    }
    if (state.hasDocument && !m_selectedId.isNull()) {
        if (const Layer* sel = m_document->findLayer(m_selectedId))
            state.layerLocked = sel->locked || sel->locks.all;
    }
    m_toolOptionsBarWidget->refreshContextActions(state);
}

void MainWindow::updateSelectionMenuEnabled()
{
    refreshContextualActions();
    // Menu Selecionar: Modify/Color Range só fazem sentido com uma seleção
    // ativa (antes ficavam habilitados e eram no-op silencioso — confuso).
    const bool hasSelection = m_document && !m_document->pixelSelection().isNull();
    const bool hasImageLayer = m_selectedId.isNull() ? false : [&] {
        Layer* l = m_document ? m_document->findLayer(m_selectedId) : nullptr;
        return l && l->type() == LayerType::Image;
    }();
    for (QAction* act : m_modifyActions) {
        if (act)
            act->setEnabled(hasSelection);
    }
    if (m_deselectAction)
        m_deselectAction->setEnabled(hasSelection);
    if (m_invertSelectionAction)
        m_invertSelectionAction->setEnabled(hasSelection);
    if (m_selectionOpsAction)
        m_selectionOpsAction->setEnabled(hasSelection);
    if (m_colorRangeAction)
        m_colorRangeAction->setEnabled(hasImageLayer);
    const bool hasPrevious = m_document && !m_document->previousPixelSelection().isNull();
    if (m_reselectAction)
        m_reselectAction->setEnabled(hasPrevious);
    if (m_actions && m_actions->transformSelectionAction)
        m_actions->transformSelectionAction->setEnabled(hasSelection);
    if (m_actions && m_actions->rotateSelectionCWAction)
        m_actions->rotateSelectionCWAction->setEnabled(hasSelection);
    if (m_actions && m_actions->rotateSelectionCCWAction)
        m_actions->rotateSelectionCCWAction->setEnabled(hasSelection);
    if (m_saveSelectionAction)
        m_saveSelectionAction->setEnabled(hasSelection);
    if (m_loadSelectionMenu)
        m_loadSelectionMenu->setEnabled(!m_document
                                        || !m_document->savedSelections().empty());
    // Fill/Clear precisam de uma camada de imagem ativa (a seleção é
    // opcional — sem ela, a operação cobre a camada toda, como no PS).
    if (m_fillSelectionAction)
        m_fillSelectionAction->setEnabled(hasImageLayer);
    if (m_actions && m_actions->contentAwareFillAction)
        m_actions->contentAwareFillAction->setEnabled(hasSelection && hasImageLayer);
    if (m_clearSelectionAction)
        m_clearSelectionAction->setEnabled(hasImageLayer);
    // Stroke só faz sentido com seleção ativa.
    if (m_strokeSelectionAction)
        m_strokeSelectionAction->setEnabled(hasSelection && hasImageLayer);
    // Clipboard: copiar/recortar precisam de camada selecionada; colar
    // fica ativo sempre que há documento (valida o conteúdo ao executar).
    const bool hasLayer = m_document && !m_selectedId.isNull()
                          && m_document->findLayer(m_selectedId) != nullptr;
    if (m_copyAction)
        m_copyAction->setEnabled(hasLayer);
    if (m_zoomToSelectionAction)
        m_zoomToSelectionAction->setEnabled(m_document
            && (!m_selectedId.isNull() || !m_document->pixelSelection().isNull()));
    if (m_copyCanvasImageAction)
        m_copyCanvasImageAction->setEnabled(m_document != nullptr);
    if (m_cutAction)
        m_cutAction->setEnabled(hasLayer);
    if (m_pasteAction)
        m_pasteAction->setEnabled(m_document != nullptr);
    if (m_pasteIntoAction)
        m_pasteIntoAction->setEnabled(m_document != nullptr && hasSelection);
}


void MainWindow::buildStatusBar()
{
    m_zoomButton = new QToolButton(this);
    m_zoomButton->setObjectName(QStringLiteral("ZoomMenuButton"));
    m_zoomButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_zoomButton->setPopupMode(QToolButton::InstantPopup);
    m_zoomButton->setCursor(Qt::PointingHandCursor);
    auto* zoomMenu = new QMenu(m_zoomButton);
    if (m_zoomFitAction)
        zoomMenu->addAction(m_zoomFitAction);
    zoomMenu->addSeparator();
    for (const int percent : {25, 50, 100, 200, 400}) {
        QAction* action = zoomMenu->addAction(QStringLiteral("%1%").arg(percent));
        connect(action, &QAction::triggered, this, [this, percent] {
            if (m_canvas)
                m_canvas->zoomTo(static_cast<double>(percent) / 100.0);
        });
    }
    m_zoomButton->setMenu(zoomMenu);
    m_positionLabel = new QLabel(this);
    m_positionLabel->setObjectName(QStringLiteral("StatusChip"));
    m_languageLabel = new QLabel(this);
    m_languageLabel->setObjectName(QStringLiteral("StatusChip"));
    m_versionLabel = new QLabel(this);
    m_versionLabel->setObjectName(QStringLiteral("StatusChip"));
    // Estado de gravação visível: um asterisco no título é fácil de perder.
    m_savedStateLabel = new QLabel(this);
    m_savedStateLabel->setObjectName(QStringLiteral("StatusChip"));
    // Ordem semantica: estado do documento · posicao do cursor · escala ||
    // sistema (idioma, versao). O espaçador separa os dois grupos.
    m_docInfoLabel = new QLabel(this);
    m_docInfoLabel->setObjectName(QStringLiteral("StatusChip"));
    m_docInfoLabel->setVisible(false);
    statusBar()->addPermanentWidget(m_savedStateLabel);
    statusBar()->addPermanentWidget(m_docInfoLabel);
    statusBar()->addPermanentWidget(m_positionLabel);
    statusBar()->addPermanentWidget(m_zoomButton);
    auto* statusGap = new QLabel(this);
    statusGap->setObjectName(QStringLiteral("StatusGap"));
    statusBar()->addPermanentWidget(statusGap);

    // Mensagens persistentes (erros que exigem decisão) têm botão ✕ próprio;
    // a label interna de mensagens é elidida com tooltip do texto completo
    // em vez de cortar a meio da palavra (critique F8/F9).
    m_statusClearBtn = new QToolButton(this);
    m_statusClearBtn->setObjectName(QStringLiteral("StatusClearButton"));
    m_statusClearBtn->setIcon(ThemeIcons::actionCancel());
    m_statusClearBtn->setIconSize(QSize(12, 12));
    m_statusClearBtn->setAutoRaise(true);
    m_statusClearBtn->setVisible(false);
    statusBar()->addPermanentWidget(m_statusClearBtn);
    connect(m_statusClearBtn, &QToolButton::clicked, this, [this] {
        m_persistentStatusText.clear();
        statusBar()->clearMessage();
        m_statusClearBtn->hide();
    });
    connect(statusBar(), &QStatusBar::messageChanged, this, [this](const QString& msg) {
        m_statusFullText = msg;
        captureStatusMsgLabel(); // a label interna só nasce no 1.º showMessage
        elideStatusMessage();
        if (msg != m_persistentStatusText && m_statusClearBtn)
            m_statusClearBtn->hide();
    });

    // Tosta: chip de confirmação proprio, criado desde o início (e não na
    // primeira mensagem) para estar sempre disponível.
    m_toastLabel = new QLabel(this);
    m_toastLabel->setObjectName(QStringLiteral("ToastLabel"));
    m_toastLabel->clear();
    m_toastTimer.setSingleShot(true);
    connect(&m_toastTimer, &QTimer::timeout, this, [this] {
        if (m_toastUndo) {
            m_toastUndo->deleteLater();
            m_toastUndo = nullptr;
        }
        if (m_toastLabel)
            m_toastLabel->clear();
    });
    statusBar()->insertPermanentWidget(0, m_toastLabel);

    // Progresso de exportação no espaço de estado já existente: indeterminado
    // porque QImageWriter não expõe bytes codificados. O texto identifica a
    // fase real; durante a codificação raster o worker mantém a animação viva.
    m_exportProgressLabel = new QLabel(this);
    m_exportProgressLabel->setObjectName(QStringLiteral("ExportProgressLabel"));
    m_exportProgressLabel->hide();
    statusBar()->insertPermanentWidget(0, m_exportProgressLabel);

    m_exportProgressBar = new QProgressBar(this);
    m_exportProgressBar->setObjectName(QStringLiteral("ExportProgressBar"));
    m_exportProgressBar->setRange(0, 0);
    m_exportProgressBar->setTextVisible(false);
    m_exportProgressBar->setFixedSize(140, 16);
    m_exportProgressBar->setToolTip(i18nText("export.progressBusy", "Export in progress"));
    m_exportProgressBar->hide();
    statusBar()->insertPermanentWidget(0, m_exportProgressBar);

    statusBar()->addPermanentWidget(m_languageLabel);
    statusBar()->addPermanentWidget(m_versionLabel);
}

void MainWindow::showStartScreen()
{
    m_centralStack->setCurrentWidget(m_startScreen);
    if (m_layersDock) m_layersDock->hide();
    if (m_textDock) m_textDock->hide();
    if (m_shapeDock) m_shapeDock->hide();
    if (m_imageDock) m_imageDock->hide();
    if (m_frameDock) m_frameDock->hide();
    if (m_historyDock) m_historyDock->hide();
    if (m_navigatorDock) m_navigatorDock->hide();
    if (m_swatchesDock) m_swatchesDock->hide();
    if (m_onboardingDock) m_onboardingDock->hide();
    if (m_quickToolBar) m_quickToolBar->hide();
    if (m_toolsBar) m_toolsBar->hide();
    if (m_toolsBarCompact) m_toolsBarCompact->hide();
    if (m_toolOptionsBar) m_toolOptionsBar->hide();
    if (m_transformToolBar) m_transformToolBar->hide();
    if (m_startScreen) m_startScreen->refreshRecents();
}

void MainWindow::enterEditor()
{
    // A stack primeiro: isEditorVisible() e o painel de primeiros passos
    // dependem do canvas ser o widget actual.
    m_centralStack->setCurrentWidget(m_canvas);
    showBeginnerTipsBar();
    updateCanvasEmptyHint();
    updateOnboarding();
    if (m_idleCoach) {
        m_idleCoach->setDocument(m_document);
        m_idleCoach->poke();
    }
    if (m_layersDock) m_layersDock->show();
    if (m_textDock) m_textDock->show();
    if (m_shapeDock) m_shapeDock->show();
    if (m_imageDock) m_imageDock->show();
    // Sem seleção de texto, o inspetor por omissão é o de Imagem (F7).
    // raise() síncrono não pega antes da janela mostrar: adia para o fim
    // da fila de eventos, reavaliando a seleção atual.
    QMetaObject::invokeMethod(this, [this] {
        const Layer* sel = (m_document && !m_selectedId.isNull())
                               ? m_document->findLayer(m_selectedId) : nullptr;
        if ((!sel || sel->type() != LayerType::Text) && m_imageDock)
            m_imageDock->raise();
    }, Qt::QueuedConnection);
    if (m_frameDock) m_frameDock->show();
    if (m_historyDock) m_historyDock->show();
    if (m_toggleHistoryAction) m_toggleHistoryAction->setChecked(true);
    refreshContextualActions();
    updateResponsiveLayout();
    updateWindowTitle();
}

void MainWindow::startFromPreset(const NewDocumentSpec& spec)
{
    if (!confirmDiscardUnsavedChanges())
        return;

    auto doc = createDocument(spec);
    if (!doc) {
        showToast(i18nText("document.canvasTooLarge",
                           "Canvas exceeds the 256 MP safety limit."), 4000);
        return;
    }
    attachDocument(std::move(doc));
    enterEditor();
    updateWindowTitle();
}

void MainWindow::openFromPath(const QString& path)
{
    if (!confirmDiscardUnsavedChanges())
        return;

    QString error;
    auto loaded = loadDocument(path, &error);
    if (!loaded) {
        if (m_i18n)
            QMessageBox::warning(this,
                                 m_i18n->t("common", "dialog.openError.title"),
                                 error);
        return;
    }

    if (m_autosave) {
        m_autosave->discardRecovery();
    }
    attachDocument(std::move(loaded), path);
    if (m_recentFiles)
        m_recentFiles->push(path);
    enterEditor();
    updateWindowTitle();
}

void MainWindow::refreshRecentMenu()
{
    if (!m_openRecentMenu || !m_recentFiles)
        return;
    m_openRecentMenu->clear();
    const QStringList paths = m_recentFiles->paths();
    if (paths.isEmpty()) {
        QAction* empty = m_openRecentMenu->addAction(QStringLiteral("—"));
        empty->setEnabled(false);
        return;
    }
    for (const QString& path : paths) {
        QAction* act = m_openRecentMenu->addAction(QFileInfo(path).fileName());
        act->setToolTip(path);
        act->setStatusTip(path);
        connect(act, &QAction::triggered, this, [this, path] {
            openFromPath(path);
        });
    }
    m_openRecentMenu->addSeparator();
    QAction* clearAct = m_openRecentMenu->addAction(
        m_i18n ? m_i18n->t("common", "menu.file.clearRecents")
               : QStringLiteral("Clear Recent List"));
    connect(clearAct, &QAction::triggered, this, [this] {
        m_recentFiles->clear();
        if (m_startScreen)
            m_startScreen->refreshRecents();
    });
}

void MainWindow::newDocument()
{
    if (!confirmDiscardUnsavedChanges())
        return;

    NewDocumentDialog dialog(m_i18n, m_presetStore.get(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    if (m_autosave) {
        m_autosave->discardRecovery();
    }
    auto doc = createDocument(dialog.spec());
    if (!doc) {
        showToast(i18nText("document.canvasTooLarge",
                           "Canvas exceeds the 256 MP safety limit."), 4000);
        return;
    }
    attachDocument(std::move(doc));
    updateWindowTitle();
    enterEditor();
}

void MainWindow::newDocumentFromClipboard()
{
    const QImage image = QGuiApplication::clipboard()
                             ? QGuiApplication::clipboard()->image()
                             : QImage();
    if (image.isNull()) {
        showToast(i18nText("clipboard.emptyImage", "Clipboard has no image to use."), 3000);
        return;
    }
    if (!ImageLimits::isSupportedSize(image.size())) {
        showToast(i18nText("clipboard.imageTooLarge",
                           "Clipboard image exceeds the 256 MP safety limit."), 4000);
        return;
    }
    if (!confirmDiscardUnsavedChanges())
        return;

    if (m_autosave)
        m_autosave->discardRecovery();

    auto doc = std::make_unique<Document>(image.width(), image.height());
    auto layer = std::make_unique<ImageLayer>();
    layer->name = i18nText("clipboard.newFromImage", "Image from clipboard");
    layer->assetId = doc->assets().addImage(image);
    layer->naturalWidth = image.width();
    layer->naturalHeight = image.height();
    layer->transform.position = QPointF(image.width() / 2.0, image.height() / 2.0);
    doc->addLayer(std::move(layer));

    attachDocument(std::move(doc));
    updateWindowTitle();
    enterEditor();
    showToast(i18nText("clipboard.newDocumentCreated",
                       "New document created from clipboard (%1×%2).")
                  .arg(image.width()).arg(image.height()),
              3000);
}

void MainWindow::importImageViaDialog()
{
    if (!m_i18n)
        return;
    const QString path = QFileDialog::getOpenFileName(
        this,
        m_i18n->t("editor", "import.dialog.title"),
        QString(),
        m_i18n->t("editor", "import.dialog.filter"));
    if (!path.isEmpty())
        importImage(path);
}

void MainWindow::importImage(const QString& filePath)
{
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    ImportResult result;
    try {
        result = importImageFromFile(filePath);
    } catch (const std::exception& e) {
        result.status = ImportStatus::CorruptImage;
        result.errorMessage = QString::fromUtf8(e.what());
    } catch (...) {
        result.status = ImportStatus::CorruptImage;
        result.errorMessage = QStringLiteral("Unknown image import error.");
    }
    QGuiApplication::restoreOverrideCursor();
    if (result.status != ImportStatus::Ok) {
        if (!m_i18n)
            return;
        QString reason;
        switch (result.status) {
        case ImportStatus::FileNotFound:
            reason = m_i18n->t("editor", "import.error.notFound"); break;
        case ImportStatus::CannotRead:
            reason = m_i18n->t("editor", "import.error.cannotRead"); break;
        case ImportStatus::TooLarge:
            reason = m_i18n->t("editor", "import.error.tooLarge"); break;
        case ImportStatus::UnsupportedFormat:
            reason = m_i18n->t("editor", "import.error.unsupported"); break;
        case ImportStatus::CorruptImage:
            reason = m_i18n->t("editor", "import.error.corrupt"); break;
        default:
            return;
        }
        QMessageBox::warning(this,
                             m_i18n->t("editor", "import.error.title"), reason);
        return;
    }

    const bool importingIntoExistingDocument = m_document != nullptr;
    if (!m_document) {
        if (m_autosave)
            m_autosave->discardRecovery();
        auto doc = std::make_unique<Document>(result.image.width(), result.image.height());
        if (result.colorSpace)
            doc->setColorSpace(*result.colorSpace);
        doc->setIccProfile(result.iccProfile);
        attachDocument(std::move(doc));
        updateWindowTitle();
        enterEditor();
    }

    if (importingIntoExistingDocument) {
        const QByteArray targetProfile = !m_document->iccProfile().isEmpty()
            ? m_document->iccProfile() : iccProfileFor(m_document->colorSpace());
        // Unsupported profiles are preserved unconverted; conversion failure
        // must never discard or partially rewrite the imported asset.
        (void)convertImportToColorSpace(result, targetProfile);
    }

    const LayerId assetId = m_document->assets().add(result.encoded, result.format);
    if (assetId.isNull()) {
        if (m_i18n)
            QMessageBox::warning(this,
                                 m_i18n->t("editor", "import.error.title"),
                                 m_i18n->t("editor", "import.error.corrupt"));
        return;
    }

    auto layer = std::make_unique<ImageLayer>();
    layer->name = QFileInfo(filePath).fileName();
    layer->assetId = assetId;
    layer->naturalWidth = result.image.width();
    layer->naturalHeight = result.image.height();
    // Importa a imagem inteira dentro da área de trabalho, preservando a
    // proporção. Imagens pequenas não são ampliadas automaticamente.
    const double margin = 0.92;
    const double fitScale = std::min(
        (m_document->width() * margin) / std::max(1, result.image.width()),
        (m_document->height() * margin) / std::max(1, result.image.height()));
    const double scale = std::min(1.0, fitScale);
    layer->transform.scaleX = scale;
    layer->transform.scaleY = scale;
    layer->transform.position = m_canvas ? m_canvas->visibleCenterDoc()
                                         : QPointF(m_document->width() / 2.0,
                                                   m_document->height() / 2.0);

    m_history->execute(
        std::make_unique<AddLayerCommand>(*m_document, std::move(layer)));
}

void MainWindow::addText()
{
    if (!m_document || !m_i18n)
        return;

    auto layer = std::make_unique<TextLayer>();
    layer->name = QStringLiteral("Text");
    layer->content = m_i18n->t("editor", "text.default");
    layer->transform.position = m_canvas ? m_canvas->visibleCenterDoc()
                                         : QPointF(m_document->width() / 2.0,
                                                   m_document->height() / 2.0);
    const LayerId id = layer->id();

    m_history->execute(
        std::make_unique<AddLayerCommand>(*m_document, std::move(layer)));
    m_canvas->setSelectedLayer(id);
    m_canvas->beginTextEdit(id);
}

void MainWindow::addShape(ShapeKind kind)
{
    if (!m_document || !m_i18n)
        return;

    auto layer = std::make_unique<ShapeLayer>();
    layer->kind = kind;

    // Dimensões do documento para calcular proporções adequadas
    const double docW = m_document->width();
    const double docH = m_document->height();

    // Centraliza a nova forma no meio da área visível (não do documento:
    // com zoom num canto, o centro do documento ficaria fora da tela).
    layer->transform.position = m_canvas ? m_canvas->visibleCenterDoc()
                                         : QPointF(docW / 2.0, docH / 2.0);

    switch (kind) {
    case ShapeKind::Rectangle: {
        // Remove '&' do mnemônico da tradução para o nome da camada ficar limpo
        layer->name = m_i18n->t("common", "menu.layer.shape.rect").remove('&');
        const double w = std::clamp(docW * 0.3, 100.0, 400.0);
        const double h = std::clamp(docH * 0.25, 80.0, 300.0);
        layer->points = QPolygonF{
            QPointF(0, 0), QPointF(w, 0), QPointF(w, h), QPointF(0, h)
        };
        layer->fill = QColor(64, 128, 255);
        layer->stroke = QColor(30, 30, 30);
        layer->strokeWidth = 2.0;
        break;
    }
    case ShapeKind::RoundedRect: {
        layer->name = m_i18n->t("common", "menu.layer.shape.roundedRect").remove('&');
        const double w = std::clamp(docW * 0.3, 100.0, 400.0);
        const double h = std::clamp(docH * 0.25, 80.0, 300.0);
        layer->points = QPolygonF{
            QPointF(0, 0), QPointF(w, 0), QPointF(w, h), QPointF(0, h)
        };
        layer->cornerRadius = 16.0;
        layer->fill = QColor(64, 128, 255);
        layer->stroke = QColor(30, 30, 30);
        layer->strokeWidth = 2.0;
        break;
    }
    case ShapeKind::Ellipse: {
        layer->name = m_i18n->t("common", "menu.layer.shape.ellipse").remove('&');
        const double size = std::clamp(std::min(docW, docH) * 0.25, 100.0, 300.0);
        layer->points = QPolygonF{
            QPointF(0, 0), QPointF(size, 0), QPointF(size, size), QPointF(0, size)
        };
        layer->fill = QColor(255, 105, 180);
        layer->stroke = QColor(30, 30, 30);
        layer->strokeWidth = 2.0;
        break;
    }
    case ShapeKind::Line: {
        layer->name = m_i18n->t("common", "menu.layer.shape.line").remove('&');
        const double len = std::clamp(docW * 0.35, 100.0, 500.0);
        layer->points = QPolygonF{
            QPointF(0, 0), QPointF(len, 0)
        };
        layer->stroke = QColor(30, 30, 30);
        layer->strokeWidth = 4.0;
        layer->fill = Qt::transparent;
        break;
    }
    case ShapeKind::ArrowRight: {
        layer->name = m_i18n->t("common", "menu.layer.shape.arrowRight").remove('&');
        const double w = std::clamp(docW * 0.25, 120.0, 360.0);
        const double h = w * 0.5;
        layer->points = QPolygonF{
            QPointF(0, 0), QPointF(w, 0), QPointF(w, h), QPointF(0, h)
        };
        layer->fill = QColor(255, 68, 68); // Vermelho vibrante de thumbnail
        layer->stroke = Qt::white;
        layer->strokeWidth = 3.0;
        break;
    }
    case ShapeKind::ArrowCurved: {
        layer->name = m_i18n->t("common", "menu.layer.shape.arrowCurved").remove('&');
        const double w = std::clamp(docW * 0.22, 120.0, 320.0);
        const double h = w * 0.8;
        layer->points = QPolygonF{
            QPointF(0, 0), QPointF(w, 0), QPointF(w, h), QPointF(0, h)
        };
        layer->fill = QColor(255, 204, 0); // Amarelo vibrante
        layer->stroke = QColor(30, 30, 30);
        layer->strokeWidth = 3.0;
        break;
    }
    case ShapeKind::Star: {
        layer->name = m_i18n->t("common", "menu.layer.shape.star").remove('&');
        const double size = std::clamp(std::min(docW, docH) * 0.22, 100.0, 260.0);
        layer->points = QPolygonF{
            QPointF(0, 0), QPointF(size, 0), QPointF(size, size), QPointF(0, size)
        };
        layer->fill = QColor(255, 215, 0); // Dourado
        layer->stroke = QColor(180, 100, 0);
        layer->strokeWidth = 2.0;
        break;
    }
    case ShapeKind::Badge: {
        layer->name = m_i18n->t("common", "menu.layer.shape.badge").remove('&');
        const double size = std::clamp(std::min(docW, docH) * 0.22, 110.0, 260.0);
        layer->points = QPolygonF{
            QPointF(0, 0), QPointF(size, 0), QPointF(size, size), QPointF(0, size)
        };
        layer->fill = QColor(230, 30, 80); // Vermelho/rosa badge
        layer->stroke = Qt::white;
        layer->strokeWidth = 3.0;
        break;
    }
    case ShapeKind::SpeechBubble: {
        layer->name = m_i18n->t("common", "menu.layer.shape.speechBubble").remove('&');
        const double w = std::clamp(docW * 0.32, 140.0, 420.0);
        const double h = std::clamp(docH * 0.22, 100.0, 280.0);
        layer->points = QPolygonF{
            QPointF(0, 0), QPointF(w, 0), QPointF(w, h), QPointF(0, h)
        };
        layer->cornerRadius = 20.0;
        layer->fill = Qt::white;
        layer->stroke = QColor(30, 30, 30);
        layer->strokeWidth = 3.0;
        break;
    }
    case ShapeKind::Heart: {
        layer->name = m_i18n->t("common", "menu.layer.shape.heart").remove('&');
        const double size = std::clamp(std::min(docW, docH) * 0.24, 100.0, 280.0);
        layer->points = QPolygonF{
            QPointF(0, 0), QPointF(size, 0), QPointF(size, size), QPointF(0, size)
        };
        layer->fill = QColor(244, 63, 94); // Vermelho/rosa romântico
        layer->stroke = Qt::white;
        layer->strokeWidth = 2.0;
        break;
    }
    default:
        break;
    }

    const LayerId id = layer->id();

    // Adiciona a forma através do histórico (suporte a Desfazer/Refazer)
    m_history->execute(
        std::make_unique<AddLayerCommand>(*m_document, std::move(layer)));

    // Seleciona a camada recém-criada
    m_canvas->setSelectedLayer(id);
}

void MainWindow::alignSelectedLayer(AlignTarget target)
{
    if (!m_document)
        return;

    if (m_canvas && m_canvas->selectedLayers().size() > 1) {
        alignMultipleLayers(target);
        return;
    }

    if (m_selectedId.isNull())
        return;

    if (LayerAlignment::alignLayer(*m_document, m_history.get(), m_selectedId, target)) {
        if (m_canvas)
            m_canvas->update();
    }
}

void MainWindow::centerSelectedLayerOnCanvas()
{
    if (!m_document || m_selectedId.isNull() || !m_history)
        return;
    Layer* layer = m_document->findLayer(m_selectedId);
    if (!layer)
        return;
    const QRectF bounds = layer->transform.matrix(layer->contentBounds()).mapRect(layer->contentBounds());
    const QPointF target(m_document->width() / 2.0, m_document->height() / 2.0);
    const QPointF delta = target - bounds.center();
    if (qAbs(delta.x()) < 0.01 && qAbs(delta.y()) < 0.01)
        return;
    AffineTransform updated = layer->transform;
    updated.position += delta;
    m_history->execute(std::make_unique<SetLayerTransformCommand>(
        *m_document, m_selectedId, layer->transform, updated));
    if (m_canvas)
        m_canvas->update();
    if (m_docController)
        m_docController->setModified(true);
    updateWindowTitle();
}

void MainWindow::alignMultipleLayers(AlignTarget target)
{
    if (!m_document || !m_canvas)
        return;
    const QList<LayerId> ids = m_canvas->selectedLayers();
    if (ids.size() < 2)
        return;

    if (LayerAlignment::alignLayers(*m_document, m_history.get(), ids, target)) {
        m_canvas->update();
    }
}

void MainWindow::distributeHorizontally()
{
    if (!m_document || !m_canvas)
        return;
    const QList<LayerId> ids = m_canvas->selectedLayers();
    if (ids.size() < 3)
        return;

    if (LayerAlignment::distributeHorizontally(*m_document, m_history.get(), ids)) {
        m_canvas->update();
    }
}

void MainWindow::distributeVertically()
{
    if (!m_document || !m_canvas)
        return;
    const QList<LayerId> ids = m_canvas->selectedLayers();
    if (ids.size() < 3)
        return;

    if (LayerAlignment::distributeVertically(*m_document, m_history.get(), ids)) {
        m_canvas->update();
    }
}

void MainWindow::groupSelectedLayers()
{
    if (!m_document || !m_canvas)
        return;
    const QList<LayerId> rawIds = m_canvas->selectedLayers();
    const QString groupName = m_i18n ? m_i18n->t("editor", "layer.group") : QStringLiteral("Group");
    const LayerId groupId = LayerOperations::groupSelected(*m_document, m_history.get(), rawIds, groupName);
    if (!groupId.isNull()) {
        m_canvas->setSelectedLayer(groupId);
        m_canvas->update();
        if (m_layersPanel)
            m_layersPanel->refresh();
    }
}

void MainWindow::ungroupSelectedLayer()
{
    if (!m_document || !m_canvas)
        return;
    const LayerId nextSelection = LayerOperations::ungroup(*m_document, m_history.get(), m_selectedId);
    if (!nextSelection.isNull()) {
        m_canvas->setSelectedLayer(nextSelection);
        m_canvas->update();
        if (m_layersPanel)
            m_layersPanel->refresh();
    }
}

QString MainWindow::i18nText(const QString& key, const QString& fallback) const
{
    return m_i18n ? m_i18n->t("editor", key) : fallback;
}

void MainWindow::mergeSelectedLayers()
{
    if (!m_document || !m_canvas)
        return;
    const QList<LayerId> ids = m_canvas->selectedLayers();
    const LayerId mergedId = LayerOperations::mergeSelected(*m_document, m_history.get(), ids, i18nText("layer.merge", "Merged layers"));
    if (mergedId.isNull()) {
        showPersistentStatus(i18nText("layer.mergeNeedSelection", "Select two or more layers in the same group, or a layer above another, to merge."));
        return;
    }
    m_canvas->setSelectedLayer(mergedId);
    if (m_layersPanel)
        m_layersPanel->refresh();
    showUndoToast(i18nText("layer.mergedToast", "Layers merged"));
}

void MainWindow::mergeVisibleLayers()
{
    if (!m_document || !m_canvas)
        return;
    const LayerId mergedId = LayerOperations::mergeVisible(*m_document, m_history.get(), i18nText("layer.mergeVisible", "Visible merge"));
    if (mergedId.isNull()) {
        showPersistentStatus(i18nText("layer.mergeVisibleNeedLayers", "At least two visible unlocked layers are required."));
        return;
    }
    m_canvas->setSelectedLayer(mergedId);
    if (m_layersPanel)
        m_layersPanel->refresh();
    showUndoToast(i18nText("layer.mergedToast", "Layers merged"));
}

void MainWindow::flattenDocument()
{
    if (!m_document || !m_canvas || !m_history)
        return;
    const LayerId flatId = LayerOperations::flatten(*m_document, m_history.get(), i18nText("layer.flatten", "Flattened image"));
    if (flatId.isNull()) {
        showPersistentStatus(i18nText("layer.flattenAllLocked", "All layers are locked — nothing to flatten."));
        return;
    }
    m_canvas->setSelectedLayer(flatId);
    if (m_layersPanel)
        m_layersPanel->refresh();
    // Achatar junta tudo numa so camada: confirma com DESFAZER a um clique.
    showUndoToast(i18nText("layer.flattenedToast", "Layers flattened"));
}

void MainWindow::duplicateSelectedLayer()
{
    if (!m_document || !m_history || m_selectedId.isNull())
        return;
    if (!m_document->findLayer(m_selectedId))
        return;
    auto cmd = std::make_unique<DuplicateLayerCommand>(*m_document, m_selectedId);
    const DuplicateLayerCommand* raw = cmd.get();
    m_history->execute(std::move(cmd));
    // Seleciona a cópia (o comando corre o redo de imediato, copyId já existe).
    if (m_canvas && !raw->copyId().isNull())
        m_canvas->setSelectedLayer(raw->copyId());
    if (m_layersPanel)
        m_layersPanel->refresh();
}

void MainWindow::mergeDownSelectedLayer()
{
    if (!m_document || !m_canvas || m_selectedId.isNull())
        return;
    // mergeSelected com uma única camada já implementa o "Merge Down"
    // (mescla com a camada imediatamente abaixo, no mesmo grupo).
    const LayerId mergedId = LayerOperations::mergeSelected(
        *m_document, m_history.get(), {m_selectedId},
        m_i18n ? m_i18n->t("editor", "layer.mergeDown") : i18nText("layer.mergeDown", "Merged down"));
    if (mergedId.isNull()) {
        statusBar()->showMessage(
            m_i18n ? m_i18n->t("editor", "layer.mergeDownNothing")
                   : i18nText("layer.mergeDownNothingBelow", "Nothing below to merge with."), 3500);
        return;
    }
    m_canvas->setSelectedLayer(mergedId);
    if (m_layersPanel)
        m_layersPanel->refresh();
    showUndoToast(i18nText("layer.mergeDownToast", "Merged down"));
}

void MainWindow::rasterizeSelectedLayer()
{
    if (!m_document || m_selectedId.isNull())
        return;
    Layer* layer = m_document->findLayer(m_selectedId);
    if (!layer)
        return;
    if (layer->type() == LayerType::Image || layer->type() == LayerType::Group
        || layer->type() == LayerType::Background) {
        statusBar()->showMessage(
            m_i18n ? m_i18n->t("editor", "layer.rasterizeType")
                   : i18nText("layer.rasterizeUnsupported", "Only text, shape, vector, fill or adjustment layers can be rasterized."), 3500);
        return;
    }
    const auto locks = m_document->effectiveLocks(m_selectedId);
    if (locks.pixels || locks.all) {
        statusBar()->showMessage(
            m_i18n ? m_i18n->t("editor", "canvas.status.layerLocked")
                   : i18nText("layer.rasterizeLocked", "The layer is locked (image pixels)."), 3500);
        return;
    }
    auto raster = LayerOperations::rasterLayerFor(*m_document, {m_selectedId},
                                                  layer->name
                                                      + (m_i18n ? m_i18n->t("editor", "layer.rasterizedSuffix")
                                                                : QStringLiteral(" rasterized")));
    if (!raster) {
        statusBar()->showMessage(
            m_i18n ? m_i18n->t("editor", "layer.rasterizeFailed")
                   : i18nText("layer.rasterizeFailed", "Rasterize failed."), 3500);
        return;
    }
    const LayerId rasterId = raster->id();
    auto cmd = std::make_unique<ReplaceLayersWithRasterCommand>(
        *m_document, QList<LayerId>{m_selectedId}, std::move(raster),
        QStringLiteral("layer.rasterize"));
    if (m_history)
        m_history->execute(std::move(cmd));
    else
        cmd->redo();
    if (m_canvas)
        m_canvas->setSelectedLayer(rasterId);
    if (m_layersPanel)
        m_layersPanel->refresh();
    showUndoToast(i18nText("layer.rasterizedToast", "Layer rasterized"));
}

void MainWindow::addAdjustmentLayer(cc::AdjustmentType type)
{
    if (!m_document) return;

    auto layer = std::make_unique<AdjustmentLayer>();
    QString name;
    switch (type) {
    case AdjustmentType::BrightnessContrast:
        name = m_i18n ? m_i18n->t("editor", "layer.adjust.brightnessContrast") : QStringLiteral("Brightness / Contrast");
        layer->parameters = {{QStringLiteral("brightness"), 10.0},
                             {QStringLiteral("contrast"), 10.0}};
        break;
    case AdjustmentType::HueSaturation:
        name = m_i18n ? m_i18n->t("editor", "layer.adjust.hueSaturation") : QStringLiteral("Hue / Saturation");
        layer->parameters = {{QStringLiteral("hue"), 0.0},
                             {QStringLiteral("saturation"), 0.0}};
        break;
    case AdjustmentType::ColorBalance:
        name = m_i18n ? m_i18n->t("editor", "layer.adjust.colorBalance") : QStringLiteral("Color Balance");
        layer->parameters = {{QStringLiteral("temperature"), 20.0}};
        break;
    case AdjustmentType::PhotoFilter:
        name = m_i18n ? m_i18n->t("editor", "layer.adjust.photoFilter") : QStringLiteral("Photo Filter");
        layer->parameters = {{QStringLiteral("temperature"), 20.0}};
        break;
    case AdjustmentType::Invert:
        name = m_i18n ? m_i18n->t("editor", "layer.adjust.invert") : QStringLiteral("Invert");
        break;
    case AdjustmentType::Posterize:
        name = m_i18n ? m_i18n->t("editor", "layer.adjust.posterize") : QStringLiteral("Posterize");
        layer->parameters = {{QStringLiteral("levels"), 4.0}};
        break;
    case AdjustmentType::Threshold:
        name = m_i18n ? m_i18n->t("editor", "layer.adjust.threshold") : QStringLiteral("Threshold");
        layer->parameters = {{QStringLiteral("threshold"), 128.0}};
        break;
    case AdjustmentType::GradientMap:
        name = m_i18n ? m_i18n->t("editor", "layer.adjust.gradientMap") : QStringLiteral("Gradient Map");
        break;
    default:
        name = QStringLiteral("Adjustment");
        break;
    }
    layer->name = name;
    layer->kind = type;

    if (m_history) {
        m_history->execute(std::make_unique<AddLayerCommand>(
            *m_document, std::move(layer), m_document->rootGroup(), -1));
    } else {
        m_document->addLayer(std::move(layer));
    }
}

void MainWindow::textBehindSubject()
{
    if (!m_document || !m_canvas || !m_history)
        return;
    const QList<LayerId> ids = m_canvas->selectedLayers();
    if (ids.size() != 2)
        return;

    LayerId textId;
    LayerId subjectId;
    for (const LayerId& id : ids) {
        const Layer* layer = m_document->findLayer(id);
        if (!layer) continue;
        if (layer->type() == LayerType::Text) textId = id;
        if (layer->type() == LayerType::Image) subjectId = id;
    }
    LayerOperations::textBehindSubject(*m_document, m_history.get(), textId, subjectId);
}


void MainWindow::startFromTemplate(int templateKind)
{
    if (!confirmDiscardUnsavedChanges())
        return;

    auto kind = static_cast<TemplateKind>(templateKind);
    auto doc = TemplateFactory::createTemplate(kind, m_i18n);
    if (!doc)
        return;

    attachDocument(std::move(doc));
    m_canvas->fitToViewport();
    enterEditor();
    updateWindowTitle();
}

void MainWindow::exportSocialPackage()
{
    if (!m_document)
        return;
    if (m_exportInProgress) {
        showToast(i18nText("export.progressBusy", "Export in progress"));
        return;
    }

    const QString chooseTitle = m_i18n
        ? m_i18n->t("editor", QStringLiteral("socialExport.chooseDirectory"))
        : QStringLiteral("Choose output directory");
    const QString outputDirectory = QFileDialog::getExistingDirectory(this, chooseTitle);
    if (outputDirectory.isEmpty())
        return;

    QString baseName = QStringLiteral("export");
    if (!m_currentFilePath.isEmpty())
        baseName = QFileInfo(m_currentFilePath).completeBaseName();
    if (baseName.trimmed().isEmpty())
        baseName = QStringLiteral("export");

    QVector<SocialExportResult> results;
    QString error;
    // Função livre explicitamente qualificada: MainWindow tem método homónimo.
    const bool success = cc::exportSocialPackage(
        *m_document, outputDirectory, baseName, /*overwrite=*/false, &results, &error);

    int succeeded = 0;
    QStringList details;
    for (const SocialExportResult& result : results) {
        if (result.ok) {
            ++succeeded;
        } else if (!result.error.isEmpty()) {
            details << result.presetId + QStringLiteral(": ") + result.error;
        }
    }
    if (!success && error.isEmpty())
        error = QStringLiteral("One or more outputs failed.");
    if (!success && details.isEmpty() && !error.isEmpty())
        details << error;

    if (m_settings)
        m_settings->setLastExportDir(outputDirectory);
    if (succeeded > 0)
        markExported();

    if (success) {
        showToast(m_i18n
            ? m_i18n->t("editor", QStringLiteral("socialExport.done"))
                  .arg(succeeded).arg(outputDirectory)
            : QStringLiteral("Social package exported: %1 outputs").arg(succeeded), 4000);
    } else {
        QMessageBox::warning(
            this,
            m_i18n ? m_i18n->t("editor", QStringLiteral("socialExport.failed"))
                   : QStringLiteral("Social export failed"),
            details.join(QLatin1Char('\n')));
    }
}

void MainWindow::exportImage()
{
    if (!m_i18n || !m_document)
        return;
    if (m_exportInProgress) {
        showToast(i18nText("export.progressBusy", "Export in progress"));
        return;
    }

    QUuid selectedLayerId;
    if (m_canvas && !m_canvas->selectedLayers().isEmpty())
        selectedLayerId = m_canvas->selectedLayers().first();
    else if (m_layersPanel && !m_layersPanel->selectedLayer().isNull())
        selectedLayerId = m_layersPanel->selectedLayer();

    ExportDialog dialog(m_document, m_i18n, selectedLayerId, this);
    if (m_lastExportSettings)
        dialog.setOutputSettings(*m_lastExportSettings);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const ExportSettings settings = dialog.settings();
    m_lastExportSettings = std::make_unique<ExportSettings>(
        dialog.outputSettingsForReuse());
    const QString filter = ExportCoordinator::fileFilterForFormat(settings.format);
    const QString defaultName =
        ExportCoordinator::defaultExportName(m_document, settings);

    QString path = QFileDialog::getSaveFileName(
        this, m_i18n->t("editor", "export.dialog.title"),
        QDir(initialExportDir()).filePath(defaultName), filter);
    if (path.isEmpty())
        return;

    path = ExportCoordinator::normalizedExportPath(path, settings.format);

    if (settings.format != QLatin1String("pdf")
        && settings.format != QLatin1String("svg")) {
        startRasterExport(settings, path);
        return;
    }

    // PDF/SVG ainda usam o renderer/documento ao vivo e permanecem síncronos.
    // O feedback é honesto: actividade indeterminada, sem percentagem fictícia.
    m_exportInProgress = true;
    setExportActionsEnabled(false);
    showExportProgress(i18nText("export.progress.vector", "Creating %1…")
                       .arg(settings.format.toUpper()));
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);

    QString error;
    bool success = false;
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    try {
        if (settings.format == QLatin1String("pdf"))
            success = exportDocumentToPdf(*m_document, path, settings.scale, &error);
        else
            success = exportDocumentToSvg(*m_document, path, settings.scale, &error);
    } catch (const std::exception& e) {
        success = false;
        error = QString::fromUtf8(e.what());
    } catch (...) {
        success = false;
        error = i18nText("export.error.generic", "The file could not be exported.");
    }
    QGuiApplication::restoreOverrideCursor();
    completeExport(success, path, error);
}

void MainWindow::setExportActionsEnabled(bool enabled)
{
    if (!enabled) {
        m_exportActionWasEnabled = m_exportAction && m_exportAction->isEnabled();
        m_quickDocumentActionWasEnabled = m_actions
            && m_actions->exportDocumentPngAction
            && m_actions->exportDocumentPngAction->isEnabled();
        m_quickLayerActionWasEnabled = m_actions
            && m_actions->quickExportLayerPngAction
            && m_actions->quickExportLayerPngAction->isEnabled();
    }

    if (m_exportAction)
        m_exportAction->setEnabled(enabled && m_exportActionWasEnabled);
    if (m_actions && m_actions->exportDocumentPngAction) {
        m_actions->exportDocumentPngAction->setEnabled(
            enabled && m_quickDocumentActionWasEnabled);
    }
    if (m_actions && m_actions->quickExportLayerPngAction) {
        m_actions->quickExportLayerPngAction->setEnabled(
            enabled && m_quickLayerActionWasEnabled);
    }
}

void MainWindow::showExportProgress(const QString& message)
{
    if (m_exportProgressLabel) {
        m_exportProgressLabel->setText(message);
        m_exportProgressLabel->setToolTip(message);
        m_exportProgressLabel->show();
    }
    if (m_exportProgressBar) {
        m_exportProgressBar->setToolTip(message);
        m_exportProgressBar->show();
    }
}

void MainWindow::startRasterExport(
    const ExportSettings& settings, const QString& path,
    std::function<void(const QString&)> failureFallback)
{
    if (!m_document || m_exportInProgress)
        return;

    m_exportInProgress = true;
    setExportActionsEnabled(false);
    showExportProgress(i18nText("export.progress.rendering", "Compositing layers…"));
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    // Uma única passagem pinta o estado antes da composição potencialmente
    // pesada. Input fica excluído para não alterar o documento a meio do render.
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);

    QString error;
    QImage image;
    const bool keepAlphaForWriter = settings.transparent
        || settings.format == QLatin1String("jpeg");
    try {
        image = settings.exportSelectedLayerOnly
                && !settings.selectedLayerId.isNull()
            ? renderLayerForExport(*m_document, settings.selectedLayerId,
                                   settings.scale, keepAlphaForWriter, &error)
            : renderDocumentForExport(*m_document, settings.scale,
                                      keepAlphaForWriter, &error);
    } catch (const std::exception& e) {
        error = QString::fromUtf8(e.what());
    } catch (...) {
        error = i18nText("export.error.generic", "The file could not be exported.");
    }
    QGuiApplication::restoreOverrideCursor();

    if (image.isNull()) {
        completeExport(false, path, error);
        return;
    }

    // A partir daqui o worker só toca em valores copiados: nunca no Document,
    // no renderer global, em QPixmap ou em widgets. O editor continua utilizável.
    ExportCoordinator::WritePayload payload;
    payload.image = image;
    payload.path = path;
    payload.format = settings.format;
    payload.quality = settings.quality;
    payload.iccProfile = m_document->iccProfile();
    payload.colorSpace = m_document->colorSpace();
    // O fallback do quick export serve apenas para falha de ESCRITA. Uma
    // falha de composição/alocação já foi tratada acima com um erro direto.
    m_exportFailureFallback = std::move(failureFallback);
    showExportProgress(i18nText("export.progress.encoding", "Encoding and writing %1…")
                       .arg(payload.format.toUpper()));

    QPointer<MainWindow> self(this);
    const bool started = m_exportCoordinator->startWrite(payload,
        [self](bool success, const QString& outPath, const QString& error) {
            if (self)
                self->completeExport(success, outPath, error);
        });
    if (!started)
        completeExport(false, path, i18nText("export.error.startFailed",
                                             "Could not start the export worker."));
}

void MainWindow::completeExport(bool success, const QString& path, const QString& error)
{
    m_exportInProgress = false;
    const bool closeAfterExport = m_closeAfterExport;
    m_closeAfterExport = false;
    auto failureFallback = std::move(m_exportFailureFallback);
    m_exportFailureFallback = nullptr;
    setExportActionsEnabled(true);
    if (m_exportProgressBar)
        m_exportProgressBar->hide();
    if (m_exportProgressLabel)
        m_exportProgressLabel->hide();

    if (!success) {
        const QString reason = error.isEmpty()
            ? i18nText("export.error.generic", "The file could not be exported.")
            : error;
        // Se o utilizador pediu para sair, não abrir um novo diálogo de destino
        // nem fechar após uma falha: o erro fica visível e requer uma decisão.
        if (failureFallback && !closeAfterExport) {
            failureFallback(reason);
            return;
        }
        QMessageBox::warning(this, i18nText("export.error.title", "Export failed"), reason);
        return;
    }

    if (m_settings)
        m_settings->setLastExportDir(QFileInfo(path).absolutePath());
    markExported();

    if (closeAfterExport) {
        QTimer::singleShot(0, this, &QWidget::close);
        return;
    }

    // Confirmação não modal: o progresso desaparece e o destino fica visível.
    statusBar()->showMessage(i18nText("export.success", "Exported to %1").arg(path), 10000);
}

void MainWindow::openBatchDialog()
{
    if (!m_i18n || !m_document)
        return;

    BatchDialog dialog(m_i18n, this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const QStringList files = dialog.inputFiles();
    const QString outputDir = dialog.outputDirectory();
    const QStringList operations = dialog.operations();
    const bool overwrite = dialog.overwriteExisting();
    const QSize resizeSize = dialog.resizeSize();
    const bool keepAspectRatio = dialog.keepAspectRatio();
    const QByteArray outputFormat = dialog.outputFormat();
    const int outputQuality = dialog.outputQuality();

    if (files.isEmpty() || outputDir.isEmpty() || operations.isEmpty())
        return;

    QProgressDialog progress(this);
    progress.setWindowTitle(m_i18n->t("editor", "batch.processing.title"));
    progress.setLabelText(m_i18n->t("editor", "batch.processing"));
    progress.setRange(0, files.size());
    progress.setWindowModality(Qt::WindowModal);

    BatchJob job;
    job.files = files;
    job.outputDir = outputDir;
    job.operations = operations;
    job.resizeSize = resizeSize;
    job.keepAspectRatio = keepAspectRatio;
    job.outputFormat = outputFormat;
    job.outputQuality = outputQuality;
    job.overwrite = overwrite;
    if (const QString error = BatchCoordinator::validateJob(job); !error.isEmpty()) {
        qWarning() << "Invalid batch job:" << error;
        return;
    }

    const BatchRunSummary result = BatchCoordinator::run(
        job, m_i18n, [this, &progress](int processed, const QString& currentFile) {
            progress.setValue(processed);
            progress.setLabelText(m_i18n->t("editor", "batch.processing.file").arg(currentFile));
            QCoreApplication::processEvents();
            return !progress.wasCanceled();
        });
    progress.setValue(result.processed);
    const int processed = result.processed;
    const int succeeded = result.succeeded;
    const QStringList errors = result.errors;

    QMessageBox summary(this);
    summary.setIcon(errors.isEmpty() ? QMessageBox::Information
                                     : QMessageBox::Warning);
    summary.setWindowTitle(m_i18n->t("editor", "batch.done.title"));
    summary.setText(m_i18n->t("editor", "batch.done.message")
                    .arg(succeeded).arg(processed));
    if (!errors.isEmpty()) {
        summary.setInformativeText(m_i18n->t("editor", "batch.done.errors")
                                   .arg(errors.size()));
        summary.setDetailedText(errors.join(QChar('\n')));
    }
    summary.exec();
}

void MainWindow::openWorkspaceLayoutDialog()
{
    WorkspaceLayoutDialog dialog(m_i18n, this);
    dialog.exec();
}

void MainWindow::buildOnboardingDock()
{
    m_onboardingPanel = new cc::OnboardingPanel(m_i18n, this);
    m_onboardingDock = new QDockWidget(this);
    m_onboardingDock->setObjectName(QStringLiteral("OnboardingDock"));
    m_onboardingDock->setWidget(m_onboardingPanel);
    if (m_i18n)
        m_onboardingDock->setWindowTitle(m_i18n->t("editor", "onboarding.title"));
    m_onboardingDock->setAllowedAreas(Qt::RightDockWidgetArea
                                      | Qt::LeftDockWidgetArea);
    addDockWidget(Qt::RightDockWidgetArea, m_onboardingDock);
    m_onboardingDock->hide();

    // Fechar o painel (botão "Saltar" ou canto da dock) tem de ser
    // definitivo: sem persistência ele voltava a cada updateOnboarding().
    auto dismissOnboarding = [this] {
        m_onboardingDismissed = true;
        if (m_settings)
            m_settings->setOnboardingDismissed(true);
        if (m_onboardingDock)
            m_onboardingDock->hide();
    };
    connect(m_onboardingPanel, &cc::OnboardingPanel::dismissed,
            this, dismissOnboarding);
    connect(m_onboardingDock, &QDockWidget::visibilityChanged, this,
            [this, dismissOnboarding](bool visible) {
                // Esconder por troca de tab NÃO é fecho do utilizador: o
                // evento chega assíncrono (membro pode estar stale), por
                // isso a guarda consulta o estado tabificado REAL.
                // O fecho real continua a vir do botão Skip do painel.
                bool tabbed = m_onboardingTabified;
                if (auto* mw = qobject_cast<QMainWindow*>(window()))
                    tabbed = !mw->tabifiedDockWidgets(m_onboardingDock).isEmpty();
                if (!visible && !tabbed)
                    dismissOnboarding();
            });
}

void MainWindow::openPackBrowser()
{
    if (!m_packBrowser) {
        m_packBrowser = new cc::PackBrowser(m_i18n, this);
        connect(m_packBrowser, &cc::PackBrowser::itemChosen,
                this, &MainWindow::applyPackItem);
    }
    m_packBrowser->show();
    m_packBrowser->raise();
}

void MainWindow::applyPackItem(const QString& resource, const QSize& naturalSize)
{
    if (resource.isEmpty())
        return;

    // Sem documento, a importacao cria um documento do tamanho exacto da
    // imagem: o item passa a ser a propria tela (o caso de uso "fundo").
    const bool hadDocument = (m_document != nullptr);
    // A camada que o importador criou e a nova (ultima do grupo raiz); sem
    // isto, o ajuste de sobreposição cairia na camada que estivesse
    // selecionada -- mudando o layout do utilizador.
    LayerId previousTop;
    if (m_document && m_document->rootGroup() && !m_document->rootGroup()->children.empty()) {
        previousTop = m_document->rootGroup()->children.back()->id();
    }
    importImage(resource);

    LayerId imported;
    if (m_document && m_document->rootGroup()) {
        for (const auto& child : m_document->rootGroup()->children) {
            if (child->id() != previousTop) {
                imported = child->id();
                break;
            }
        }
    }
    if (!imported.isNull())
        m_canvas->setSelectedLayer(imported);

    // Itens que declaram um modo de mesclagem no manifesto (ex.:
    // sobreposicoes com Screen) entram a cobrir a tela: o preto comporta-se
    // como transparente. O blend vem do pack.json, nao do caminho.
    const cc::PackItem packItem = cc::PackStore::itemForResource(resource);
    if (hadDocument && m_document && packItem.blend == QLatin1String("screen")
        && !imported.isNull()) {
        if (m_document->findLayer(imported)) {
            // Via API do Document (bumpRevision + sinal): mutar os campos
            // directamente deixava a cache do renderer com conteúdo stale.
            AffineTransform t = m_document->findLayer(imported)->transform;
            t.scaleX = static_cast<double>(m_document->width())
                / qMax(1, naturalSize.width());
            t.scaleY = static_cast<double>(m_document->height())
                / qMax(1, naturalSize.height());
            t.position = QPointF(m_document->width() / 2.0,
                                 m_document->height() / 2.0);
            m_document->setLayerTransform(imported, t);
            m_document->setLayerBlendMode(imported, cc::BlendMode::Screen);
            if (m_docController)
                m_docController->setModified(true);
        }
    }

    if (m_i18n)
        statusBar()->showMessage(m_i18n->t("editor", "pack.applied"), 3000);
}

QString MainWindow::initialExportDir(const QString& suggestedDir) const
{
    return ExportCoordinator::initialExportDir(
        m_settings ? m_settings->lastExportDir() : QString(),
        m_currentFilePath, suggestedDir);
}

void MainWindow::markExported()
{
    m_hasExported = true;
    if (m_settings)
        m_settings->setHasExported(true);
    updateOnboarding();
}

void MainWindow::updateOnboarding()
{
    if (!m_onboardingPanel)
        return;

    const bool hasDocument = (m_document != nullptr);
    const bool hasLayer = hasDocument && m_document->rootGroup()
                        && !m_document->rootGroup()->children.empty();
    const bool hasSelection = !m_selectedId.isNull();

    m_onboardingPanel->setSteps({hasDocument, hasLayer, hasSelection, m_hasExported});

    if (m_onboardingPanel->allDone()) {
        m_onboardingDismissed = true;
        if (m_onboardingDock && m_onboardingDock->isVisible())
            m_onboardingDock->hide();
        return;
    }

    // Visível apenas no editor e enquanto houver passos por concluir. O
    // painel é passivo (não bloqueia nada), por isso aparece também nos modos
    // automatizados -- excepto o tutorial, que esse é modal.
    const bool shouldShow = isEditorVisible() && !m_onboardingDismissed;
    // Tabificado: NÃO mexer na visibilidade. setVisible(false) numa dock
    // em tab remove-a do grupo (Qt) e raise() por cima das Layers era o
    // comportamento que a critique F3 veio corrigir — a tab fica
    // acessível ao clique, sem auto-elevação nem dismiss acidental.
    // O estado é consultado LIVE (o membro pode estar stale a meio de um
    // layout): se o onboarding for parar a tab corrente, as Layers voltam
    // à frente.
    const bool tabbedNow = m_onboardingDock && m_layersDock
        && tabifiedDockWidgets(m_layersDock).contains(m_onboardingDock);
    if (m_onboardingDock && !tabbedNow) {
        m_onboardingDock->setVisible(shouldShow);
    } else if (tabbedNow && shouldShow && m_layersDock && m_onboardingDock->isVisible()) {
        m_layersDock->raise();
    }
}

void MainWindow::startOnboardingTour()
{
    if (!m_tour || !m_toolsBar)
        return;
    QWidget* toolsBar = (m_toolsBar->isVisible()) ? static_cast<QWidget*>(m_toolsBar)
                                                   : static_cast<QWidget*>(m_toolsBarCompact);
    m_tour->setTargets({toolsBar, static_cast<QWidget*>(m_toolOptionsBar),
                        static_cast<QWidget*>(m_layersDock),
                        static_cast<QWidget*>(m_quickToolBar)});
    m_tour->start();
}

void MainWindow::showToolHint(CanvasTool tool)
{
    if (!m_i18n || !statusBar())
        return;

    // Dica contextual: com seleção de píxeis ativa, as ferramentas de
    // pintura/preenchimento ficam confinadas a ela — dizer já na troca.
    auto withContextSuffix = [this](const QString& hint) {
        if (m_document && !m_document->pixelSelection().isNull()) {
            const QString suffix = m_i18n->t("editor", "hints.selectionActiveSuffix");
            if (!suffix.isEmpty() && !hint.endsWith(suffix))
                return hint + QStringLiteral(" ") + suffix;
        }
        return hint;
    };

    // O laço tem quatro combinações de modo; a dica certa depende do estado
    // actual (a tecla do meio dizia só "poligonal" e omitia o magnético).
    if (tool == CanvasTool::Lasso && m_canvas) {
        const bool polygonal = m_canvas->lassoPolygonal();
        const bool magnetic = m_canvas->lassoMagnetic();
        const char* lassoKey = polygonal && magnetic ? "tool.lassoPolygonalMagnetic"
                             : polygonal              ? "tool.lassoPolygonal"
                             : magnetic               ? "tool.lassoMagnetic"
                                                      : "tool.lasso";
        const QString lassoHint = m_i18n->t("editor", QStringLiteral("hints.") + QLatin1String(lassoKey));
        if (!lassoHint.isEmpty()) {
            statusBar()->showMessage(withContextSuffix(lassoHint), 6000);
            return;
        }
    }

    const char* key = nullptr;
    switch (tool) {
    case CanvasTool::Select:       key = "tool.select";     break;
    case CanvasTool::Marquee:      key = "tool.marquee";    break;
    case CanvasTool::Lasso:        key = "tool.lasso";      break;
    case CanvasTool::QuickSelection: key = "tool.quickSelect"; break;
    case CanvasTool::Hand:         key = "tool.hand";       break;
    case CanvasTool::Zoom:         key = "tool.zoom";       break;
    case CanvasTool::HistoryBrush: key = "tool.historyBrush"; break;
    case CanvasTool::Liquify:      key = "tool.liquify";    break;
    case CanvasTool::TypeMask:     key = "tool.typeMask";   break;
    case CanvasTool::Frame:        key = "tool.frame";      break;
    case CanvasTool::Crop:         key = "tool.crop";       break;
    case CanvasTool::Scissors:     key = "tool.scissors";   break;
    case CanvasTool::MagicWand:    key = "tool.wand";       break;
    case CanvasTool::CloneStamp:   key = "tool.clone";      break;
    case CanvasTool::Paint:        key = "tool.paint";      break;
    case CanvasTool::Gradient:     key = "tool.gradient";   break;
    case CanvasTool::FloodFill:    key = "tool.flood";      break;
    case CanvasTool::Eyedropper:   key = "tool.eyedropper"; break;
    case CanvasTool::Vector:       key = "tool.pen";        break;
    case CanvasTool::VectorNodes:  key = "tool.vectorNodes"; break;
    case CanvasTool::Retouch:      key = "tool.retouch";    break;
    case CanvasTool::Healing:      key = "tool.healing";    break;
    default:                        return;
    }
    const QString hint = m_i18n->t("editor", QStringLiteral("hints.") + QLatin1String(key));
    if (!hint.isEmpty())
        statusBar()->showMessage(withContextSuffix(hint), 6000);
}

void MainWindow::updateCanvasEmptyHint()
{
    if (!m_canvasEmptyHint)
        return;

    // Visível e sem conteúdo editável: vazio, ou só a camada Background
    // (que visualmente é um canvas em branco — critique F14).
    const auto* root = m_document && isEditorVisible() ? m_document->rootGroup() : nullptr;
    const bool onlyBackground = root && root->children.size() == 1
        && root->children.front()->type() == LayerType::Background;
    const bool empty = root && (root->children.empty() || onlyBackground);
    if (!empty) {
        m_canvasEmptyHint->hide();
        return;
    }

    if (m_i18n) {
        const QString title = m_i18n->t("editor", "hints.canvasEmptyTitle");
        const QString hint = m_i18n->t("editor", "hints.canvasEmptyHint");
        m_canvasEmptyHint->setText(title + QStringLiteral("\n") + hint);
    }
    positionCanvasEmptyHint();
    m_canvasEmptyHint->show();
    m_canvasEmptyHint->raise();
}

void MainWindow::positionCanvasEmptyHint()
{
    if (!m_canvas || !m_canvasEmptyHint || !m_canvasEmptyHint->isVisible())
        return;

    const QSize hintSize = m_canvasEmptyHint->sizeHint();
    const QRect area = m_canvas->rect();
    m_canvasEmptyHint->setGeometry(
        (area.width() - hintSize.width()) / 2,
        (area.height() - hintSize.height()) / 2,
        hintSize.width(), hintSize.height());
}

void MainWindow::showBeginnerTipsBar()
{
    if (!m_tipsBar || !m_tipsBarLabel || !m_tipsBarClose)
        return;

    // Já dispensada (ou sem idioma): nada a mostrar.
    if (!m_settings || !m_i18n || m_settings->hintsBarDismissed()) {
        m_tipsBar->hide();
        return;
    }

    m_tipsBarLabel->setText(m_i18n->t("editor", "hints.tipsBar"));
    m_tipsBarClose->setText(m_i18n->t("editor", "hints.tipsBarDismiss"));
    m_tipsBar->show();
    // Primeira edição com sucesso dispensa o banner para sempre (critique F3):
    // a ajuda inicial não deve competir com o trabalho real.
    if (!m_tipsAutoDismissWired && m_history) {
        m_tipsAutoDismissWired = true;
        connect(m_history.get(), &CommandStack::stateChanged, this, [this] {
            if (m_tipsBar && m_tipsBar->isVisible()) {
                if (m_settings)
                    m_settings->setHintsBarDismissed(true);
                m_tipsBar->hide();
            }
        });
    }
}

void MainWindow::quickExportSelectedLayerPng()
{
    if (!m_selectedId.isNull())
        quickExportLayerPng(m_selectedId);
}

void MainWindow::openShortcutsDialog()
{
    // Janela de consulta (nao decisao): reutilizavel e NAO modal, para se
    // poder consultar enquanto se trabalha -- em vez de bloquear o editor.
    if (!m_shortcutsDialog) {
        m_shortcutsDialog = new ShortcutDialog(m_actions, this);
        m_shortcutsDialog->setModal(false);
        connect(m_shortcutsDialog, &QDialog::finished, this, [this] {
            warnDuplicateShortcuts(this);
        });
    }
    m_shortcutsDialog->show();
    m_shortcutsDialog->raise();
}

void MainWindow::openQuickReference()
{
    QuickReferenceDialog dialog(m_i18n, this);
    dialog.exec();
}

void MainWindow::openCommandPalette()
{
    if (!m_actions)
        return;
    // Uma única instância reutilizada: refresh antes de mostrar mantém os
    // rótulos no idioma actual e o estado das acções deste documento.
    if (!m_commandPalette) {
        m_commandPalette = new cc::CommandPalette(m_actions, m_i18n, this);
        m_commandPalette->setAttribute(Qt::WA_DeleteOnClose);
        connect(m_commandPalette, &QObject::destroyed, this, [this] {
            m_commandPalette = nullptr;
        });
    } else {
        m_commandPalette->refresh();
    }
    m_commandPalette->show();
    m_commandPalette->raise();
}

bool MainWindow::processBatchFile(const QString& inputPath, const QString& outputPath,
                                  const QStringList& operations, const QSize& resizeSize,
                                  bool keepAspectRatio, const QByteArray& outputFormat,
                                  int outputQuality, bool overwrite,
                                  QString* errorMessage)
{
    return BatchCoordinator::processFile(inputPath, outputPath, operations, resizeSize,
                                         keepAspectRatio, outputFormat, outputQuality,
                                         overwrite, errorMessage);
}

void MainWindow::quickExportDocumentPng()
{
    if (!m_document)
        return;
    if (m_exportInProgress) {
        showToast(i18nText("export.progressBusy", "Export in progress"));
        return;
    }

    QString defaultName = QStringLiteral("document");
    if (!m_currentFilePath.isEmpty())
        defaultName = QFileInfo(m_currentFilePath).completeBaseName();
    defaultName = ExportCoordinator::sanitizeFileStem(defaultName, QStringLiteral("document"));

    const QString exportDir = initialExportDir();
    const QString directPath = QDir(exportDir).filePath(
        defaultName + QStringLiteral(".png"));

    const ExportSettings settings = ExportCoordinator::quickPngSettings();

    // Um clique quando o destino ainda não existe. Se a escrita falhar, o
    // callback volta ao diálogo como antes, mas sem bloquear a codificação.
    if (!QFileInfo::exists(directPath)) {
        startRasterExport(settings, directPath,
                          [this](const QString& error) {
            qWarning() << "Quick export directo falhou:" << error;
            quickExportDocumentPngViaDialog();
        });
        return;
    }

    quickExportDocumentPngViaDialog();
}

void MainWindow::quickExportDocumentPngViaDialog()
{
    if (!m_document || m_exportInProgress)
        return;

    QString defaultName = QStringLiteral("document");
    if (!m_currentFilePath.isEmpty())
        defaultName = QFileInfo(m_currentFilePath).completeBaseName();
    defaultName = ExportCoordinator::sanitizeFileStem(defaultName, QStringLiteral("document"));
    const QString defaultPath = QDir(initialExportDir()).filePath(
        defaultName + QStringLiteral(".png"));
    const QString path = QFileDialog::getSaveFileName(
        this,
        m_i18n ? m_i18n->t("editor", "export.quickPng")
               : QStringLiteral("Save PNG Copy"),
        defaultPath, QStringLiteral("PNG (*.png)"));
    if (path.isEmpty())
        return;

    const ExportSettings settings = ExportCoordinator::quickPngSettings();
    startRasterExport(settings, withPngSuffix(path));
}

void MainWindow::quickExportLayerPng(const LayerId& id)
{
    if (!m_document || id.isNull())
        return;
    if (m_exportInProgress) {
        showToast(i18nText("export.progressBusy", "Export in progress"));
        return;
    }

    const auto* layer = m_document->findLayer(id);
    if (!layer)
        return;

    QString defaultName = layer->name.trimmed();
    if (defaultName.isEmpty())
        defaultName = QStringLiteral("layer");
    defaultName = ExportCoordinator::sanitizeFileStem(defaultName, QStringLiteral("layer"));
    const QString defaultPath = QDir(initialExportDir()).filePath(
        defaultName + QStringLiteral(".png"));
    const QString path = QFileDialog::getSaveFileName(
        this,
        m_i18n ? m_i18n->t("common", "panel.quickExportPng")
               : QStringLiteral("Quick Export as PNG"),
        defaultPath, QStringLiteral("PNG (*.png)"));
    if (path.isEmpty())
        return;

    const ExportSettings settings = ExportCoordinator::quickPngSettings(true, id);
    startRasterExport(settings, withPngSuffix(path));
}

void MainWindow::flipLayer(bool horizontal)
{
    if (!m_document || m_selectedId.isNull())
        return;
    LayerOperations::flip(*m_document, m_history.get(), m_selectedId, horizontal);
}

void MainWindow::rotateLayer(double degrees)
{
    if (!m_document || m_selectedId.isNull())
        return;
    LayerOperations::rotate(*m_document, m_history.get(), m_selectedId, degrees);
}

void MainWindow::openImageSizeDialog()
{
    if (!m_document || !m_history)
        return;
    ImageSizeDialog dialog(m_document, m_i18n, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const ImageResizeOptions options = dialog.options();
    if (options.size == QSize(m_document->width(), m_document->height()))
        return;
    if (!ImageLimits::isSupportedSize(options.size)) {
        showToast(i18nText("document.canvasTooLarge",
                           "Canvas exceeds the 256 MP safety limit."), 4000);
        return;
    }
    auto command = std::make_unique<ResizeImageCommand>(*m_document, options);
    auto* raw = command.get();
    m_history->execute(std::move(command));
    if (!raw->wasApplied() && !raw->error().isEmpty())
        QMessageBox::warning(this, dialog.windowTitle(), raw->error());
}

void MainWindow::openSmartFilterDialog(AdjustmentType type)
{
    if (!m_document || !m_history || m_selectedId.isNull())
        return;
    Layer* layer = m_document->findLayer(m_selectedId);
    if (!layer || layer->type() != LayerType::Image)
        return;
    QString whyNot;
    if (!SelectionOperations::canEditPixels(*m_document, m_selectedId, &whyNot)) {
        statusBar()->showMessage(whyNot, 3000);
        return;
    }
    auto* image = static_cast<ImageLayer*>(layer);
    const QImage source = m_document->assets().decodedImage(image->assetId);
    if (source.isNull())
        return;

    // A prévia é limitada para não executar filtros grandes no thread da UI.
    // Os parâmetros em pixels são convertidos de volta ao tamanho original.
    constexpr int kPreviewMax = 768;
    const QImage preview = source.scaled(QSize(kPreviewMax, kPreviewMax),
                                         Qt::KeepAspectRatio, Qt::SmoothTransformation);
    SmartFilterDialog dialog(preview, type, m_i18n, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    SmartFilterRequest request = dialog.request();
    if (!request.valid)
        return;
    const double pixelScale = double(source.width()) / preview.width();
    for (auto& [key, value] : request.params) {
        if (key == QLatin1String("radius") || key == QLatin1String("length")
            || key == QLatin1String("wavelength"))
            value *= pixelScale;
    }
    const QString name = m_i18n ? m_i18n->t("editor", "filters.smartFilter")
                                : QStringLiteral("Smart Filter");
    if (!request.nonDestructive) {
        // O caminho destrutivo usa o executor assíncrono que já converte e
        // aplica a seleção ativa no espaço da camada.
        const AdjustmentType filterType = request.type;
        const AdjustmentParams filterParams = request.params;
        applyImageFilterToActiveLayer(
            [filterType, filterParams](const QImage& bitmap) {
                return applyAdjustmentParameters(bitmap, filterType, filterParams);
            }, name);
        return;
    }
    if (!executeApplySmartFilter(*m_document, m_history.get(), m_selectedId,
                                 request.type, request.params,
                                 request.nonDestructive, name)) {
        statusBar()->showMessage(
            m_i18n ? m_i18n->t("editor", "filters.error.apply")
                   : QStringLiteral("Could not apply the filter."), 3000);
    }
}

void MainWindow::openTransformSelectionDialog()
{
    if (!m_document || m_document->pixelSelection().isNull())
        return;
    TransformSelectionDialog dialog(m_document->pixelSelection(), m_i18n, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    if (!SelectionTransform::apply(*m_document, m_history.get(), dialog.parameters())) {
        statusBar()->showMessage(
            m_i18n ? m_i18n->t("editor", "selection.transformFailed")
                   : QStringLiteral("Could not transform the selection."), 3000);
    }
}

void MainWindow::rotateActiveSelection(double degrees)
{
    if (!m_document || m_document->pixelSelection().isNull())
        return;
    SelectionTransformParameters parameters;
    parameters.rotationDegrees = degrees;
    if (!SelectionTransform::apply(*m_document, m_history.get(), parameters,
                                   QStringLiteral("selection.rotate"))) {
        statusBar()->showMessage(
            m_i18n ? m_i18n->t("editor", "selection.transformFailed")
                   : QStringLiteral("Could not transform the selection."), 3000);
    }
}

void MainWindow::openCanvasSizeDialog()
{
    if (!m_document || !m_history)
        return;

    QDialog dlg(this);
    dlg.setWindowTitle(m_i18n ? m_i18n->t("common", "canvasSize.title")
                               : QStringLiteral("Canvas Size"));

    auto* form = new QFormLayout(&dlg);

    auto* widthSpin = new QSpinBox(&dlg);
    widthSpin->setRange(1, 16384);
    widthSpin->setValue(m_document->width());
    widthSpin->setSuffix(QStringLiteral(" px"));
    form->addRow(m_i18n ? m_i18n->t("common", "canvasSize.width")
                         : QStringLiteral("Width:"), widthSpin);

    auto* heightSpin = new QSpinBox(&dlg);
    heightSpin->setRange(1, 16384);
    heightSpin->setValue(m_document->height());
    heightSpin->setSuffix(QStringLiteral(" px"));
    form->addRow(m_i18n ? m_i18n->t("common", "canvasSize.height")
                         : QStringLiteral("Height:"), heightSpin);

    // Âncora 3×3: a aresta oposta à âncora é a que fica fixa; as camadas
    // deslocam-se pelo offset correspondente.
    auto* anchorCombo = new QComboBox(&dlg);
    static const char* const anchorKeys[] = {
        "canvasSize.anchor.tl", "canvasSize.anchor.tc", "canvasSize.anchor.tr",
        "canvasSize.anchor.ml", "canvasSize.anchor.c",  "canvasSize.anchor.mr",
        "canvasSize.anchor.bl", "canvasSize.anchor.bc", "canvasSize.anchor.br",
    };
    static const double anchorFactors[][2] = {
        {0.0, 0.0}, {0.5, 0.0}, {1.0, 0.0},
        {0.0, 0.5}, {0.5, 0.5}, {1.0, 0.5},
        {0.0, 1.0}, {0.5, 1.0}, {1.0, 1.0},
    };
    for (int i = 0; i < 9; ++i) {
        anchorCombo->addItem(m_i18n ? m_i18n->t("common", anchorKeys[i])
                                    : QString::fromLatin1(anchorKeys[i]),
                             QPointF(anchorFactors[i][0], anchorFactors[i][1]));
    }
    anchorCombo->setCurrentIndex(4); // centro
    form->addRow(m_i18n ? m_i18n->t("common", "canvasSize.anchor")
                         : QStringLiteral("Anchor:"), anchorCombo);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dlg);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() != QDialog::Accepted)
        return;

    const int newW = widthSpin->value();
    const int newH = heightSpin->value();
    if (newW == m_document->width() && newH == m_document->height())
        return;
    if (!ImageLimits::isSupportedSize(QSize(newW, newH))) {
        showToast(i18nText("document.canvasTooLarge",
                           "Canvas exceeds the 256 MP safety limit."), 4000);
        return;
    }
    const QPointF anchor = anchorCombo->currentData().toPointF();
    const QPointF offset((newW - m_document->width()) * anchor.x(),
                         (newH - m_document->height()) * anchor.y());
    m_history->execute(std::make_unique<ResizeCanvasCommand>(
        *m_document, newW, newH, offset));
}

void MainWindow::trimCanvasToContent()
{
    if (!m_document)
        return;

    QString error;
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const QImage composite = renderDocumentForExport(*m_document, 1.0, true, &error);
    QGuiApplication::restoreOverrideCursor();
    if (composite.isNull()) {
        showToast(error.isEmpty()
                      ? i18nText("canvas.trim.failed", "Could not analyze the document content.")
                      : error,
                  5000);
        return;
    }

    const QRect content = ImageProcessing::findAlphaContentBounds(composite);
    if (!content.isValid()) {
        showToast(i18nText("canvas.trim.noContent", "There is no visible content to trim to."));
        return;
    }
    if (content == composite.rect()) {
        showToast(i18nText("canvas.trim.unchanged", "The canvas already fits its content."));
        return;
    }

    const QPointF offset(-content.x(), -content.y());
    if (m_history) {
        m_history->execute(std::make_unique<ResizeCanvasCommand>(
            *m_document, content.width(), content.height(), offset,
            QStringLiteral("canvas.trim")));
    } else {
        m_document->setCanvasSize(content.width(), content.height(), offset);
    }
    showToast(i18nText("canvas.trim.success", "Canvas trimmed to %1 × %2")
                  .arg(content.width()).arg(content.height()));
}

void MainWindow::rotateCanvas(double degrees)
{
    if (!m_document || !m_history)
        return;
    m_history->execute(std::make_unique<RotateCanvasCommand>(*m_document, degrees));
}

void MainWindow::deleteSelectedLayer()
{
    if (!m_document || !m_history) {
        if (m_i18n)
            statusBar()->showMessage(m_i18n->t("editor", "hints.selectLayerFirst"), 3000);
        return;
    }

    QList<LayerId> targets = m_canvas ? m_canvas->selectedLayers() : QList<LayerId>{};
    if (targets.isEmpty() && !m_selectedId.isNull())
        targets.append(m_selectedId);

    if (targets.isEmpty()) {
        // Nada selecionado: em silêncio a tecla Delete parece avariada.
        if (m_i18n)
            statusBar()->showMessage(m_i18n->t("editor", "hints.selectLayerFirst"), 3000);
        return;
    }

    if (targets.size() == 1) {
        const LayerId targetId = targets.first();
        if (LayerOperations::deleteLayer(*m_document, m_history.get(), targetId)) {
            if (m_canvas)
                m_canvas->clearSelection();
            showUndoToast(i18nText("layer.deletedToast", "Layer deleted"));
        } else {
            if (!m_document->findLayer(targetId)) {
                m_selectedId = LayerId();
                if (m_canvas)
                    m_canvas->clearSelection();
            }
        }
        return;
    }

    QSet<LayerId> targetSet;
    for (const LayerId& id : targets) {
        if (!id.isNull())
            targetSet.insert(id);
    }

    auto compound = std::make_unique<CompoundCommand>(QStringLiteral("layer.removeMultiple"));
    QSet<LayerId> seen;
    for (const LayerId& id : targets) {
        if (id.isNull() || seen.contains(id))
            continue;
        seen.insert(id);
        if (!m_document->findLayer(id) || m_document->effectiveLocks(id).all)
            continue;
        // Skip descendants whose ancestor group is already being deleted.
        bool ancestorSelected = false;
        for (GroupLayer* p = m_document->parentOf(id); p != nullptr; p = m_document->parentOf(p->id())) {
            if (targetSet.contains(p->id())) {
                ancestorSelected = true;
                break;
            }
        }
        if (!ancestorSelected)
            compound->addCommand(std::make_unique<RemoveLayerCommand>(*m_document, id));
    }

    if (!compound->isEmpty()) {
        m_history->execute(std::move(compound));
        if (m_canvas)
            m_canvas->clearSelection();
        showUndoToast(i18nText("layer.deletedToast", "Layer deleted"));
    }
}

void MainWindow::setSelectedLayerClipped(bool clipped)
{
    if (!m_document || m_selectedId.isNull())
        return;
    Layer* layer = m_document->findLayer(m_selectedId);
    if (!layer)
        return;

    if (layer->clipped == clipped) {
        if (m_i18n) {
            statusBar()->showMessage(
                clipped ? m_i18n->t("common", "action.clippingMaskAlready")
                        : m_i18n->t("common", "action.noClippingMask"),
                3000);
        }
        return;
    }

    // O Document valida: existe uma camada base visível abaixo? A camada é
    // de ajuste (não pode ser recortada isolada)? Se recusar, avisa.
    // O comando aplica via redo() e fica no histórico para desfazer.
    if (m_history) {
        m_history->execute(std::make_unique<LayerClippedCommand>(
            *m_document, m_selectedId, QStringLiteral("layer.clipped"),
            &Document::setLayerClipped, layer->clipped, clipped));
    } else {
        m_document->setLayerClipped(m_selectedId, clipped);
    }

    // Se o Document recusou, a camada continua sem recorte: avisa e sai.
    const Layer* after = m_document->findLayer(m_selectedId);
    if (after && after->clipped != clipped) {
        if (m_i18n) {
            statusBar()->showMessage(
                m_i18n->t("common", "action.createClippingMaskNoBase"), 5000);
        }
        return;
    }

    if (m_i18n) {
        statusBar()->showMessage(
            clipped ? m_i18n->t("common", "action.clippingMaskCreated")
                    : m_i18n->t("common", "action.clippingMaskReleased"),
            3000);
    }
}

bool MainWindow::saveDocument()
{
    if (!m_docController || !m_document)
        return false;
    if (m_currentFilePath.isEmpty())
        return saveDocumentAs();

    QString error;
    const QImage thumb = generateThumbnail(*m_document);
    if (!m_docController->saveDocument(&error, &thumb)) {
        if (m_i18n)
            QMessageBox::warning(this,
                                 m_i18n->t("common", "dialog.saveError.title"),
                                 error);
        return false;
    }
    if (m_history)
        m_history->markClean();   // emits stateChanged; novo checkpoint limpo
    m_modified = false;
    if (m_currentTab >= 0 && m_currentTab < m_docTabsData.size()) {
        DocumentTab& tab = m_docTabsData[m_currentTab];
        tab.filePath = m_currentFilePath;
        tab.title = QFileInfo(m_currentFilePath).fileName();
        tab.modified = false;
    }
    if (m_autosave)
        m_autosave->discardRecovery();
    // Snapshot de sessão separado do projeto original recém-guardado.
    saveCurrentTabToSlot();
    updateWindowTitle();
    return true;
}

bool MainWindow::saveDocumentAs()
{
    if (!m_i18n || !m_docController || !m_document)
        return false;
    // Pré-preenchimento: vazio por padrão; após abrir uma recuperação como
    // cópia, sugere o arquivo original para o usuário não perder o rastro.
    const QString suggestion = !m_suggestedSavePath.isEmpty()
                                   ? m_suggestedSavePath
                                   : QStringLiteral("untitled.creatorcanvas");
    m_suggestedSavePath.clear();
    QString path = QFileDialog::getSaveFileName(
        this,
        m_i18n->t("common", "dialog.saveAs.title"),
        suggestion,
        QStringLiteral("CreatorCanvas (*.creatorcanvas)"));
    if (path.isEmpty())
        return false;
    if (!path.endsWith(QLatin1String(".creatorcanvas")))
        path += QLatin1String(".creatorcanvas");

    QString error;
    const QImage thumb = generateThumbnail(*m_document);
    if (!m_docController->saveDocumentAs(path, &error, &thumb)) {
        QMessageBox::warning(this,
                             m_i18n->t("common", "dialog.saveError.title"), error);
        return false;
    }
    m_currentFilePath = path;
    m_modified = false;
    if (m_history)
        m_history->markClean();
    if (m_currentTab >= 0 && m_currentTab < m_docTabsData.size()) {
        DocumentTab& tab = m_docTabsData[m_currentTab];
        tab.filePath = path;
        tab.title = QFileInfo(path).fileName();
        tab.modified = false;
    }
    if (m_autosave) {
        m_autosave->discardRecovery();
        m_autosave->setSourcePath(path);
    }
    saveCurrentTabToSlot();
    updateWindowTitle();
    return true;
}

void MainWindow::openDocument()
{
    if (!m_i18n)
        return;
    const QString path = QFileDialog::getOpenFileName(
        this,
        m_i18n->t("common", "dialog.open.title"),
        QString(),
        QStringLiteral("CreatorCanvas (*.creatorcanvas)"));
    if (path.isEmpty())
        return;
    openFromPath(path);
}

void MainWindow::duplicateDocument()
{
    if (!m_document)
        return;

    // Serializa para um ficheiro temporário e volta a carregar: a cópia usa o
    // mesmo caminho de validação do save/load normal, sem um deep-copy paralelo.
    QTemporaryFile temp(QDir::tempPath() + QStringLiteral("/CreatorCanvas-duplicate-XXXXXX.creatorcanvas"));
    if (!temp.open()) {
        showToast(i18nText("document.duplicateFailed", "Could not duplicate the document."), 4000);
        return;
    }
    temp.close();
    QString error;
    if (!cc::saveDocument(*m_document, temp.fileName(), &error)) {
        showToast(error.isEmpty() ? i18nText("document.duplicateFailed", "Could not duplicate the document.") : error, 4000);
        return;
    }
    auto copy = cc::loadDocument(temp.fileName(), &error);
    if (!copy) {
        showToast(error.isEmpty() ? i18nText("document.duplicateFailed", "Could not duplicate the document.") : error, 4000);
        return;
    }

    if (m_autosave)
        m_autosave->discardRecovery();
    attachDocument(std::move(copy));
    updateWindowTitle();
    enterEditor();
    showToast(i18nText("document.duplicated", "Document duplicated as an unsaved copy."), 3000);
}

void MainWindow::revealCurrentInFolder()
{
    QString targetDir;
    if (!m_currentFilePath.isEmpty())
        targetDir = QFileInfo(m_currentFilePath).absolutePath();
    else if (m_settings) {
        const QString last = m_settings->lastExportDir();
        if (!last.isEmpty() && QDir(last).exists())
            targetDir = last;
    }
    if (targetDir.isEmpty())
        targetDir = QDir::homePath();

    if (QDesktopServices::openUrl(QUrl::fromLocalFile(targetDir)))
        showToast(i18nText("file.revealed", "Opened folder: %1").arg(targetDir), 2500);
    else
        showToast(i18nText("file.revealFailed", "Could not open the folder."), 3500);
}

void MainWindow::copyCurrentPath()
{
    QString path = m_currentFilePath;
    if (path.isEmpty() && m_settings)
        path = m_settings->lastExportDir();
    if (path.isEmpty())
        path = QDir::homePath();

    if (QGuiApplication::clipboard())
        QGuiApplication::clipboard()->setText(QDir::toNativeSeparators(path));
    showToast(i18nText("file.pathCopied", "Copied path: %1").arg(path), 2500);
}

void MainWindow::openSampleProjects()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidates;
    const QString configuredDir = qEnvironmentVariable("CC_SAMPLE_PROJECTS_DIR");
    if (!configuredDir.isEmpty())
        candidates << configuredDir;
    candidates << QDir(appDir + QStringLiteral("/../exemplos_projetos")).canonicalPath()
               << QDir(appDir + QStringLiteral("/exemplos_projetos")).canonicalPath()
               << QDir(appDir + QStringLiteral("/../share/creatorcanvas/exemplos_projetos")).canonicalPath()
               << QDir::current().filePath(QStringLiteral("exemplos_projetos"));

    QString examplesDir;
    for (const QString& candidate : candidates) {
        if (!candidate.isEmpty() && QDir(candidate).exists()) {
            examplesDir = QDir(candidate).absolutePath();
            break;
        }
    }
    if (examplesDir.isEmpty())
        examplesDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);

    const QString title = m_i18n
        ? m_i18n->t("editor", QStringLiteral("sampleProjects.title"))
        : QStringLiteral("Open sample project");
    const QString path = QFileDialog::getOpenFileName(
        this, title, examplesDir, QStringLiteral("CreatorCanvas (*.creatorcanvas)"));
    if (path.isEmpty())
        return;
    openFromPath(path);
}

bool MainWindow::confirmDiscardUnsavedChanges()
{
    // Modo suprimido (smoke test, ui-snapshot, testes): nunca abrir modal --
    // era exactamente o que este diálogo fazia, travando a execução headless
    // ao fechar uma janela com documento modificado.
    if (m_suppressStartupInteractions)
        return true;
    if (!m_modified || !m_i18n)
        return true;

    QMessageBox box(this);
    box.setWindowTitle(m_i18n->t("common", "dialog.unsaved.title"));
    box.setText(m_i18n->t("common", "dialog.unsaved.body"));
    QAbstractButton* saveButton =
        box.addButton(m_i18n->t("common", "dialog.unsaved.save"),
                      QMessageBox::AcceptRole);
    QAbstractButton* discardButton =
        box.addButton(m_i18n->t("common", "dialog.unsaved.discard"),
                      QMessageBox::DestructiveRole);
    box.addButton(QMessageBox::Cancel);
    box.exec();

    if (box.clickedButton() == saveButton)
        return saveDocument();
    return box.clickedButton() == discardButton;
}

bool MainWindow::confirmDiscardAllUnsavedChanges(bool* discardUnsaved)
{
    if (discardUnsaved)
        *discardUnsaved = false;
    if (m_suppressStartupInteractions || !m_i18n)
        return true;

    bool inactiveModified = false;
    for (int i = 0; i < m_docTabsData.size(); ++i) {
        if (i != m_currentTab && m_docTabsData[i].modified) {
            inactiveModified = true;
            break;
        }
    }
    if (!m_modified && !inactiveModified)
        return true;

    QMessageBox box(this);
    box.setWindowTitle(m_i18n->t("common", "dialog.unsaved.title"));
    box.setText(m_i18n->t("common", "dialog.unsaved.body"));
    QAbstractButton* saveButton =
        box.addButton(m_i18n->t("common", "dialog.unsaved.save"),
                      QMessageBox::AcceptRole);
    QAbstractButton* discardButton =
        box.addButton(m_i18n->t("common", "dialog.unsaved.discard"),
                      QMessageBox::DestructiveRole);
    box.addButton(QMessageBox::Cancel);
    box.exec();

    if (box.clickedButton() != saveButton && box.clickedButton() != discardButton)
        return false;
    if (box.clickedButton() == discardButton) {
        if (discardUnsaved) *discardUnsaved = true;
        return true;
    }

    // Guardar todas as abas modificadas, não só a actualmente carregada.
    if (m_modified && !saveDocument())
        return false;

    QVector<int> targets;
    for (int i = 0; i < m_docTabsData.size(); ++i) {
        if (i != m_currentTab && m_docTabsData[i].modified)
            targets.push_back(i);
    }
    for (int target : targets) {
        if (target < 0 || target >= m_docTabsData.size() || target == m_currentTab)
            continue;
        switchToTab(target);
        if (m_modified && !saveDocument())
            return false;
    }
    return true;
}

void MainWindow::checkForRecoveryFile()
{
    if (!m_autosave || !m_autosave->hasRecoveryFile())
        return;

    RecoveryDialog dialog(m_i18n, m_autosave->recoveryFilePath(),
                          m_autosave->recoverySourcePath(), this);
    if (dialog.exec() != QDialog::Accepted) {
        // Esc/X NÃO apaga a única cópia do trabalho não salvo — só um
        // descarte explícito remove o arquivo. O diálogo reaparece no
        // próximo início.
        return;
    }

    const auto choice = dialog.userChoice();
    if (choice == RecoveryDialog::Choice::Discard) {
        m_autosave->discardRecovery();
        return;
    }

    QString error;
    auto loaded = loadDocument(m_autosave->recoveryFilePath(), &error);
    if (!loaded) {
        if (m_i18n)
            QMessageBox::warning(this,
                                 m_i18n->t("common", "dialog.openError.title"), error);
        // Recuperação ilegível (corrompida/versão nova): preserva o arquivo
        // renomeado para .corrupt em vez de apagá-lo — o usuário ainda pode
        // resgatar o conteúdo.
        m_autosave->quarantineRecovery();
        return;
    }

    // Procedência: se o arquivo ORIGINAL é mais recente que a recuperação,
    // avisar antes de abrir — salvar a recuperação por cima pode jogar fora
    // trabalho novo (o usuário editou e salvou entre o crash e agora).
    const QString sourcePath = m_autosave->recoverySourcePath();
    if (!sourcePath.isEmpty() && QFileInfo::exists(sourcePath)) {
        const QDateTime srcModified = QFileInfo(sourcePath).lastModified();
        const QDateTime recModified = QFileInfo(m_autosave->recoveryFilePath()).lastModified();
        if (srcModified > recModified) {
            const QString title = m_i18n
                ? m_i18n->t("common", "dialog.recovery.newerTitle")
                : QStringLiteral("O arquivo do projeto é mais recente");
            const QString body = (m_i18n
                ? m_i18n->t("common", "dialog.recovery.newerBody")
                : QStringLiteral("O arquivo \"%1\" foi salvo em %2 — DEPOIS da recuperação (%3). Se você salvar a recuperação por cima dele, pode perder o trabalho mais novo. Continuar com a recuperação?"))
                  .arg(QDir::toNativeSeparators(sourcePath),
                       srcModified.toString(QStringLiteral("dd/MM/yyyy HH:mm:ss")),
                       recModified.toString(QStringLiteral("dd/MM/yyyy HH:mm:ss")));
            const auto answer = QMessageBox::warning(
                this, title, body,
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
            if (answer != QMessageBox::Yes) {
                // Mantém a recuperação no disco e o documento atual intacto.
                return;
            }
        }
    }

    attachDocument(std::move(loaded));
    m_modified = true; // recovered session stays unsaved until explicitly saved
    if (m_docController) {
        m_docController->setModified(true);
    }
    updateWindowTitle();
    enterEditor();

    if (choice == RecoveryDialog::Choice::OpenAsCopy) {
        // Pré-preenche o "Salvar Como" com o arquivo original: conveniente
        // e mantém a trilha de onde veio o conteúdo.
        m_suggestedSavePath = sourcePath;
        saveDocumentAs();
    }
}

void MainWindow::onTransformEdited(const LayerId& id, AffineTransform oldTransform,
                                  AffineTransform newTransform)
{
    if (!m_document || !m_history || id.isNull())
        return;
    Layer* layer = m_document->findLayer(id);
    if (!layer)
        return;
    m_history->execute(std::make_unique<cc::SetLayerTransformCommand>(
        *m_document, id, oldTransform, newTransform));
    if (m_canvas)
        m_canvas->update();
    if (m_docController)
        m_docController->setModified(true);
}

void MainWindow::checkAccessibility()
{
    if (!m_document) return;
    const QVector<AccessibilityFinding> findings = cc::checkAccessibility(*m_document);
    const QString title = m_i18n
        ? m_i18n->t("editor", QStringLiteral("accessibility.title"))
        : QStringLiteral("Accessibility check");
    if (findings.isEmpty()) {
        const QString message = m_i18n
            ? m_i18n->t("editor", QStringLiteral("accessibility.ok"))
            : QStringLiteral("No basic accessibility issues found.");
        QMessageBox::information(this, title, message);
        return;
    }

    QStringList lines;
    for (const AccessibilityFinding& finding : findings) {
        QString message = m_i18n
            ? m_i18n->t("editor", finding.messageKey)
            : finding.messageKey;
        if (!finding.detail.isEmpty())
            message = message.arg(finding.detail);
        lines << QStringLiteral("%1 — %2").arg(finding.layerName, message);
    }
    const QString summary = m_i18n
        ? m_i18n->t("editor", QStringLiteral("accessibility.summary")).arg(findings.size())
        : QStringLiteral("%1 finding(s)").arg(findings.size());
    QMessageBox::warning(this, title, summary + QStringLiteral("\n\n") + lines.join(QLatin1Char('\n')));
}

void MainWindow::applySimpleWorkspace()
{
    if (m_settings)
        m_settings->setAdvancedModeEnabled(false);
    m_advancedMode = false;
    if (m_toggleAdvancedModeAction)
        m_toggleAdvancedModeAction->setChecked(false);

    // Workspace leve: canvas + layers + image inspector; extras só sob pedido.
    if (m_layersDock) m_layersDock->show();
    if (m_imageDock) m_imageDock->show();
    if (m_textDock) m_textDock->hide();
    if (m_shapeDock) m_shapeDock->hide();
    if (m_frameDock) m_frameDock->hide();
    if (m_historyDock) m_historyDock->hide();
    if (m_navigatorDock) m_navigatorDock->hide();
    if (m_swatchesDock) m_swatchesDock->hide();

    if (m_toggleLayersDockAction) m_toggleLayersDockAction->setChecked(true);
    if (m_toggleImageDockAction) m_toggleImageDockAction->setChecked(true);
    if (m_toggleTextDockAction) m_toggleTextDockAction->setChecked(false);
    if (m_toggleShapeDockAction) m_toggleShapeDockAction->setChecked(false);
    if (m_toggleHistoryAction) m_toggleHistoryAction->setChecked(false);
    if (m_toggleNavigatorAction) m_toggleNavigatorAction->setChecked(false);
    if (m_toggleSwatchesAction) m_toggleSwatchesAction->setChecked(false);
    if (m_toggleToolsBarAction) m_toggleToolsBarAction->setChecked(true);
    if (m_toggleRightPanelAction) m_toggleRightPanelAction->setChecked(true);

    applyAdvancedMode();
}

void MainWindow::applyAdvancedMode()
{
    // Ponto único onde as features profissionais se ligam ao modo.
    // Ajustes profissionais (sombras/realces, vinheta, misturador de canais
    // e mapa de gradiente) só aparecem no menu em modo avançado — o
    // essencial (brilho/contraste, matiz, inverter, posterizar, threshold,
    // níveis e curvas) está sempre disponível.
    static const int kAdvancedAdjustmentIndices[] = {2, 3, 9, 10};
    for (int i : kAdvancedAdjustmentIndices) {
        if (i < m_adjustmentActions.size() && m_adjustmentActions[i])
            m_adjustmentActions[i]->setVisible(m_advancedMode);
    }

    if (m_toolVectorNodesAction)
        m_toolVectorNodesAction->setVisible(true);

    // Refine Edge só faz sentido com selecção e em modo avançado.
    if (m_refineEdgeAction)
        m_refineEdgeAction->setVisible(m_advancedMode);

    // Inspectores: secções profissionais só em modo avançado.
    if (m_imageInspector)
        m_imageInspector->setAdvancedMode(m_advancedMode);
    if (m_shapeInspector)
        m_shapeInspector->setAdvancedMode(m_advancedMode);

    updateResponsiveLayout();
}

void MainWindow::openRefineEdge()
{
    if (!m_document)
        return;
    const QImage selection = m_document->pixelSelection();
    if (selection.isNull()) {
        QMessageBox::information(this, QStringLiteral("Refinar Borda"),
                                 QStringLiteral("Faça primeiro uma selecção (marquee, varinha ou scissors)."));
        return;
    }

    RefineEdgeDialog dlg(selection, m_i18n, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const QImage refined = dlg.refinedSelection();
    if (refined.isNull())
        return;

    const QString cmdName = m_i18n ? m_i18n->t("editor", "canvas.command.refineEdge")
                                   : QStringLiteral("Refine Edge");
    cc::executeSetPixelSelection(*m_document, m_history.get(), std::move(refined), cmdName);
    if (m_canvas)
        m_canvas->update();
}

void MainWindow::createDocumentCheckpoint()
{
    if (!m_document || !m_history) return;
    const QString title = m_i18n
        ? m_i18n->t("editor", QStringLiteral("checkpoint.createTitle"))
        : QStringLiteral("Create document checkpoint");
    bool nameOk = false;
    QString name = QInputDialog::getText(
        this, title,
        m_i18n ? m_i18n->t("editor", QStringLiteral("checkpoint.name"))
               : QStringLiteral("Checkpoint name:"),
        QLineEdit::Normal, QStringLiteral("Checkpoint"), &nameOk);
    if (!nameOk) return; // cancelled
    name = name.trimmed();
    if (name.isEmpty()) name = QStringLiteral("Checkpoint");

    auto command = std::make_unique<CreateDocumentVersionCommand>(*m_document, name);
    auto* raw = command.get();
    m_history->execute(std::move(command));
    if (raw->createdId().isNull()) {
        showToast(m_i18n ? m_i18n->t("editor", QStringLiteral("checkpoint.createFailed"))
                         : QStringLiteral("Could not create checkpoint."), 4000);
        return;
    }
    showToast(m_i18n ? m_i18n->t("editor", QStringLiteral("checkpoint.created")).arg(name)
                     : QStringLiteral("Checkpoint created: %1").arg(name), 3000);
}

void MainWindow::restoreDocumentCheckpoint()
{
    if (!m_document || !m_history) return;
    const std::vector<Document::DocumentVersion> versions = m_document->documentVersions();
    if (versions.empty()) {
        showToast(m_i18n ? m_i18n->t("editor", QStringLiteral("checkpoint.none"))
                         : QStringLiteral("No checkpoints yet."), 3000);
        return;
    }

    QStringList labels;
    for (const Document::DocumentVersion& version : versions) {
        QString label = version.name.trimmed().isEmpty()
            ? QStringLiteral("Checkpoint") : version.name;
        if (version.createdAt.isValid())
            label += QStringLiteral(" — ") + version.createdAt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        labels << label;
    }

    bool ok = false;
    const QString selected = QInputDialog::getItem(
        this,
        m_i18n ? m_i18n->t("editor", QStringLiteral("checkpoint.restoreTitle"))
               : QStringLiteral("Restore checkpoint"),
        m_i18n ? m_i18n->t("editor", QStringLiteral("checkpoint.choose"))
               : QStringLiteral("Choose checkpoint:"),
        labels, labels.size() - 1, false, &ok);
    if (!ok || selected.isEmpty()) return;
    const int index = labels.indexOf(selected);
    if (index < 0 || index >= static_cast<int>(versions.size())) return;

    m_history->execute(std::make_unique<RestoreDocumentVersionCommand>(
        *m_document, versions[static_cast<size_t>(index)].id));
    showToast(m_i18n ? m_i18n->t("editor", QStringLiteral("checkpoint.restored")).arg(versions[static_cast<size_t>(index)].name)
                     : QStringLiteral("Checkpoint restored."), 3000);
}

void MainWindow::openLayerComps()
{
    if (!m_document)
        return;
    LayerCompsDialog dlg(*m_document, m_history.get(), m_i18n, this);
    dlg.exec();
}

void MainWindow::openWebSlices()
{
    if (!m_document)
        return;
    WebSlicesDialog dlg(*m_document, m_history.get(), m_selectedId, m_i18n, this, m_advancedMode);
    dlg.exec();
}

void MainWindow::openAdjustments(cc::AdjustmentType type)
{
    if (!m_canvas || !m_document || m_selectedId.isNull())
        return;
    Layer* layer = m_document->findLayer(m_selectedId);
    if (!layer || layer->type() != LayerType::Image)
        return;
    const auto* img = static_cast<ImageLayer*>(layer);
    const QImage src = m_document->assets().decodedImage(img->assetId);
    if (src.isNull())
        return;

    cc::AdjustmentsDialog dlg(src, type, m_i18n, this, m_advancedMode);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const cc::AdjustmentRequest req = dlg.request();
    if (!req.valid)
        return;

    const QString cmdName = m_i18n ? m_i18n->t("editor", "canvas.command.adjustment")
                                   : QStringLiteral("Adjustment");
    if (cc::executeApplyAdjustment(*m_document, m_history.get(), m_selectedId, req.type,
                                   req.params, req.nonDestructive, cmdName)) {
        if (m_canvas)
            m_canvas->update();
        if (m_imageInspector)
            m_imageInspector->setSelectedLayer(m_selectedId);
        updateWindowTitle();
    }
}

void MainWindow::zoomToSelection()
{
    if (!m_canvas || !m_document)
        return;

    QRectF target;
    if (!m_selectedId.isNull()) {
        if (const Layer* layer = m_document->findLayer(m_selectedId))
            target = layer->transform.matrix(layer->contentBounds()).mapRect(layer->contentBounds());
    }
    if (target.isEmpty()) {
        const QImage selection = m_document->pixelSelection();
        if (!selection.isNull()) {
            int minX = selection.width(), minY = selection.height(), maxX = -1, maxY = -1;
            for (int y = 0; y < selection.height(); ++y) {
                for (int x = 0; x < selection.width(); ++x) {
                    if (qAlpha(selection.pixel(x, y)) > 0) {
                        minX = qMin(minX, x); maxX = qMax(maxX, x);
                        minY = qMin(minY, y); maxY = qMax(maxY, y);
                    }
                }
            }
            if (maxX >= 0) {
                const QRectF local(minX, minY, maxX - minX + 1, maxY - minY + 1);
                if (m_document->pixelSelectionSpace() == SelectionSpace::Document)
                    target = local;
                else if (const Layer* layer = m_document->findLayer(m_selectedId))
                    target = layer->transform.matrix(local).mapRect(local);
            }
        }
    }
    if (target.isEmpty())
        target = QRectF(0, 0, m_document->width(), m_document->height());

    const double zx = m_canvas->width() / target.width();
    const double zy = m_canvas->height() / target.height();
    const double zoom = qBound(0.1, qMin(zx, zy) * 0.9, 32.0);
    m_canvas->zoomTo(zoom);
    m_canvas->centerOn(target.center());
}

void MainWindow::openSettings()
{
    // Uma única janela não modal: o utilizador pode aplicar, observar o
    // editor e continuar a ajustar sem repetir Abrir → OK → Abrir.
    if (!m_settingsDialog) {
        m_settingsDialog = new SettingsDialog(m_i18n, m_settings, this);
        m_settingsDialog->setAttribute(Qt::WA_DeleteOnClose);
    }
    m_settingsDialog->show();
    m_settingsDialog->raise();
    m_settingsDialog->activateWindow();
}

void MainWindow::showToast(const QString& text, int msec)
{
    if (text.isEmpty() || !m_toastLabel)
        return;
    // Chip proprio (nao a area de mensagens): nao colide com as dicas longas
    // de ferramentas e do idle coach.
    m_toastLabel->setText(text);
    m_toastTimer.start(qMax(500, msec));
}

void MainWindow::showUndoToast(const QString& text, int msec)
{
    if (text.isEmpty())
        return;
    // Tosta destrutiva: confirma o que aconteceu E oferece DESFAZER, em vez
    // de um dialogo modal que interrompe. Desaparece sozinho.

    m_toastLabel->setText(text);
    if (m_toastUndo) {
        m_toastUndo->deleteLater();
        m_toastUndo = nullptr;
    }
    m_toastUndo = new QToolButton(this);
    m_toastUndo->setObjectName(QStringLiteral("ToastUndo"));
    m_toastUndo->setText(i18nText("history.undo", "Undo"));
    m_toastUndo->setToolTip(i18nText("history.undoShortcut", "Undo (Ctrl+Z)"));
    connect(m_toastUndo, &QToolButton::clicked, this, [this] {
        if (m_history)
            m_history->undo();
        m_toastTimer.stop();
        if (m_toastUndo) {
            m_toastUndo->deleteLater();
            m_toastUndo = nullptr;
        }
        if (m_toastLabel)
            m_toastLabel->clear();
    });
    if (statusBar())
        statusBar()->insertPermanentWidget(1, m_toastUndo);
    m_toastTimer.start(qMax(500, msec));
}

void MainWindow::showPersistentStatus(const QString& msg)
{
    // Mensagem que fica até ser dispensada (✕) ou substituída: para erros
    // que exigem decisão do utilizador (critique F9).
    m_persistentStatusText = msg;
    statusBar()->showMessage(msg, 0);
    if (m_statusClearBtn)
        m_statusClearBtn->show();
}

void MainWindow::captureStatusMsgLabel()
{
    if (m_statusMsgLabel)
        return;
    const QSet<QLabel*> permanent = {m_savedStateLabel, m_docInfoLabel, m_positionLabel,
                                     m_languageLabel, m_versionLabel, m_toastLabel,
                                     m_exportProgressLabel};
    for (QLabel* lbl : statusBar()->findChildren<QLabel*>()) {
        if (!permanent.contains(lbl) && lbl->objectName() != QStringLiteral("StatusChip")
            && lbl->objectName() != QStringLiteral("ToastLabel")) {
            m_statusMsgLabel = lbl;
            break;
        }
    }
    if (m_statusMsgLabel)
        m_statusMsgLabel->installEventFilter(this);
}

void MainWindow::elideStatusMessage()
{
    if (!m_statusMsgLabel)
        return;
    const int w = m_statusMsgLabel->width();
    const QString shown = w > 4
        ? m_statusMsgLabel->fontMetrics().elidedText(m_statusFullText, Qt::ElideRight, w)
        : m_statusFullText;
    if (m_statusMsgLabel->text() != shown)
        m_statusMsgLabel->setText(shown);
    m_statusMsgLabel->setToolTip(m_statusFullText);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_statusMsgLabel && event->type() == QEvent::Resize)
        elideStatusMessage();
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::updateWindowTitle()
{
    QString title = m_i18n ? m_i18n->t("common", "app.title")
                           : QStringLiteral("CreatorCanvas");
    if (!m_currentFilePath.isEmpty())
        title += QStringLiteral(" - ")
                 + QFileInfo(m_currentFilePath).fileName();
    if (m_modified)
        title += QStringLiteral(" *");
    setWindowTitle(title);

    if (m_savedStateLabel) {
        const bool saved = !m_modified;
        QString savedText = m_i18n
            ? m_i18n->t("common", saved ? "statusbar.saved" : "statusbar.unsaved")
            : QString();
        if (saved)
            savedText += QStringLiteral(" · ") + (m_currentFilePath.isEmpty()
                ? (m_i18n ? m_i18n->t("common", "statusbar.untitled") : QStringLiteral("Untitled"))
                : QFileInfo(m_currentFilePath).fileName());
        m_savedStateLabel->setText(savedText);
    }

    if (m_docInfoLabel) {
        if (m_document && m_document->width() > 0 && m_document->height() > 0) {
            const int w = m_document->width();
            const int h = m_document->height();
            const int g = std::gcd(w, h);
            m_docInfoLabel->setText(QStringLiteral("%1 × %2 · %3:%4")
                                        .arg(w).arg(h).arg(g > 0 ? w / g : w).arg(g > 0 ? h / g : h));
            m_docInfoLabel->setVisible(true);
        } else {
            m_docInfoLabel->setVisible(false);
        }
    }
}

void MainWindow::updateZoomLabel()
{
    if (!m_i18n || !m_zoomButton)
        return;
    m_zoomButton->setText(m_i18n->t("common", "statusbar.zoom")
                             .arg(QString::number(m_currentZoom * 100.0,
                                                  'f', 0))
                         + QStringLiteral(" ▾"));
    m_zoomButton->setToolTip(m_i18n->t("common", "statusbar.zoomOptionsTooltip"));
    m_zoomButton->setAccessibleName(m_i18n->t("common", "statusbar.zoomOptions"));
}

void MainWindow::updatePositionLabel(const QPointF& documentPos)
{
    m_lastCursorPos = documentPos;
    if (!m_i18n || !m_positionLabel)
        return;
    QString text = m_i18n->t("common", "statusbar.position")
                       .arg(QString::number(documentPos.x(), 'f', 0),
                            QString::number(documentPos.y(), 'f', 0));
    // Info: cor do píxel sob o cursor na camada de imagem ativa (aproximação
    // pela transform da própria camada; grupos aninhados ficam de fora).
    if (m_document && !m_selectedId.isNull()) {
        if (const auto* img = dynamic_cast<const ImageLayer*>(
                m_document->findLayer(m_selectedId))) {
            bool invertible = false;
            const QTransform toLocal =
                img->transform.matrix(img->contentBounds()).inverted(&invertible);
            if (invertible) {
                const QPointF local = toLocal.map(documentPos);
                const QImage bmp = m_document->assets().decodedImage(img->assetId);
                if (!bmp.isNull()
                    && QRectF(QPointF(0, 0), bmp.size()).contains(local)) {
                    const QColor c = bmp.pixelColor(
                        qBound(0, int(local.x()), bmp.width() - 1),
                        qBound(0, int(local.y()), bmp.height() - 1));
                    text += QStringLiteral("  |  %1 A%2")
                                .arg(c.name(QColor::HexRgb)).arg(c.alpha());
                }
            }
        }
    }
    m_positionLabel->setText(text);
}

void MainWindow::newGuide()
{
    if (!m_document)
        return;
    const QString hText = m_i18n ? m_i18n->t("editor", "guides.horizontal")
                                 : QStringLiteral("Horizontal");
    const QString vText = m_i18n ? m_i18n->t("editor", "guides.vertical")
                                 : QStringLiteral("Vertical");
    const QString title = m_i18n ? m_i18n->t("editor", "guides.new")
                                  : QStringLiteral("New Guide");

    bool ok = false;
    const QString orient = QInputDialog::getItem(
        this, title,
        m_i18n ? m_i18n->t("editor", "guides.orientation") : QStringLiteral("Orientation:"),
        {hText, vText}, 0, false, &ok);
    if (!ok)
        return;

    const double maxPos = m_document->width() + m_document->height();
    const double pos = QInputDialog::getDouble(
        this, title,
        m_i18n ? m_i18n->t("editor", "guides.position") : QStringLiteral("Position (px):"),
        orient == hText ? m_lastCursorPos.y() : m_lastCursorPos.x(),
        0.0, maxPos, 1, &ok);
    if (!ok)
        return;

    Guide g;
    g.horizontal = (orient == hText);
    g.position = pos;
    m_document->addGuide(g);
}

void MainWindow::retranslateUi()
{
    if (!m_i18n)
        return;

    if (m_actions)
        m_actions->retranslate(m_i18n);
    if (m_menuBuilder)
        m_menuBuilder->retranslate(m_i18n);

    if (m_layersDock)
        m_layersDock->setWindowTitle(m_i18n->t("common", "panel.layers"));
    if (m_textDock)
        m_textDock->setWindowTitle(m_i18n->t("editor", "text.title"));
    if (m_shapeDock)
        m_shapeDock->setWindowTitle(m_i18n->t("editor", "shape.title"));
    if (m_imageDock)
        m_imageDock->setWindowTitle(m_i18n->t("common", "panel.image"));
    if (m_frameDock)
        m_frameDock->setWindowTitle(m_i18n->t("editor", "layer.frame"));
    if (m_historyDock)
        m_historyDock->setWindowTitle(m_i18n->t("common", "panel.history"));
    if (m_onboardingDock)
        m_onboardingDock->setWindowTitle(m_i18n->t("editor", "onboarding.title"));
    if (m_navigatorDock)
        m_navigatorDock->setWindowTitle(m_i18n->t("common", "panel.navigator"));
    if (m_swatchesDock)
        m_swatchesDock->setWindowTitle(m_i18n->t("common", "panel.swatches"));

    if (m_toolOptionsBarWidget)
        m_toolOptionsBarWidget->retranslateUi();
    if (m_transformBar)
        m_transformBar->setI18n(m_i18n);

    // As dicas de iniciante vivem fora do sistema de tradução dos docks.
    showBeginnerTipsBar();
    if (m_canvasEmptyHint && m_canvasEmptyHint->isVisible())
        updateCanvasEmptyHint();

    updateZoomLabel();
    updatePositionLabel(m_lastCursorPos);

    m_versionLabel->setText(
        m_i18n->t("common", "statusbar.version")
            .arg(QApplication::applicationVersion()));
    m_languageLabel->setText(
        m_i18n->t("common", "statusbar.language")
            .arg(m_i18n->displayName(m_i18n->currentLanguage())));

    updateWindowTitle();
}

} // namespace cc
