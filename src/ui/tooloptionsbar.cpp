#include "tooloptionsbar.h"

#include <QDoubleSpinBox>

#include <QHBoxLayout>
#include <QLabel>
#include <QSlider>
#include <QComboBox>
#include <QCheckBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QScrollArea>
#include <QColorDialog>
#include <QInputDialog>
#include <QMouseEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QSignalBlocker>
#include <algorithm>

#include "canvasview.h"
#include "localization/i18nservice.h"
#include "services/settingsservice.h"
#include "themeicons.h"

namespace cc {

namespace {

int toolOptionsPageIndex(CanvasTool tool)
{
    switch (tool) {
    case CanvasTool::Select:     return 0;
    case CanvasTool::Crop:       return 1;
    case CanvasTool::Scissors:   return 2;
    case CanvasTool::MagicWand:  return 3;
    case CanvasTool::CloneStamp: return 4;
    case CanvasTool::Paint:      return 5;
    case CanvasTool::FloodFill:  return 6;
    case CanvasTool::Eyedropper: return 7;
    case CanvasTool::Marquee:    return 8;
    case CanvasTool::Lasso:      return 13;  // página dedicada do laço
    case CanvasTool::Gradient:   return 9;
    case CanvasTool::Retouch:    return 10;
    case CanvasTool::Healing:    return 11;
    case CanvasTool::Vector:      return 12;   // página da caneta (traço)
    case CanvasTool::VectorNodes: return 14;   // página própria dos nós
    case CanvasTool::QuickSelection: return 15;
    case CanvasTool::Hand:
    case CanvasTool::Zoom:       return 16;   // página de navegação
    case CanvasTool::HistoryBrush: return 17;
    case CanvasTool::Liquify:    return 18;
    case CanvasTool::TypeMask:   return 0; // página Select (hint + contexto)
    default:                     return 0;
    }
}

QString swatchStyle(const QColor& color, bool dashed = false)
{
    const QString border = dashed ? QStringLiteral("1px dashed rgba(255, 255, 255, 0.35)")
                                  : QStringLiteral("1px solid rgba(255, 255, 255, 0.22)");
    return QStringLiteral("background-color: %1; border: %2; border-radius: 6px; min-width: 24px; min-height: 20px;")
        .arg(color.name(), border);
}

} // namespace

ToolOptionsBar::ToolOptionsBar(QWidget* parent)
    : QWidget(parent)
{
    buildUi();
}

void ToolOptionsBar::setCanvas(CanvasView* canvas)
{
    m_canvas = canvas;
    syncInitialValues();
    if (m_canvas) {
        connect(m_canvas, &CanvasView::cropRectChanged, this, [this](const QRectF&) {
            syncCropControls();
        });
        auto syncSlider = [this](QSlider* slider, QLabel* label, int v, const char* suffix) {
            if (!slider || slider->value() == v)
                return;
            const QSignalBlocker blocker(slider);
            slider->setValue(v);
            if (label)
                label->setText(QString::number(v) + QLatin1String(suffix));
        };
        connect(m_canvas, &CanvasView::cloneRadiusChanged, this,
                [this, syncSlider](int v) { syncSlider(m_cloneRadiusSlider, m_cloneRadiusValueLabel, v, "px"); });
        connect(m_canvas, &CanvasView::retouchSizeChanged, this,
                [this, syncSlider](int v) { syncSlider(m_retouchSizeSlider, m_retouchSizeValueLabel, v, "px"); });
        connect(m_canvas, &CanvasView::healingRadiusChanged, this,
                [this, syncSlider](int v) { syncSlider(m_healingRadiusSlider, m_healingRadiusValueLabel, v, "px"); });
        // [ ] muda o tamanho do pincel no CanvasView: manter o slider em dia.
        connect(m_canvas, &CanvasView::brushTipCursorChanged, this, [this](bool on) {
            if (m_paintTipCursorCheck && m_paintTipCursorCheck->isChecked() != on) {
                const QSignalBlocker blocker(m_paintTipCursorCheck);
                m_paintTipCursorCheck->setChecked(on);
            }
        });
        connect(m_canvas, &CanvasView::paintSizeChanged, this, [this](int size) {
            if (!m_paintSizeSlider || m_paintSizeSlider->value() == size)
                return;
            const QSignalBlocker blocker(m_paintSizeSlider);
            m_paintSizeSlider->setValue(size);
            if (m_paintSizeValueLabel)
                m_paintSizeValueLabel->setText(QString::number(size) + QStringLiteral("px"));
        });
    }
}

void ToolOptionsBar::setSelectAiEnabled(bool enabled)
{
    if (m_selectAiBgBtn)
        m_selectAiBgBtn->setEnabled(enabled);
}

void ToolOptionsBar::setSettings(SettingsService* settings)
{
    m_settings = settings;
    m_contextUseCounts.clear();
    if (m_settings) {
        const QVariantMap stored = m_settings->customValue(
            QStringLiteral("contextUseCounts"), QVariantMap()).toMap();
        for (auto it = stored.constBegin(); it != stored.constEnd(); ++it)
            m_contextUseCounts.insert(it.key(), it.value().toInt());
    }
    refreshContextActions(m_contextState);
}

void ToolOptionsBar::syncPaintBrushType(int brushEnum)
{
    if (!m_paintBrushCombo)
        return;
    for (int i = 0; i < m_paintBrushCombo->count(); ++i) {
        if (m_paintBrushCombo->itemData(i).toInt() == brushEnum) {
            const QSignalBlocker blocker(m_paintBrushCombo);
            m_paintBrushCombo->setCurrentIndex(i);
            updatePaintConditionalControls(brushEnum);
            return;
        }
    }
}

void ToolOptionsBar::updatePaintConditionalControls(int brushEnum)
{
    // Controlos condicionais por tipo: substituição (8), padrão (9),
    // misturador (10), textura/escala (5/6/7/9), rotação (7).
    const bool isReplacement = brushEnum == 8;
    const bool isMixer = brushEnum == 10;
    const bool usesTexture = brushEnum == 5 || brushEnum == 6 || brushEnum == 7 || brushEnum == 9;
    const bool isRotation = brushEnum == 6 || brushEnum == 7; // Scatter lê rotação/jitter
    const bool usesHardness = brushEnum == 0 || brushEnum == 6; // Brush/Scatter
    // Esconder (não só desativar) liberta a largura da barra: com tudo
    // visível a linha cortava fora do ecrã mesmo a 1600px (critique F1/F13).
    if (m_paintReplacementLabel) m_paintReplacementLabel->setVisible(isReplacement);
    if (m_paintReplacementCombo) m_paintReplacementCombo->setVisible(isReplacement);
    if (m_paintWetnessLabel) m_paintWetnessLabel->setVisible(isMixer);
    if (m_paintWetnessSlider) m_paintWetnessSlider->setVisible(isMixer);
    if (m_paintWetnessValueLabel) m_paintWetnessValueLabel->setVisible(isMixer);
    if (m_paintPatternBtn) m_paintPatternBtn->setVisible(brushEnum == 9);
    if (m_paintTextureBtn) m_paintTextureBtn->setVisible(usesTexture);
    if (m_paintTextureScaleLabel) m_paintTextureScaleLabel->setVisible(usesTexture);
    if (m_paintTextureScaleSlider) m_paintTextureScaleSlider->setVisible(usesTexture);
    if (m_paintTextureScaleValueLabel) m_paintTextureScaleValueLabel->setVisible(usesTexture);
    if (m_paintRotationLabel) m_paintRotationLabel->setVisible(isRotation);
    if (m_paintRotationSlider) m_paintRotationSlider->setVisible(isRotation);
    if (m_paintRotationValueLabel) m_paintRotationValueLabel->setVisible(isRotation);
    if (m_paintRotationJitterLabel) m_paintRotationJitterLabel->setVisible(isRotation);
    if (m_paintRotationJitterSlider) m_paintRotationJitterSlider->setVisible(isRotation);
    if (m_paintRotationJitterValueLabel) m_paintRotationJitterValueLabel->setVisible(isRotation);
    if (m_paintHardnessLabel) m_paintHardnessLabel->setVisible(usesHardness);
    if (m_paintHardnessSlider) m_paintHardnessSlider->setVisible(usesHardness);
    if (m_paintHardnessValueLabel) m_paintHardnessValueLabel->setVisible(usesHardness);
}

void ToolOptionsBar::syncMarqueeControls()
{
    if (!m_canvas)
        return;
    if (m_marqueeRatioCombo) {
        const double ratio = m_canvas->marqueeFixedRatio();
        int found = 0;
        for (int i = 0; i < m_marqueeRatioCombo->count(); ++i) {
            if (qFuzzyCompare(m_marqueeRatioCombo->itemData(i).toDouble() + 1.0, ratio + 1.0)) {
                found = i;
                break;
            }
        }
        const QSignalBlocker blocker(m_marqueeRatioCombo);
        m_marqueeRatioCombo->setCurrentIndex(m_marqueeFixedWSpin && m_canvas->marqueeFixedWidth() > 0 ? 0 : found);
    }
    if (m_marqueeFixedWSpin) {
        const QSignalBlocker bw(m_marqueeFixedWSpin);
        m_marqueeFixedWSpin->setValue(static_cast<int>(m_canvas->marqueeFixedWidth()));
    }
    if (m_marqueeFixedHSpin) {
        const QSignalBlocker bh(m_marqueeFixedHSpin);
        m_marqueeFixedHSpin->setValue(static_cast<int>(m_canvas->marqueeFixedHeight()));
    }
}

void ToolOptionsBar::syncCropControls()
{
    if (!m_canvas || !m_cropXSpin)
        return;
    const QRectF r = m_canvas->cropRect();
    auto setSpin = [](QDoubleSpinBox* spin, double v) {
        if (!spin) return;
        const QSignalBlocker blocker(spin);
        spin->setValue(v);
    };
    setSpin(m_cropXSpin, r.x());
    setSpin(m_cropYSpin, r.y());
    setSpin(m_cropWSpin, r.width());
    setSpin(m_cropHSpin, r.height());
}

void ToolOptionsBar::syncHistorySnapshots(int count)
{
    if (!m_historyStateSlider)
        return;
    const int idx = std::max(0, count - 1);
    const QSignalBlocker blocker(m_historyStateSlider);
    m_historyStateSlider->setRange(0, std::max(0, count - 1));
    m_historyStateSlider->setValue(idx);
    m_historyStateSlider->setEnabled(count > 0);
    if (m_historyStateValueLabel) {
        m_historyStateValueLabel->setText(
            m_i18n ? m_i18n->t("editor", "tools.historyBrush.stateOf")
                         .arg(count > 0 ? idx + 1 : 0).arg(count)
                   : QStringLiteral("%1 / %2").arg(count > 0 ? idx + 1 : 0).arg(count));
    }
    if (m_canvas)
        m_canvas->setHistorySnapshotIndex(idx);
}

void ToolOptionsBar::setPaintTargetMode(int mode)
{
    m_paintTargetMode = mode;
    if (!m_paintTargetLabel)
        return;
    if (mode == 2) {
        m_paintTargetLabel->setText(m_i18n ? m_i18n->t("editor", "tools.paint.targetMask")
                                           : QStringLiteral("Painting mask"));
        m_paintTargetLabel->setVisible(true);
    } else if (mode == 1) {
        m_paintTargetLabel->setText(m_i18n ? m_i18n->t("editor", "tools.paint.targetChannel")
                                           : QStringLiteral("Painting channel"));
        m_paintTargetLabel->setVisible(true);
    } else {
        m_paintTargetLabel->setVisible(false);
    }
}

void ToolOptionsBar::syncRetouchMode(int index)
{
    if (!m_retouchModeCombo || index < 0 || index >= m_retouchModeCombo->count())
        return;
    const QSignalBlocker blocker(m_retouchModeCombo);
    m_retouchModeCombo->setCurrentIndex(index);
}

void ToolOptionsBar::refreshContextActions(const ContextState& state)
{
    m_contextState = state;
    // O botão de IA só faz sentido com uma camada de imagem selecionada.
    setSelectAiEnabled(state.layerKind == 1);
    if (!m_selectContextLayout)
        return;

    while (QLayoutItem* item = m_selectContextLayout->takeAt(0)) {
        if (item->widget())
            delete item->widget();
        delete item;
    }

    auto text = [this](const QString& key, const QString& fallback) {
        return m_i18n ? m_i18n->t("editor", key) : fallback;
    };
    // Candidatas por relevância do estado; depois ordenadas pela frequência
    // de uso nesta sessão (estável: empates mantêm a relevância).
    QList<QPair<QString, QString>> candidates;
    auto offer = [&candidates](const QString& id, const QString& fallback) {
        candidates.append({id, fallback});
    };
    auto flush = [this, &text, &candidates]() {
        std::stable_sort(candidates.begin(), candidates.end(),
                         [this](const QPair<QString, QString>& a, const QPair<QString, QString>& b) {
                             return m_contextUseCounts.value(a.first) > m_contextUseCounts.value(b.first);
                         });
        for (const auto& [id, fallback] : candidates) {
            auto* btn = new QPushButton(text(QStringLiteral("tools.context.") + id, fallback), this);
            btn->setObjectName(QStringLiteral("ContextAction_") + id);
            connect(btn, &QPushButton::clicked, this, [this, id]() {
                ++m_contextUseCounts[id];
                if (m_settings) {
                    QVariantMap map;
                    for (auto it = m_contextUseCounts.constBegin(); it != m_contextUseCounts.constEnd(); ++it)
                        map.insert(it.key(), it.value());
                    m_settings->setCustomValue(QStringLiteral("contextUseCounts"), map);
                }
                emit contextActionRequested(id);
            });
            m_selectContextLayout->addWidget(btn);
        }
    };

    QString title;
    if (!state.hasDocument || !state.hasLayers)
        title = text(QStringLiteral("tools.context.empty"), QStringLiteral("Empty document - start here:"));
    else if (state.hasPixelSelection)
        title = text(QStringLiteral("tools.context.selectionTitle"), QStringLiteral("Selection active:"));
    else if (state.layerKind == 0 && state.hasBackground)
        title = text(QStringLiteral("tools.context.backgroundOnly"),
                     QStringLiteral("Background is the base layer — select a layer above it to edit blending:"));
    else if (state.layerKind == 0)
        title = text(QStringLiteral("tools.context.noLayer"), QStringLiteral("No layer selected:"));
    else
        title = text(QStringLiteral("tools.context.title"), QStringLiteral("Suggested for this layer:"));
    if (m_contextLabel)
        m_contextLabel->setText(title);

    if (state.hasPixelSelection) {
        offer(QStringLiteral("copySelection"), QStringLiteral("Copy selection to new layer"));
        offer(QStringLiteral("maskFromSelection"), QStringLiteral("Mask from selection"));
        offer(QStringLiteral("invertSelection"), QStringLiteral("Invert selection"));
        offer(QStringLiteral("deselect"), QStringLiteral("Deselect"));
    }
    if (state.hasMultipleLayers) {
        offer(QStringLiteral("groupLayers"), QStringLiteral("Group layers"));
        offer(QStringLiteral("mergeSelected"), QStringLiteral("Merge selected"));
    }
    if (state.textBehindReady)
        offer(QStringLiteral("textBehindSubject"), QStringLiteral("Text behind subject"));
    if (state.layerKind == 1) {
        offer(QStringLiteral("quickRemoveBg"), QStringLiteral("Quick-remove background (AI)"));
        offer(QStringLiteral("selectSubject"), QStringLiteral("Select subject (AI)"));
        offer(QStringLiteral("adjustments"), QStringLiteral("Adjustments"));
    } else if (state.layerKind == 2) {
        offer(QStringLiteral("editText"), QStringLiteral("Edit text"));
    }
    if (state.layerLocked)
        offer(QStringLiteral("unlockLayer"), QStringLiteral("Unlock layer"));
    offer(QStringLiteral("importImage"), QStringLiteral("Import image"));
    offer(QStringLiteral("addText"), QStringLiteral("Add text"));
    flush();
}

void ToolOptionsBar::setI18n(I18nService* i18n)
{
    m_i18n = i18n;
    retranslateUi();
}

void ToolOptionsBar::setCurrentTool(CanvasTool tool)
{
    m_currentTool = tool;
    updateToolReadout();
    if (m_stack) {
        m_stack->setCurrentIndex(toolOptionsPageIndex(tool));
    }
    if (tool == CanvasTool::Lasso)
        syncLassoControls();
    if (tool == CanvasTool::Marquee)
        syncMarqueeControls();
    if (tool == CanvasTool::Crop)
        syncCropControls();
    if (tool == CanvasTool::Hand || tool == CanvasTool::Zoom) {
        m_viewIsZoom = tool == CanvasTool::Zoom;
        if (m_viewHintLabel) {
            m_viewHintLabel->setText(m_i18n
                ? m_i18n->t("editor", m_viewIsZoom ? QStringLiteral("hints.tool.zoom")
                                                   : QStringLiteral("hints.tool.hand"))
                : (m_viewIsZoom ? QStringLiteral("Zoom - click to zoom in, Alt+click out, drag a rectangle to fit it.")
                                : QStringLiteral("Hand - drag to pan the view.")));
        }
    }
    updateStackWidthLimits();
}

bool ToolOptionsBar::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonDblClick) {
        struct EditSpec { QLabel* label; QSlider* slider; };
        const EditSpec specs[] = {
            {m_paintSizeValueLabel, m_paintSizeSlider},
            {m_paintOpacityValueLabel, m_paintOpacitySlider},
            {m_paintSpacingValueLabel, m_paintSpacingSlider},
            {m_paintJitterValueLabel, m_paintJitterSlider},
            {m_paintHardnessValueLabel, m_paintHardnessSlider},
        };
        for (const auto& spec : specs) {
            if (watched == spec.label && spec.slider) {
                bool ok = false;
                const int entered = QInputDialog::getInt(
                    this, m_i18n ? m_i18n->t("editor", "tools.paint.editValueHint") : QStringLiteral("Value"),
                    spec.label->text(), spec.slider->value(),
                    spec.slider->minimum(), spec.slider->maximum(), 1, &ok);
                if (ok)
                    spec.slider->setValue(entered); // emite valueChanged (canvas + etiqueta)
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ToolOptionsBar::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    elidePaintHint();
}

void ToolOptionsBar::elidePaintHint()
{
    if (!m_paintHintLabel)
        return;
    const int w = m_paintHintLabel->width();
    m_paintHintLabel->setText(w > 4
        ? m_paintHintLabel->fontMetrics().elidedText(m_paintHintFull, Qt::ElideRight, w)
        : m_paintHintFull);
}

void ToolOptionsBar::updateToolReadout()
{
    if (!m_toolNameLabel)
        return;
    // Chave por ferramenta (ordem do enum CanvasTool estendida a TypeMask/Frame).
    static const char* const kKeys[] = {
        "readout.select", "readout.crop", "readout.scissors", "readout.magicWand",
        "readout.cloneStamp", "readout.paint", "readout.floodFill", "readout.eyedropper",
        "readout.marquee", "readout.lasso", "readout.gradient", "readout.retouch",
        "readout.healing", "readout.vector", "readout.vectorNodes", "readout.quickSelection",
        "readout.hand", "readout.zoom", "readout.historyBrush", "readout.liquify",
        "readout.typeMask", "readout.frame",
    };
    static const char* const kFallback[] = {
        "Select", "Crop", "Scissors", "Magic Wand", "Clone Stamp", "Paint", "Paint Bucket",
        "Eyedropper", "Marquee", "Lasso", "Gradient", "Retouch", "Healing", "Pen",
        "Node Editing", "Quick Selection", "Hand", "Zoom", "History Brush", "Liquify",
        "Type Mask", "Frame",
    };
    const int idx = static_cast<int>(m_currentTool);
    if (idx < 0 || idx >= int(sizeof(kKeys) / sizeof(kKeys[0])))
        return;
    m_toolNameLabel->setText(m_i18n ? m_i18n->t("editor", QString::fromLatin1(kKeys[idx]))
                                    : QString::fromLatin1(kFallback[idx]));
}

void ToolOptionsBar::updateLassoHint()
{
    if (!m_lassoHintLabel)
        return;
    const bool polygonal = m_lassoPolygonalCheck && m_lassoPolygonalCheck->isChecked();
    const bool magnetic = m_lassoMagneticCheck && m_lassoMagneticCheck->isChecked();
    const char* key = polygonal && magnetic ? "hints.tool.lassoPolygonalMagnetic"
                        : polygonal          ? "hints.tool.lassoPolygonal"
                        : magnetic           ? "hints.tool.lassoMagnetic"
                                             : "hints.tool.lasso";
    const char* fallback = polygonal && magnetic
        ? "Magnetic polygonal lasso - click point by point and the line follows the edge to the next point; Enter or double-click closes, Esc cancels. Shift adds, Alt subtracts."
        : polygonal
            ? "Polygonal lasso - click point by point; Enter, double-click or clicking near the first point closes. Esc cancels. Shift adds, Alt subtracts."
            : magnetic
                ? "Magnetic lasso - drag and the outline snaps to edges; adjust the radius above. Release to close. Shift adds, Alt subtracts."
                : "Lasso - drag freehand; with Magnetic on it follows edges while dragging. Shift adds, Alt subtracts.";
    m_lassoHintLabel->setText(m_i18n ? m_i18n->t("editor", QLatin1String(key))
                                     : QString::fromUtf8(fallback));
}

void ToolOptionsBar::syncLassoControls()
{
    // Reflete o estado actual do laço (pode ter sido mudado pelos toggles do
    // menu Seleccionar) sem re-disparar os setters. Só quando a página do
    // laço está activa — mudanças via menu com outra ferramenta activa não
    // devem trocar a página.
    if (m_canvas && m_stack && m_stack->currentIndex() == 13) {
        auto syncCheck = [](QCheckBox* c, bool v) {
            if (!c) return;
            const QSignalBlocker blocker(c);
            c->setChecked(v);
        };
        auto syncSlider = [](QSlider* s, QLabel* lbl, int v) {
            if (!s) return;
            const QSignalBlocker blocker(s);
            s->setValue(v);
            if (lbl)
                lbl->setText(QStringLiteral("%1 px").arg(v));
        };
        syncCheck(m_lassoPolygonalCheck, m_canvas->lassoPolygonal());
        syncCheck(m_lassoMagneticCheck, m_canvas->lassoMagnetic());
        syncSlider(m_lassoFeatherSlider, m_lassoFeatherValueLabel, m_canvas->lassoFeather());
        syncSlider(m_lassoRadiusSlider, m_lassoRadiusValueLabel, m_canvas->lassoMagneticRadius());
        updateLassoHint();
    }
}

int ToolOptionsBar::currentToolIndex() const
{
    return m_stack ? m_stack->currentIndex() : 0;
}

void ToolOptionsBar::setPaintColor(const QColor& color)
{
    m_currentPaintColor = color;
    if (m_paintColorBtn)
        m_paintColorBtn->setStyleSheet(swatchStyle(color));
    if (m_floodColorBtn)
        m_floodColorBtn->setStyleSheet(swatchStyle(color));
    if (m_canvas)
        m_canvas->setPaintColor(color);
    emit paintColorChanged(color);
}

void ToolOptionsBar::syncInitialValues()
{
    if (!m_canvas)
        return;

    m_canvas->setMarqueeEllipse(false);
    m_canvas->setMarqueeFeather(0);
    m_canvas->setGradientRadial(false);
    m_canvas->setGradientStartColor(m_gradientStartColor);
    m_canvas->setGradientEndColor(m_gradientEndColor);
    m_canvas->setGradientOpacity(1.0);
    m_canvas->setRetouchMode(0);
    m_canvas->setRetouchSize(40);
    m_canvas->setRetouchStrength(0.4);
    m_canvas->setHealingMode(0);
    m_canvas->setHealingRadius(24);
    m_canvas->setHealingStrength(0.85);
}

void ToolOptionsBar::buildUi()
{
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // Linha de contexto inteligente PERSISTENTE: sugestões do estado actual
    // (camada/seleção) visíveis com qualquer ferramenta activa — a "próxima
    // ação provável" depois de, ex., criar uma seleção com a Varinha.
    auto* contextRow = new QWidget(this);
    auto* contextRowLayout = new QHBoxLayout(contextRow);
    contextRowLayout->setContentsMargins(8, 2, 8, 2);
    contextRowLayout->setSpacing(6);
    m_toolNameLabel = new QLabel(this);
    m_toolNameLabel->setObjectName(QStringLiteral("ToolNameReadout"));
    contextRowLayout->addWidget(m_toolNameLabel);
    m_contextLabel = new QLabel(this);
    contextRowLayout->addWidget(m_contextLabel);
    m_selectContextLayout = new QHBoxLayout();
    m_selectContextLayout->setContentsMargins(0, 0, 0, 0);
    m_selectContextLayout->setSpacing(6);
    contextRowLayout->addLayout(m_selectContextLayout);
    contextRowLayout->addStretch();
    rootLayout->addWidget(contextRow);

    m_stack = new QStackedWidget(this);
    connect(m_stack, &QStackedWidget::currentChanged, this,
            [this](int) { updateStackWidthLimits(); });

    // --- Página 0: Seleção (Select) ---
    QWidget* selectPage = new QWidget(this);
    QHBoxLayout* selectLayout = new QHBoxLayout(selectPage);
    m_selectHintLabel = new QLabel(this);
    m_selectHintLabel->setObjectName(QStringLiteral("HintLabel"));
    selectLayout->addWidget(m_selectHintLabel);

    m_selectAiBgBtn = new QPushButton(m_i18n ? m_i18n->t("editor", "aiBackground.quickBtn") : QStringLiteral("✂️ Remover Fundo com IA"), this);
    m_selectAiBgBtn->setObjectName(QStringLiteral("PrimaryButton"));
    connect(m_selectAiBgBtn, &QPushButton::clicked, this, [this]() {
        if (!m_canvas) return;
        const auto sel = m_canvas->selectedLayers();
        if (!sel.isEmpty()) {
            m_canvas->openAiBackgroundRemoval(sel.first());
        }
    });

    selectLayout->addWidget(m_selectAiBgBtn);

    selectLayout->addStretch();
    m_stack->addWidget(selectPage);

    // --- Página 1: Corte Retangular/Proporção (Crop) ---
    QWidget* cropPage = new QWidget(this);
    QHBoxLayout* cropLayout = new QHBoxLayout(cropPage);
    cropLayout->setContentsMargins(8, 2, 8, 2);
    cropLayout->setSpacing(8);

    m_cropAspectLabel = new QLabel(this);
    m_cropAspectCombo = new QComboBox(this);
    m_cropAspectCombo->addItem(QStringLiteral("Free"), 0.0);
    m_cropAspectCombo->addItem(QStringLiteral("1:1 (Square)"), 1.0);
    m_cropAspectCombo->addItem(QStringLiteral("16:9 (Widescreen)"), 16.0 / 9.0);
    m_cropAspectCombo->addItem(QStringLiteral("4:3 (Standard)"), 4.0 / 3.0);
    m_cropAspectCombo->addItem(QStringLiteral("9:16 (Stories/Reels)"), 9.0 / 16.0);
    m_cropAspectCombo->addItem(QStringLiteral("4:5 (Instagram Portrait)"), 4.0 / 5.0);
    connect(m_cropAspectCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (m_canvas && index >= 0) {
            double ratio = m_cropAspectCombo->itemData(index).toDouble();
            m_canvas->setCropAspectRatio(ratio);
        }
    });

    m_cropApplyBtn = new QPushButton(this);
    m_cropApplyBtn->setObjectName(QStringLiteral("PrimaryButton"));
    m_cropApplyBtn->setIcon(ThemeIcons::actionCheck(Qt::white));
    m_cropApplyBtn->setIconSize(QSize(16, 16));
    connect(m_cropApplyBtn, &QPushButton::clicked, this, [this] {
        if (m_canvas) m_canvas->applyCrop();
    });

    m_cropCancelBtn = new QPushButton(this);
    m_cropCancelBtn->setIcon(ThemeIcons::actionCancel());
    m_cropCancelBtn->setIconSize(QSize(16, 16));
    connect(m_cropCancelBtn, &QPushButton::clicked, this, [this] {
        if (m_canvas) m_canvas->cancelCrop();
    });

    m_cropCustomLabel = new QLabel(QStringLiteral("Custom:"), this);
    m_cropCustomSpin = new QDoubleSpinBox(this);
    m_cropCustomSpin->setRange(0.1, 10.0);
    m_cropCustomSpin->setDecimals(2);
    m_cropCustomSpin->setSingleStep(0.25);
    m_cropCustomSpin->setValue(1.5);
    m_cropCustomSpin->setSuffix(QStringLiteral(" : 1"));
    m_cropCustomSpin->setFixedWidth(84);
    m_cropCustomBtn = new QPushButton(QStringLiteral("Use"), this);
    connect(m_cropCustomBtn, &QPushButton::clicked, this, [this] {
        if (m_canvas) m_canvas->setCropAspectRatio(m_cropCustomSpin->value());
    });

    cropLayout->addWidget(m_cropAspectLabel);
    cropLayout->addWidget(m_cropAspectCombo);
    cropLayout->addWidget(m_cropCustomLabel);
    cropLayout->addWidget(m_cropCustomSpin);
    cropLayout->addWidget(m_cropCustomBtn);

    auto makeCropSpin = [this](const QString& objectName) {
        auto* spin = new QDoubleSpinBox(this);
        spin->setObjectName(objectName);
        spin->setRange(-10000.0, 10000.0);
        spin->setDecimals(1);
        spin->setSingleStep(1.0);
        spin->setFixedWidth(74);
        return spin;
    };
    m_cropXSpin = makeCropSpin(QStringLiteral("CropXSpin"));
    m_cropYSpin = makeCropSpin(QStringLiteral("CropYSpin"));
    m_cropWSpin = makeCropSpin(QStringLiteral("CropWSpin"));
    m_cropHSpin = makeCropSpin(QStringLiteral("CropHSpin"));
    auto cropSpinChanged = [this]() {
        if (!m_canvas || !m_cropXSpin)
            return;
        m_canvas->setCropRect(QRectF(m_cropXSpin->value(), m_cropYSpin->value(),
                                     m_cropWSpin->value(), m_cropHSpin->value()));
    };
    connect(m_cropXSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, cropSpinChanged);
    connect(m_cropYSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, cropSpinChanged);
    connect(m_cropWSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, cropSpinChanged);
    connect(m_cropHSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, cropSpinChanged);
    cropLayout->addWidget(m_cropXSpin);
    cropLayout->addWidget(m_cropYSpin);
    cropLayout->addWidget(m_cropWSpin);
    cropLayout->addWidget(m_cropHSpin);
    cropLayout->addWidget(m_cropApplyBtn);
    cropLayout->addWidget(m_cropCancelBtn);
    cropLayout->addStretch();
    m_stack->addWidget(cropPage);

    // --- Página 2: Corte com Tesoura (Scissors Cut) ---
    QWidget* scissorsPage = new QWidget(this);
    QHBoxLayout* scissorsLayout = new QHBoxLayout(scissorsPage);
    scissorsLayout->setContentsMargins(8, 2, 8, 2);
    scissorsLayout->setSpacing(8);

    m_scissorsModeLabel = new QLabel(this);
    m_scissorsModeCombo = new QComboBox(this);
    m_scissorsModeCombo->addItem(QStringLiteral("Keep Inside (Cutout)"), true);
    m_scissorsModeCombo->addItem(QStringLiteral("Erase Inside (Hole)"), false);
    connect(m_scissorsModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (m_canvas && index >= 0) {
            bool keep = m_scissorsModeCombo->itemData(index).toBool();
            m_canvas->setScissorsKeepInside(keep);
        }
    });

    m_scissorsApplyBtn = new QPushButton(this);
    m_scissorsApplyBtn->setObjectName(QStringLiteral("PrimaryButton"));
    m_scissorsApplyBtn->setIcon(ThemeIcons::actionCheck(Qt::white));
    m_scissorsApplyBtn->setIconSize(QSize(16, 16));
    connect(m_scissorsApplyBtn, &QPushButton::clicked, this, [this] {
        if (m_canvas) m_canvas->applyScissorsCut();
    });

    m_scissorsCancelBtn = new QPushButton(this);
    m_scissorsCancelBtn->setIcon(ThemeIcons::actionCancel());
    m_scissorsCancelBtn->setIconSize(QSize(16, 16));
    connect(m_scissorsCancelBtn, &QPushButton::clicked, this, [this] {
        if (m_canvas) m_canvas->cancelScissorsCut();
    });

    m_scissorsHintLabel = new QLabel(this);
    m_scissorsHintLabel->setObjectName(QStringLiteral("HintLabel"));

    scissorsLayout->addWidget(m_scissorsModeLabel);
    scissorsLayout->addWidget(m_scissorsModeCombo);
    scissorsLayout->addWidget(m_scissorsApplyBtn);
    scissorsLayout->addWidget(m_scissorsCancelBtn);
    scissorsLayout->addWidget(m_scissorsHintLabel);
    scissorsLayout->addStretch();
    m_stack->addWidget(scissorsPage);

    // --- Página 3: Varinha Mágica (Magic Wand) ---
    QWidget* wandPage = new QWidget(this);
    QHBoxLayout* wandLayout = new QHBoxLayout(wandPage);
    wandLayout->setContentsMargins(8, 2, 8, 2);
    wandLayout->setSpacing(8);

    m_wandTolLabel = new QLabel(this);
    m_wandTolSlider = new QSlider(Qt::Horizontal, this);
    m_wandTolSlider->setRange(0, 100);
    m_wandTolSlider->setValue(25);
    m_wandTolSlider->setFixedWidth(120);
    m_wandTolValueLabel = new QLabel(QStringLiteral("25%"), this);
    m_wandTolValueLabel->setFixedWidth(36);

    connect(m_wandTolSlider, &QSlider::valueChanged, this, [this](int val) {
        m_wandTolValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        if (m_canvas) m_canvas->setWandTolerance(val);
        if (m_floodTolSlider && m_floodTolSlider->value() != val) {
            const QSignalBlocker blocker(m_floodTolSlider);
            m_floodTolSlider->setValue(val);
            if (m_floodTolValueLabel)
                m_floodTolValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        }
    });

    m_wandContiguousCheck = new QCheckBox(this);
    m_wandContiguousCheck->setChecked(true);
    connect(m_wandContiguousCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_canvas) m_canvas->setWandContiguous(checked);
    });

    m_wandHintLabel = new QLabel(this);
    m_wandHintLabel->setObjectName(QStringLiteral("HintLabel"));

    m_wandModeLabel = new QLabel(QStringLiteral("Mode:"), this);
    m_wandModeCombo = new QComboBox(this);
    m_wandModeCombo->addItem(QStringLiteral("New"), 0);
    m_wandModeCombo->addItem(QStringLiteral("Add"), 1);
    m_wandModeCombo->addItem(QStringLiteral("Subtract"), 2);
    m_wandModeCombo->addItem(QStringLiteral("Intersect"), 3);
    connect(m_wandModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                if (m_canvas) m_canvas->setWandCombineMode(index);
            });

    wandLayout->addWidget(m_wandTolLabel);
    wandLayout->addWidget(m_wandTolSlider);
    wandLayout->addWidget(m_wandTolValueLabel);
    wandLayout->addWidget(m_wandContiguousCheck);
    wandLayout->addWidget(m_wandModeLabel);
    wandLayout->addWidget(m_wandModeCombo);
    m_wandFeatherLabel = new QLabel(this);
    m_wandFeatherSlider = new QSlider(Qt::Horizontal, this);
    m_wandFeatherSlider->setRange(0, 100);
    m_wandFeatherSlider->setValue(0);
    m_wandFeatherSlider->setFixedWidth(90);
    m_wandFeatherValueLabel = new QLabel(QStringLiteral("0 px"), this);
    m_wandFeatherValueLabel->setFixedWidth(44);
    connect(m_wandFeatherSlider, &QSlider::valueChanged, this, [this](int val) {
        m_wandFeatherValueLabel->setText(QString::number(val) + QStringLiteral(" px"));
        if (m_canvas) m_canvas->setWandFeather(val);
    });
    wandLayout->addWidget(m_wandFeatherLabel);
    wandLayout->addWidget(m_wandFeatherSlider);
    wandLayout->addWidget(m_wandFeatherValueLabel);
    wandLayout->addWidget(m_wandHintLabel);
    wandLayout->addStretch();
    m_stack->addWidget(wandPage);

    // --- Página 4: Carimbo de Clonagem (Clone Stamp) ---
    QWidget* clonePage = new QWidget(this);
    QHBoxLayout* cloneLayout = new QHBoxLayout(clonePage);
    cloneLayout->setContentsMargins(8, 2, 8, 2);
    cloneLayout->setSpacing(8);

    m_cloneRadiusLabel = new QLabel(this);
    m_cloneRadiusSlider = new QSlider(Qt::Horizontal, this);
    m_cloneRadiusSlider->setRange(1, 100);
    m_cloneRadiusSlider->setValue(20);
    m_cloneRadiusSlider->setFixedWidth(78);
    m_cloneRadiusValueLabel = new QLabel(QStringLiteral("20px"), this);
    m_cloneRadiusValueLabel->setFixedWidth(36);

    connect(m_cloneRadiusSlider, &QSlider::valueChanged, this, [this](int val) {
        m_cloneRadiusValueLabel->setText(QString::number(val) + QStringLiteral("px"));
        if (m_canvas) m_canvas->setCloneRadius(val);
    });

    m_cloneHardnessLabel = new QLabel(this);
    m_cloneHardnessSlider = new QSlider(Qt::Horizontal, this);
    m_cloneHardnessSlider->setRange(0, 100);
    m_cloneHardnessSlider->setValue(80);
    m_cloneHardnessSlider->setFixedWidth(78);
    m_cloneHardnessValueLabel = new QLabel(QStringLiteral("80%"), this);
    m_cloneHardnessValueLabel->setFixedWidth(36);

    connect(m_cloneHardnessSlider, &QSlider::valueChanged, this, [this](int val) {
        m_cloneHardnessValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        if (m_canvas) m_canvas->setCloneHardness(val / 100.0);
    });

    m_cloneOpacityLabel = new QLabel(this);
    m_cloneOpacitySlider = new QSlider(Qt::Horizontal, this);
    m_cloneOpacitySlider->setRange(10, 100);
    m_cloneOpacitySlider->setValue(100);
    m_cloneOpacitySlider->setFixedWidth(78);
    m_cloneOpacityValueLabel = new QLabel(QStringLiteral("100%"), this);
    m_cloneOpacityValueLabel->setFixedWidth(40);

    connect(m_cloneOpacitySlider, &QSlider::valueChanged, this, [this](int val) {
        m_cloneOpacityValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        if (m_canvas) m_canvas->setCloneOpacity(val / 100.0);
    });

    m_cloneHintLabel = new QLabel(this);
    m_cloneHintLabel->setObjectName(QStringLiteral("HintLabel"));
    m_cloneRadiusLabel->setFixedWidth(48);
    m_cloneHardnessLabel->setFixedWidth(58);
    m_cloneOpacityLabel->setFixedWidth(52);

    cloneLayout->addWidget(m_cloneRadiusLabel);
    cloneLayout->addWidget(m_cloneRadiusSlider);
    cloneLayout->addWidget(m_cloneRadiusValueLabel);
    cloneLayout->addWidget(m_cloneHardnessLabel);
    cloneLayout->addWidget(m_cloneHardnessSlider);
    cloneLayout->addWidget(m_cloneHardnessValueLabel);
    cloneLayout->addWidget(m_cloneOpacityLabel);
    cloneLayout->addWidget(m_cloneOpacitySlider);
    cloneLayout->addWidget(m_cloneOpacityValueLabel);
    m_cloneAlignedCheck = new QCheckBox(this);
    connect(m_cloneAlignedCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (m_canvas) m_canvas->setCloneAligned(on);
    });
    cloneLayout->addWidget(m_cloneAlignedCheck);
    cloneLayout->addWidget(m_cloneHintLabel);
    cloneLayout->addStretch();
    m_stack->addWidget(clonePage);

    // --- Página 5: Pintura (Paint Tool) ---
    QWidget* paintPage = new QWidget(this);
    QHBoxLayout* paintLayout = new QHBoxLayout(paintPage);
    paintLayout->setContentsMargins(8, 2, 8, 2);
    paintLayout->setSpacing(8);

    m_paintBrushLabel = new QLabel(this);
    m_paintBrushCombo = new QComboBox(this);
    m_paintBrushCombo->addItem(QStringLiteral("Brush"), 0);
    m_paintBrushCombo->addItem(QStringLiteral("Pencil"), 1);
    m_paintBrushCombo->addItem(QStringLiteral("Highlighter"), 2);
    m_paintBrushCombo->addItem(QStringLiteral("Airbrush"), 3);
    m_paintBrushCombo->addItem(QStringLiteral("Eraser"), 4);
    m_paintBrushCombo->addItem(QStringLiteral("Scatter"), 6); // BrushType::Scatter
    m_paintBrushCombo->addItem(QStringLiteral("Texture"), 5);  // BrushType::Texture
    m_paintBrushCombo->addItem(QStringLiteral("Color Replacement"), 8);
    m_paintBrushCombo->addItem(QStringLiteral("Pattern Stamp"), 9);
    m_paintBrushCombo->addItem(QStringLiteral("Mixer Brush"), 10);
    connect(m_paintBrushCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (idx < 0) return;
        const int brushEnum = m_paintBrushCombo->itemData(idx).toInt();
        if (m_canvas) m_canvas->setPaintBrush(brushEnum);
        updatePaintConditionalControls(brushEnum);
        emit paintBrushTypeChosen(brushEnum);
    });

    m_paintColorBtn = new QPushButton(this);
    m_paintColorBtn->setFixedSize(28, 24);
    m_paintColorBtn->setStyleSheet(swatchStyle(m_currentPaintColor));
    connect(m_paintColorBtn, &QPushButton::clicked, this, [this] {
        const QColor chosen = QColorDialog::getColor(m_currentPaintColor, this);
        if (chosen.isValid())
            setPaintColor(chosen);
    });

    m_paintSizeLabel = new QLabel(this);
    m_paintSizeSlider = new QSlider(Qt::Horizontal, this);
    m_paintSizeSlider->setObjectName(QStringLiteral("PaintSizeSlider"));
    m_paintSizeSlider->setRange(1, 200);
    m_paintSizeSlider->setValue(20);
    m_paintSizeSlider->setFixedWidth(60);
    m_paintSizeValueLabel = new QLabel(QStringLiteral("20px"), this);
    m_paintSizeValueLabel->setFixedWidth(36);
    connect(m_paintSizeSlider, &QSlider::valueChanged, this, [this](int val) {
        m_paintSizeValueLabel->setText(QString::number(val) + QStringLiteral("px"));
        if (m_canvas) m_canvas->setPaintSize(val);
    });

    m_paintOpacityLabel = new QLabel(this);
    m_paintOpacitySlider = new QSlider(Qt::Horizontal, this);
    m_paintOpacitySlider->setObjectName(QStringLiteral("PaintOpacitySlider"));
    m_paintOpacitySlider->setRange(10, 100);
    m_paintOpacitySlider->setValue(100);
    m_paintOpacitySlider->setFixedWidth(60);
    m_paintOpacityValueLabel = new QLabel(QStringLiteral("100%"), this);
    m_paintOpacityValueLabel->setFixedWidth(40);
    connect(m_paintOpacitySlider, &QSlider::valueChanged, this, [this](int val) {
        m_paintOpacityValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        if (m_canvas) m_canvas->setPaintOpacity(val / 100.0);
    });

    paintLayout->addWidget(m_paintBrushLabel);
    paintLayout->addWidget(m_paintBrushCombo);
    paintLayout->addWidget(m_paintColorBtn);
    paintLayout->addWidget(m_paintSizeLabel);
    paintLayout->addWidget(m_paintSizeSlider);
    paintLayout->addWidget(m_paintSizeValueLabel);
    paintLayout->addWidget(m_paintOpacityLabel);
    paintLayout->addWidget(m_paintOpacitySlider);
    paintLayout->addWidget(m_paintOpacityValueLabel);

    m_paintSpacingLabel = new QLabel(this);
    m_paintSpacingSlider = new QSlider(Qt::Horizontal, this);
    m_paintSpacingSlider->setRange(5, 100);
    m_paintSpacingSlider->setValue(10);
    m_paintSpacingSlider->setFixedWidth(60);
    m_paintSpacingValueLabel = new QLabel(QStringLiteral("10%"), this);
    m_paintSpacingValueLabel->setFixedWidth(40);
    connect(m_paintSpacingSlider, &QSlider::valueChanged, this, [this](int val) {
        m_paintSpacingValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        if (m_canvas) m_canvas->setPaintSpacing(val);
    });
    paintLayout->addWidget(m_paintSpacingLabel);
    paintLayout->addWidget(m_paintSpacingSlider);
    paintLayout->addWidget(m_paintSpacingValueLabel);

    m_paintJitterLabel = new QLabel(this);
    m_paintJitterSlider = new QSlider(Qt::Horizontal, this);
    m_paintJitterSlider->setRange(0, 100);
    m_paintJitterSlider->setValue(0);
    m_paintJitterSlider->setFixedWidth(60);
    m_paintJitterValueLabel = new QLabel(QStringLiteral("0%"), this);
    m_paintJitterValueLabel->setFixedWidth(40);
    connect(m_paintJitterSlider, &QSlider::valueChanged, this, [this](int val) {
        m_paintJitterValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        if (m_canvas) m_canvas->setPaintJitter(val / 100.0);
    });
    paintLayout->addWidget(m_paintJitterLabel);
    paintLayout->addWidget(m_paintJitterSlider);
    paintLayout->addWidget(m_paintJitterValueLabel);

    m_paintHardnessLabel = new QLabel(this);
    m_paintHardnessSlider = new QSlider(Qt::Horizontal, this);
    m_paintHardnessSlider->setRange(0, 100);
    m_paintHardnessSlider->setValue(100);
    m_paintHardnessSlider->setFixedWidth(60);
    m_paintHardnessValueLabel = new QLabel(QStringLiteral("100%"), this);
    m_paintHardnessValueLabel->setFixedWidth(40);
    connect(m_paintHardnessSlider, &QSlider::valueChanged, this, [this](int val) {
        m_paintHardnessValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        if (m_canvas) m_canvas->setPaintHardness(val / 100.0);
    });
    paintLayout->addWidget(m_paintHardnessLabel);
    paintLayout->addWidget(m_paintHardnessSlider);
    paintLayout->addWidget(m_paintHardnessValueLabel);

    m_paintTextureBtn = new QPushButton(this);
    connect(m_paintTextureBtn, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, QString(), QString(),
            QStringLiteral("Images (*.png *.jpg *.jpeg *.webp *.bmp);;All Files (*)"));
        if (path.isEmpty())
            return;
        const QImage texture(path);
        if (texture.isNull())
            return;
        if (m_canvas) {
            m_canvas->setPaintTexture(texture);
            m_canvas->setPaintBrush(5); // BrushType::Texture
        }
        syncPaintBrushType(5);
        emit paintBrushTypeChosen(5);
        m_paintTextureBtn->setToolTip(QFileInfo(path).fileName());
    });
    paintLayout->addWidget(m_paintTextureBtn);

    m_paintTextureScaleLabel = new QLabel(this);
    m_paintTextureScaleSlider = new QSlider(Qt::Horizontal, this);
    m_paintTextureScaleSlider->setRange(10, 300);
    m_paintTextureScaleSlider->setValue(100);
    m_paintTextureScaleSlider->setFixedWidth(60);
    m_paintTextureScaleValueLabel = new QLabel(QStringLiteral("100%"), this);
    m_paintTextureScaleValueLabel->setFixedWidth(40);
    connect(m_paintTextureScaleSlider, &QSlider::valueChanged, this, [this](int val) {
        m_paintTextureScaleValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        if (m_canvas) m_canvas->setPaintTextureScale(val / 100.0);
    });
    paintLayout->addWidget(m_paintTextureScaleLabel);
    paintLayout->addWidget(m_paintTextureScaleSlider);
    paintLayout->addWidget(m_paintTextureScaleValueLabel);

    m_paintRotationLabel = new QLabel(this);
    m_paintRotationSlider = new QSlider(Qt::Horizontal, this);
    m_paintRotationSlider->setRange(-180, 180);
    m_paintRotationSlider->setValue(0);
    m_paintRotationSlider->setFixedWidth(60);
    m_paintRotationValueLabel = new QLabel(QStringLiteral("0°"), this);
    m_paintRotationValueLabel->setFixedWidth(40);
    connect(m_paintRotationSlider, &QSlider::valueChanged, this, [this](int val) {
        m_paintRotationValueLabel->setText(QString::number(val) + QStringLiteral("°"));
        if (m_canvas) m_canvas->setPaintRotation(val);
    });
    paintLayout->addWidget(m_paintRotationLabel);
    paintLayout->addWidget(m_paintRotationSlider);
    paintLayout->addWidget(m_paintRotationValueLabel);

    m_paintRotationJitterLabel = new QLabel(this);
    m_paintRotationJitterSlider = new QSlider(Qt::Horizontal, this);
    m_paintRotationJitterSlider->setRange(0, 180);
    m_paintRotationJitterSlider->setValue(0);
    m_paintRotationJitterSlider->setFixedWidth(60);
    m_paintRotationJitterValueLabel = new QLabel(QStringLiteral("0°"), this);
    m_paintRotationJitterValueLabel->setFixedWidth(40);
    connect(m_paintRotationJitterSlider, &QSlider::valueChanged, this, [this](int val) {
        m_paintRotationJitterValueLabel->setText(QString::number(val) + QStringLiteral("°"));
        if (m_canvas) m_canvas->setPaintRotationJitter(val);
    });
    paintLayout->addWidget(m_paintRotationJitterLabel);
    paintLayout->addWidget(m_paintRotationJitterSlider);
    paintLayout->addWidget(m_paintRotationJitterValueLabel);

    m_paintReplacementLabel = new QLabel(this);
    m_paintReplacementCombo = new QComboBox(this);
    m_paintReplacementCombo->addItem(QStringLiteral("Color"), 2);
    m_paintReplacementCombo->addItem(QStringLiteral("Hue"), 0);
    m_paintReplacementCombo->addItem(QStringLiteral("Saturation"), 1);
    m_paintReplacementCombo->addItem(QStringLiteral("Luminosity"), 3);
    connect(m_paintReplacementCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                if (m_canvas && index >= 0)
                    m_canvas->setPaintReplacementMode(
                        m_paintReplacementCombo->itemData(index).toInt());
            });
    paintLayout->addWidget(m_paintReplacementLabel);
    paintLayout->addWidget(m_paintReplacementCombo);

    m_paintPatternBtn = new QPushButton(this);
    connect(m_paintPatternBtn, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, QString(), QString(),
            QStringLiteral("Images (*.png *.jpg *.jpeg *.webp *.bmp);;All Files (*)"));
        if (path.isEmpty())
            return;
        const QImage pattern(path);
        if (pattern.isNull())
            return;
        if (m_canvas) {
            m_canvas->setPaintTexture(pattern);
            m_canvas->setPaintBrush(9); // BrushType::PatternStamp
        }
        syncPaintBrushType(9);
        emit paintBrushTypeChosen(9);
        m_paintPatternBtn->setToolTip(QFileInfo(path).fileName());
    });
    paintLayout->addWidget(m_paintPatternBtn);

    m_paintWetnessLabel = new QLabel(this);
    m_paintWetnessSlider = new QSlider(Qt::Horizontal, this);
    m_paintWetnessSlider->setRange(0, 100);
    m_paintWetnessSlider->setValue(25);
    m_paintWetnessSlider->setFixedWidth(60);
    m_paintWetnessValueLabel = new QLabel(QStringLiteral("25%"), this);
    m_paintWetnessValueLabel->setFixedWidth(40);
    connect(m_paintWetnessSlider, &QSlider::valueChanged, this, [this](int val) {
        m_paintWetnessValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        if (m_canvas) m_canvas->setPaintMixWetness(val / 100.0);
    });
    paintLayout->addWidget(m_paintWetnessLabel);
    paintLayout->addWidget(m_paintWetnessSlider);
    paintLayout->addWidget(m_paintWetnessValueLabel);

    m_paintTipCursorCheck = new QCheckBox(this);
    connect(m_paintTipCursorCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (m_canvas) m_canvas->setBrushTipCursor(on);
    });
    paintLayout->addWidget(m_paintTipCursorCheck);

    m_paintTargetLabel = new QLabel(this);
    m_paintTargetLabel->setObjectName(QStringLiteral("HintLabel"));
    m_paintTargetLabel->setVisible(false);
    paintLayout->addWidget(m_paintTargetLabel);
    m_paintHintLabel = new QLabel(this);
    m_paintHintLabel->setObjectName(QStringLiteral("HintLabel"));
    // Dica no fim e encolhível: com os controlos condicionais ocultos (F13)
    // a fila cabe; em larguras pequenas é a dica que cede primeiro (F1/F9).
    m_paintHintLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_paintHintLabel->setMinimumWidth(0);
    paintLayout->addWidget(m_paintHintLabel);
    // Valores do Paint editáveis por duplo-clique (critique F16).
    for (QLabel* lbl : {m_paintSizeValueLabel, m_paintOpacityValueLabel,
                        m_paintSpacingValueLabel, m_paintJitterValueLabel,
                        m_paintHardnessValueLabel}) {
        if (lbl) {
            lbl->installEventFilter(this);
            lbl->setCursor(Qt::PointingHandCursor);
            // Affordance visível do duplo-clique (critique F16).
            lbl->setStyleSheet(QStringLiteral("text-decoration: underline;"));
        }
    }
    paintLayout->addStretch();
    m_stack->addWidget(paintPage);

    // --- Página 6: Preenchimento (Flood Fill Tool) ---
    QWidget* floodPage = new QWidget(this);
    QHBoxLayout* floodLayout = new QHBoxLayout(floodPage);
    floodLayout->setContentsMargins(8, 2, 8, 2);
    floodLayout->setSpacing(8);

    m_floodColorBtn = new QPushButton(this);
    m_floodColorBtn->setFixedSize(28, 24);
    m_floodColorBtn->setStyleSheet(swatchStyle(m_currentPaintColor));
    connect(m_floodColorBtn, &QPushButton::clicked, this, [this] {
        const QColor chosen = QColorDialog::getColor(m_currentPaintColor, this);
        if (chosen.isValid())
            setPaintColor(chosen);
    });

    m_floodTolLabel = new QLabel(this);
    m_floodTolSlider = new QSlider(Qt::Horizontal, this);
    m_floodTolSlider->setRange(0, 100);
    m_floodTolSlider->setValue(25);
    m_floodTolSlider->setFixedWidth(120);
    m_floodTolValueLabel = new QLabel(QStringLiteral("25%"), this);
    m_floodTolValueLabel->setFixedWidth(36);
    connect(m_floodTolSlider, &QSlider::valueChanged, this, [this](int val) {
        m_floodTolValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        if (m_canvas) m_canvas->setWandTolerance(val);
        if (m_wandTolSlider && m_wandTolSlider->value() != val) {
            const QSignalBlocker blocker(m_wandTolSlider);
            m_wandTolSlider->setValue(val);
            if (m_wandTolValueLabel)
                m_wandTolValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        }
    });

    floodLayout->addWidget(m_floodColorBtn);
    floodLayout->addWidget(m_floodTolLabel);
    floodLayout->addWidget(m_floodTolSlider);
    floodLayout->addWidget(m_floodTolValueLabel);
    m_floodOpacityLabel = new QLabel(this);
    m_floodOpacitySlider = new QSlider(Qt::Horizontal, this);
    m_floodOpacitySlider->setRange(10, 100);
    m_floodOpacitySlider->setValue(100);
    m_floodOpacitySlider->setFixedWidth(90);
    m_floodOpacityValueLabel = new QLabel(QStringLiteral("100%"), this);
    m_floodOpacityValueLabel->setFixedWidth(40);
    connect(m_floodOpacitySlider, &QSlider::valueChanged, this, [this](int val) {
        m_floodOpacityValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        if (m_canvas) m_canvas->setFloodOpacity(val / 100.0);
    });
    floodLayout->addWidget(m_floodOpacityLabel);
    floodLayout->addWidget(m_floodOpacitySlider);
    floodLayout->addWidget(m_floodOpacityValueLabel);
    m_floodHintLabel = new QLabel(this);
    m_floodHintLabel->setObjectName(QStringLiteral("HintLabel"));
    floodLayout->addWidget(m_floodHintLabel);
    floodLayout->addStretch();
    m_stack->addWidget(floodPage);

    // --- Página 7: Conta-gotas (Eyedropper Tool) ---
    QWidget* eyedropperPage = new QWidget(this);
    QHBoxLayout* eyedropperLayout = new QHBoxLayout(eyedropperPage);
    eyedropperLayout->setContentsMargins(8, 2, 8, 2);
    eyedropperLayout->setSpacing(8);
    m_eyedropperHintLabel = new QLabel(QStringLiteral("Click the canvas to sample a color."), this);
    eyedropperLayout->addWidget(m_eyedropperHintLabel);
    m_eyedropperSampleLabel = new QLabel(this);
    eyedropperLayout->addWidget(m_eyedropperSampleLabel);
    m_eyedropperSampleCombo = new QComboBox(this);
    m_eyedropperSampleCombo->addItem(QStringLiteral("Point"), 1);
    m_eyedropperSampleCombo->addItem(QStringLiteral("3x3"), 3);
    m_eyedropperSampleCombo->addItem(QStringLiteral("5x5"), 5);
    m_eyedropperSampleCombo->addItem(QStringLiteral("11x11"), 11);
    m_eyedropperSampleCombo->addItem(QStringLiteral("31x31"), 31);
    connect(m_eyedropperSampleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                if (m_canvas && index >= 0)
                    m_canvas->setSampleSize(m_eyedropperSampleCombo->itemData(index).toInt());
            });
    eyedropperLayout->addWidget(m_eyedropperSampleCombo);
    eyedropperLayout->addStretch();
    m_stack->addWidget(eyedropperPage);

    // --- Página 8: Seleção retangular/elíptica (Marquee) ---
    QWidget* marqueePage = new QWidget(this);
    auto* marqueeLayout = new QHBoxLayout(marqueePage);
    marqueeLayout->setContentsMargins(8, 2, 8, 2);
    marqueeLayout->setSpacing(8);

    m_marqueeShapeLabel = new QLabel(QStringLiteral("Shape"), this);
    m_marqueeShapeCombo = new QComboBox(this);
    m_marqueeShapeCombo->addItem(QStringLiteral("Rectangle"), 0);
    m_marqueeShapeCombo->addItem(QStringLiteral("Ellipse"), 1);
    connect(m_marqueeShapeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                if (m_canvas) m_canvas->setMarqueeEllipse(index == 1);
            });

    m_marqueeFeatherLabel = new QLabel(QStringLiteral("Feather"), this);
    m_marqueeFeatherSlider = new QSlider(Qt::Horizontal, this);
    m_marqueeFeatherSlider->setRange(0, 40);
    m_marqueeFeatherSlider->setValue(0);
    m_marqueeFeatherSlider->setMinimumWidth(90);
    m_marqueeFeatherValueLabel = new QLabel(QStringLiteral("0 px"), this);
    m_marqueeFeatherValueLabel->setMinimumWidth(44);
    connect(m_marqueeFeatherSlider, &QSlider::valueChanged, this, [this](int value) {
        if (m_marqueeFeatherValueLabel)
            m_marqueeFeatherValueLabel->setText(QStringLiteral("%1 px").arg(value));
        if (m_canvas) m_canvas->setMarqueeFeather(value);
    });

    marqueeLayout->addWidget(m_marqueeShapeLabel);
    marqueeLayout->addWidget(m_marqueeShapeCombo);
    marqueeLayout->addWidget(m_marqueeFeatherLabel);
    marqueeLayout->addWidget(m_marqueeFeatherSlider);
    marqueeLayout->addWidget(m_marqueeFeatherValueLabel);

    m_marqueeModeLabel = new QLabel(this);
    m_marqueeModeCombo = new QComboBox(this);
    m_marqueeModeCombo->addItem(QStringLiteral("New"), 0);
    m_marqueeModeCombo->addItem(QStringLiteral("Add"), 1);
    m_marqueeModeCombo->addItem(QStringLiteral("Subtract"), 2);
    m_marqueeModeCombo->addItem(QStringLiteral("Intersect"), 3);
    connect(m_marqueeModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                if (m_canvas) m_canvas->setMarqueeCombineMode(index);
            });
    marqueeLayout->addWidget(m_marqueeModeLabel);
    marqueeLayout->addWidget(m_marqueeModeCombo);

    m_marqueeRatioLabel = new QLabel(this);
    m_marqueeRatioCombo = new QComboBox(this);
    m_marqueeRatioCombo->addItem(QStringLiteral("Free"), 0.0);
    m_marqueeRatioCombo->addItem(QStringLiteral("1:1"), 1.0);
    m_marqueeRatioCombo->addItem(QStringLiteral("4:3"), 4.0 / 3.0);
    m_marqueeRatioCombo->addItem(QStringLiteral("3:2"), 3.0 / 2.0);
    m_marqueeRatioCombo->addItem(QStringLiteral("16:9"), 16.0 / 9.0);
    m_marqueeRatioCombo->addItem(QStringLiteral("2:1"), 2.0);
    connect(m_marqueeRatioCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                if (m_canvas && index >= 0)
                    m_canvas->setMarqueeFixedRatio(m_marqueeRatioCombo->itemData(index).toDouble());
            });
    marqueeLayout->addWidget(m_marqueeRatioLabel);
    marqueeLayout->addWidget(m_marqueeRatioCombo);

    m_marqueeFixedSizeLabel = new QLabel(this);
    m_marqueeFixedWSpin = new QSpinBox(this);
    m_marqueeFixedWSpin->setRange(0, 99999);
    m_marqueeFixedWSpin->setSuffix(QStringLiteral(" px"));
    m_marqueeFixedWSpin->setFixedWidth(86);
    m_marqueeFixedHSpin = new QSpinBox(this);
    m_marqueeFixedHSpin->setRange(0, 99999);
    m_marqueeFixedHSpin->setSuffix(QStringLiteral(" px"));
    m_marqueeFixedHSpin->setFixedWidth(86);
    auto fixedSizeChanged = [this]() {
        if (m_canvas)
            m_canvas->setMarqueeFixedSize(m_marqueeFixedWSpin->value(), m_marqueeFixedHSpin->value());
    };
    connect(m_marqueeFixedWSpin, qOverload<int>(&QSpinBox::valueChanged), this, fixedSizeChanged);
    connect(m_marqueeFixedHSpin, qOverload<int>(&QSpinBox::valueChanged), this, fixedSizeChanged);
    marqueeLayout->addWidget(m_marqueeFixedSizeLabel);
    marqueeLayout->addWidget(m_marqueeFixedWSpin);
    marqueeLayout->addWidget(m_marqueeFixedHSpin);

    m_marqueeClearBtn = new QPushButton(this);
    connect(m_marqueeClearBtn, &QPushButton::clicked, this, [this] {
        if (m_canvas) m_canvas->clearMarqueeFixedGeometry();
        syncMarqueeControls();
    });
    marqueeLayout->addWidget(m_marqueeClearBtn);

    m_marqueeNumericBtn = new QPushButton(this);
    connect(m_marqueeNumericBtn, &QPushButton::clicked, this, [this]() {
        emit marqueeNumericRequested();
    });
    marqueeLayout->addWidget(m_marqueeNumericBtn);
    m_marqueeHintLabel = new QLabel(this);
    m_marqueeHintLabel->setObjectName(QStringLiteral("HintLabel"));
    marqueeLayout->addWidget(m_marqueeHintLabel);
    marqueeLayout->addStretch();
    m_stack->addWidget(marqueePage);

    // --- Página 9: Gradiente (Gradient) ---
    QWidget* gradientPage = new QWidget(this);
    auto* gradientLayout = new QHBoxLayout(gradientPage);
    gradientLayout->setContentsMargins(8, 2, 8, 2);
    gradientLayout->setSpacing(8);

    m_gradientTypeLabel = new QLabel(QStringLiteral("Type"), this);
    m_gradientTypeCombo = new QComboBox(this);
    m_gradientTypeCombo->addItem(QStringLiteral("Linear"), 0);
    m_gradientTypeCombo->addItem(QStringLiteral("Radial"), 1);
    m_gradientTypeCombo->addItem(QStringLiteral("Angular"), 2);
    m_gradientTypeCombo->addItem(QStringLiteral("Reflected"), 3);
    m_gradientTypeCombo->addItem(QStringLiteral("Diamond"), 4);
    connect(m_gradientTypeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                if (m_canvas && index >= 0)
                    m_canvas->setGradientMode(m_gradientTypeCombo->itemData(index).toInt());
            });

    m_gradientStartColorBtn = new QPushButton(this);
    m_gradientStartColorBtn->setFixedSize(34, 24);
    m_gradientStartColorBtn->setToolTip(QStringLiteral("Start color"));
    m_gradientStartColorBtn->setStyleSheet(swatchStyle(m_gradientStartColor));
    connect(m_gradientStartColorBtn, &QPushButton::clicked, this, [this] {
        const QColor chosen = QColorDialog::getColor(
            m_gradientStartColor, this,
            m_i18n ? m_i18n->t("editor", "tools.gradient.start")
                   : QStringLiteral("Start color"),
            QColorDialog::ShowAlphaChannel);
        if (!chosen.isValid())
            return;
        m_gradientStartColor = chosen;
        m_gradientStartColorBtn->setStyleSheet(swatchStyle(chosen));
        if (m_canvas) m_canvas->setGradientStartColor(chosen);
    });

    m_gradientEndColorBtn = new QPushButton(this);
    m_gradientEndColorBtn->setFixedSize(34, 24);
    m_gradientEndColorBtn->setToolTip(QStringLiteral("End color"));
    {
        QColor end = m_gradientEndColor;
        end.setAlpha(255);
        m_gradientEndColorBtn->setStyleSheet(swatchStyle(end, true));
    }
    connect(m_gradientEndColorBtn, &QPushButton::clicked, this, [this] {
        const QColor chosen = QColorDialog::getColor(
            m_gradientEndColor, this,
            m_i18n ? m_i18n->t("editor", "tools.gradient.end")
                   : QStringLiteral("End color"),
            QColorDialog::ShowAlphaChannel);
        if (!chosen.isValid())
            return;
        m_gradientEndColor = chosen;
        m_gradientEndColorBtn->setStyleSheet(swatchStyle(chosen, chosen.alpha() < 255));
        if (m_canvas) m_canvas->setGradientEndColor(chosen);
    });

    m_gradientOpacityLabel = new QLabel(QStringLiteral("Opacity"), this);
    m_gradientOpacitySlider = new QSlider(Qt::Horizontal, this);
    m_gradientOpacitySlider->setRange(10, 100);
    m_gradientOpacitySlider->setValue(100);
    m_gradientOpacitySlider->setMinimumWidth(90);
    m_gradientOpacityValueLabel = new QLabel(QStringLiteral("100%"), this);
    m_gradientOpacityValueLabel->setMinimumWidth(44);
    connect(m_gradientOpacitySlider, &QSlider::valueChanged, this, [this](int value) {
        if (m_gradientOpacityValueLabel)
            m_gradientOpacityValueLabel->setText(QStringLiteral("%1%").arg(value));
        if (m_canvas) m_canvas->setGradientOpacity(value / 100.0);
    });

    gradientLayout->addWidget(m_gradientTypeLabel);
    gradientLayout->addWidget(m_gradientTypeCombo);
    gradientLayout->addWidget(m_gradientStartColorBtn);
    gradientLayout->addWidget(m_gradientEndColorBtn);
    gradientLayout->addWidget(m_gradientOpacityLabel);
    gradientLayout->addWidget(m_gradientOpacitySlider);
    gradientLayout->addWidget(m_gradientOpacityValueLabel);
    m_gradientHintLabel = new QLabel(this);
    m_gradientHintLabel->setObjectName(QStringLiteral("HintLabel"));
    gradientLayout->addWidget(m_gradientHintLabel);
    gradientLayout->addStretch();
    m_stack->addWidget(gradientPage);

    // --- Página 10: Retoque (Retouch) ---
    QWidget* retouchPage = new QWidget(this);
    auto* retouchLayout = new QHBoxLayout(retouchPage);
    retouchLayout->setContentsMargins(8, 2, 8, 2);
    retouchLayout->setSpacing(8);

    m_retouchModeLabel = new QLabel(QStringLiteral("Mode"), this);
    m_retouchModeCombo = new QComboBox(this);
    m_retouchModeCombo->addItem(QStringLiteral("Blur"), 0);
    m_retouchModeCombo->addItem(QStringLiteral("Sharpen"), 1);
    m_retouchModeCombo->addItem(QStringLiteral("Smudge"), 2);
    m_retouchModeCombo->addItem(QStringLiteral("Dodge (lighten)"), 3);
    m_retouchModeCombo->addItem(QStringLiteral("Burn (darken)"), 4);
    m_retouchModeCombo->addItem(QStringLiteral("Sponge (desaturate)"), 5);
    connect(m_retouchModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                if (m_canvas) m_canvas->setRetouchMode(index);
                if (index >= 0) emit retouchModeChosen(index);
            });

    m_retouchSizeLabel = new QLabel(QStringLiteral("Size"), this);
    m_retouchSizeSlider = new QSlider(Qt::Horizontal, this);
    m_retouchSizeSlider->setRange(4, 200);
    m_retouchSizeSlider->setValue(40);
    m_retouchSizeSlider->setMinimumWidth(90);
    m_retouchSizeValueLabel = new QLabel(QStringLiteral("40 px"), this);
    m_retouchSizeValueLabel->setMinimumWidth(52);
    connect(m_retouchSizeSlider, &QSlider::valueChanged, this, [this](int value) {
        if (m_retouchSizeValueLabel)
            m_retouchSizeValueLabel->setText(QStringLiteral("%1 px").arg(value));
        if (m_canvas) m_canvas->setRetouchSize(value);
    });

    m_retouchStrengthLabel = new QLabel(QStringLiteral("Strength"), this);
    m_retouchStrengthSlider = new QSlider(Qt::Horizontal, this);
    m_retouchStrengthSlider->setRange(5, 100);
    m_retouchStrengthSlider->setValue(40);
    m_retouchStrengthSlider->setMinimumWidth(90);
    m_retouchStrengthValueLabel = new QLabel(QStringLiteral("40%"), this);
    m_retouchStrengthValueLabel->setMinimumWidth(44);
    connect(m_retouchStrengthSlider, &QSlider::valueChanged, this, [this](int value) {
        if (m_retouchStrengthValueLabel)
            m_retouchStrengthValueLabel->setText(QStringLiteral("%1%").arg(value));
        if (m_canvas) m_canvas->setRetouchStrength(value / 100.0);
    });

    retouchLayout->addWidget(m_retouchModeLabel);
    retouchLayout->addWidget(m_retouchModeCombo);
    retouchLayout->addWidget(m_retouchSizeLabel);
    retouchLayout->addWidget(m_retouchSizeSlider);
    retouchLayout->addWidget(m_retouchSizeValueLabel);
    retouchLayout->addWidget(m_retouchStrengthLabel);
    retouchLayout->addWidget(m_retouchStrengthSlider);
    retouchLayout->addWidget(m_retouchStrengthValueLabel);
    m_retouchHintLabel = new QLabel(this);
    m_retouchHintLabel->setObjectName(QStringLiteral("HintLabel"));
    retouchLayout->addWidget(m_retouchHintLabel);
    retouchLayout->addStretch();
    m_stack->addWidget(retouchPage);

    // --- Página 11: Reparo (Healing) ---
    QWidget* healingPage = new QWidget(this);
    auto* healingLayout = new QHBoxLayout(healingPage);
    healingLayout->setContentsMargins(8, 2, 8, 2);
    healingLayout->setSpacing(8);

    m_healingModeLabel = new QLabel(QStringLiteral("Mode"), this);
    m_healingModeCombo = new QComboBox(this);
    m_healingModeCombo->addItem(QStringLiteral("Spot Healing"), 0);
    m_healingModeCombo->addItem(QStringLiteral("Red Eye"), 1);
    connect(m_healingModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                if (m_canvas) m_canvas->setHealingMode(index);
                // RedEye usa só o raio: Strength não tem efeito nesse modo.
                const bool spot = index == 0;
                if (m_healingStrengthSlider) m_healingStrengthSlider->setEnabled(spot);
                if (m_healingStrengthLabel) m_healingStrengthLabel->setEnabled(spot);
                if (m_healingStrengthValueLabel) m_healingStrengthValueLabel->setEnabled(spot);
                if (m_healingHardnessSlider) m_healingHardnessSlider->setEnabled(spot);
                if (m_healingHardnessLabel) m_healingHardnessLabel->setEnabled(spot);
                if (m_healingHardnessValueLabel) m_healingHardnessValueLabel->setEnabled(spot);
            });

    m_healingRadiusLabel = new QLabel(QStringLiteral("Radius"), this);
    m_healingRadiusSlider = new QSlider(Qt::Horizontal, this);
    m_healingRadiusSlider->setRange(4, 120);
    m_healingRadiusSlider->setValue(24);
    m_healingRadiusSlider->setMinimumWidth(90);
    m_healingRadiusValueLabel = new QLabel(QStringLiteral("24 px"), this);
    m_healingRadiusValueLabel->setMinimumWidth(52);
    connect(m_healingRadiusSlider, &QSlider::valueChanged, this, [this](int value) {
        if (m_healingRadiusValueLabel)
            m_healingRadiusValueLabel->setText(QStringLiteral("%1 px").arg(value));
        if (m_canvas) m_canvas->setHealingRadius(value);
    });

    m_healingStrengthLabel = new QLabel(QStringLiteral("Strength"), this);
    m_healingStrengthSlider = new QSlider(Qt::Horizontal, this);
    m_healingStrengthSlider->setRange(5, 100);
    m_healingStrengthSlider->setValue(85);
    m_healingStrengthSlider->setMinimumWidth(90);
    m_healingStrengthValueLabel = new QLabel(QStringLiteral("85%"), this);
    m_healingStrengthValueLabel->setMinimumWidth(44);
    connect(m_healingStrengthSlider, &QSlider::valueChanged, this, [this](int value) {
        if (m_healingStrengthValueLabel)
            m_healingStrengthValueLabel->setText(QStringLiteral("%1%").arg(value));
        if (m_canvas) m_canvas->setHealingStrength(value / 100.0);
    });

    healingLayout->addWidget(m_healingModeLabel);
    healingLayout->addWidget(m_healingModeCombo);
    healingLayout->addWidget(m_healingRadiusLabel);
    healingLayout->addWidget(m_healingRadiusSlider);
    healingLayout->addWidget(m_healingRadiusValueLabel);
    healingLayout->addWidget(m_healingStrengthLabel);
    healingLayout->addWidget(m_healingStrengthSlider);
    healingLayout->addWidget(m_healingStrengthValueLabel);
    m_healingHardnessLabel = new QLabel(this);
    m_healingHardnessSlider = new QSlider(Qt::Horizontal, this);
    m_healingHardnessSlider->setRange(0, 100);
    m_healingHardnessSlider->setValue(70);
    m_healingHardnessSlider->setMinimumWidth(90);
    m_healingHardnessValueLabel = new QLabel(QStringLiteral("70%"), this);
    m_healingHardnessValueLabel->setMinimumWidth(40);
    connect(m_healingHardnessSlider, &QSlider::valueChanged, this, [this](int val) {
        m_healingHardnessValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        if (m_canvas) m_canvas->setHealingHardness(val / 100.0);
    });
    healingLayout->addWidget(m_healingHardnessLabel);
    healingLayout->addWidget(m_healingHardnessSlider);
    healingLayout->addWidget(m_healingHardnessValueLabel);
    m_healingHintLabel = new QLabel(this);
    m_healingHintLabel->setObjectName(QStringLiteral("HintLabel"));
    healingLayout->addWidget(m_healingHintLabel);
    healingLayout->addStretch();
    QWidget* penPage = new QWidget(this);
    QHBoxLayout* penLayout = new QHBoxLayout(penPage);
    penLayout->setContentsMargins(4, 4, 4, 4);
    m_penColorLabel = new QLabel(QStringLiteral("Traço:"), this);
    penLayout->addWidget(m_penColorLabel);
    m_penColorBtn = new QPushButton(this);
    m_penColorBtn->setFixedSize(28, 24);
    m_penColorBtn->setStyleSheet(swatchStyle(m_penColor));
    connect(m_penColorBtn, &QPushButton::clicked, this, [this] {
        const QColor chosen = QColorDialog::getColor(m_penColor, this);
        if (chosen.isValid()) {
            m_penColor = chosen;
            m_penColorBtn->setStyleSheet(swatchStyle(chosen));
            if (m_canvas) m_canvas->setPenStrokeColor(chosen);
        }
    });
    penLayout->addWidget(m_penColorBtn);
    m_penWidthLabel = new QLabel(QStringLiteral("Espessura:"), this);
    penLayout->addWidget(m_penWidthLabel);
    m_penWidthSpin = new QDoubleSpinBox(this);
    m_penWidthSpin->setRange(1.0, 40.0);
    m_penWidthSpin->setDecimals(0);
    m_penWidthSpin->setValue(3.0);
    m_penWidthSpin->setSuffix(QStringLiteral(" px"));
    connect(m_penWidthSpin, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, [this](double w) {
                if (m_canvas) m_canvas->setPenStrokeWidth(w);
            });
    penLayout->addWidget(m_penWidthSpin);

    m_penFillLabel = new QLabel(this);
    penLayout->addWidget(m_penFillLabel);
    m_penFillBtn = new QPushButton(this);
    m_penFillBtn->setFixedSize(28, 24);
    m_penFillBtn->setStyleSheet(swatchStyle(m_penFillColor));
    connect(m_penFillBtn, &QPushButton::clicked, this, [this] {
        const QColor chosen = QColorDialog::getColor(
            m_penFillColor, this, QString(), QColorDialog::ShowAlphaChannel);
        if (chosen.isValid()) {
            m_penFillColor = chosen;
            m_penFillBtn->setStyleSheet(swatchStyle(chosen));
            if (m_canvas) m_canvas->setPenFillColor(chosen);
        }
    });
    penLayout->addWidget(m_penFillBtn);

    m_penFinishBtn = new QPushButton(this);
    m_penFinishBtn->setIcon(ThemeIcons::actionCheck());
    connect(m_penFinishBtn, &QPushButton::clicked, this, [this] {
        if (m_canvas) m_canvas->finishPenPath();
    });
    penLayout->addWidget(m_penFinishBtn);

    m_penCancelBtn = new QPushButton(this);
    m_penCancelBtn->setIcon(ThemeIcons::actionCancel());
    connect(m_penCancelBtn, &QPushButton::clicked, this, [this] {
        if (m_canvas) m_canvas->cancelPenPath();
    });
    penLayout->addWidget(m_penCancelBtn);
    m_penHintLabel = new QLabel(this);
    m_penHintLabel->setObjectName(QStringLiteral("HintLabel"));
    penLayout->addWidget(m_penHintLabel);
    penLayout->addStretch(1);

    m_stack->addWidget(healingPage);
    m_stack->addWidget(penPage);

    // --- Página 13: Laço (poligonal / magnético / feather / raio) ---
    QWidget* lassoPage = new QWidget(this);
    auto* lassoLayout = new QHBoxLayout(lassoPage);
    lassoLayout->setContentsMargins(8, 2, 8, 2);
    lassoLayout->setSpacing(8);

    m_lassoModeLabel = new QLabel(this);
    m_lassoModeCombo = new QComboBox(this);
    m_lassoModeCombo->addItem(QStringLiteral("New"), 0);
    m_lassoModeCombo->addItem(QStringLiteral("Add"), 1);
    m_lassoModeCombo->addItem(QStringLiteral("Subtract"), 2);
    m_lassoModeCombo->addItem(QStringLiteral("Intersect"), 3);
    connect(m_lassoModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                if (m_canvas) m_canvas->setLassoCombineMode(index);
            });
    lassoLayout->addWidget(m_lassoModeLabel);
    lassoLayout->addWidget(m_lassoModeCombo);

    m_lassoPolygonalCheck = new QCheckBox(QStringLiteral("Polygonal"), this);
    connect(m_lassoPolygonalCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (m_canvas) m_canvas->setLassoPolygonal(on);
        updateLassoHint();
    });
    lassoLayout->addWidget(m_lassoPolygonalCheck);

    m_lassoMagneticCheck = new QCheckBox(QStringLiteral("Magnetic"), this);
    connect(m_lassoMagneticCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (m_canvas) m_canvas->setLassoMagnetic(on);
        updateLassoHint();
    });
    lassoLayout->addWidget(m_lassoMagneticCheck);

    m_lassoFeatherLabel = new QLabel(QStringLiteral("Feather"), this);
    lassoLayout->addWidget(m_lassoFeatherLabel);
    m_lassoFeatherSlider = new QSlider(Qt::Horizontal, this);
    m_lassoFeatherSlider->setRange(0, 50);
    m_lassoFeatherSlider->setValue(0);
    m_lassoFeatherSlider->setMinimumWidth(90);
    m_lassoFeatherValueLabel = new QLabel(QStringLiteral("0 px"), this);
    m_lassoFeatherValueLabel->setMinimumWidth(44);
    connect(m_lassoFeatherSlider, &QSlider::valueChanged, this, [this](int v) {
        if (m_lassoFeatherValueLabel)
            m_lassoFeatherValueLabel->setText(QStringLiteral("%1 px").arg(v));
        if (m_canvas) m_canvas->setLassoFeather(v);
    });
    lassoLayout->addWidget(m_lassoFeatherSlider);
    lassoLayout->addWidget(m_lassoFeatherValueLabel);

    m_lassoRadiusLabel = new QLabel(QStringLiteral("Magnetic Radius"), this);
    lassoLayout->addWidget(m_lassoRadiusLabel);
    m_lassoRadiusSlider = new QSlider(Qt::Horizontal, this);
    m_lassoRadiusSlider->setRange(2, 64);
    m_lassoRadiusSlider->setValue(12);
    m_lassoRadiusSlider->setMinimumWidth(90);
    m_lassoRadiusValueLabel = new QLabel(QStringLiteral("12 px"), this);
    m_lassoRadiusValueLabel->setMinimumWidth(44);
    connect(m_lassoRadiusSlider, &QSlider::valueChanged, this, [this](int v) {
        if (m_lassoRadiusValueLabel)
            m_lassoRadiusValueLabel->setText(QStringLiteral("%1 px").arg(v));
        if (m_canvas) m_canvas->setLassoMagneticRadius(v);
    });
    lassoLayout->addWidget(m_lassoRadiusSlider);
    lassoLayout->addWidget(m_lassoRadiusValueLabel);
    m_lassoHintLabel = new QLabel(this);
    m_lassoHintLabel->setObjectName(QStringLiteral("HintLabel"));
    lassoLayout->addWidget(m_lassoHintLabel);
    lassoLayout->addStretch();
    m_stack->addWidget(lassoPage);

    // --- Página 14: Edição de Nós (VectorNodes) ---
    // Antes partilhava a página da Caneta (cor/espessura do traço novo),
    // que não significa nada para editar nós existentes.
    QWidget* vectorNodesPage = new QWidget(this);
    auto* vectorNodesLayout = new QHBoxLayout(vectorNodesPage);
    vectorNodesLayout->setContentsMargins(8, 2, 8, 2);
    vectorNodesLayout->setSpacing(8);
    m_vectorNodesHintLabel = new QLabel(this);
    m_vectorNodesHintLabel->setObjectName(QStringLiteral("HintLabel"));
    vectorNodesLayout->addWidget(m_vectorNodesHintLabel);
    m_vectorToggleBtn = new QPushButton(this);
    connect(m_vectorToggleBtn, &QPushButton::clicked, this, [this] {
        if (m_canvas) m_canvas->vectorToggleClosed();
    });
    vectorNodesLayout->addWidget(m_vectorToggleBtn);
    m_vectorDeleteBtn = new QPushButton(this);
    connect(m_vectorDeleteBtn, &QPushButton::clicked, this, [this] {
        if (m_canvas) m_canvas->vectorDeleteNode();
    });
    vectorNodesLayout->addWidget(m_vectorDeleteBtn);
    vectorNodesLayout->addStretch();
    m_stack->addWidget(vectorNodesPage);

    // --- Página 15: Seleção Rápida (Quick Selection) ---
    QWidget* quickSelectPage = new QWidget(this);
    auto* quickSelectLayout = new QHBoxLayout(quickSelectPage);
    quickSelectLayout->setContentsMargins(8, 2, 8, 2);
    quickSelectLayout->setSpacing(8);

    m_quickSelectModeLabel = new QLabel(this);
    m_quickSelectModeCombo = new QComboBox(this);
    m_quickSelectModeCombo->addItem(QStringLiteral("Add"), 0);
    m_quickSelectModeCombo->addItem(QStringLiteral("Subtract"), 1);
    m_quickSelectModeCombo->addItem(QStringLiteral("Intersect"), 2);
    m_quickSelectModeCombo->addItem(QStringLiteral("New"), 3);
    connect(m_quickSelectModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                if (m_canvas) m_canvas->setQuickSelectCombineMode(index);
            });
    quickSelectLayout->addWidget(m_quickSelectModeLabel);
    quickSelectLayout->addWidget(m_quickSelectModeCombo);

    m_quickSelectTolLabel = new QLabel(this);
    m_quickSelectTolSlider = new QSlider(Qt::Horizontal, this);
    m_quickSelectTolSlider->setRange(0, 255);
    m_quickSelectTolSlider->setValue(32);
    m_quickSelectTolSlider->setMinimumWidth(90);
    m_quickSelectTolValueLabel = new QLabel(QStringLiteral("32"), this);
    m_quickSelectTolValueLabel->setMinimumWidth(36);
    connect(m_quickSelectTolSlider, &QSlider::valueChanged, this, [this](int val) {
        m_quickSelectTolValueLabel->setText(QString::number(val));
        if (m_canvas) m_canvas->setQuickSelectTolerance(val);
    });
    quickSelectLayout->addWidget(m_quickSelectTolLabel);
    quickSelectLayout->addWidget(m_quickSelectTolSlider);
    quickSelectLayout->addWidget(m_quickSelectTolValueLabel);

    m_quickSelectSizeLabel = new QLabel(this);
    m_quickSelectSizeSlider = new QSlider(Qt::Horizontal, this);
    m_quickSelectSizeSlider->setRange(2, 300);
    m_quickSelectSizeSlider->setValue(24);
    m_quickSelectSizeSlider->setMinimumWidth(90);
    m_quickSelectSizeValueLabel = new QLabel(QStringLiteral("24 px"), this);
    m_quickSelectSizeValueLabel->setMinimumWidth(44);
    connect(m_quickSelectSizeSlider, &QSlider::valueChanged, this, [this](int val) {
        m_quickSelectSizeValueLabel->setText(QString::number(val) + QStringLiteral(" px"));
        if (m_canvas) m_canvas->setQuickSelectBrushSize(val);
    });
    quickSelectLayout->addWidget(m_quickSelectSizeLabel);
    quickSelectLayout->addWidget(m_quickSelectSizeSlider);
    quickSelectLayout->addWidget(m_quickSelectSizeValueLabel);
    m_quickSelectFeatherLabel = new QLabel(this);
    m_quickSelectFeatherSlider = new QSlider(Qt::Horizontal, this);
    m_quickSelectFeatherSlider->setRange(0, 100);
    m_quickSelectFeatherSlider->setValue(0);
    m_quickSelectFeatherSlider->setMinimumWidth(90);
    m_quickSelectFeatherValueLabel = new QLabel(QStringLiteral("0 px"), this);
    m_quickSelectFeatherValueLabel->setMinimumWidth(44);
    connect(m_quickSelectFeatherSlider, &QSlider::valueChanged, this, [this](int val) {
        m_quickSelectFeatherValueLabel->setText(QString::number(val) + QStringLiteral(" px"));
        if (m_canvas) m_canvas->setQuickSelectFeather(val);
    });
    quickSelectLayout->addWidget(m_quickSelectFeatherLabel);
    quickSelectLayout->addWidget(m_quickSelectFeatherSlider);
    quickSelectLayout->addWidget(m_quickSelectFeatherValueLabel);
    quickSelectLayout->addStretch();
    m_stack->addWidget(quickSelectPage);

    // --- Página 16: Navegação (Mão / Zoom) ---
    QWidget* viewPage = new QWidget(this);
    auto* viewLayout = new QHBoxLayout(viewPage);
    viewLayout->setContentsMargins(8, 2, 8, 2);
    viewLayout->setSpacing(8);
    m_viewHintLabel = new QLabel(this);
    m_viewHintLabel->setObjectName(QStringLiteral("HintLabel"));
    viewLayout->addWidget(m_viewHintLabel);
    viewLayout->addStretch();
    m_stack->addWidget(viewPage);

    // --- Página 17: Pincel de Histórico (History Brush) ---
    QWidget* historyPage = new QWidget(this);
    auto* historyLayout = new QHBoxLayout(historyPage);
    historyLayout->setContentsMargins(8, 2, 8, 2);
    historyLayout->setSpacing(8);

    m_historyStateLabel = new QLabel(this);
    m_historyStateSlider = new QSlider(Qt::Horizontal, this);
    m_historyStateSlider->setRange(0, 0);
    m_historyStateSlider->setMinimumWidth(90);
    m_historyStateValueLabel = new QLabel(QStringLiteral("0 / 0"), this);
    m_historyStateValueLabel->setMinimumWidth(52);
    connect(m_historyStateSlider, &QSlider::valueChanged, this, [this](int val) {
        const int total = m_historyStateSlider->maximum() + 1;
        m_historyStateValueLabel->setText(
            m_i18n ? m_i18n->t("editor", "tools.historyBrush.stateOf")
                         .arg(val + 1).arg(total)
                   : QStringLiteral("%1 / %2").arg(val + 1).arg(total));
        if (m_canvas) m_canvas->setHistorySnapshotIndex(val);
    });
    historyLayout->addWidget(m_historyStateLabel);
    historyLayout->addWidget(m_historyStateSlider);
    historyLayout->addWidget(m_historyStateValueLabel);

    m_historySizeLabel = new QLabel(this);
    m_historySizeSlider = new QSlider(Qt::Horizontal, this);
    m_historySizeSlider->setRange(2, 400);
    m_historySizeSlider->setValue(40);
    m_historySizeSlider->setMinimumWidth(90);
    m_historySizeValueLabel = new QLabel(QStringLiteral("40 px"), this);
    m_historySizeValueLabel->setMinimumWidth(44);
    connect(m_historySizeSlider, &QSlider::valueChanged, this, [this](int val) {
        m_historySizeValueLabel->setText(QString::number(val) + QStringLiteral(" px"));
        if (m_canvas) m_canvas->setHistoryBrushSize(val);
    });
    historyLayout->addWidget(m_historySizeLabel);
    historyLayout->addWidget(m_historySizeSlider);
    historyLayout->addWidget(m_historySizeValueLabel);

    m_historyOpacityLabel = new QLabel(this);
    m_historyOpacitySlider = new QSlider(Qt::Horizontal, this);
    m_historyOpacitySlider->setRange(10, 100);
    m_historyOpacitySlider->setValue(100);
    m_historyOpacitySlider->setMinimumWidth(90);
    m_historyOpacityValueLabel = new QLabel(QStringLiteral("100%"), this);
    m_historyOpacityValueLabel->setMinimumWidth(40);
    connect(m_historyOpacitySlider, &QSlider::valueChanged, this, [this](int val) {
        m_historyOpacityValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        if (m_canvas) m_canvas->setHistoryBrushOpacity(val / 100.0);
    });
    historyLayout->addWidget(m_historyOpacityLabel);
    historyLayout->addWidget(m_historyOpacitySlider);
    historyLayout->addWidget(m_historyOpacityValueLabel);
    historyLayout->addStretch();
    m_stack->addWidget(historyPage);

    // --- Página 18: Liquify ---
    QWidget* liquifyPage = new QWidget(this);
    auto* liquifyLayout = new QHBoxLayout(liquifyPage);
    liquifyLayout->setContentsMargins(8, 2, 8, 2);
    liquifyLayout->setSpacing(8);

    m_liquifyModeLabel = new QLabel(this);
    m_liquifyModeCombo = new QComboBox(this);
    m_liquifyModeCombo->addItem(QStringLiteral("Forward Warp"), 0);
    m_liquifyModeCombo->addItem(QStringLiteral("Twirl Clockwise"), 1);
    m_liquifyModeCombo->addItem(QStringLiteral("Twirl Counter-Clockwise"), 2);
    m_liquifyModeCombo->addItem(QStringLiteral("Pucker"), 3);
    m_liquifyModeCombo->addItem(QStringLiteral("Bloat"), 4);
    connect(m_liquifyModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                if (m_canvas && index >= 0)
                    m_canvas->setLiquifyMode(m_liquifyModeCombo->itemData(index).toInt());
            });
    liquifyLayout->addWidget(m_liquifyModeLabel);
    liquifyLayout->addWidget(m_liquifyModeCombo);

    m_liquifySizeLabel = new QLabel(this);
    m_liquifySizeSlider = new QSlider(Qt::Horizontal, this);
    m_liquifySizeSlider->setRange(4, 600);
    m_liquifySizeSlider->setValue(100);
    m_liquifySizeSlider->setMinimumWidth(90);
    m_liquifySizeValueLabel = new QLabel(QStringLiteral("100 px"), this);
    m_liquifySizeValueLabel->setMinimumWidth(52);
    connect(m_liquifySizeSlider, &QSlider::valueChanged, this, [this](int val) {
        m_liquifySizeValueLabel->setText(QString::number(val) + QStringLiteral(" px"));
        if (m_canvas) m_canvas->setLiquifyBrushSize(val);
    });
    liquifyLayout->addWidget(m_liquifySizeLabel);
    liquifyLayout->addWidget(m_liquifySizeSlider);
    liquifyLayout->addWidget(m_liquifySizeValueLabel);

    m_liquifyStrengthLabel = new QLabel(this);
    m_liquifyStrengthSlider = new QSlider(Qt::Horizontal, this);
    m_liquifyStrengthSlider->setRange(1, 100);
    m_liquifyStrengthSlider->setValue(50);
    m_liquifyStrengthSlider->setMinimumWidth(90);
    m_liquifyStrengthValueLabel = new QLabel(QStringLiteral("50%"), this);
    m_liquifyStrengthValueLabel->setMinimumWidth(40);
    connect(m_liquifyStrengthSlider, &QSlider::valueChanged, this, [this](int val) {
        m_liquifyStrengthValueLabel->setText(QString::number(val) + QStringLiteral("%"));
        if (m_canvas) m_canvas->setLiquifyStrength(val / 100.0);
    });
    liquifyLayout->addWidget(m_liquifyStrengthLabel);
    liquifyLayout->addWidget(m_liquifyStrengthSlider);
    liquifyLayout->addWidget(m_liquifyStrengthValueLabel);
    liquifyLayout->addStretch();
    m_stack->addWidget(liquifyPage);

    // Scroll Area wrapper
    m_stack->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setObjectName(QStringLiteral("ToolOptionsScrollArea"));
    m_scrollArea->setWidget(m_stack);
    m_scrollArea->setWidgetResizable(false);
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_scrollArea->setStyleSheet(QStringLiteral(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollBar:horizontal { height: 8px; margin: 0 8px; }"
    ));

    rootLayout->addWidget(m_scrollArea);
    updatePaintConditionalControls(0);
    updateStackWidthLimits();
}

