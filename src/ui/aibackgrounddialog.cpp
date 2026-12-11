#include "aibackgrounddialog.h"

#include "designtokens.h"
#include "themeicons.h"
#include "core/image/BackgroundRemover.h"
#include "localization/i18nservice.h"
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QMenu>
#include <QScreen>
#include <QToolButton>
#include <QVBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QSlider>
#include <QColorDialog>
#include <QComboBox>
#include <QProgressBar>
#include <QThread>
#include <QTimer>
#include <QFileInfo>
#include <QFileDialog>
#include <QMessageBox>
#include <QPointer>
#include <QCoreApplication>
#include <QTabWidget>

namespace cc {

AiBackgroundDialog::AiBackgroundDialog(const QImage& sourceImage, I18nService* i18n,
                                       QWidget* parent, bool autoRunInference,
                                       bool selectionMode)
    : QDialog(parent),
      m_originalImage(sourceImage),
      m_i18n(i18n)
    , m_selectionMode(selectionMode)
    , m_cancelFlag(std::make_shared<std::atomic<bool>>(false))
{
    setWindowTitle(m_i18n
        ? m_i18n->t("editor", m_selectionMode ? "aiBackground.titleSelection" : "aiBackground.title")
        : QStringLiteral("Remoção de Fundo com IA - CreatorCanvas"));
    // Precisa caber em 800x520 (mínimo real do app). O mínimo do diálogo
    // era 920x640 — maior que a janela, cortando prévia e botões.
    setMinimumSize(560, 380);
    setSizeGripEnabled(true);
    const QScreen* screen = parentWidget() ? parentWidget()->screen()
                                           : QGuiApplication::primaryScreen();
    const QRect available = screen ? screen->availableGeometry()
                                   : QRect(0, 0, 1280, 800);
    resize(qBound(560, qMin(1000, available.width() - 32), available.width()),
           qBound(380, qMin(700, available.height() - 48), available.height()));

    setupUi();

    m_editCanvas->setImage(m_originalImage, QImage());

    // Inicia o recorte com IA automaticamente ao abrir a janela
    if (autoRunInference)
        QTimer::singleShot(150, this, &AiBackgroundDialog::runAiInference);
}

AiBackgroundDialog::~AiBackgroundDialog()
{
    if (m_cancelFlag)
        m_cancelFlag->store(true);
    // O worker captura o flag por valor (shared_ptr): mesmo que este wait
    // estoure o tempo, ele NUNCA lê memória do diálogo destruído.
    if (m_workerThread && m_workerThread->isRunning())
        m_workerThread->wait(2000);
}

void AiBackgroundDialog::reject()
{
    if (m_cancelFlag)
        m_cancelFlag->store(true);
    QDialog::reject();
}

void AiBackgroundDialog::closeEvent(QCloseEvent* event)
{
    if (m_cancelFlag)
        m_cancelFlag->store(true);
    QDialog::closeEvent(event);
}

void AiBackgroundDialog::setupUi()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 12, 12, 12);
    mainLayout->setSpacing(10);

    const bool darkUi = palette().color(QPalette::Window).value() < 128;

    // --- Abas Superiores de Controle (IA ou Remoção por Cor) ---
    auto* tabWidget = new QTabWidget(this);
    tabWidget->setStyleSheet(QStringLiteral(
        "QTabWidget::pane { border: 1px solid %1; border-radius: 8px; background-color: %2; }"
        "QTabBar::tab { background: %3; color: %4; padding: 6px 14px; border-top-left-radius: 6px; border-top-right-radius: 6px; margin-right: 2px; font-weight: bold; }"
        "QTabBar::tab:selected { background: %2; color: #3b82f6; border-bottom: 2px solid #3b82f6; }"
    ).arg(darkUi ? "#2b303c" : "#d9dee7",
          darkUi ? "#202227" : "#ffffff",
          darkUi ? "#181a1f" : "#eef2f7",
          darkUi ? "#9eabba" : "#64748b"));

    // Aba 1: Inteligência Artificial (Rede Neural)
    auto* aiTab = new QWidget(this);
    auto* topLayout = new QGridLayout(aiTab);
    topLayout->setContentsMargins(12, 8, 12, 8);
    topLayout->setHorizontalSpacing(10);
    topLayout->setVerticalSpacing(6);
    topLayout->setColumnStretch(1, 1);

    auto* modelLabel = new QLabel(m_i18n ? m_i18n->t("editor", "aiBackground.model") : QStringLiteral("Modelo de IA:"), this);
    modelLabel->setStyleSheet(QStringLiteral("font-weight: bold; color: %1;").arg(darkUi ? "#E0E0E0" : "#1f2937"));
    topLayout->addWidget(modelLabel, 0, 0);

    m_modelCombo = new QComboBox(this);

    // Modelo leve PRIMEIRO (u2netp, ~4.5 MB / entrada 320px, ~5x mais rápido
    // que o ISNet de 1024px; a qualidade é suficiente para recorte rápido).
    // Quando disponível torna-se o modelo por defeito; senão fica ainda
    // listado para escolha manual e o findModelPath resolve-o em runtime.
    const QString u2netpPath = BackgroundRemover::findModelPath(QStringLiteral("u2netp.onnx"));
    const bool hasU2netp = !u2netpPath.isEmpty() && QFileInfo::exists(u2netpPath);
    if (hasU2netp) {
        m_modelCombo->addItem(m_i18n ? m_i18n->t("editor", "aiBackground.model.u2netp") : QStringLiteral("U²-Netp (Ultraleve)"), QStringLiteral("u2netp.onnx"));
    }

    const QString isnetPath = BackgroundRemover::findModelPath(QStringLiteral("isnet-general-use.onnx"));
    if (!isnetPath.isEmpty() && QFileInfo::exists(isnetPath)) {
        m_modelCombo->addItem(QStringLiteral("ISNet General (1024px Ultra HD)"), QStringLiteral("isnet-general-use.onnx"));
    }

    const QString u2netPath = BackgroundRemover::findModelPath(QStringLiteral("u2net.onnx"));
    if (!u2netPath.isEmpty() && QFileInfo::exists(u2netPath)) {
        m_modelCombo->addItem(m_i18n ? m_i18n->t("editor", "aiBackground.model.u2net") : QStringLiteral("U²-Net (Alta Precisão)"), QStringLiteral("u2net.onnx"));
    }

    const QString isnetAnimePath = BackgroundRemover::findModelPath(QStringLiteral("isnet-anime.onnx"));
    if (!isnetAnimePath.isEmpty() && QFileInfo::exists(isnetAnimePath)) {
        m_modelCombo->addItem(QStringLiteral("ISNet Anime (Ilustrações)"), QStringLiteral("isnet-anime.onnx"));
    }

    if (!hasU2netp) {
        m_modelCombo->addItem(m_i18n ? m_i18n->t("editor", "aiBackground.model.u2netp") : QStringLiteral("U²-Netp (Ultraleve)"), QStringLiteral("u2netp.onnx"));
    }
    connect(m_modelCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &AiBackgroundDialog::onModelChanged);
    topLayout->addWidget(m_modelCombo, 0, 1);

    m_browseModelBtn = new QPushButton(m_i18n ? m_i18n->t("editor", "aiBackground.browseModel") : QStringLiteral("Procurar..."), this);
    m_browseModelBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: %1; color: %2; padding: 5px 10px; border-radius: 4px; border: 1px solid %3; }"
        "QPushButton:hover { background-color: %4; }"
    ).arg(darkUi ? "#2A2D34" : "#eef2f7",
          darkUi ? "#EEE" : "#1f2937",
          darkUi ? "#3b4252" : "#cbd5e1",
          darkUi ? "#3C3F46" : "#dbeafe"));
    connect(m_browseModelBtn, &QPushButton::clicked, this, &AiBackgroundDialog::onBrowseModel);
    topLayout->addWidget(m_browseModelBtn, 0, 2);

    m_runAiButton = new QPushButton(m_i18n ? m_i18n->t("editor", "aiBackground.runAi") : QStringLiteral("✨ Recortar com IA"), this);
    m_runAiButton->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: #0078D4; color: white; font-weight: bold; padding: 6px 16px; border-radius: 4px; }"
        "QPushButton:hover { background-color: #1084E3; }"
        "QPushButton:disabled { background-color: %1; color: %2; }"
    ).arg(darkUi ? "#3C3F46" : "#e5e7eb", darkUi ? "#888888" : "#6b7280"));
    connect(m_runAiButton, &QPushButton::clicked, this, &AiBackgroundDialog::runAiInference);
    topLayout->addWidget(m_runAiButton, 0, 3);

    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, 0); // Modo indeterminado (busy)
    m_progressBar->setFixedHeight(16);
    m_progressBar->setFixedWidth(140);
    m_progressBar->setVisible(false);
    topLayout->addWidget(m_progressBar, 0, 4);

    auto* bgPreviewLabel = new QLabel(m_i18n ? m_i18n->t("editor", "aiBackground.background") : QStringLiteral("Fundo:"), this);
    bgPreviewLabel->setStyleSheet(QStringLiteral("color: #BBB;"));
    topLayout->addWidget(bgPreviewLabel, 1, 0);

    m_bgColorCombo = new QComboBox(this);
    m_bgColorCombo->addItem(m_i18n ? m_i18n->t("editor", "aiBackground.bg.checker") : QStringLiteral("Xadrez Transparente"));
    m_bgColorCombo->addItem(m_i18n ? m_i18n->t("editor", "aiBackground.bg.white") : QStringLiteral("Branco"));
    m_bgColorCombo->addItem(m_i18n ? m_i18n->t("editor", "aiBackground.bg.black") : QStringLiteral("Preto"));
    connect(m_bgColorCombo, &QComboBox::currentIndexChanged, this, &AiBackgroundDialog::onBgColorChanged);
    topLayout->addWidget(m_bgColorCombo, 1, 1);
    bgPreviewLabel->setVisible(!m_selectionMode);
    m_bgColorCombo->setVisible(!m_selectionMode);

    tabWidget->addTab(aiTab, ThemeIcons::actionSparklesAi(), m_i18n ? m_i18n->t("editor", "aiBackground.tabAi") : QStringLiteral("Inteligência Artificial (IA)"));

    // Aba 2: Remoção por Cor (Solid Color / Pixel Art / Chroma)
    auto* colorTab = new QWidget(this);
    auto* colorLayout = new QVBoxLayout(colorTab);
    colorLayout->setContentsMargins(12, 8, 12, 8);
    colorLayout->setSpacing(6);

    auto* cRow1 = new QHBoxLayout;
    auto* targetColorLabel = new QLabel(m_i18n ? m_i18n->t("editor", "aiBackground.targetColor") : QStringLiteral("Cor Alvo:"), this);
    targetColorLabel->setStyleSheet(QStringLiteral("font-weight: bold; color: %1;").arg(darkUi ? "#E0E0E0" : "#1f2937"));
    cRow1->addWidget(targetColorLabel);

    m_targetColor = BackgroundRemover::detectCornerColor(m_originalImage);

    m_targetColorBtn = new QPushButton(this);
    m_targetColorBtn->setFixedWidth(90);
    auto updateTargetColorUi = [this]() {
        const QString hex = m_targetColor.name().toUpper();
        const int lum = (m_targetColor.red() * 299 + m_targetColor.green() * 587 + m_targetColor.blue() * 114) / 1000;
        const QString textCol = lum > 128 ? QStringLiteral("#000000") : QStringLiteral("#ffffff");
        m_targetColorBtn->setText(hex);
        m_targetColorBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: %1; color: %2; font-weight: bold; border-radius: 4px; padding: 4px 8px; border: 1px solid #555; }"
        ).arg(hex, textCol));
    };
    updateTargetColorUi();
    connect(m_targetColorBtn, &QPushButton::clicked, this, &AiBackgroundDialog::onPickTargetColor);
    cRow1->addWidget(m_targetColorBtn);

    m_detectCornerBtn = new QPushButton(m_i18n ? m_i18n->t("editor", "aiBackground.detectCorner") : QStringLiteral("🎯 Detectar Cantos"), this);
    m_detectCornerBtn->setToolTip(QStringLiteral("Detecta automaticamente a cor predominante nos cantos da imagem"));
    connect(m_detectCornerBtn, &QPushButton::clicked, this, &AiBackgroundDialog::onDetectCornerColor);
    cRow1->addWidget(m_detectCornerBtn);

    cRow1->addStretch();

    m_runColorRemoveBtn = new QPushButton(m_i18n ? m_i18n->t("editor", "aiBackground.runColorRemoval") : QStringLiteral("🎨 Remover Cor de Fundo"), this);
    m_runColorRemoveBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: #2E7D32; color: white; font-weight: bold; padding: 6px 16px; border-radius: 4px; }"
        "QPushButton:hover { background-color: #388E3C; }"
    ));
    connect(m_runColorRemoveBtn, &QPushButton::clicked, this, &AiBackgroundDialog::onRunColorRemoval);
    cRow1->addWidget(m_runColorRemoveBtn);
    colorLayout->addLayout(cRow1);

    auto* cRow2 = new QHBoxLayout;
    auto* tolLabel = new QLabel(m_i18n ? m_i18n->t("editor", "aiBackground.tolerance") : QStringLiteral("Tolerância:"), this);
    cRow2->addWidget(tolLabel);

    m_colorToleranceSlider = new QSlider(Qt::Horizontal, this);
    m_colorToleranceSlider->setRange(0, 100);
    m_colorToleranceSlider->setValue(10);
    m_colorToleranceSlider->setFixedWidth(120);
    cRow2->addWidget(m_colorToleranceSlider);

    m_colorToleranceLabel = new QLabel(QStringLiteral("10%"), this);
    m_colorToleranceLabel->setFixedWidth(36);
    connect(m_colorToleranceSlider, &QSlider::valueChanged, this, [this](int val) {
        m_colorToleranceLabel->setText(QString::number(val) + QStringLiteral("%"));
    });
    cRow2->addWidget(m_colorToleranceLabel);

    cRow2->addSpacing(14);

    m_colorContiguousCheck = new QCheckBox(m_i18n ? m_i18n->t("editor", "aiBackground.contiguous") : QStringLiteral("Contíguo às bordas"), this);
    m_colorContiguousCheck->setChecked(true);
    m_colorContiguousCheck->setToolTip(QStringLiteral("Marcado: remove apenas o fundo conectado às bordas exteriores.\nDesmarcado: remove a cor em toda a imagem."));
    cRow2->addWidget(m_colorContiguousCheck);

    m_colorPixelArtCheck = new QCheckBox(m_i18n ? m_i18n->t("editor", "aiBackground.pixelArt") : QStringLiteral("Preservar Pixel Art / Sprites"), this);
    m_colorPixelArtCheck->setChecked(true);
    m_colorPixelArtCheck->setToolTip(QStringLiteral("Mantém as bordas nítidas sem suavização (essencial para sprites e pixel art)"));
    cRow2->addWidget(m_colorPixelArtCheck);

    cRow2->addStretch();
    colorLayout->addLayout(cRow2);

    tabWidget->addTab(colorTab, ThemeIcons::actionColorRange(), m_i18n ? m_i18n->t("editor", "aiBackground.tabColor") : QStringLiteral("Remover por Cor (Pixel Art / Sólido)"));

    mainLayout->addWidget(tabWidget);

    // --- Barra de Retoque de Máscara (Pincel) ---
    auto* toolsCard = new QWidget(this);
    toolsCard->setStyleSheet(QStringLiteral(
        "background-color: %1; border: 1px solid %2; border-radius: 6px;"
    ).arg(darkUi ? "#1A1C20" : "#f8fafc", darkUi ? "#2b303c" : "#d9dee7"));
    auto* toolsLayout = new QHBoxLayout(toolsCard);
    toolsLayout->setContentsMargins(10, 6, 10, 6);
    toolsLayout->setSpacing(10);

    // Criar o canvas antes de ligar as acções de retoque. O widget continua a
    // ser adicionado ao layout mais abaixo, mas já existe quando os controlos
    // "Desfazer" e "Repor" criam as respectivas ligações. Conectar a um
    // receptor nulo gerava avisos Qt e deixava estas acções sem efeito.
    m_editCanvas = new MaskEditCanvas(this);
    m_editCanvas->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    auto* toolsHeader = new QLabel(m_i18n ? m_i18n->t("editor", "aiBackground.touchup") : QStringLiteral("Pincel de Retoque:"), this);
    toolsHeader->setStyleSheet(QStringLiteral("color: #888; font-size: 11px; font-weight: bold;"));
    toolsLayout->addWidget(toolsHeader);

    m_restoreBtn = new QPushButton(m_i18n ? m_i18n->t("editor", "aiBackground.restore") : QStringLiteral("🖌️ Restaurar"), this);
    m_restoreBtn->setCheckable(true);
    m_restoreBtn->setChecked(true);
    m_restoreBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; color: %2; padding: 4px 10px; border-radius: 4px; border: 1px solid %3; }"
        "QPushButton:hover { background: %4; }"
        "QPushButton:checked { background: #2E7D32; color: white; font-weight: bold; }"
    ).arg(darkUi ? "#2A2D34" : "#eef2f7",
          darkUi ? "#EEE" : "#1f2937",
          darkUi ? "#3b4252" : "#cbd5e1",
          darkUi ? "#3C3F46" : "#dbeafe"));
    connect(m_restoreBtn, &QPushButton::clicked, this, &AiBackgroundDialog::onModeRestore);
    toolsLayout->addWidget(m_restoreBtn);

    m_eraseBtn = new QPushButton(m_i18n ? m_i18n->t("editor", "aiBackground.erase") : QStringLiteral("🧹 Apagar"), this);
    m_eraseBtn->setCheckable(true);
    m_eraseBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; color: %2; padding: 4px 10px; border-radius: 4px; border: 1px solid %3; }"
        "QPushButton:hover { background: %4; }"
        "QPushButton:checked { background: #C62828; color: white; font-weight: bold; }"
    ).arg(darkUi ? "#2A2D34" : "#eef2f7",
          darkUi ? "#EEE" : "#1f2937",
          darkUi ? "#3b4252" : "#cbd5e1",
          darkUi ? "#3C3F46" : "#dbeafe"));
    connect(m_eraseBtn, &QPushButton::clicked, this, &AiBackgroundDialog::onModeErase);
    toolsLayout->addWidget(m_eraseBtn);

    auto* sizeLabel = new QLabel(m_i18n ? m_i18n->t("editor", "aiBackground.brushSize") : QStringLiteral("Tamanho:"), this);
    sizeLabel->setStyleSheet(QStringLiteral("color: #BBB; font-size: 11px;"));
    toolsLayout->addWidget(sizeLabel);

    m_brushSlider = new QSlider(Qt::Horizontal, this);
    m_brushSlider->setRange(1, 100);
    m_brushSlider->setValue(15);
    m_brushSlider->setMinimumWidth(80);
    m_brushSlider->setMaximumWidth(220);
    toolsLayout->addWidget(m_brushSlider);

    m_brushValLabel = new QLabel(QStringLiteral("15px"), this);
    m_brushValLabel->setFixedWidth(36);
    m_brushValLabel->setStyleSheet(QStringLiteral("color: #888; font-size: 11px;"));
    toolsLayout->addWidget(m_brushValLabel);

    connect(m_brushSlider, &QSlider::valueChanged, this, [this](int val) {
        m_brushValLabel->setText(QString::number(val) + QStringLiteral("px"));
        m_editCanvas->setBrushRadius(val);
    });

    // Desfazer/Restaurar são secundários: menu "⋯" mantém a barra dentro
    // de 800px (antes os dois botões empurravam a linha para fora).
    auto* moreBtn = new QToolButton(this);
    moreBtn->setText(QStringLiteral("\u22EF"));
    moreBtn->setToolTip(m_i18n ? m_i18n->t("editor", "aiBackground.more")
                               : QStringLiteral("More actions"));
    moreBtn->setPopupMode(QToolButton::InstantPopup);
    auto* moreMenu = new QMenu(moreBtn);
    auto* undoAct = moreMenu->addAction(m_i18n ? m_i18n->t("common", "action.undo")
                                               : QStringLiteral("Undo"));
    connect(undoAct, &QAction::triggered, m_editCanvas, &MaskEditCanvas::undo);
    auto* resetAct = moreMenu->addAction(m_i18n ? m_i18n->t("editor", "aiBackground.resetAll")
                                                : QStringLiteral("Reset all"));
    connect(resetAct, &QAction::triggered, m_editCanvas, &MaskEditCanvas::clearEdits);
    moreBtn->setMenu(moreMenu);
    toolsLayout->addWidget(moreBtn);

    toolsLayout->addStretch();
    mainLayout->addWidget(toolsCard);

    // --- Refinamento do recorte: re-aplica o matte SEM nova inferencia ---
    auto* refineCard = new QFrame(this);
    refineCard->setObjectName(QStringLiteral("ToolOptionsBar"));
    auto* refineLayout = new QHBoxLayout(refineCard);
    refineLayout->setContentsMargins(10, 6, 10, 6);
    refineLayout->setSpacing(10);

    auto* refineTitle = new QLabel(m_i18n ? m_i18n->t("editor", "aiBackground.refineTitle") : QStringLiteral("Refinamento do Recorte:"), this);
    refineTitle->setStyleSheet(QStringLiteral("color: #888; font-size: 11px; font-weight: bold;"));
    refineLayout->addWidget(refineTitle);

    auto* cutLabel = new QLabel(m_i18n ? m_i18n->t("editor", "aiBackground.cutLevel") : QStringLiteral("Nível do corte:"), this);
    cutLabel->setStyleSheet(QStringLiteral("color: #BBB; font-size: 11px;"));
    refineLayout->addWidget(cutLabel);

    m_cutSlider = new QSlider(Qt::Horizontal, this);
    m_cutSlider->setRange(20, 80);
    m_cutSlider->setValue(50);
    m_cutSlider->setMinimumWidth(90);
    m_cutSlider->setMaximumWidth(200);
    refineLayout->addWidget(m_cutSlider);

    m_specksCheck = new QCheckBox(m_i18n ? m_i18n->t("editor", "aiBackground.removeSpecks") : QStringLiteral("Limpar manchas"), this);
    m_specksCheck->setChecked(true);
    refineLayout->addWidget(m_specksCheck);

    // Efeitos pós-recorte: Contorno Adesivo & Sombra Projetada
    m_stickerCheck = new QCheckBox(m_i18n ? m_i18n->t("editor", "aiBackground.sticker") : QStringLiteral("Adesivo"), this);
    m_stickerWidthSlider = new QSlider(Qt::Horizontal, this);
    m_stickerWidthSlider->setRange(2, 40);
    m_stickerWidthSlider->setValue(10);
    m_stickerWidthSlider->setFixedWidth(60);
    m_stickerWidthSlider->setEnabled(false);

    m_stickerColorBtn = new QPushButton(this);
    m_stickerColorBtn->setFixedSize(18, 18);
    m_stickerColorBtn->setStyleSheet(QStringLiteral("background-color: white; border: 1px solid #666; border-radius: 3px;"));
    m_stickerColorBtn->setEnabled(false);

    connect(m_stickerCheck, &QCheckBox::toggled, this, [this](bool on) {
        m_stickerWidthSlider->setEnabled(on);
        m_stickerColorBtn->setEnabled(on);
    });
    connect(m_stickerColorBtn, &QPushButton::clicked, this, [this] {
        const QColor c = QColorDialog::getColor(m_stickerColor, this);
        if (c.isValid()) {
            m_stickerColor = c;
            m_stickerColorBtn->setStyleSheet(QStringLiteral("background-color: %1; border: 1px solid #666; border-radius: 3px;").arg(c.name()));
        }
    });

    m_shadowCheck = new QCheckBox(m_i18n ? m_i18n->t("editor", "aiBackground.shadow") : QStringLiteral("Sombra"), this);
    m_shadowBlurSlider = new QSlider(Qt::Horizontal, this);
    m_shadowBlurSlider->setRange(2, 40);
    m_shadowBlurSlider->setValue(10);
    m_shadowBlurSlider->setFixedWidth(60);
    m_shadowBlurSlider->setEnabled(false);
    connect(m_shadowCheck, &QCheckBox::toggled, m_shadowBlurSlider, &QSlider::setEnabled);

    if (!m_selectionMode) {
        refineLayout->addWidget(m_stickerCheck);
        refineLayout->addWidget(m_stickerWidthSlider);
        refineLayout->addWidget(m_stickerColorBtn);
        refineLayout->addWidget(m_shadowCheck);
        refineLayout->addWidget(m_shadowBlurSlider);
    }

    refineLayout->addStretch();

    m_cutSlider->setEnabled(false);
    m_specksCheck->setEnabled(false);
    connect(m_cutSlider, &QSlider::sliderReleased, this, &AiBackgroundDialog::reapplyMatte);
    connect(m_specksCheck, &QCheckBox::toggled, this, &AiBackgroundDialog::reapplyMatte);

    mainLayout->addWidget(refineCard);

    // --- Canvas de Edição e Visualização ---
    // O widget foi criado antes da barra de retoque para que as acções
    // "Desfazer" e "Repor" sejam ligadas a um receptor válido.
    mainLayout->addWidget(m_editCanvas, 1);

    // --- Rodapé: status em linha própria + botões sempre visíveis ---
    auto* footerWidget = new QWidget(this);
    auto* footerV = new QVBoxLayout(footerWidget);
    footerV->setContentsMargins(0, 0, 0, 0);
    footerV->setSpacing(6);
    m_statusLabel = new QLabel(m_i18n
        ? m_i18n->t("editor", m_selectionMode ? "aiBackground.tipSelection" : "aiBackground.tip")
        : QStringLiteral("Tip: brush over the image to restore or erase areas."), this);
    m_statusLabel->setStyleSheet(QStringLiteral("color: #888; font-size: 11px;"));
    m_statusLabel->setWordWrap(true);
    footerV->addWidget(m_statusLabel);

    auto* footerLayout = new QHBoxLayout();
    footerLayout->addStretch();

    auto* cancelBtn = new QPushButton(m_i18n ? m_i18n->t("common", "action.cancel") : QStringLiteral("Cancelar"), this);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    footerLayout->addWidget(cancelBtn);

    auto* applyBtn = new QPushButton(m_i18n
        ? m_i18n->t("editor", m_selectionMode ? "aiBackground.applySelection" : "aiBackground.apply")
        : QStringLiteral("✓ Aplicar ao Canvas"), this);
    applyBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: %1; color: white; font-weight: bold; padding: 6px 18px; border-radius: 4px; }"
        "QPushButton:hover { background-color: %2; }"
    ).arg(Design::Success().name(), Design::SuccessHover().name()));
    connect(applyBtn, &QPushButton::clicked, this, &QDialog::accept);
    footerLayout->addWidget(applyBtn);

    footerV->addLayout(footerLayout);
    mainLayout->addWidget(footerWidget);
}

