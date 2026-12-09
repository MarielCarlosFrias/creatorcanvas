#include "settingsdialog.h"

#include "localization/i18nservice.h"
#include "services/settingsservice.h"
#include "ui/darktheme.h"

#include <QApplication>
#include <QComboBox>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLayout>
#include <QPushButton>
#include <QScrollArea>
#include <QFrame>
#include <QVBoxLayout>

namespace cc {
namespace {

constexpr int kCustomValueRole = Qt::UserRole + 100;

void selectComboValue(QComboBox* combo, int value)
{
    const int previousCustom = combo->findData(true, kCustomValueRole);
    int index = combo->findData(value);
    if (index < 0) {
        // No máximo um valor dinâmico: alterações externas sucessivas não
        // devem deixar valores obsoletos acumulados na lista.
        if (previousCustom >= 0)
            combo->removeItem(previousCustom);
        combo->addItem(QString::number(value), value);
        index = combo->count() - 1;
        combo->setItemData(index, true, kCustomValueRole);
    } else if (previousCustom >= 0 && previousCustom != index) {
        combo->removeItem(previousCustom);
        index = combo->findData(value);
    }
    combo->setCurrentIndex(index);
}

} // namespace

SettingsDialog::SettingsDialog(I18nService* i18n, SettingsService* settings,
                               QWidget* parent)
    : QDialog(parent)
    , m_i18n(i18n)
    , m_settings(settings)
{
    setObjectName(QStringLiteral("SettingsDialog"));
    setModal(false);
    setMinimumSize(480, 360);
    setMaximumSize(900, 700);
    resize(620, 500);
    setSizeGripEnabled(true);
    auto* layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetMinimumSize);
    auto* formContainer = new QWidget(this);
    auto* form = new QFormLayout(formContainer);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);

    m_language = new QComboBox(this);
    m_language->setObjectName(QStringLiteral("SettingsLanguage"));
    if (m_i18n) {
        const QStringList codes = m_i18n->availableLanguages();
        for (const QString& code : codes)
            m_language->addItem(m_i18n->displayName(code), code);
    }
    m_languageLabel = new QLabel(this);
    form->addRow(m_languageLabel, m_language);

    m_autosave = new QComboBox(this);
    m_autosave->setObjectName(QStringLiteral("SettingsAutosave"));
    m_autosave->addItem(QStringLiteral("0"), 0);
    m_autosave->addItem(QStringLiteral("1"), 1);
    m_autosave->addItem(QStringLiteral("5"), 5);
    m_autosave->addItem(QStringLiteral("10"), 10);
    m_autosaveLabel = new QLabel(this);
    form->addRow(m_autosaveLabel, m_autosave);

    m_historyLimit = new QComboBox(this);
    m_historyLimit->setObjectName(QStringLiteral("SettingsHistoryLimit"));
    m_historyLimit->addItem(QStringLiteral("50"), 50);
    m_historyLimit->addItem(QStringLiteral("100"), 100);
    m_historyLimit->addItem(QStringLiteral("200"), 200);
    m_historyLimit->addItem(QStringLiteral("500"), 500);
    m_historyLimitLabel = new QLabel(this);
    form->addRow(m_historyLimitLabel, m_historyLimit);

    m_historyMemory = new QComboBox(this);
    m_historyMemory->setObjectName(QStringLiteral("SettingsHistoryMemory"));
    m_historyMemory->addItem(QStringLiteral("256"), 256);
    m_historyMemory->addItem(QStringLiteral("512"), 512);
    m_historyMemory->addItem(QStringLiteral("1024"), 1024);
    m_historyMemory->addItem(QStringLiteral("2048"), 2048);
    m_historyMemoryLabel = new QLabel(this);
    form->addRow(m_historyMemoryLabel, m_historyMemory);

    m_gpuAcceleration = new QCheckBox(this);
    // Ainda não existe backend GPU: a opção fica explicitamente indisponível
    // em vez de prometer aceleração ao reiniciar.
    m_gpuAcceleration->setEnabled(false);
    m_gpuAccelerationLabel = new QLabel(this);
    form->addRow(m_gpuAccelerationLabel, m_gpuAcceleration);

    m_restartHintLabel = new QLabel(this);
    m_restartHintLabel->setObjectName(QStringLiteral("SettingsGpuHint"));
    m_restartHintLabel->setWordWrap(true);
    m_restartHintLabel->setStyleSheet(QStringLiteral("font-size: 11px;"));
    form->addRow(QString(), m_restartHintLabel);

    m_darkMode = new QCheckBox(this);
    m_darkMode->setObjectName(QStringLiteral("SettingsDarkMode"));
    m_appearanceLabel = new QLabel(this);
    form->addRow(m_appearanceLabel, m_darkMode);

    m_confirmExit = new QCheckBox(this);
    m_confirmExit->setObjectName(QStringLiteral("SettingsConfirmExit"));
    form->addRow(QString(), m_confirmExit);

    m_showGrid = new QCheckBox(this);
    m_showGrid->setObjectName(QStringLiteral("SettingsShowGrid"));
    m_canvasLabel = new QLabel(this);
    form->addRow(m_canvasLabel, m_showGrid);

    m_snapToGrid = new QCheckBox(this);
    m_snapToGrid->setObjectName(QStringLiteral("SettingsSnapToGrid"));
    form->addRow(QString(), m_snapToGrid);

    m_advancedMode = new QCheckBox(this);
    m_advancedMode->setObjectName(QStringLiteral("SettingsAdvancedMode"));
    m_advancedLabel = new QLabel(this);
    form->addRow(m_advancedLabel, m_advancedMode);

    m_languageLabel->setBuddy(m_language);
    m_autosaveLabel->setBuddy(m_autosave);
    m_historyLimitLabel->setBuddy(m_historyLimit);
    m_historyMemoryLabel->setBuddy(m_historyMemory);
    m_gpuAccelerationLabel->setBuddy(m_gpuAcceleration);

    auto* formScroll = new QScrollArea(this);
    formScroll->setWidgetResizable(true);
    formScroll->setFrameShape(QFrame::NoFrame);
    formScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    formScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    formScroll->setWidget(formContainer);
    layout->addWidget(formScroll, 1);

    m_previewHintLabel = new QLabel(this);
    m_previewHintLabel->setObjectName(QStringLiteral("SettingsPreviewHint"));
    m_previewHintLabel->setWordWrap(true);
    m_previewHintLabel->setStyleSheet(QStringLiteral("font-size: 11px;"));
    layout->addWidget(m_previewHintLabel);

    m_buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Apply |
        QDialogButtonBox::Reset | QDialogButtonBox::Cancel, this);
    m_applyButton = m_buttons->button(QDialogButtonBox::Apply);
    m_resetButton = m_buttons->button(QDialogButtonBox::Reset);
    m_applyButton->setObjectName(QStringLiteral("SettingsApplyButton"));
    m_resetButton->setObjectName(QStringLiteral("SettingsResetButton"));
    m_buttons->button(QDialogButtonBox::Ok)->setObjectName(
        QStringLiteral("SettingsOkButton"));
    m_buttons->button(QDialogButtonBox::Cancel)->setObjectName(
        QStringLiteral("SettingsCancelButton"));
    connect(m_buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);
    connect(m_applyButton, &QPushButton::clicked,
            this, &SettingsDialog::applySettings);
    connect(m_resetButton, &QPushButton::clicked,
            this, &SettingsDialog::syncFromSettings);
    layout->addWidget(m_buttons);

    const auto markPending = [this] { updatePendingState(); };
    for (QComboBox* combo : {m_language, m_autosave, m_historyLimit, m_historyMemory})
        connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), this, markPending);
    for (QCheckBox* box : {m_darkMode, m_confirmExit, m_showGrid,
                           m_snapToGrid, m_advancedMode})
        connect(box, &QCheckBox::toggled, this, markPending);

    if (m_settings) {
        connect(m_settings, &SettingsService::changed, this, [this] {
            // Sem rascunho, refletir imediatamente mudanças feitas pelo menu
            // ou por outro consumidor. Com rascunho, não destruir as edições.
            if (!m_applyingSettings && !hasPendingChanges())
                syncFromSettings();
        });
    }
    if (m_i18n)
        connect(m_i18n, &I18nService::languageChanged,
                this, &SettingsDialog::retranslateUi);
    syncFromSettings();
    retranslateUi();
    updatePendingState();
}

