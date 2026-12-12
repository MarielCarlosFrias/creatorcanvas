#pragma once

#include <QPointer>
#include <QWidget>
#include "core/Document.h"
#include "core/DocumentController.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QScrollArea;

namespace cc {

class I18nService;
class CommandStack;

/// Inspector dedicado da FrameLayer: modo de ajuste (Cover/Contain/Stretch),
/// tamanho do quadro e preencher/limpar a imagem. Estado vazio quando a
/// camada selecionada não é um quadro.
class FrameInspector final : public QWidget, public IDocumentObserver
{
    Q_OBJECT
public:
    FrameInspector(I18nService* i18n, Document* document,
                   CommandStack* history = nullptr,
                   QWidget* parent = nullptr);

    void onDocumentChanged(Document* doc) override { setDocument(doc); }
    void setSelectedLayer(const LayerId& id);
    void setDocument(Document* document);
    void refresh();
    void retranslateUi();

private:
    void buildUi();
    bool editingFrame(FrameLayer** out) const;

    I18nService* m_i18n = nullptr;
    QPointer<Document> m_document;
    CommandStack* m_history = nullptr;
    LayerId m_id;
    bool m_loading = false;

    QScrollArea* m_contentScroll = nullptr;
    QLabel* m_emptyHintLabel = nullptr;
    QLabel* m_fitLabel = nullptr;
    QComboBox* m_fitCombo = nullptr;
    QLabel* m_widthLabel = nullptr;
    QDoubleSpinBox* m_widthSpin = nullptr;
    QLabel* m_heightLabel = nullptr;
    QDoubleSpinBox* m_heightSpin = nullptr;
    QPushButton* m_fillBtn = nullptr;
    QPushButton* m_clearBtn = nullptr;
};

} // namespace cc