void AiBackgroundDialog::onModeRestore()
{
    m_restoreBtn->setChecked(true);
    m_eraseBtn->setChecked(false);
    m_editCanvas->setMode(MaskEditCanvas::Restore);
}

void AiBackgroundDialog::onModeErase()
{
    m_eraseBtn->setChecked(true);
    m_restoreBtn->setChecked(false);
    m_editCanvas->setMode(MaskEditCanvas::Erase);
}

void AiBackgroundDialog::onModelChanged(int)
{
    runAiInference();
}

void AiBackgroundDialog::onBrowseModel()
{
    const QString title = m_i18n ? m_i18n->t("editor", "aiBackground.selectModelTitle") : QStringLiteral("Selecionar Arquivo de Modelo ONNX");
    const QString path = QFileDialog::getOpenFileName(this, title, QString(), QStringLiteral("ONNX Models (*.onnx);;All Files (*.*)"));
    if (path.isEmpty())
        return;

    const QFileInfo fi(path);
    const QString displayName = fi.fileName();

    int existingIdx = -1;
    for (int i = 0; i < m_modelCombo->count(); ++i) {
        if (m_modelCombo->itemData(i).toString() == path) {
            existingIdx = i;
            break;
        }
    }

    if (existingIdx >= 0) {
        m_modelCombo->setCurrentIndex(existingIdx);
    } else {
        m_modelCombo->addItem(displayName, path);
        m_modelCombo->setCurrentIndex(m_modelCombo->count() - 1);
    }
}