void SettingsDialog::retranslateUi()
{
    if (!m_i18n)
        return;
    setWindowTitle(m_i18n->t("settings", "dialog.title"));
    m_languageLabel->setText(m_i18n->t("settings", "dialog.language"));
    m_autosaveLabel->setText(m_i18n->t("settings", "dialog.autosave"));
    m_historyLimitLabel->setText(m_i18n->t("settings", "dialog.historyLimit"));
    m_historyMemoryLabel->setText(m_i18n->t("settings", "dialog.historyMemory"));
    m_gpuAccelerationLabel->setText(m_i18n->t("settings", "dialog.gpuAcceleration"));
    m_restartHintLabel->setText(m_i18n->t("settings", "dialog.gpuUnavailableHint"));
    m_gpuAcceleration->setToolTip(m_i18n->t("settings", "dialog.gpuUnavailableHint"));
    m_gpuAccelerationLabel->setToolTip(m_i18n->t("settings", "dialog.gpuUnavailableHint"));
    m_appearanceLabel->setText(m_i18n->t("settings", "dialog.appearance"));
    m_darkMode->setText(m_i18n->t("settings", "dialog.darkMode"));
    m_confirmExit->setText(m_i18n->t("settings", "dialog.confirmExit"));
    m_canvasLabel->setText(m_i18n->t("settings", "dialog.canvas"));
    m_showGrid->setText(m_i18n->t("settings", "dialog.showGrid"));
    m_snapToGrid->setText(m_i18n->t("settings", "dialog.snapToGrid"));
    m_advancedLabel->setText(m_i18n->t("settings", "dialog.advancedMode"));
    m_advancedMode->setText(m_i18n->t("settings", "dialog.advancedMode"));
    m_advancedMode->setToolTip(m_i18n->t("settings", "dialog.advancedModeHint"));
    m_previewHintLabel->setText(m_i18n->t("settings", "dialog.previewHint"));

    m_buttons->button(QDialogButtonBox::Ok)->setText(
        m_i18n->t("settings", "dialog.ok"));
    m_applyButton->setText(m_i18n->t("settings", "dialog.apply"));
    m_applyButton->setToolTip(m_i18n->t("settings", "dialog.applyTooltip"));
    m_resetButton->setText(m_i18n->t("settings", "dialog.reset"));
    m_resetButton->setToolTip(m_i18n->t("settings", "dialog.resetTooltip"));
    m_buttons->button(QDialogButtonBox::Cancel)->setText(
        m_i18n->t("settings", "dialog.cancel"));

    m_language->setAccessibleName(m_languageLabel->text());
    m_autosave->setAccessibleName(m_autosaveLabel->text());
    m_historyLimit->setAccessibleName(m_historyLimitLabel->text());
    m_historyMemory->setAccessibleName(m_historyMemoryLabel->text());
    m_gpuAcceleration->setAccessibleName(m_gpuAccelerationLabel->text());
    m_gpuAcceleration->setAccessibleDescription(
        m_i18n->t("settings", "dialog.gpuUnavailableHint"));
}

