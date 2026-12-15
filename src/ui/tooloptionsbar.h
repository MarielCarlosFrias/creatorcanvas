#pragma once

#include <QWidget>
#include <QHash>
#include "tools/CanvasTool.h"

class QLabel;
class QHBoxLayout;
class QSlider;
class QComboBox;
class QCheckBox;
class QDoubleSpinBox;
class QSpinBox;
class QPushButton;
class QStackedWidget;
class QScrollArea;

namespace cc {

class CanvasView;
class I18nService;
class SettingsService;

class ToolOptionsBar final : public QWidget
{
    Q_OBJECT
public:
    explicit ToolOptionsBar(QWidget* parent = nullptr);
    ~ToolOptionsBar() override = default;

    void setCanvas(CanvasView* canvas);
    void setI18n(I18nService* i18n);

    void setCurrentTool(CanvasTool tool);
    void updateToolReadout();
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void elidePaintHint();
    QString m_paintHintFull;
    int currentToolIndex() const;
    /// Reflects lasso state set elsewhere (Select menu) into page controls.
    void syncLassoControls();
    /// Enables the Select-page AI background button (image layer selected).
    void setSelectAiEnabled(bool enabled);
    /// Persists/restores context-action use counts (frequency ordering
    /// across sessions).
    void setSettings(SettingsService* settings);
    /// Reflects menu/palette variant choices into the combos (no re-emit).
    void syncPaintBrushType(int index);
    void syncRetouchMode(int index);
    /// Reflects marquee fixed geometry (set via menu dialogs) into page 8.
    void syncMarqueeControls();
    void syncCropControls();
    /// Snapshot list size changed (history brush): refresh state slider.
    void syncHistorySnapshots(int count);
    /// Paint target badge: 0 normal, 1 color channel, 2 mask.
    void setPaintTargetMode(int mode);

    /// Smart-context state for the Select page suggestions (see
    /// refreshContextActions). layerKind: 0 none, 1 image, 2 text, 3 shape,
    /// 4 other.
    struct ContextState
    {
        bool hasDocument = false;
        bool hasLayers = false;
        int layerKind = 0;
        bool hasPixelSelection = false;
        bool hasMultipleLayers = false;
        bool textBehindReady = false; // 1 texto + 1 imagem no mesmo grupo
        bool layerLocked = false;
        bool hasBackground = false;
    };
    /// Rebuilds the contextual suggestion buttons for the current state and
    /// emits contextActionRequested when one is clicked.
    void refreshContextActions(const ContextState& state);

    void applyCompact(bool compact);
    void retranslateUi();

    void setPaintColor(const QColor& color);
    QColor currentPaintColor() const { return m_currentPaintColor; }

signals:
    /// Smart-context suggestion clicked (id: importImage, addText,
    /// selectSubject, adjustments, editText, copySelection,
    /// maskFromSelection, invertSelection, deselect).
    void contextActionRequested(const QString& actionId);
    /// Brush-type / retouch-mode combo changed (sync menu actions).
    void paintBrushTypeChosen(int index);
    /// "Numeric..." button on the Marquee page (MainWindow runs the dialog).
    void marqueeNumericRequested();
    void retouchModeChosen(int index);

signals:
    void paintColorChanged(const QColor& color);

private:
    void buildUi();
    /// Stack width follows the CURRENT page only (see buildUi scroll area).
    void updateStackWidthLimits();
    void syncInitialValues();

    CanvasView* m_canvas = nullptr;
    I18nService* m_i18n = nullptr;

    QScrollArea* m_scrollArea = nullptr;
    QStackedWidget* m_stack = nullptr;

    QLabel* m_selectHintLabel = nullptr;
    QLabel* m_contextLabel = nullptr;
    QLabel* m_toolNameLabel = nullptr; // readout do nome da ferramenta (critique F2)
    CanvasTool m_currentTool = CanvasTool::Select;
    SettingsService* m_settings = nullptr;
    QPushButton* m_selectAiBgBtn = nullptr;
    QHBoxLayout* m_selectContextLayout = nullptr;
    QHash<QString, int> m_contextUseCounts; // frequência das sugestões (sessão)
    ContextState m_contextState;