void AiBackgroundDialog::onBgColorChanged(int index)
{
    switch (index) {
    case 1: m_editCanvas->setBackgroundColor(Qt::white); break;
    case 2: m_editCanvas->setBackgroundColor(Qt::black); break;
    default: m_editCanvas->setBackgroundColor(QColor()); break;
    }
}

void AiBackgroundDialog::runAiInference()
{
    if (m_workerThread && m_workerThread->isRunning())
        return;

    const QString modelData = m_modelCombo->currentData().toString();
    QString modelPath;
    if (QFileInfo::exists(modelData)) {
        modelPath = modelData;
    } else {
        modelPath = BackgroundRemover::findModelPath(modelData);
    }

    if (modelPath.isEmpty() || !QFileInfo::exists(modelPath)) {
        const QMessageBox::StandardButton reply = QMessageBox::warning(
            this,
            m_i18n ? m_i18n->t("editor", "aiBackground.modelNotFound.title") : QStringLiteral("Modelo não encontrado"),
            m_i18n ? m_i18n->t("editor", "aiBackground.modelNotFound.body", {modelData}) : QStringLiteral("Não foi possível encontrar o arquivo do modelo ONNX (%1). Você pode selecionar o arquivo manualmente.").arg(modelData),
            QMessageBox::Open | QMessageBox::Cancel,
            QMessageBox::Open);
        if (reply == QMessageBox::Open) {
            onBrowseModel();
        }
        return;
    }

    m_cancelFlag = std::make_shared<std::atomic<bool>>(false);
    m_runAiButton->setEnabled(false);
    m_modelCombo->setEnabled(false);
    m_browseModelBtn->setEnabled(false);
    m_progressBar->setVisible(true);
    m_statusLabel->setText(m_i18n ? m_i18n->t("editor", "aiBackground.processing") : QStringLiteral("⏳ Processando imagem com a rede neural..."));

    const QImage input = m_originalImage;
    const float cutLevel = m_cutSlider ? m_cutSlider->value() / 100.0f : 0.5f;
    const bool removeSpecks = m_specksCheck ? m_specksCheck->isChecked() : true;
    QPointer<AiBackgroundDialog> self(this);

    const std::shared_ptr<std::atomic<bool>> cancelFlag = m_cancelFlag;
    m_workerThread = QThread::create([self, input, modelPath, cutLevel, removeSpecks, cancelFlag]() {
        // Sessão cacheada por caminho de modelo: reexecutar a inferência não
        // deve pagar o custo de recarregar o ONNX (~178 MB no ISNet) toda vez.
        const auto remover = BackgroundRemover::sharedInstance(modelPath);
        const std::atomic<bool>* cancelPtr = cancelFlag.get();
        MatteOptions options;
        options.cutLevel = cutLevel;
        options.removeSpecks = removeSpecks;
        QImage rawAlpha;
        QString inferenceError;
        QImage result = remover
            ? remover->removeBackground(input, cancelPtr, options, &rawAlpha, &inferenceError)
            : QImage();

        QMetaObject::invokeMethod(qApp, [self, result, rawAlpha, inferenceError, cancelFlag]() {
            if (!self)
                return;
            self->m_progressBar->setVisible(false);
            self->m_runAiButton->setEnabled(true);
            self->m_modelCombo->setEnabled(true);
            self->m_browseModelBtn->setEnabled(true);
            if (cancelFlag->load()) {
                self->m_statusLabel->setText(self->m_i18n ? self->m_i18n->t("editor", "aiBackground.tip") : QStringLiteral("Processamento cancelado ou interrompido."));
                return;
            }
            if (!inferenceError.isEmpty()) {
                self->m_statusLabel->setText(inferenceError);
                return;
            }
            if (result.isNull() || rawAlpha.isNull()) {
                self->m_statusLabel->setText(self->m_i18n
                    ? self->m_i18n->t("editor", "aiBackground.inferenceFailed")
                    : QStringLiteral("Inferência de IA falhou; imagem original preservada."));
                return;
            }

            self->m_processedImage = result;
            self->m_rawAlpha = rawAlpha;
            if (self->m_cutSlider) self->m_cutSlider->setEnabled(true);
            if (self->m_specksCheck) self->m_specksCheck->setEnabled(true);
            self->m_editCanvas->setImage(self->m_originalImage, self->m_processedImage);
            self->m_statusLabel->setText(self->m_i18n
                ? self->m_i18n->t("editor", self->m_selectionMode ? "aiBackground.doneSelection" : "aiBackground.done")
                : QStringLiteral("✓ Recorte concluído!"));
        });
    });

    connect(m_workerThread, &QThread::finished, m_workerThread, &QObject::deleteLater);
    connect(m_workerThread, &QThread::finished, this, [this, worker = m_workerThread]() {
        // QPointer já zera quando o deleteLater roda; só limpa se for ESTE
        // worker — um finished atrasado não pode anular um worker novo e
        // deixar dois Run() concorrentes na mesma sessão ONNX cacheada.
        if (m_workerThread == worker)
            m_workerThread = nullptr;
    });
    m_workerThread->start();
}