SettingsDialog::Values SettingsDialog::currentSettings() const
{
    Values values;
    if (m_i18n)
        values.language = m_i18n->currentLanguage();
    if (m_settings) {
        values.autosave = m_settings->autosaveIntervalMinutes();
        values.historyLimit = m_settings->historyLimit();
        values.historyMemory = m_settings->historyMemoryBudgetMb();
        values.darkMode = m_settings->darkModeEnabled();
        values.confirmExit = m_settings->confirmBeforeExit();
        values.showGrid = m_settings->showGridByDefault();
        values.snapToGrid = m_settings->snapToGridByDefault();
        values.advancedMode = m_settings->advancedModeEnabled();
    }
    return values;
}

SettingsDialog::Values SettingsDialog::currentControls() const
{
    Values values;
    values.language = m_language->currentData().toString();
    values.autosave = m_autosave->currentData().toInt();
    values.historyLimit = m_historyLimit->currentData().toInt();
    values.historyMemory = m_historyMemory->currentData().toInt();
    values.darkMode = m_darkMode->isChecked();
    values.confirmExit = m_confirmExit->isChecked();
    values.showGrid = m_showGrid->isChecked();
    values.snapToGrid = m_snapToGrid->isChecked();
    values.advancedMode = m_advancedMode->isChecked();
    return values;
}

