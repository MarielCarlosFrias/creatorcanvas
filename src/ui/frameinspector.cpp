#include "frameinspector.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include "core/history/DocumentCommands.h"
#include "core/commands/LayerPropertyCommands.h"
#include "core/history/CommandStack.h"
#include "localization/i18nservice.h"

namespace cc {

FrameInspector::FrameInspector(I18nService* i18n, Document* document,
                               CommandStack* history, QWidget* parent)
    : QWidget(parent)
    , m_i18n(i18n)
    , m_document(document)
    , m_history(history)
{
    buildUi();
    if (m_i18n) {
        connect(m_i18n, &I18nService::languageChanged,
                this, &FrameInspector::retranslateUi);
    }
    retranslateUi();
    // Estado vazio inicial (dica centrada) até um quadro ser selecionado.
    if (m_contentScroll) m_contentScroll->setVisible(false);
    if (m_emptyHintLabel) m_emptyHintLabel->setVisible(true);
}

bool FrameInspector::editingFrame(FrameLayer** out) const
{
    if (!m_document || m_id.isNull())
        return false;
    Layer* layer = m_document->findLayer(m_id);
    if (!layer || layer->type() != LayerType::Frame)
        return false;
    if (out)
        *out = static_cast<FrameLayer*>(layer);
    return true;
}

void FrameInspector::setDocument(Document* document)
{
    m_document = document;
    m_id = LayerId();
    refresh();
}

void FrameInspector::setSelectedLayer(const LayerId& id)
{
    m_id = id;
    refresh();
}

void FrameInspector::refresh()
{
    FrameLayer* frame = nullptr;
    const bool isFrame = editingFrame(&frame);
    if (m_contentScroll) m_contentScroll->setVisible(isFrame);
    if (m_emptyHintLabel) m_emptyHintLabel->setVisible(!isFrame);
    if (!isFrame || !frame)
        return;

    m_loading = true;
    if (m_fitCombo) {
        const QSignalBlocker blocker(m_fitCombo);
        m_fitCombo->setCurrentIndex(qBound(0, frame->fitMode, 2));
    }
    if (m_widthSpin) {
        const QSignalBlocker blocker(m_widthSpin);
        m_widthSpin->setValue(frame->frameRect.width());
    }
    if (m_heightSpin) {
        const QSignalBlocker blocker(m_heightSpin);
        m_heightSpin->setValue(frame->frameRect.height());
    }
    m_loading = false;
}

void FrameInspector::buildUi()
{
    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* content = new QWidget(this);
    auto* form = new QFormLayout(content);
    form->setContentsMargins(4, 4, 4, 4);

    m_fitLabel = new QLabel(this);
    m_fitCombo = new QComboBox(this);
    m_fitCombo->addItem(QStringLiteral("Cover"), 0);
    m_fitCombo->addItem(QStringLiteral("Contain"), 1);
    m_fitCombo->addItem(QStringLiteral("Stretch"), 2);
    form->addRow(m_fitLabel, m_fitCombo);
    connect(m_fitCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                FrameLayer* frame = nullptr;
                if (m_loading || index < 0 || !editingFrame(&frame)) return;
                const int mode = m_fitCombo->itemData(index).toInt();
                if (frame->fitMode == mode) return;
                if (m_history && m_document) {
                    m_history->execute(std::make_unique<LayerPropertyCommand<int>>(
                        *m_document, m_id, QStringLiteral("frame.fitMode"),
                        &Document::setLayerFrameFitMode, frame->fitMode, mode));
                } else if (m_document) {
                    m_document->setLayerFrameFitMode(m_id, mode);
                }
            });

    m_widthLabel = new QLabel(this);
    m_widthSpin = new QDoubleSpinBox(this);
    m_widthSpin->setRange(1.0, 100000.0);
    m_widthSpin->setDecimals(0);
    m_widthSpin->setSuffix(QStringLiteral(" px"));
    form->addRow(m_widthLabel, m_widthSpin);

