#pragma once

#include <QWidget>
#include <QPointer>
#include "core/Document.h"
#include "core/DocumentController.h"

// Forward declarations de classes Qt necessárias para a interface gráfica
class QCheckBox;
class QDoubleSpinBox;
class QSpinBox;
class QPushButton;
class QLabel;
class QScrollArea;
class QGroupBox;
class QFormLayout;
class QComboBox;

namespace cc {

class GradientStopEditor;

class I18nService;
class CommandStack;

/// Painel de propriedades para ShapeLayers (retângulos, elipses, linhas, etc.):
/// Permite alterar a cor de preenchimento, cor de contorno, espessura da linha e raio dos cantos.
/// Projetado com suporte a C++20/Qt6 e compatibilidade multiplataforma (Linux/Windows).
class ShapeInspector final : public QWidget, public IDocumentObserver
{
    Q_OBJECT
public:
    explicit ShapeInspector(I18nService* i18n, Document* document,
                            CommandStack* history = nullptr,
                            QWidget* parent = nullptr);

    void onDocumentChanged(Document* doc) override { setDocument(doc); }
    // Define qual camada está selecionada atualmente no canvas
    void setSelectedLayer(const LayerId& id);

    // Atualiza o ponteiro do documento ativo (ex: ao criar ou abrir outro projeto)
    void setDocument(Document* document);

    // Recarrega todos os valores da camada selecionada para a interface
    void refresh();

    /// Modo avançado: revela o editor multi-stop de gradiente.
    void setAdvancedMode(bool advanced);

private:
    // Constrói os layouts e widgets visuais
    void buildUi();

    // Atualiza os textos dos labels com base no idioma atual
    void retranslateUi();

    // Obtém o ponteiro tipado para a ShapeLayer sendo editada
    bool editingLayer(ShapeLayer** out) const;

    // Atualiza o estilo visual do botão de cor (preenchimento ou contorno)
    static void updateColorButton(QPushButton* button, const QColor& color);

    I18nService* m_i18n = nullptr;
    QLabel* m_emptyHintLabel = nullptr;
    QScrollArea* m_contentScroll = nullptr;
    QPointer<Document> m_document;
    CommandStack* m_history = nullptr;
    LayerId m_id;
    bool m_loading = false;

    void commitGradient(Gradient next);

    // Widgets para preenchimento, contorno e cantos
    QGroupBox* m_groupBox = nullptr;
    QFormLayout* m_formLayout = nullptr;
    QComboBox* m_kindCombo = nullptr;
    QPushButton* m_fillColorBtn = nullptr;
    QPushButton* m_strokeColorBtn = nullptr;

    // Gradiente (preenchimento)
    QGroupBox* m_gradientBox = nullptr;
    QFormLayout* m_gradientForm = nullptr;
    QCheckBox* m_gradientOn = nullptr;
    QComboBox* m_gradientKindCombo = nullptr;
    QDoubleSpinBox* m_gradientAngleSpin = nullptr;
    QPushButton* m_gradientStartBtn = nullptr;
    QPushButton* m_gradientEndBtn = nullptr;
    GradientStopEditor* m_stopEditor = nullptr;
    QLabel* m_stopEditorLabel = nullptr;
    QLabel* m_gradientKindLabel = nullptr;
    QLabel* m_gradientAngleLabel = nullptr;
    QLabel* m_gradientStartLabel = nullptr;
    QLabel* m_gradientEndLabel = nullptr;

    // Estrela / Tracejado / Sombra
    QSpinBox* m_starPointsSpin = nullptr;
    QDoubleSpinBox* m_starRatioSpin = nullptr;
    QDoubleSpinBox* m_dashRatioSpin = nullptr;
    QLabel* m_starPointsLabel = nullptr;
    QLabel* m_starRatioLabel = nullptr;
    QLabel* m_dashLabel = nullptr;

    QGroupBox* m_shadowBox = nullptr;
    QFormLayout* m_shadowForm = nullptr;
    QCheckBox* m_shadowOn = nullptr;
    QPushButton* m_shadowColorBtn = nullptr;
    QDoubleSpinBox* m_shadowXSpin = nullptr;
    QDoubleSpinBox* m_shadowYSpin = nullptr;
    QDoubleSpinBox* m_shadowBlurSpin = nullptr;
    QLabel* m_shadowColorLabel = nullptr;
    QLabel* m_shadowXLabel = nullptr;
    QLabel* m_shadowYLabel = nullptr;
    QLabel* m_shadowBlurLabel = nullptr;
    QDoubleSpinBox* m_strokeWidthSpin = nullptr;
    QDoubleSpinBox* m_cornerRadiusSpin = nullptr;

    QLabel* m_kindLabel = nullptr;
    QLabel* m_fillLabel = nullptr;
    QLabel* m_strokeLabel = nullptr;
    QLabel* m_strokeWidthLabel = nullptr;
    QLabel* m_cornerRadiusLabel = nullptr;
};

} // namespace cc