    QLabel* m_cropAspectLabel = nullptr;
    QComboBox* m_cropAspectCombo = nullptr;
    QPushButton* m_cropApplyBtn = nullptr;
    QPushButton* m_cropCancelBtn = nullptr;

    QLabel* m_scissorsModeLabel = nullptr;
    QComboBox* m_scissorsModeCombo = nullptr;
    QPushButton* m_scissorsApplyBtn = nullptr;
    QPushButton* m_scissorsCancelBtn = nullptr;
    QLabel* m_scissorsHintLabel = nullptr;

    QLabel* m_wandTolLabel = nullptr;
    QSlider* m_wandTolSlider = nullptr;
    QLabel* m_wandTolValueLabel = nullptr;
    QCheckBox* m_wandContiguousCheck = nullptr;
    QLabel* m_wandHintLabel = nullptr;

    QLabel* m_cloneRadiusLabel = nullptr;
    QSlider* m_cloneRadiusSlider = nullptr;
    QLabel* m_cloneRadiusValueLabel = nullptr;
    QLabel* m_cloneHardnessLabel = nullptr;
    QSlider* m_cloneHardnessSlider = nullptr;
    QLabel* m_cloneHardnessValueLabel = nullptr;
    QLabel* m_cloneOpacityLabel = nullptr;
    QSlider* m_cloneOpacitySlider = nullptr;
    QLabel* m_cloneOpacityValueLabel = nullptr;
    QLabel* m_cloneHintLabel = nullptr;

    QLabel* m_paintBrushLabel = nullptr;
    QComboBox* m_paintBrushCombo = nullptr;
    QPushButton* m_paintColorBtn = nullptr;

    // Caneta (Bézier): cor e espessura do traço.
    QLabel* m_penColorLabel = nullptr;
    QPushButton* m_penColorBtn = nullptr;
    QLabel* m_penWidthLabel = nullptr;
    QDoubleSpinBox* m_penWidthSpin = nullptr;
    QColor m_penColor = QColor(0x43, 0x78, 0xff);
    QLabel* m_paintSizeLabel = nullptr;
    QSlider* m_paintSizeSlider = nullptr;
    QLabel* m_paintSizeValueLabel = nullptr;
    QLabel* m_paintOpacityLabel = nullptr;
    QSlider* m_paintOpacitySlider = nullptr;
    QLabel* m_paintOpacityValueLabel = nullptr;
    QColor m_currentPaintColor{230, 50, 50};

    QLabel* m_eyedropperHintLabel = nullptr;

    QLabel* m_floodTolLabel = nullptr;
    QSlider* m_floodTolSlider = nullptr;
    QLabel* m_floodTolValueLabel = nullptr;
    QPushButton* m_floodColorBtn = nullptr;