void AiBackgroundDialog::reapplyMatte()
{
    if (m_rawAlpha.isNull())
        return;
    MatteOptions options;
    if (m_cutSlider)
        options.cutLevel = m_cutSlider->value() / 100.0f;
    if (m_specksCheck)
        options.removeSpecks = m_specksCheck->isChecked();
    m_processedImage = BackgroundRemover::applyMatte(m_originalImage, m_rawAlpha, options);
    m_editCanvas->setImage(m_originalImage, m_processedImage);
    if (m_statusLabel)
        m_statusLabel->setText(m_i18n ? m_i18n->t("editor", "aiBackground.refineNote")
                                      : QStringLiteral("Ajustes aplicados ao vivo sobre o recorte da IA (edições do pincel são refeitas)."));
}

QImage AiBackgroundDialog::finalImage() const
{
    QImage img = m_editCanvas ? m_editCanvas->getEditedImage() : m_processedImage;
    if (img.isNull())
        return img;

    if (m_stickerCheck && m_stickerCheck->isChecked()) {
        const int w = m_stickerWidthSlider ? m_stickerWidthSlider->value() : 10;
        img = BackgroundRemover::applyStickerOutline(img, w, m_stickerColor);
    }
    if (m_shadowCheck && m_shadowCheck->isChecked()) {
        const int blur = m_shadowBlurSlider ? m_shadowBlurSlider->value() : 10;
        img = BackgroundRemover::applyDropShadow(img, 6, 8, blur, 0.6f);
    }
    return img;
}

