#pragma once

#include <QDialog>
#include <QString>

class QComboBox;
class QCheckBox;
class QDialogButtonBox;
class QLabel;
class QPushButton;

namespace cc {

class I18nService;
class SettingsService;

/// Preferências gerais com pré-visualização não modal. Aplicar grava sem
/// fechar; Cancelar ignora apenas as alterações ainda não aplicadas.
class SettingsDialog final : public QDialog
{
    Q_OBJECT
public:
    explicit SettingsDialog(I18nService* i18n, SettingsService* settings,
                            QWidget* parent = nullptr);

private:
    struct Values {
        QString language;
        int autosave = 5;
        int historyLimit = 100;
        int historyMemory = 512;
        bool darkMode = false;
        bool confirmExit = true;
        bool showGrid = false;
        bool snapToGrid = false;
        bool advancedMode = false;
        bool operator==(const Values&) const = default;
    };

    void accept() override;
    void reject() override;
    void applySettings();
    void syncFromSettings();
    void retranslateUi();
    void updatePendingState();
    bool hasPendingChanges() const;
    Values currentSettings() const;
    Values currentControls() const;

    I18nService* m_i18n = nullptr;
    SettingsService* m_settings = nullptr;
    QComboBox* m_language = nullptr;
    QComboBox* m_autosave = nullptr;
    QComboBox* m_historyLimit = nullptr;
    QComboBox* m_historyMemory = nullptr;
    QCheckBox* m_gpuAcceleration = nullptr;
    QCheckBox* m_darkMode = nullptr;
    QCheckBox* m_confirmExit = nullptr;
    QCheckBox* m_showGrid = nullptr;
    QCheckBox* m_snapToGrid = nullptr;
    QCheckBox* m_advancedMode = nullptr;
    QLabel* m_languageLabel = nullptr;
    QLabel* m_autosaveLabel = nullptr;
    QLabel* m_historyLimitLabel = nullptr;
    QLabel* m_historyMemoryLabel = nullptr;
    QLabel* m_gpuAccelerationLabel = nullptr;
    QLabel* m_restartHintLabel = nullptr;
    QLabel* m_appearanceLabel = nullptr;
    QLabel* m_canvasLabel = nullptr;
    QLabel* m_advancedLabel = nullptr;
    QLabel* m_previewHintLabel = nullptr;
    QDialogButtonBox* m_buttons = nullptr;
    QPushButton* m_applyButton = nullptr;
    QPushButton* m_resetButton = nullptr;
    Values m_baseline;
    bool m_applyingSettings = false;
};

} // namespace cc