    QLabel* m_marqueeShapeLabel = nullptr;
    QComboBox* m_marqueeShapeCombo = nullptr;
    QLabel* m_marqueeFeatherLabel = nullptr;
    QSlider* m_marqueeFeatherSlider = nullptr;
    QLabel* m_marqueeFeatherValueLabel = nullptr;
    QLabel* m_marqueeModeLabel = nullptr;
    QComboBox* m_marqueeModeCombo = nullptr;
    QLabel* m_marqueeRatioLabel = nullptr;
    QComboBox* m_marqueeRatioCombo = nullptr;
    QLabel* m_marqueeFixedSizeLabel = nullptr;
    QSpinBox* m_marqueeFixedWSpin = nullptr;
    QSpinBox* m_marqueeFixedHSpin = nullptr;
    QPushButton* m_marqueeClearBtn = nullptr;
    QPushButton* m_marqueeNumericBtn = nullptr;
    QLabel* m_cropCustomLabel = nullptr;
    QDoubleSpinBox* m_cropCustomSpin = nullptr;
    QPushButton* m_cropCustomBtn = nullptr;
    QDoubleSpinBox* m_cropXSpin = nullptr;
    QDoubleSpinBox* m_cropYSpin = nullptr;
    QDoubleSpinBox* m_cropWSpin = nullptr;
    QDoubleSpinBox* m_cropHSpin = nullptr;
    QLabel* m_wandModeLabel = nullptr;
    QComboBox* m_wandModeCombo = nullptr;
    QLabel* m_lassoModeLabel = nullptr;
    QComboBox* m_lassoModeCombo = nullptr;
    QLabel* m_paintSpacingLabel = nullptr;
    QSlider* m_paintSpacingSlider = nullptr;
    QLabel* m_paintSpacingValueLabel = nullptr;
    QLabel* m_paintJitterLabel = nullptr;
    QSlider* m_paintJitterSlider = nullptr;
    QLabel* m_paintJitterValueLabel = nullptr;
    QLabel* m_paintTargetLabel = nullptr;
    QLabel* m_paintReplacementLabel = nullptr;
    QComboBox* m_paintReplacementCombo = nullptr;
    QPushButton* m_paintPatternBtn = nullptr;
    QLabel* m_paintWetnessLabel = nullptr;
    QSlider* m_paintWetnessSlider = nullptr;
    QLabel* m_paintWetnessValueLabel = nullptr;
    QCheckBox* m_paintTipCursorCheck = nullptr;
    void updatePaintConditionalControls(int brushEnum);
    QLabel* m_paintHardnessLabel = nullptr;
    QSlider* m_paintHardnessSlider = nullptr;
    QLabel* m_paintHardnessValueLabel = nullptr;
    QPushButton* m_paintTextureBtn = nullptr;
    QLabel* m_paintTextureScaleLabel = nullptr;
    QSlider* m_paintTextureScaleSlider = nullptr;
    QLabel* m_paintTextureScaleValueLabel = nullptr;
    QLabel* m_paintRotationLabel = nullptr;
    QSlider* m_paintRotationSlider = nullptr;
    QLabel* m_paintRotationValueLabel = nullptr;
    QLabel* m_paintRotationJitterLabel = nullptr;
    QSlider* m_paintRotationJitterSlider = nullptr;
    QLabel* m_paintRotationJitterValueLabel = nullptr;
    int m_paintTargetMode = 0;
    QLabel* m_penFillLabel = nullptr;
    QPushButton* m_penFillBtn = nullptr;
    QPushButton* m_penFinishBtn = nullptr;
    QPushButton* m_penCancelBtn = nullptr;
    QColor m_penFillColor = Qt::transparent;
    QLabel* m_vectorNodesHintLabel = nullptr;
    QLabel* m_quickSelectTolLabel = nullptr;
    QSlider* m_quickSelectTolSlider = nullptr;
    QLabel* m_quickSelectTolValueLabel = nullptr;
    QLabel* m_quickSelectSizeLabel = nullptr;
    QSlider* m_quickSelectSizeSlider = nullptr;
    QLabel* m_quickSelectSizeValueLabel = nullptr;
    QLabel* m_quickSelectModeLabel = nullptr;
    QComboBox* m_quickSelectModeCombo = nullptr;
    QLabel* m_viewHintLabel = nullptr;
    bool m_viewIsZoom = false;
    QLabel* m_eyedropperSampleLabel = nullptr;
    QLabel* m_historyStateLabel = nullptr;
    QSlider* m_historyStateSlider = nullptr;
    QLabel* m_historyStateValueLabel = nullptr;
    QLabel* m_historySizeLabel = nullptr;
    QSlider* m_historySizeSlider = nullptr;
    QLabel* m_historySizeValueLabel = nullptr;
    QLabel* m_historyOpacityLabel = nullptr;
    QSlider* m_historyOpacitySlider = nullptr;
    QLabel* m_historyOpacityValueLabel = nullptr;
    QLabel* m_liquifyModeLabel = nullptr;
    QComboBox* m_liquifyModeCombo = nullptr;
    QLabel* m_liquifySizeLabel = nullptr;
    QSlider* m_liquifySizeSlider = nullptr;
    QLabel* m_liquifySizeValueLabel = nullptr;
    QLabel* m_liquifyStrengthLabel = nullptr;
    QSlider* m_liquifyStrengthSlider = nullptr;
    QLabel* m_liquifyStrengthValueLabel = nullptr;
    QComboBox* m_eyedropperSampleCombo = nullptr;
    QPushButton* m_vectorToggleBtn = nullptr;
    QPushButton* m_vectorDeleteBtn = nullptr;

