#include "darktheme.h"
#include "designtokens.h"

#include <QApplication>
#include <QColor>
#include <QPalette>

namespace cc {
namespace {

struct Skin {
    QString base0, base1, base2, base3, hov, press, line;
    QString textHi, textMd, textLo;
    QString accent, accentHover, accentPress;
};

QString hx(const QColor& c) { return c.name(); }

Skin darkSkin()
{
    Skin k;
    k.base0 = hx(Design::Base0());   k.base1 = hx(Design::Base1());
    k.base2 = hx(Design::Base2());  k.base3 = hx(Design::Base3());
    k.hov   = hx(Design::Hover());  k.press = hx(Design::Press());
    k.line  = hx(Design::Line());
    k.textHi = hx(Design::TextHi()); k.textMd = hx(Design::TextMd());
    k.textLo = hx(Design::TextLo());
    k.accent      = hx(Design::Accent());
    k.accentHover = hx(Design::AccentHover());
    k.accentPress = hx(Design::AccentPress());
    return k;
}

Skin lightSkin()
{
    Skin k;
    k.base0 = hx(Design::LBase0());  k.base1 = hx(Design::LBase1());
    k.base2 = hx(Design::LBase2());  k.base3 = hx(Design::LBase3());
    k.hov   = hx(Design::LHover());  k.press = hx(Design::LPress());
    k.line  = hx(Design::LLine());
    k.textHi = hx(Design::LTextHi()); k.textMd = hx(Design::LTextMd());
    k.textLo = hx(Design::LTextLo());
    k.accent      = hx(Design::Accent());
    k.accentHover = hx(Design::AccentHover());
    k.accentPress = hx(Design::AccentPress());
    return k;
}

QString buildQss(const Skin& k)
{
    QString s;

    // -- Tipografia global e reset --
    s += "* { font-family: -apple-system, BlinkMacSystemFont, \"Inter\", \"Segoe UI\", Roboto, \"Helvetica Neue\", Ubuntu, sans-serif; }";
    s += "QWidget { color: " + k.textHi + "; outline: none; }";

    // -- Janela e chrome --
    s += "QMainWindow { background-color: " + k.base0 + "; }";
    s += "QMainWindow::separator { background-color: " + k.line + "; width: 1px; height: 1px; }";
    s += "QMenuBar { background-color: " + k.base1 + "; color: " + k.textHi + "; border-bottom: 1px solid " + k.line + "; font-size: 12px; }";
    s += "QMenuBar::item { background: transparent; padding: 5px 10px; color: " + k.textHi + "; border-radius: 4px; }";
    s += "QMenuBar::item:selected { background-color: " + k.hov + "; }";
    s += "QMenu { background-color: " + k.base2 + "; color: " + k.textHi + "; border: 1px solid " + k.line + "; padding: 5px; border-radius: 8px; }";
    s += "QMenu::item { padding: 6px 24px 6px 12px; border-radius: 4px; font-size: 12px; }";
    s += "QMenu::item:selected { background-color: " + k.accent + "; color: #ffffff; }";
    s += "QMenu::item:disabled { color: " + k.textLo + "; }";
    s += "QMenu::separator { height: 1px; background: " + k.line + "; margin: 4px 6px; }";
    s += "QStatusBar { background-color: " + k.base1 + "; color: " + k.textMd + "; border-top: 1px solid " + k.line + "; min-height: 28px; padding: 2px 6px; }";

    // -- Toolbars --
    s += "QToolBar { background-color: " + k.base1 + "; border: none; min-height: 34px; }";
    s += "QToolBar#ToolsToolBar { border-right: 1px solid " + k.line + "; padding: 6px 4px; spacing: 4px; }";
    s += "QToolBar#ToolsToolBar QToolButton { min-width: 36px; min-height: 36px; border-radius: 6px; }";
    s += "QToolBar#ToolsCompactToolBar { border-bottom: 1px solid " + k.line + "; padding: 2px 8px; spacing: 2px; min-height: 32px; }";
    s += "QToolBar#ToolsCompactToolBar QToolButton { min-width: 28px; min-height: 28px; border-radius: 5px; }";
    s += "QToolBar#ToolsToolBar QToolButton::menu-indicator, QToolBar#ToolsCompactToolBar QToolButton::menu-indicator { image: none; width: 0px; }";
    s += "QToolBar#QuickAccessToolBar { border-bottom: 1px solid " + k.line + "; padding: 2px 10px; spacing: 4px; min-height: 34px; }";
    s += "QToolBar#ToolOptionsBar { background-color: " + k.base2 + "; border-bottom: 1px solid " + k.line + "; min-height: 34px; }";

    // -- ToolButtons --
    s += "QToolButton { background: transparent; color: " + k.textHi + "; border: 1px solid transparent; border-radius: 5px; padding: 4px; }";
    s += "QToolButton:hover { background-color: " + k.hov + "; }";
    s += "QToolButton:pressed { background-color: " + k.press + "; }";
    s += "QToolButton:checked { background-color: " + k.accent + "; color: #ffffff; }";
    s += "QToolButton:disabled { color: " + k.textLo + "; }";
    s += "QToolButton#CollapsibleHeaderButton { background-color: " + k.base2 + "; color: " + k.textHi + "; font-weight: 600; font-size: 11px; text-align: left; padding: 6px 10px; border: 1px solid " + k.line + "; border-radius: 6px; }";
    s += "QToolButton#CollapsibleHeaderButton:hover { background-color: " + k.hov + "; border-color: " + k.hov + "; }";
    s += "QToolButton#CollapsibleHeaderButton:pressed { background-color: " + k.press + "; }";

    // -- Tabs: estilo PRO = underline 2px --
    s += "QTabBar { background-color: " + k.base1 + "; qproperty-drawBase: 0; qproperty-usesScrollButtons: true; }";
    s += "QTabBar::tab { background: transparent; color: " + k.textMd + "; padding: 8px 14px; margin: 0; border: none; border-bottom: 2px solid transparent; min-width: 48px; font-weight: 500; font-size: 12px; }";
    s += "QTabBar::tab:hover { color: " + k.textHi + "; }";
    s += "QTabBar::tab:selected { color: " + k.textHi + "; border-bottom: 2px solid " + k.accent + "; font-weight: 600; }";
    s += "QTabWidget::pane { border-top: 1px solid " + k.line + "; }";

    // -- Docks --
    s += "QDockWidget { color: " + k.textHi + "; border: 1px solid " + k.line + "; }";
    s += "QDockWidget::title { background-color: " + k.base1 + "; padding: 8px 12px; text-align: left; color: " + k.textMd + "; font-weight: 600; font-size: 11px; border-bottom: 1px solid " + k.line + "; }";

    // -- Listas (Layers/History cobertos pelo estilo global) --
    s += "QListWidget { background-color: " + k.base2 + "; border: 1px solid " + k.line + "; border-radius: 6px; padding: 4px; outline: none; }";
    s += "QListWidget::item { border-radius: 4px; padding: 6px 8px; color: " + k.textHi + "; }";
    s += "QListWidget::item:hover { background-color: " + k.hov + "; }";
    s += "QListWidget::item:selected { background-color: " + k.base3 + "; color: " + k.textHi + "; border-left: 3px solid " + k.accent + "; }";

    // -- Scrollbars 6px modernas flutuantes --
    s += "QScrollBar:vertical { background: transparent; width: 6px; margin: 0; }";
    s += "QScrollBar::handle:vertical { background: " + k.base3 + "; border-radius: 3px; min-height: 24px; }";
    s += "QScrollBar::handle:vertical:hover { background: " + k.hov + "; }";
    s += "QScrollBar:horizontal { background: transparent; height: 6px; margin: 0; }";
    s += "QScrollBar::handle:horizontal { background: " + k.base3 + "; border-radius: 3px; min-width: 24px; }";
    s += "QScrollBar::handle:horizontal:hover { background: " + k.hov + "; }";
    s += "QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }";
    s += "QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }";

    // -- Inputs + FOCUS RING --
    s += "QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit { background-color: " + k.base1 + "; color: " + k.textHi + "; border: 1px solid " + k.line + "; border-radius: 5px; padding: 4px 8px; selection-background-color: " + k.accent + "; min-height: 22px; font-size: 12px; }";
    s += "QLineEdit:hover, QSpinBox:hover, QDoubleSpinBox:hover, QComboBox:hover { border-color: " + k.hov + "; }";
    s += "QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus { border: 1px solid " + k.accent + "; }";
    s += "QSpinBox, QDoubleSpinBox { min-width: 48px; padding-left: 4px; padding-right: 4px; }";
    s += "QSpinBox::up-button, QDoubleSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::down-button { width: 14px; background: transparent; border: none; }";
    s += "QSpinBox::up-button:hover, QDoubleSpinBox::up-button:hover, QSpinBox::down-button:hover, QDoubleSpinBox::down-button:hover { background-color: " + k.hov + "; border-radius: 2px; }";
    s += "QComboBox { min-width: 56px; }";
    s += "QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled, QComboBox:disabled { color: " + k.textLo + "; }";
    s += "QComboBox::drop-down { border: none; width: 22px; }";
    s += "QComboBox QAbstractItemView { background-color: " + k.base2 + "; color: " + k.textHi + "; border: 1px solid " + k.line + "; selection-background-color: " + k.accent + "; selection-color: #ffffff; outline: none; border-radius: 6px; padding: 4px; }";

    // -- Botoes padrao + variantes por objectName --
    s += "QPushButton { background-color: " + k.base3 + "; color: " + k.textHi + "; border: 1px solid " + k.line + "; border-radius: 5px; padding: 6px 12px; font-size: 12px; }";
    s += "QPushButton:hover { background-color: " + k.hov + "; border-color: " + k.hov + "; }";
    s += "QPushButton:pressed { background-color: " + k.press + "; }";
    s += "QPushButton:disabled { color: " + k.textLo + "; background-color: " + k.base2 + "; border-color: " + k.line + "; }";
    s += "QPushButton#PrimaryButton { background-color: " + k.accent + "; border-color: " + k.accent + "; color: #ffffff; font-weight: 600; }";
    s += "QPushButton#PrimaryButton:hover { background-color: " + k.accentHover + "; border-color: " + k.accentHover + "; }";
    s += "QPushButton#PrimaryButton:pressed { background-color: " + k.accentPress + "; }";
    s += "QPushButton:disabled { background-color: " + k.base3 + "; color: " + k.textLo + "; }";
    s += "QPushButton#PrimaryButton:disabled { background-color: " + k.base3 + "; border-color: " + k.line + "; color: " + k.textLo + "; }";
    s += "QSlider:disabled { color: " + k.textLo + "; }";
    s += "QSlider::groove:horizontal:disabled { background: " + k.line + "; }";
    s += "QSlider::sub-page:horizontal:disabled { background: " + k.textLo + "; }";
    s += "QSlider::add-page:horizontal:disabled { background: " + k.line + "; }";
    s += "QSlider::handle:horizontal:disabled { background: " + k.textLo + "; border-color: " + k.line + "; }";
    s += "QLabel#ToolNameReadout { background: " + k.base3 + "; color: " + k.textHi + "; border-radius: 4px; padding: 2px 8px; font-weight: 600; }";
    s += "QComboBox:disabled, QSpinBox:disabled { color: " + k.textLo + "; }";
    s += "QPushButton#SecondaryButton { background-color: " + k.base3 + "; color: " + k.textHi + "; }";
    s += "QPushButton#GhostButton { background: transparent; border: 1px dashed " + k.line + "; color: " + k.textMd + "; }";
    s += "QPushButton#GhostButton:hover { color: " + k.textHi + "; border-color: " + k.accent + "; }";
    s += "QPushButton#PresetCard { background-color: " + k.base3 + "; border: 1px solid " + k.line + "; border-radius: 8px; padding: 10px; text-align: left; }";
    s += "QPushButton#PresetCard:hover { background-color: " + k.hov + "; border-color: " + k.accent + "; }";
    s += "QPushButton#TemplateCard { background-color: " + k.base2 + "; border: 1px solid " + k.line + "; border-radius: 8px; padding: 8px; text-align: left; }";
    s += "QPushButton#TemplateCard:hover { border-color: " + k.accent + "; }";
    s += "QPushButton#PresetChip { background-color: " + k.base3 + "; border: 1px solid " + k.line + "; border-radius: 5px; padding: 5px 10px; font-size: 11px; color: " + k.textHi + "; }";
    s += "QPushButton#PresetChip:hover { background-color: " + k.hov + "; border-color: " + k.accent + "; }";
    s += "QPushButton#PresetChip[active=\"true\"] { background-color: " + k.accent + "; color: #ffffff; }";
    s += "QPushButton#ColorSwatch { border: 1px solid " + k.line + "; border-radius: 6px; min-width: 24px; min-height: 24px; }";
    s += "QPushButton#ColorSwatch:hover { border-color: " + k.accent + "; }";

    // -- Chips de status bar modernos --
    s += "QLabel#StatusChip { background-color: " + k.base2 + "; color: " + k.textMd + "; border: 1px solid " + k.line + "; border-radius: 4px; padding: 2px 8px; font-size: 11px; margin-left: 4px; }";
    s += "QLabel#StatusGap { border: none; background: transparent; min-width: 14px; }";
    s += "QToolButton#ToastUndo { color: " + k.accent + "; border: 1px solid " + k.line + "; border-radius: 4px; padding: 2px 8px; font-size: 11px; font-weight: 600; }";
    s += "QLabel#ToastLabel { color: " + k.accent + "; border: none; font-size: 11px; font-weight: 600; margin-right: 6px; }";
    s += "QLabel#PaletteDetail { color: " + k.textLo + "; border: none; font-size: 11px; }";
    s += "QLabel#QuickRefHeader { color: " + k.accent + "; font-size: 12px; font-weight: 700; border: none; }";
    s += "QLabel#QuickRefRow { color: " + k.textMd + "; font-size: 11px; border: none; }";
    s += "QLabel#StatusChip:hover { color: " + k.textHi + "; border-color: " + k.hov + "; }";
    s += "QToolButton#ZoomMenuButton { background-color: " + k.base2 + "; color: " + k.textMd + "; border: 1px solid " + k.line + "; border-radius: 4px; padding: 2px 8px; font-size: 11px; margin-left: 4px; }";
    s += "QToolButton#ZoomMenuButton:hover { color: " + k.textHi + "; border-color: " + k.hov + "; }";
    s += "QToolButton#ZoomMenuButton::menu-indicator { image: none; width: 0; }";

    // -- Labels de secao e Start Screen --
    s += "QLabel#SectionLabel { font-size: 13px; font-weight: 600; color: " + k.textHi + "; }";
    s += "QLabel#HeroTitle { font-size: 24px; font-weight: 700; color: " + k.textHi + "; }";
    s += "QLabel#WelcomeTitle { font-size: 20px; font-weight: 700; color: " + k.textHi + "; }";
    s += "QLabel#WelcomeLangCaption { font-size: 12px; color: " + k.textMd + "; }";
    s += "QLabel#TourStep { font-size: 11px; font-weight: 700; color: " + k.accent + "; }";
    s += "QLabel#TourText { font-size: 12px; color: " + k.textHi + "; }";
    s += "QFrame#TourPopup { background-color: " + k.base2 + "; border: 1px solid " + k.accent + "; border-radius: 8px; }";
    s += "QLabel#OnboardingStepDone { color: " + k.accent + "; font-size: 12px; }";
    s += "QLabel#OnboardingStepPending { color: " + k.textMd + "; font-size: 12px; }";
    s += "QLabel#HeroTagline { font-size: 12px; color: " + k.textMd + "; }";
    s += "QWidget#EmptyState { background-color: " + k.base2 + "; border: 1px dashed " + k.line + "; border-radius: 8px; }";
    s += "QLabel#TemplatePreview { background-color: " + k.base0 + "; border: none; border-radius: 6px; }";
    s += "QLabel#CanvasPreviewFrame, QFrame#CanvasPreviewFrame { background-color: " + k.base0 + "; border: 1px solid " + k.line + "; border-radius: 6px; }";
    s += "QLabel#TemplatePlatform { font-size: 10px; font-weight: 700; border: none; background: transparent; }";
    s += "QLabel#TemplateTitle { font-size: 11px; font-weight: 600; color: " + k.textHi + "; border: none; background: transparent; }";
    s += "QLabel#TemplateDims { font-size: 9px; color: " + k.textMd + "; border: none; background: transparent; }";
    s += "QLabel#HintLabel { color: " + k.textLo + "; font-size: 11px; border: none; }";
    s += "QLabel#CanvasEmptyHint { color: " + k.textLo + "; font-size: 15px; border: none; background: transparent; }";
    s += "QLabel#PaletteHint { color: " + k.textLo + "; font-size: 11px; border: none; }";

    // -- Ajuda a iniciantes --
    s += "QFrame#TipsBar { background-color: " + k.base2 + "; border: 1px solid " + k.line + "; border-radius: 6px; margin: 6px 10px 0px 10px; }";
    s += "QFrame#TipsBar QLabel { color: " + k.textMd + "; font-size: 11px; background: transparent; border: none; }";
    s += "QPushButton#LinkButton { background: transparent; border: none; color: " + k.accent + "; font-size: 11px; font-weight: 600; padding: 2px 4px; text-align: center; }";
    s += "QPushButton#LinkButton:hover { color: " + k.textHi + "; text-decoration: underline; }";
    s += "QScrollArea#StartScrollArea { background: transparent; border: none; }";

    // -- Checkbox / Slider / GroupBox / Tooltip / Progress --
    s += "QCheckBox { color: " + k.textHi + "; spacing: 8px; font-size: 12px; }";
    s += "QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid " + k.line + "; border-radius: 4px; background-color: " + k.base1 + "; }";
    s += "QCheckBox::indicator:hover { border-color: " + k.accent + "; }";
    s += "QCheckBox::indicator:checked { background-color: " + k.accent + "; border-color: " + k.accent + "; }";
    s += "QSlider::groove:horizontal { height: 4px; background: " + k.base3 + "; border-radius: 2px; }";
    s += "QSlider::sub-page:horizontal { background: " + k.accent + "; border-radius: 2px; }";
    s += "QSlider::handle:horizontal { width: 14px; height: 14px; margin: -5px 0; border-radius: 7px; background: #ffffff; border: 1px solid " + k.line + "; }";
    s += "QSlider::handle:horizontal:hover { background: " + k.accent + "; border-color: " + k.accentHover + "; }";
    s += "QGroupBox { border: 1px solid " + k.line + "; border-radius: 8px; margin-top: 10px; padding-top: 8px; color: " + k.textMd + "; font-weight: 600; font-size: 12px; }";
    s += "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; }";
    s += "QSplitter::handle { background-color: " + k.line + "; }";
    s += "QToolTip { background-color: " + k.base3 + "; color: " + k.textHi + "; border: 1px solid " + k.line + "; padding: 5px 8px; border-radius: 5px; font-size: 11px; }";
    s += "QProgressBar { background-color: " + k.base1 + "; border: 1px solid " + k.line + "; border-radius: 5px; text-align: center; color: " + k.textHi + "; min-height: 18px; font-size: 11px; }";
    s += "QProgressBar::chunk { background-color: " + k.accent + "; border-radius: 4px; }";

    return s;
}

} // namespace

void applyDarkTheme(QApplication& app)
{
    app.setStyle(QStringLiteral("Fusion"));
    QPalette pal;
    pal.setColor(QPalette::Window, Design::Base0());
    pal.setColor(QPalette::WindowText, Design::TextHi());
    pal.setColor(QPalette::Base, Design::Base2());
    pal.setColor(QPalette::AlternateBase, Design::Base1());
    pal.setColor(QPalette::ToolTipBase, Design::Base3());
    pal.setColor(QPalette::ToolTipText, Design::TextHi());
    pal.setColor(QPalette::PlaceholderText, Design::TextLo());
    pal.setColor(QPalette::Text, Design::TextHi());
    pal.setColor(QPalette::Button, Design::Base3());
    pal.setColor(QPalette::ButtonText, Design::TextHi());
    pal.setColor(QPalette::BrightText, Qt::white);
    pal.setColor(QPalette::Link, Design::Accent());
    pal.setColor(QPalette::Highlight, Design::Accent());
    pal.setColor(QPalette::HighlightedText, Qt::white);
    pal.setColor(QPalette::Disabled, QPalette::Text, Design::TextLo());
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, Design::TextLo());
    pal.setColor(QPalette::Disabled, QPalette::WindowText, Design::TextLo());
    pal.setColor(QPalette::Disabled, QPalette::Base, Design::Base1());
    app.setPalette(pal);
    app.setStyleSheet(buildQss(darkSkin()));
}