bool SettingsDialog::hasPendingChanges() const
{
    return currentControls() != m_baseline;
}

void SettingsDialog::updatePendingState()
{
    const bool pending = hasPendingChanges();
    m_applyButton->setEnabled(pending);
    m_resetButton->setEnabled(pending);
}

void SettingsDialog::syncFromSettings()
{
    if (m_i18n) {
        const int index = m_language->findData(m_i18n->currentLanguage());
        if (index >= 0)
            m_language->setCurrentIndex(index);
    }

    selectComboValue(m_autosave,
                     m_settings ? m_settings->autosaveIntervalMinutes() : 5);
    selectComboValue(m_historyLimit,
                     m_settings ? m_settings->historyLimit() : 100);
    selectComboValue(m_historyMemory,
                     m_settings ? m_settings->historyMemoryBudgetMb() : 512);

    m_gpuAcceleration->setChecked(false);
    m_darkMode->setChecked(m_settings && m_settings->darkModeEnabled());
    m_confirmExit->setChecked(!m_settings || m_settings->confirmBeforeExit());
    m_showGrid->setChecked(m_settings && m_settings->showGridByDefault());
    m_snapToGrid->setChecked(m_settings && m_settings->snapToGridByDefault());
    m_advancedMode->setChecked(m_settings && m_settings->advancedModeEnabled());
    m_baseline = currentSettings();
    updatePendingState();
}

void SettingsDialog::applySettings()
{
    if (m_applyingSettings)
        return;
    m_applyingSettings = true;
    const Values values = currentControls();
    const Values baseline = m_baseline;

    // A janela é não modal: outra ação pode ter alterado preferências desde a
    // abertura. Gravar só os campos editados evita sobrescrever essas mudanças
    // com valores antigos de controlos que o utilizador nem tocou.
    if (m_i18n && values.language != baseline.language && !values.language.isEmpty())
        m_i18n->setLanguage(values.language);
    if (m_settings) {
        if (values.autosave != baseline.autosave)
            m_settings->setAutosaveIntervalMinutes(values.autosave);
        if (values.historyLimit != baseline.historyLimit)
            m_settings->setHistoryLimit(values.historyLimit);
        if (values.historyMemory != baseline.historyMemory)
            m_settings->setHistoryMemoryBudgetMb(values.historyMemory);
        if (values.darkMode != baseline.darkMode)
            m_settings->setDarkModeEnabled(values.darkMode);
        if (values.confirmExit != baseline.confirmExit)
            m_settings->setConfirmBeforeExit(values.confirmExit);
        if (values.showGrid != baseline.showGrid)
            m_settings->setShowGridByDefault(values.showGrid);
        if (values.snapToGrid != baseline.snapToGrid)
            m_settings->setSnapToGridByDefault(values.snapToGrid);
        if (values.advancedMode != baseline.advancedMode)
            m_settings->setAdvancedModeEnabled(values.advancedMode);
    }
    if (qApp && values.darkMode != baseline.darkMode)
        applyTheme(*qApp, values.darkMode);

    // Relê tudo: campos aplicados, mudanças externas e valores canónicos do
    // serviço ficam alinhados, e Aplicar/Repor voltam ao estado desativado.
    syncFromSettings();
    m_applyingSettings = false;
}

void SettingsDialog::accept()
{
    applySettings();
    QDialog::accept();
}

void SettingsDialog::reject()
{
    // Esc/X/Cancelar nunca deixam um rascunho escondido para a próxima
    // abertura, mesmo se a instância ainda não tiver sido destruída.
    syncFromSettings();
    QDialog::reject();
}

} // namespace cc