    // Página dedicada do laço (antes partilhava a do marquee: o slider de
    // feather ligava ao marquee e os modos Poligonal/Magnético não tinham
    // controlos visíveis).
    QCheckBox* m_lassoPolygonalCheck = nullptr;
    QCheckBox* m_lassoMagneticCheck = nullptr;
    QLabel* m_lassoFeatherLabel = nullptr;
    QSlider* m_lassoFeatherSlider = nullptr;
    QLabel* m_lassoFeatherValueLabel = nullptr;
    QLabel* m_lassoRadiusLabel = nullptr;
    QSlider* m_lassoRadiusSlider = nullptr;
    QLabel* m_lassoRadiusValueLabel = nullptr;

    QLabel* m_gradientTypeLabel = nullptr;
    QComboBox* m_gradientTypeCombo = nullptr;
    QPushButton* m_gradientStartColorBtn = nullptr;
    QPushButton* m_gradientEndColorBtn = nullptr;
    QLabel* m_gradientOpacityLabel = nullptr;
    QSlider* m_gradientOpacitySlider = nullptr;
    QLabel* m_gradientOpacityValueLabel = nullptr;
    QColor m_gradientStartColor{61, 126, 255};
    QColor m_gradientEndColor{0, 0, 0, 0};

    QLabel* m_retouchModeLabel = nullptr;
    QComboBox* m_retouchModeCombo = nullptr;
    QLabel* m_retouchSizeLabel = nullptr;
    QSlider* m_retouchSizeSlider = nullptr;
    QLabel* m_retouchSizeValueLabel = nullptr;
    QLabel* m_retouchStrengthLabel = nullptr;
    QSlider* m_retouchStrengthSlider = nullptr;
    QLabel* m_retouchStrengthValueLabel = nullptr;

    QLabel* m_healingModeLabel = nullptr;
    QComboBox* m_healingModeCombo = nullptr;
    QLabel* m_healingRadiusLabel = nullptr;
    QSlider* m_healingRadiusSlider = nullptr;
    QLabel* m_healingRadiusValueLabel = nullptr;
    QLabel* m_healingStrengthLabel = nullptr;
    QSlider* m_healingStrengthSlider = nullptr;
    QLabel* m_healingStrengthValueLabel = nullptr;
    QCheckBox* m_cloneAlignedCheck = nullptr;
    QLabel* m_wandFeatherLabel = nullptr;
    QSlider* m_wandFeatherSlider = nullptr;
    QLabel* m_wandFeatherValueLabel = nullptr;
    QLabel* m_quickSelectFeatherLabel = nullptr;
    QSlider* m_quickSelectFeatherSlider = nullptr;
    QLabel* m_quickSelectFeatherValueLabel = nullptr;
    QLabel* m_floodOpacityLabel = nullptr;
    QSlider* m_floodOpacitySlider = nullptr;
    QLabel* m_floodOpacityValueLabel = nullptr;
    QLabel* m_healingHardnessLabel = nullptr;
    QSlider* m_healingHardnessSlider = nullptr;
    QLabel* m_healingHardnessValueLabel = nullptr;
    QLabel* m_marqueeHintLabel = nullptr;
    QLabel* m_lassoHintLabel = nullptr;
    QLabel* m_paintHintLabel = nullptr;
    QLabel* m_floodHintLabel = nullptr;
    QLabel* m_gradientHintLabel = nullptr;
    QLabel* m_retouchHintLabel = nullptr;
    QLabel* m_healingHintLabel = nullptr;
    QLabel* m_penHintLabel = nullptr;
    void updateLassoHint();
};

} // namespace cc