void ToolOptionsBar::updateStackWidthLimits()
{
    if (!m_stack)
        return;
    // Sem isto, a QStackedWidget usa a largura da página mais larga (Pincel,
    // ~1200 px) como mínimo permanente: o scroll horizontal ficava enorme
    // mesmo nas páginas que cabem, com vazio ao rolar para a direita.
    QWidget* current = m_stack->currentWidget();
    const int w = current ? current->sizeHint().width() : 0;
    if (w <= 0) {
        m_stack->setMinimumWidth(0);
        m_stack->setMaximumWidth(QWIDGETSIZE_MAX);
        return;
    }
    m_stack->setMinimumWidth(w);
    m_stack->setMaximumWidth(w);
}

void ToolOptionsBar::applyCompact(bool compact)
{
    const int sliderMin = compact ? 50 : 90;
    const bool hideLabels = compact;

    for (QLabel* label : {m_cropAspectLabel, m_scissorsModeLabel, m_wandTolLabel,
                          m_cloneRadiusLabel, m_cloneHardnessLabel, m_cloneOpacityLabel,
                          m_paintBrushLabel,
                          m_paintSizeLabel, m_paintOpacityLabel, m_floodTolLabel,
                          m_marqueeShapeLabel, m_marqueeFeatherLabel,
                          m_lassoFeatherLabel, m_lassoRadiusLabel,
                          m_gradientTypeLabel, m_gradientOpacityLabel,
                          m_retouchModeLabel, m_retouchSizeLabel, m_retouchStrengthLabel,
                          m_healingModeLabel, m_healingRadiusLabel,
                          m_healingStrengthLabel,
                          m_penColorLabel, m_penWidthLabel}) {
        if (label)
            label->setVisible(!hideLabels);
    }
    for (QSlider* slider : {m_paintSizeSlider, m_paintOpacitySlider, m_floodTolSlider,
                            m_wandTolSlider, m_cloneRadiusSlider, m_cloneHardnessSlider,
                            m_cloneOpacitySlider, m_marqueeFeatherSlider,
                            m_lassoFeatherSlider, m_lassoRadiusSlider,
                            m_gradientOpacitySlider, m_retouchSizeSlider,
                            m_retouchStrengthSlider, m_healingRadiusSlider,
                            m_healingStrengthSlider}) {
        if (slider)
            slider->setMinimumWidth(sliderMin);
    }
    for (QComboBox* combo : {m_marqueeShapeCombo, m_gradientTypeCombo,
                             m_retouchModeCombo, m_healingModeCombo,
                             m_cropAspectCombo, m_scissorsModeCombo,
                             m_paintBrushCombo}) {
        if (combo)
            combo->setMinimumWidth(hideLabels ? 56 : 80);
    }
    updateStackWidthLimits();
}