    m_heightLabel = new QLabel(this);
    m_heightSpin = new QDoubleSpinBox(this);
    m_heightSpin->setRange(1.0, 100000.0);
    m_heightSpin->setDecimals(0);
    m_heightSpin->setSuffix(QStringLiteral(" px"));
    form->addRow(m_heightLabel, m_heightSpin);

    auto sizeChanged = [this]() {
        FrameLayer* frame = nullptr;
        if (m_loading || !editingFrame(&frame) || !m_widthSpin || !m_heightSpin)
            return;
        const QRectF rect(0, 0, m_widthSpin->value(), m_heightSpin->value());
        if (frame->frameRect == rect)
            return;
        if (m_history && m_document) {
            m_history->execute(std::make_unique<LayerPropertyCommand<QRectF>>(
                *m_document, m_id, QStringLiteral("frame.rect"),
                &Document::setLayerFrameRect, frame->frameRect, rect));
        } else if (m_document) {
            m_document->setLayerFrameRect(m_id, rect);
        }
    };
    connect(m_widthSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, sizeChanged);
    connect(m_heightSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, sizeChanged);

    m_fillBtn = new QPushButton(this);
    connect(m_fillBtn, &QPushButton::clicked, this, [this]() {
        FrameLayer* frame = nullptr;
        if (!editingFrame(&frame) || !m_document)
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
        if (m_history) {
            m_history->execute(std::make_unique<LayerPropertyCommand<LayerId>>(
                *m_document, m_id, QStringLiteral("frame.setImage"),
                &Document::setLayerFrameAsset, frame->imageAssetId, newAsset));
        } else {
            m_document->setLayerFrameAsset(m_id, newAsset);
        }
    });
    form->addRow(QString(), m_fillBtn);

    m_clearBtn = new QPushButton(this);
    connect(m_clearBtn, &QPushButton::clicked, this, [this]() {
        FrameLayer* frame = nullptr;
        if (!editingFrame(&frame) || !m_document || frame->imageAssetId.isNull())
            return;
        const LayerId oldAsset = frame->imageAssetId;
        if (m_history) {
            m_history->execute(std::make_unique<LayerPropertyCommand<LayerId>>(
                *m_document, m_id, QStringLiteral("frame.clearImage"),
                &Document::setLayerFrameAsset, oldAsset, LayerId()));
        } else {
            m_document->setLayerFrameAsset(m_id, LayerId());
        }
    });
    form->addRow(QString(), m_clearBtn);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);
    outerLayout->addWidget(scroll);
    m_contentScroll = scroll;

    m_emptyHintLabel = new QLabel(this);
    m_emptyHintLabel->setWordWrap(true);
    m_emptyHintLabel->setAlignment(Qt::AlignCenter);
    m_emptyHintLabel->setVisible(false);
    outerLayout->addWidget(m_emptyHintLabel);
}

void FrameInspector::retranslateUi()
{
    if (!m_i18n)
        return;
    if (m_emptyHintLabel)
        m_emptyHintLabel->setText(m_i18n->t("editor", "panels.emptyForFrame"));
    if (m_fitLabel)
        m_fitLabel->setText(m_i18n->t("editor", "frame.fitMode") + QStringLiteral(":"));
    if (m_fitCombo && m_fitCombo->count() >= 3) {
        m_fitCombo->setItemText(0, m_i18n->t("editor", "frame.fitCover"));
        m_fitCombo->setItemText(1, m_i18n->t("editor", "frame.fitContain"));
        m_fitCombo->setItemText(2, m_i18n->t("editor", "frame.fitStretch"));
    }
    if (m_widthLabel)
        m_widthLabel->setText(m_i18n->t("editor", "transformBar.width") + QStringLiteral(":"));
    if (m_heightLabel)
        m_heightLabel->setText(m_i18n->t("editor", "transformBar.height") + QStringLiteral(":"));
    if (m_fillBtn)
        m_fillBtn->setText(m_i18n->t("editor", "frame.fillImage"));
    if (m_clearBtn)
        m_clearBtn->setText(m_i18n->t("editor", "frame.clearImage"));
}

} // namespace cc