void applyLightTheme(QApplication& app)
{
    app.setStyle(QStringLiteral("Fusion"));
    QPalette pal;
    pal.setColor(QPalette::Window, Design::LBase0());
    pal.setColor(QPalette::WindowText, Design::LTextHi());
    pal.setColor(QPalette::Base, Design::LBase2());
    pal.setColor(QPalette::AlternateBase, Design::LBase1());
    pal.setColor(QPalette::ToolTipBase, Design::LBase3());
    pal.setColor(QPalette::ToolTipText, Design::LTextHi());
    pal.setColor(QPalette::PlaceholderText, Design::LTextLo());
    pal.setColor(QPalette::Text, Design::LTextHi());
    pal.setColor(QPalette::Button, Design::LBase3());
    pal.setColor(QPalette::ButtonText, Design::LTextHi());
    pal.setColor(QPalette::BrightText, Qt::white);
    pal.setColor(QPalette::Link, Design::Accent());
    pal.setColor(QPalette::Highlight, Design::Accent());
    pal.setColor(QPalette::HighlightedText, Qt::white);
    pal.setColor(QPalette::Disabled, QPalette::Text, Design::LTextLo());
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, Design::LTextLo());
    pal.setColor(QPalette::Disabled, QPalette::WindowText, Design::LTextLo());
    pal.setColor(QPalette::Disabled, QPalette::Base, Design::LBase1());
    app.setPalette(pal);
    app.setStyleSheet(buildQss(lightSkin()));
}

void applyTheme(QApplication& app, bool darkMode)
{
    Design::setDarkMode(darkMode);
    if (darkMode) applyDarkTheme(app);
    else applyLightTheme(app);
}

} // namespace cc