void ToolOptionsBar::retranslateUi()
{
    if (!m_i18n)
        return;

    if (m_selectHintLabel)
        m_selectHintLabel->setText(m_i18n->t("editor", "tools.selectHint"));
    refreshContextActions(m_contextState);
    if (m_selectAiBgBtn)
        m_selectAiBgBtn->setText(m_i18n ? m_i18n->t("editor", "aiBackground.quickBtn") : QStringLiteral("✂️ Remover Fundo com IA"));

    if (m_cropAspectLabel)
        m_cropAspectLabel->setText(m_i18n->t("editor", "tools.crop.aspect") + QStringLiteral(":"));
    if (m_cropCustomLabel)
        m_cropCustomLabel->setText(m_i18n->t("editor", "tools.crop.customRatio") + QStringLiteral(":"));
    if (m_cropCustomBtn)
        m_cropCustomBtn->setText(m_i18n->t("editor", "tools.crop.useCustom"));
    if (m_cropApplyBtn)
        m_cropApplyBtn->setText(m_i18n->t("editor", "tools.crop.apply") + QStringLiteral(" (Enter)"));
    if (m_cropCancelBtn)
        m_cropCancelBtn->setText(m_i18n->t("editor", "tools.crop.cancel") + QStringLiteral(" (Esc)"));

    if (m_cropAspectCombo && m_cropAspectCombo->count() >= 6) {
        m_cropAspectCombo->setItemText(0, m_i18n->t("editor", "tools.crop.free"));
        m_cropAspectCombo->setItemText(1, m_i18n->t("editor", "tools.crop.square"));
        m_cropAspectCombo->setItemText(2, m_i18n->t("editor", "tools.crop.widescreen"));
        m_cropAspectCombo->setItemText(3, m_i18n->t("editor", "tools.crop.standard"));
        m_cropAspectCombo->setItemText(4, m_i18n->t("editor", "tools.crop.portrait"));
        m_cropAspectCombo->setItemText(5, m_i18n->t("editor", "tools.crop.instagramPortrait"));
    }

    if (m_scissorsModeLabel)
        m_scissorsModeLabel->setText(m_i18n->t("editor", "tools.scissors.mode") + QStringLiteral(":"));
    if (m_scissorsModeCombo && m_scissorsModeCombo->count() >= 2) {
        m_scissorsModeCombo->setItemText(0, m_i18n->t("editor", "tools.scissors.keepInside"));
        m_scissorsModeCombo->setItemText(1, m_i18n->t("editor", "tools.scissors.eraseInside"));
    }
    if (m_scissorsApplyBtn)
        m_scissorsApplyBtn->setText(m_i18n->t("editor", "tools.scissors.apply") + QStringLiteral(" (Enter)"));
    if (m_scissorsCancelBtn)
        m_scissorsCancelBtn->setText(m_i18n->t("editor", "tools.scissors.cancel") + QStringLiteral(" (Esc)"));
    if (m_scissorsHintLabel)
        m_scissorsHintLabel->setText(m_i18n->t("editor", "tools.scissors.hint"));

    if (m_wandTolLabel)
        m_wandTolLabel->setText(m_i18n->t("editor", "tools.wand.tolerance") + QStringLiteral(":"));
    if (m_wandContiguousCheck)
        m_wandContiguousCheck->setText(m_i18n->t("editor", "tools.wand.contiguous"));
    if (m_wandModeLabel)
        m_wandModeLabel->setText(m_i18n->t("editor", "tools.selectionMode") + QStringLiteral(":"));
    if (m_wandModeCombo && m_wandModeCombo->count() >= 4) {
        m_wandModeCombo->setItemText(0, m_i18n->t("editor", "tools.selectionMode.new"));
        m_wandModeCombo->setItemText(1, m_i18n->t("editor", "tools.selectionMode.add"));
        m_wandModeCombo->setItemText(2, m_i18n->t("editor", "tools.selectionMode.subtract"));
        m_wandModeCombo->setItemText(3, m_i18n->t("editor", "tools.selectionMode.intersect"));
    if (m_quickSelectModeLabel)
        m_quickSelectModeLabel->setText(m_i18n->t("editor", "tools.selectionMode") + QStringLiteral(":"));
    if (m_quickSelectModeCombo && m_quickSelectModeCombo->count() >= 4) {
        m_quickSelectModeCombo->setItemText(0, m_i18n->t("editor", "tools.selectionMode.add"));
        m_quickSelectModeCombo->setItemText(1, m_i18n->t("editor", "tools.selectionMode.subtract"));
        m_quickSelectModeCombo->setItemText(2, m_i18n->t("editor", "tools.selectionMode.intersect"));
        m_quickSelectModeCombo->setItemText(3, m_i18n->t("editor", "tools.selectionMode.new"));
    }
    if (m_quickSelectTolLabel)
        m_quickSelectTolLabel->setText(m_i18n->t("editor", "tools.wand.tolerance") + QStringLiteral(":"));
    if (m_quickSelectSizeLabel)
        m_quickSelectSizeLabel->setText(m_i18n->t("editor", "tools.paint.size") + QStringLiteral(":"));
    if (m_viewHintLabel) {
        m_viewHintLabel->setText(m_i18n->t("editor", m_viewIsZoom ? QStringLiteral("hints.tool.zoom")
                                                                   : QStringLiteral("hints.tool.hand")));
    }
    }
    if (m_wandHintLabel)
        m_wandHintLabel->setText(m_i18n->t("editor", "tools.wand.hint"));

    if (m_cloneRadiusLabel)
        m_cloneRadiusLabel->setText(m_i18n->t("editor", "tools.clone.radius") + QStringLiteral(":"));
    if (m_cloneHardnessLabel)
        m_cloneHardnessLabel->setText(m_i18n->t("editor", "tools.clone.hardness") + QStringLiteral(":"));
    if (m_cloneOpacityLabel)
        m_cloneOpacityLabel->setText(m_i18n->t("editor", "tools.clone.opacity") + QStringLiteral(":"));
    if (m_cloneAlignedCheck)
        m_cloneAlignedCheck->setText(m_i18n->t("editor", "tools.clone.aligned"));
    if (m_wandFeatherLabel)
        m_wandFeatherLabel->setText(m_i18n->t("editor", "tools.marquee.feather") + QStringLiteral(":"));
    if (m_quickSelectFeatherLabel)
        m_quickSelectFeatherLabel->setText(m_i18n->t("editor", "tools.marquee.feather") + QStringLiteral(":"));
    if (m_cloneHintLabel)
        m_cloneHintLabel->setText(m_i18n->t("editor", "tools.clone.hint"));

    if (m_paintBrushLabel)
        m_paintBrushLabel->setText(m_i18n->t("editor", "tools.paint.brush"));
    if (m_paintHintLabel)
        m_paintHintFull = m_i18n->t("editor", "hints.tool.paintShort");
        m_paintHintLabel->setToolTip(m_i18n->t("editor", "hints.tool.paint"));
        elidePaintHint();
        for (QLabel* lbl : {m_paintSizeValueLabel, m_paintOpacityValueLabel,
                            m_paintSpacingValueLabel, m_paintJitterValueLabel,
                            m_paintHardnessValueLabel})
            if (lbl)
                lbl->setToolTip(m_i18n->t("editor", "tools.paint.editValueHint"));
    if (m_floodHintLabel)
        m_floodHintLabel->setText(m_i18n->t("editor", "hints.tool.flood"));
    if (m_paintBrushCombo && m_paintBrushCombo->count() >= 10) {
        m_paintBrushCombo->setItemText(0, m_i18n->t("editor", "tools.paint.brush"));
        m_paintBrushCombo->setItemText(1, m_i18n->t("editor", "tools.paint.pencil"));
        m_paintBrushCombo->setItemText(2, m_i18n->t("editor", "tools.paint.highlighter"));
        m_paintBrushCombo->setItemText(3, m_i18n->t("editor", "tools.paint.airbrush"));
        m_paintBrushCombo->setItemText(4, m_i18n->t("editor", "tools.paint.eraser"));
        m_paintBrushCombo->setItemText(5, m_i18n->t("editor", "tools.paint.scatter"));
        m_paintBrushCombo->setItemText(6, m_i18n->t("editor", "tools.paint.texture"));
        m_paintBrushCombo->setItemText(7, m_i18n->t("editor", "tools.paint.colorReplacement"));
        m_paintBrushCombo->setItemText(8, m_i18n->t("editor", "tools.paint.patternStamp"));
        m_paintBrushCombo->setItemText(9, m_i18n->t("editor", "tools.paint.mixerBrush"));
    }
    if (m_paintColorBtn)
        m_paintColorBtn->setToolTip(m_i18n->t("editor", "tools.paint.color"));
    if (m_floodColorBtn)
        m_floodColorBtn->setToolTip(m_i18n->t("editor", "tools.paint.color"));
    if (m_paintSizeLabel)
        m_paintSizeLabel->setText(m_i18n->t("editor", "tools.paint.size"));
    if (m_paintOpacityLabel)
        m_paintOpacityLabel->setText(m_i18n->t("editor", "tools.paint.opacity"));
    // Tooltips nos sliders: no modo compacto os rótulos escondem-se e cada
    // slider só se identifica pelo tooltip/valores.
    auto tipSlider = [](QSlider* slider, const QString& text) {
        if (slider && !text.isEmpty())
            slider->setToolTip(text);
    };
    tipSlider(m_paintSizeSlider, m_i18n->t("editor", "tools.paint.size"));
    if (m_paintSpacingLabel)
        m_paintSpacingLabel->setText(m_i18n->t("editor", "tools.paint.spacing") + QStringLiteral(":"));
    if (m_paintJitterLabel)
        m_paintJitterLabel->setText(m_i18n->t("editor", "tools.paint.jitter") + QStringLiteral(":"));
    tipSlider(m_paintSpacingSlider, m_i18n->t("editor", "tools.paint.spacingHint"));
    tipSlider(m_paintJitterSlider, m_i18n->t("editor", "tools.paint.jitterHint"));
    if (m_paintHardnessLabel)
        m_paintHardnessLabel->setText(m_i18n->t("editor", "tools.paint.hardness") + QStringLiteral(":"));
    tipSlider(m_paintHardnessSlider, m_i18n->t("editor", "tools.paint.hardness"));
    if (m_paintTextureBtn)
        m_paintTextureBtn->setText(m_i18n->t("editor", "tools.paint.textureFile"));
    if (m_paintTextureScaleLabel)
        m_paintTextureScaleLabel->setText(m_i18n->t("editor", "tools.paint.textureScale") + QStringLiteral(":"));
    tipSlider(m_paintTextureScaleSlider, m_i18n->t("editor", "tools.paint.textureScale"));
    if (m_paintRotationLabel)
        m_paintRotationLabel->setText(m_i18n->t("editor", "tools.paint.rotation") + QStringLiteral(":"));
    tipSlider(m_paintRotationSlider, m_i18n->t("editor", "tools.paint.rotation"));
    if (m_paintRotationJitterLabel)
        m_paintRotationJitterLabel->setText(m_i18n->t("editor", "tools.paint.rotationJitter") + QStringLiteral(":"));
    tipSlider(m_paintRotationJitterSlider, m_i18n->t("editor", "tools.paint.rotationJitter"));
    if (m_paintReplacementLabel)
        m_paintReplacementLabel->setText(m_i18n->t("editor", "tools.paint.replacementMode") + QStringLiteral(":"));
    if (m_paintReplacementCombo && m_paintReplacementCombo->count() >= 4) {
        m_paintReplacementCombo->setItemText(0, m_i18n->t("editor", "tools.paint.replColor"));
        m_paintReplacementCombo->setItemText(1, m_i18n->t("editor", "tools.paint.replHue"));
        m_paintReplacementCombo->setItemText(2, m_i18n->t("editor", "tools.paint.replSaturation"));
        m_paintReplacementCombo->setItemText(3, m_i18n->t("editor", "tools.paint.replLuminosity"));
    }
    if (m_paintPatternBtn)
        m_paintPatternBtn->setText(m_i18n->t("editor", "tools.paint.patternFile"));
    if (m_paintWetnessLabel)
        m_paintWetnessLabel->setText(m_i18n->t("editor", "tools.paint.mixWetness") + QStringLiteral(":"));
    if (m_paintTipCursorCheck)
        m_paintTipCursorCheck->setText(m_i18n->t("editor", "tools.paint.tipCursor"));
    tipSlider(m_paintWetnessSlider, m_i18n->t("editor", "tools.paint.mixWetness"));
    setPaintTargetMode(m_paintTargetMode);
    tipSlider(m_paintOpacitySlider, m_i18n->t("editor", "tools.paint.opacity"));
    tipSlider(m_wandTolSlider, m_i18n->t("editor", "tools.wand.tolerance"));
    tipSlider(m_floodTolSlider, m_i18n->t("editor", "tools.flood.tolerance"));
    tipSlider(m_cloneRadiusSlider, m_i18n->t("editor", "tools.clone.radius"));
    tipSlider(m_cloneHardnessSlider, m_i18n->t("editor", "tools.clone.hardness"));
    tipSlider(m_cloneOpacitySlider, m_i18n->t("editor", "tools.clone.opacity"));
    tipSlider(m_marqueeFeatherSlider, m_i18n->t("editor", "tools.marquee.feather"));
    tipSlider(m_wandFeatherSlider, m_i18n->t("editor", "tools.marquee.feather"));
    tipSlider(m_quickSelectFeatherSlider, m_i18n->t("editor", "tools.marquee.feather"));
    tipSlider(m_floodOpacitySlider, m_i18n->t("editor", "tools.flood.opacity"));
    tipSlider(m_healingHardnessSlider, m_i18n->t("editor", "tools.healing.hardness"));
    tipSlider(m_lassoFeatherSlider, m_i18n->t("editor", "tools.marquee.feather"));
    tipSlider(m_lassoRadiusSlider, m_i18n->t("editor", "selection.lasso.magneticRadiusTitle"));
    tipSlider(m_retouchSizeSlider, m_i18n->t("editor", "tools.retouch.size"));
    tipSlider(m_retouchStrengthSlider, m_i18n->t("editor", "tools.retouch.strength"));
    tipSlider(m_healingRadiusSlider, m_i18n->t("editor", "tools.healing.radius"));
    tipSlider(m_healingStrengthSlider, m_i18n->t("editor", "tools.healing.strength"));
    if (m_floodTolLabel)
        m_floodTolLabel->setText(m_i18n->t("editor", "tools.flood.tolerance"));
    if (m_floodOpacityLabel)
        m_floodOpacityLabel->setText(m_i18n->t("editor", "tools.flood.opacity"));

    if (m_marqueeShapeLabel)
        m_marqueeShapeLabel->setText(m_i18n->t("editor", "tools.marquee.shape") + QStringLiteral(":"));
    if (m_marqueeShapeCombo && m_marqueeShapeCombo->count() >= 2) {
        m_marqueeShapeCombo->setItemText(0, m_i18n->t("editor", "tools.marquee.rect"));
        m_marqueeShapeCombo->setItemText(1, m_i18n->t("editor", "tools.marquee.ellipse"));
    }
    if (m_marqueeFeatherLabel)
        m_marqueeFeatherLabel->setText(m_i18n->t("editor", "tools.marquee.feather") + QStringLiteral(":"));
    if (m_marqueeModeLabel)
        m_marqueeModeLabel->setText(m_i18n->t("editor", "tools.selectionMode") + QStringLiteral(":"));
    if (m_marqueeModeCombo && m_marqueeModeCombo->count() >= 4) {
        m_marqueeModeCombo->setItemText(0, m_i18n->t("editor", "tools.selectionMode.new"));
        m_marqueeModeCombo->setItemText(1, m_i18n->t("editor", "tools.selectionMode.add"));
        m_marqueeModeCombo->setItemText(2, m_i18n->t("editor", "tools.selectionMode.subtract"));
        m_marqueeModeCombo->setItemText(3, m_i18n->t("editor", "tools.selectionMode.intersect"));
    }
    if (m_marqueeRatioLabel)
        m_marqueeRatioLabel->setText(m_i18n->t("editor", "tools.marquee.fixedRatio") + QStringLiteral(":"));
    if (m_marqueeFixedSizeLabel)
        m_marqueeFixedSizeLabel->setText(m_i18n->t("editor", "tools.marquee.fixedSize") + QStringLiteral(":"));
    if (m_marqueeClearBtn)
        m_marqueeClearBtn->setText(m_i18n->t("editor", "tools.marquee.clearFixed"));
    if (m_marqueeNumericBtn)
        m_marqueeNumericBtn->setText(m_i18n->t("editor", "tools.marquee.numeric"));
    if (m_marqueeHintLabel)
        m_marqueeHintLabel->setText(m_i18n->t("editor", "hints.tool.marquee"));

    if (m_lassoPolygonalCheck)
        m_lassoPolygonalCheck->setText(m_i18n->t("common", "selection.lassoPolygonal"));
    if (m_lassoMagneticCheck)
        m_lassoMagneticCheck->setText(m_i18n->t("common", "selection.lassoMagnetic"));
    if (m_lassoFeatherLabel)
        m_lassoFeatherLabel->setText(m_i18n->t("editor", "tools.marquee.feather") + QStringLiteral(":"));
    if (m_lassoRadiusLabel)
        m_lassoRadiusLabel->setText(m_i18n->t("editor", "selection.lasso.magneticRadiusTitle") + QStringLiteral(":"));
    updateLassoHint();
    if (m_lassoModeLabel)
        m_lassoModeLabel->setText(m_i18n->t("editor", "tools.selectionMode") + QStringLiteral(":"));
    if (m_lassoModeCombo && m_lassoModeCombo->count() >= 4) {
        m_lassoModeCombo->setItemText(0, m_i18n->t("editor", "tools.selectionMode.new"));
        m_lassoModeCombo->setItemText(1, m_i18n->t("editor", "tools.selectionMode.add"));
        m_lassoModeCombo->setItemText(2, m_i18n->t("editor", "tools.selectionMode.subtract"));
        m_lassoModeCombo->setItemText(3, m_i18n->t("editor", "tools.selectionMode.intersect"));
    }

    if (m_gradientTypeLabel)
        m_gradientTypeLabel->setText(m_i18n->t("editor", "tools.gradient.type") + QStringLiteral(":"));
    if (m_gradientTypeCombo && m_gradientTypeCombo->count() >= 2) {
        m_gradientTypeCombo->setItemText(0, m_i18n->t("editor", "tools.gradient.linear"));
        m_gradientTypeCombo->setItemText(1, m_i18n->t("editor", "tools.gradient.radial"));
        m_gradientTypeCombo->setItemText(2, m_i18n->t("editor", "tools.gradient.angular"));
        m_gradientTypeCombo->setItemText(3, m_i18n->t("editor", "tools.gradient.reflected"));
        m_gradientTypeCombo->setItemText(4, m_i18n->t("editor", "tools.gradient.diamond"));
    }
    if (m_gradientStartColorBtn)
        m_gradientStartColorBtn->setToolTip(m_i18n->t("editor", "tools.gradient.start"));
    if (m_gradientEndColorBtn)
        m_gradientEndColorBtn->setToolTip(m_i18n->t("editor", "tools.gradient.end"));
    if (m_gradientOpacityLabel)
        m_gradientOpacityLabel->setText(m_i18n->t("editor", "tools.gradient.opacity") + QStringLiteral(":"));
    if (m_gradientHintLabel)
        m_gradientHintLabel->setText(m_i18n->t("editor", "hints.tool.gradient"));

    if (m_retouchModeLabel)
        m_retouchModeLabel->setText(m_i18n->t("editor", "tools.retouch.mode") + QStringLiteral(":"));
    if (m_retouchModeCombo && m_retouchModeCombo->count() >= 6) {
        m_retouchModeCombo->setItemText(0, m_i18n->t("editor", "tools.retouch.blur"));
        m_retouchModeCombo->setItemText(1, m_i18n->t("editor", "tools.retouch.sharpen"));
        m_retouchModeCombo->setItemText(2, m_i18n->t("editor", "tools.retouch.smudge"));
        m_retouchModeCombo->setItemText(3, m_i18n->t("editor", "tools.retouch.dodge"));
        m_retouchModeCombo->setItemText(4, m_i18n->t("editor", "tools.retouch.burn"));
        m_retouchModeCombo->setItemText(5, m_i18n->t("editor", "tools.retouch.sponge"));
    }
    if (m_retouchSizeLabel)
        m_retouchSizeLabel->setText(m_i18n->t("editor", "tools.retouch.size") + QStringLiteral(":"));
    if (m_retouchStrengthLabel)
        m_retouchStrengthLabel->setText(m_i18n->t("editor", "tools.retouch.strength") + QStringLiteral(":"));
    if (m_retouchHintLabel)
        m_retouchHintLabel->setText(m_i18n->t("editor", "hints.tool.retouch"));

    if (m_healingModeLabel)
        m_healingModeLabel->setText(m_i18n->t("editor", "tools.healing.mode") + QStringLiteral(":"));
    if (m_healingModeCombo && m_healingModeCombo->count() >= 2) {
        m_healingModeCombo->setItemText(0, m_i18n->t("editor", "tools.healing.spot"));
        m_healingModeCombo->setItemText(1, m_i18n->t("editor", "tools.healing.redEye"));
    }
    if (m_healingRadiusLabel)
        m_healingRadiusLabel->setText(m_i18n->t("editor", "tools.healing.radius") + QStringLiteral(":"));
    if (m_healingStrengthLabel)
        m_healingStrengthLabel->setText(m_i18n->t("editor", "tools.healing.strength") + QStringLiteral(":"));
    if (m_healingHardnessLabel)
        m_healingHardnessLabel->setText(m_i18n->t("editor", "tools.healing.hardness") + QStringLiteral(":"));
    if (m_healingHintLabel)
        m_healingHintLabel->setText(m_i18n->t("editor", "hints.tool.healing"));

    if (m_eyedropperHintLabel)
        m_eyedropperHintLabel->setText(m_i18n->t("editor", "tools.eyedropper.hint"));
    if (m_eyedropperSampleLabel)
        m_eyedropperSampleLabel->setText(m_i18n->t("editor", "tools.eyedropper.sampleSize") + QStringLiteral(":"));
    if (m_eyedropperSampleCombo && m_eyedropperSampleCombo->count() >= 1)
        m_eyedropperSampleCombo->setItemText(0, m_i18n->t("editor", "tools.eyedropper.samplePoint"));

    if (m_penColorLabel)
        m_penColorLabel->setText(m_i18n->t("editor", "shape.stroke") + QStringLiteral(":"));
    if (m_penFillLabel)
        m_penFillLabel->setText(m_i18n->t("editor", "shape.fill") + QStringLiteral(":"));
    if (m_penFillBtn)
        m_penFillBtn->setToolTip(m_i18n->t("editor", "shape.fill"));
    if (m_penFinishBtn)
        m_penFinishBtn->setToolTip(m_i18n->t("editor", "tools.pen.finish"));
    if (m_penCancelBtn)
        m_penCancelBtn->setToolTip(m_i18n->t("editor", "tools.pen.cancelPath"));
    if (m_vectorNodesHintLabel)
        m_vectorNodesHintLabel->setText(m_i18n->t("editor", "hints.tool.vectorNodes"));
    if (m_penHintLabel)
        m_penHintLabel->setText(m_i18n->t("editor", "hints.tool.pen"));
    if (m_vectorToggleBtn)
        m_vectorToggleBtn->setText(m_i18n->t("editor", "tools.vectorNodes.toggleClosed"));
    if (m_vectorDeleteBtn)
        m_vectorDeleteBtn->setText(m_i18n->t("editor", "tools.vectorNodes.deleteNode"));
    if (m_historyStateLabel)
        m_historyStateLabel->setText(m_i18n->t("editor", "tools.historyBrush.state") + QStringLiteral(":"));
    if (m_historySizeLabel)
        m_historySizeLabel->setText(m_i18n->t("editor", "tools.paint.size") + QStringLiteral(":"));
    if (m_historyOpacityLabel)
        m_historyOpacityLabel->setText(m_i18n->t("editor", "tools.paint.opacity") + QStringLiteral(":"));
    tipSlider(m_historyStateSlider, m_i18n->t("editor", "tools.historyBrush.state"));
    if (m_liquifyModeLabel)
        m_liquifyModeLabel->setText(m_i18n->t("editor", "tools.liquify.mode") + QStringLiteral(":"));
    if (m_liquifyModeCombo && m_liquifyModeCombo->count() >= 5) {
        m_liquifyModeCombo->setItemText(0, m_i18n->t("editor", "tools.liquify.forward"));
        m_liquifyModeCombo->setItemText(1, m_i18n->t("editor", "tools.liquify.twirlCw"));
        m_liquifyModeCombo->setItemText(2, m_i18n->t("editor", "tools.liquify.twirlCcw"));
        m_liquifyModeCombo->setItemText(3, m_i18n->t("editor", "tools.liquify.pucker"));
        m_liquifyModeCombo->setItemText(4, m_i18n->t("editor", "tools.liquify.bloat"));
    }
    if (m_liquifySizeLabel)
        m_liquifySizeLabel->setText(m_i18n->t("editor", "tools.paint.size") + QStringLiteral(":"));
    if (m_liquifyStrengthLabel)
        m_liquifyStrengthLabel->setText(m_i18n->t("editor", "tools.retouch.strength") + QStringLiteral(":"));
    tipSlider(m_liquifySizeSlider, m_i18n->t("editor", "tools.paint.size"));
    tipSlider(m_liquifyStrengthSlider, m_i18n->t("editor", "tools.retouch.strength"));
    if (m_penWidthLabel)
        m_penWidthLabel->setText(m_i18n->t("editor", "shape.strokeWidth") + QStringLiteral(":"));
    updateToolReadout();
    updateStackWidthLimits();
}

} // namespace cc
