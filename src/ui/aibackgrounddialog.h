#pragma once

#include <QDialog>
#include <QImage>
#include <QPointer>
#include <QThread>
#include <atomic>
#include <memory>
#include "maskeditcanvas.h"

class QComboBox;
class QCheckBox;
class QSlider;
class QLabel;
class QPushButton;
class QProgressBar;
class QCloseEvent;

namespace cc {

class BackgroundRemover;
class I18nService;

class AiBackgroundDialog : public QDialog
{
    Q_OBJECT
public:
    /// autoRunInference=false é usado por testes/capturas de layout: sem
    /// isso o diálogo abre a inferência e, sem modelo, um QMessageBox modal
    /// bloqueia qualquer execução headless.
    /// selectionMode=true troca o resultado de "imagem sem fundo" para
    /// "seleção de píxeis do sujeito" (recorte não-destrutivo): o botão de
    /// aplicar vira "Criar Seleção" e finalSelection() devolve a máscara.
    explicit AiBackgroundDialog(const QImage& sourceImage, I18nService* i18n = nullptr,
                                QWidget* parent = nullptr,
                                bool autoRunInference = true,
                                bool selectionMode = false);
    ~AiBackgroundDialog() override;

    QImage finalImage() const;

    /// Máscara Alpha8 da silhueta editada (tamanho da imagem original).
    /// Só faz sentido no modo seleção; nula nos outros casos.
    QImage finalSelection() const;

public slots:
    void reject() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void runAiInference();
    void reapplyMatte();
    void onModelChanged(int index);
    void onBrowseModel();
    void onBgColorChanged(int index);
    void onModeRestore();
    void onModeErase();
    void onPickTargetColor();
    void onDetectCornerColor();
    void onRunColorRemoval();

private:
    void setupUi();

    QImage m_originalImage;
    QImage m_processedImage;
    QImage m_rawAlpha;   // mascara bruta da IA p/ re-aplicar ao vivo

    MaskEditCanvas* m_editCanvas = nullptr;
    QComboBox* m_modelCombo = nullptr;
    QPushButton* m_browseModelBtn = nullptr;
    QPushButton* m_runAiButton = nullptr;
    QProgressBar* m_progressBar = nullptr;
    QPushButton* m_restoreBtn = nullptr;
    QPushButton* m_eraseBtn = nullptr;
    QSlider* m_brushSlider = nullptr;
    QSlider* m_cutSlider = nullptr;
    QCheckBox* m_specksCheck = nullptr;
    QLabel* m_brushValLabel = nullptr;
    QComboBox* m_bgColorCombo = nullptr;
    QPushButton* m_undoBtn = nullptr;
    QPushButton* m_resetBtn = nullptr;
    QLabel* m_statusLabel = nullptr;

    // Efeitos de Acabamento (Sticker & Sombra)
    QCheckBox* m_stickerCheck = nullptr;
    QSlider* m_stickerWidthSlider = nullptr;
    QPushButton* m_stickerColorBtn = nullptr;
    QColor m_stickerColor = Qt::white;
    QCheckBox* m_shadowCheck = nullptr;
    QSlider* m_shadowBlurSlider = nullptr;

    // Remoção por Cor Alvo (Fundo Sólido / Pixel Art / Chroma)
    QColor m_targetColor = Qt::magenta;
    QPushButton* m_targetColorBtn = nullptr;
    QPushButton* m_detectCornerBtn = nullptr;
    QSlider* m_colorToleranceSlider = nullptr;
    QLabel* m_colorToleranceLabel = nullptr;
    QCheckBox* m_colorContiguousCheck = nullptr;
    QCheckBox* m_colorPixelArtCheck = nullptr;
    QPushButton* m_runColorRemoveBtn = nullptr;

    I18nService* m_i18n = nullptr;
    bool m_selectionMode = false;
    // QPointer: zera sozinho quando o thread se auto-deleta via deleteLater,
    // blindando os guards de re-entrada contra um QThread destruído.
    QPointer<QThread> m_workerThread;
    // shared_ptr capturado POR VALOR pelo worker: o flag sobrevive ao
    // diálogo (alocado na stack) mesmo que a inferência ultrapasse os
    // waits do destrutor — antes era um ponteiro cru para o membro e o
    // worker lesse memória liberada.
    std::shared_ptr<std::atomic<bool>> m_cancelFlag;
};

} // namespace cc