QImage AiBackgroundDialog::finalSelection() const
{
    if (!m_selectionMode || !m_editCanvas)
        return {};
    const QImage mask = m_editCanvas->getEditedMask();
    return mask.isNull() ? QImage() : mask.copy();
}

void AiBackgroundDialog::onPickTargetColor()
{
    const QColor col = QColorDialog::getColor(m_targetColor, this, QStringLiteral("Selecionar Cor Alvo"));
    if (col.isValid()) {
        m_targetColor = col;
        if (m_targetColorBtn) {
            const QString hex = m_targetColor.name().toUpper();
            const int lum = (m_targetColor.red() * 299 + m_targetColor.green() * 587 + m_targetColor.blue() * 114) / 1000;
            const QString textCol = lum > 128 ? QStringLiteral("#000000") : QStringLiteral("#ffffff");
            m_targetColorBtn->setText(hex);
            m_targetColorBtn->setStyleSheet(QStringLiteral(
                "QPushButton { background-color: %1; color: %2; font-weight: bold; border-radius: 4px; padding: 4px 8px; border: 1px solid #555; }"
            ).arg(hex, textCol));
        }
    }
}

void AiBackgroundDialog::onDetectCornerColor()
{
    m_targetColor = BackgroundRemover::detectCornerColor(m_originalImage);
    if (m_targetColorBtn) {
        const QString hex = m_targetColor.name().toUpper();
        const int lum = (m_targetColor.red() * 299 + m_targetColor.green() * 587 + m_targetColor.blue() * 114) / 1000;
        const QString textCol = lum > 128 ? QStringLiteral("#000000") : QStringLiteral("#ffffff");
        m_targetColorBtn->setText(hex);
        m_targetColorBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: %1; color: %2; font-weight: bold; border-radius: 4px; padding: 4px 8px; border: 1px solid #555; }"
        ).arg(hex, textCol));
    }
}

void AiBackgroundDialog::onRunColorRemoval()
{
    if (m_originalImage.isNull() || !m_targetColor.isValid())
        return;

    const int tol = m_colorToleranceSlider ? m_colorToleranceSlider->value() : 10;
    const bool contiguous = m_colorContiguousCheck ? m_colorContiguousCheck->isChecked() : true;
    const bool pixelArt = m_colorPixelArtCheck ? m_colorPixelArtCheck->isChecked() : true;

    m_processedImage = BackgroundRemover::removeByColor(m_originalImage, m_targetColor, tol, contiguous, pixelArt);

    // Extrai o canal alpha resultante para m_rawAlpha de forma que ajustes e edições manuais funcionem
    m_rawAlpha = QImage(m_processedImage.size(), QImage::Format_Alpha8);
    for (int y = 0; y < m_processedImage.height(); ++y) {
        const uchar* src = m_processedImage.constScanLine(y);
        uchar* dst = m_rawAlpha.scanLine(y);
        for (int x = 0; x < m_processedImage.width(); ++x) {
            dst[x] = src[x * 4 + 3];
        }
    }

    if (m_editCanvas) {
        m_editCanvas->setImage(m_originalImage, m_processedImage);
    }
    if (m_statusLabel) {
        m_statusLabel->setText(m_i18n ? m_i18n->t("editor", "aiBackground.colorRemovalDone")
                                      : QStringLiteral("✓ Remoção por cor concluída!"));
    }
}

} // namespace cc
