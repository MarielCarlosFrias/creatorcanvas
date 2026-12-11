#include "webslicesdialog.h"
#include "slicepreviewwidget.h"

#include "core/Document.h"
#include "core/commands/LayerCompCommands.h"
#include "core/history/CommandStack.h"
#include "core/layers/Layer.h"
#include "core/selection/SelectionEngine.h"
#include "rendering/CanvasRenderer.h"
#include "imageio/DocumentExporter.h"
#include "exportcoordinator.h"
#include "localization/i18nservice.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QSet>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace cc {

WebSlicesDialog::WebSlicesDialog(Document& doc, CommandStack* history,
                                 const LayerId& selectedLayer,
                                 I18nService* i18n, QWidget* parent,
                                 bool advancedMode)
    : QDialog(parent)
    , m_doc(doc)
    , m_history(history)
    , m_selectedLayer(selectedLayer)
    , m_i18n(i18n)
    , m_advancedMode(advancedMode)
{
    setWindowTitle(tr("title", QStringLiteral("Fatias de Exportação Web - CreatorCanvas")));
    setMinimumSize(540, 430);

    auto* layout = new QVBoxLayout(this);

    m_preview = new SlicePreviewWidget(this);
    m_preview->setMinimumHeight(150);
    // Sempre interactivo: permite desenhar e ajustar fatias directamente na prévia.
    m_preview->setInteractive(true);
    layout->addWidget(m_preview, 1);

    m_list = new QListWidget(this);
    m_list->setMaximumHeight(110);
    layout->addWidget(m_list, 1);

    // --- Criação por valores ---
    // Rótulos + larguras mínimas: sem eles o QHBoxLayout espreme os spins
    // para ~4px e o utilizador vê "..." em vez de conseguir escrever.
    auto* formRow = new QHBoxLayout;
    formRow->setSpacing(4);
    m_nameEdit = new QLineEdit(this);
    m_nameEdit->setPlaceholderText(tr("namePlaceholder", QStringLiteral("Nome da fatia")));
    m_nameEdit->setMinimumWidth(120);
    m_xSpin = new QSpinBox(this); m_ySpin = new QSpinBox(this);
    m_wSpin = new QSpinBox(this); m_hSpin = new QSpinBox(this);
    for (QSpinBox* s : {m_xSpin, m_ySpin, m_wSpin, m_hSpin}) {
        s->setRange(0, 100000);
        s->setSuffix(QStringLiteral(" px"));
        s->setMinimumWidth(72);
        s->setMaximumWidth(96);
    }
    m_wSpin->setValue(640);
    m_hSpin->setValue(360);
    m_formatCombo = new QComboBox(this);
    m_formatCombo->setMinimumWidth(78);
    m_formatCombo->addItem(QStringLiteral("PNG"), QStringLiteral("png"));
    m_formatCombo->addItem(QStringLiteral("JPEG"), QStringLiteral("jpeg"));
    m_formatCombo->addItem(QStringLiteral("WebP"), QStringLiteral("webp"));

    auto fieldLabel = [this](const QString& text) {
        auto* label = new QLabel(text, this);
        label->setStyleSheet(QStringLiteral("color: #9aa3b2;"));
        return label;
    };

    formRow->addWidget(m_nameEdit, 1);
    formRow->addWidget(m_formatCombo);
    layout->addLayout(formRow);

    // Segunda linha só com a geometria: numa linha única os campos e o
    // nome disputavam espaço e o texto dos botões ficava cortado.
    auto* geometryRow = new QHBoxLayout;
    geometryRow->setSpacing(4);
    geometryRow->addWidget(fieldLabel(QStringLiteral("X")));
    geometryRow->addWidget(m_xSpin);
    geometryRow->addWidget(fieldLabel(QStringLiteral("Y")));
    geometryRow->addWidget(m_ySpin);
    geometryRow->addWidget(fieldLabel(QStringLiteral("L")));
    geometryRow->addWidget(m_wSpin);
    geometryRow->addWidget(fieldLabel(QStringLiteral("A")));
    geometryRow->addWidget(m_hSpin);
    geometryRow->addStretch(1);
    layout->addLayout(geometryRow);

    auto* buttons = new QHBoxLayout;
    auto* fromSelectionBtn = new QPushButton(
        tr("fromSelection", QStringLiteral("Da selecção")), this);
    auto* addBtn = new QPushButton(tr("add", QStringLiteral("Adicionar fatia")), this);
    m_removeButton = new QPushButton(tr("remove", QStringLiteral("Remover")), this);
    m_exportButton = new QPushButton(tr("exportAll", QStringLiteral("Exportar todas…")), this);
    m_removeButton->setEnabled(false);
    m_exportButton->setEnabled(false);
    auto* closeBtn = new QPushButton(tr("close", QStringLiteral("Close")), this);
    buttons->addWidget(fromSelectionBtn);
    buttons->addWidget(addBtn);
    buttons->addWidget(m_removeButton);
    buttons->addStretch(1);
    buttons->addWidget(m_exportButton);
    buttons->addWidget(closeBtn);
    layout->addLayout(buttons);

    // Prévia em tempo real: escrever coordenadas desenha o pendente sem
    // precisar de adicionar a fatia primeiro.
    for (QSpinBox* s : {m_xSpin, m_ySpin, m_wSpin, m_hSpin}) {
        connect(s, &QSpinBox::valueChanged, this, [this]() { updatePreview(); });
    }
    connect(m_nameEdit, &QLineEdit::textChanged, this, [this]() { updatePreview(); });
    // Arrastar/redimensionar o pendente na prévia (modo avançado) escreve
    // as coordenadas de volta nos campos.
    connect(m_preview, &SlicePreviewWidget::pendingEdited, this,
            [this](const QRectF& docRect) {
                if (!m_xSpin || !m_ySpin || !m_wSpin || !m_hSpin)
                    return;
                const QSignalBlocker b1(m_xSpin), b2(m_ySpin), b3(m_wSpin), b4(m_hSpin);
                m_xSpin->setValue(qRound(docRect.x()));
                m_ySpin->setValue(qRound(docRect.y()));
                m_wSpin->setValue(qRound(docRect.width()));
                m_hSpin->setValue(qRound(docRect.height()));
            });
    connect(m_formatCombo, &QComboBox::currentIndexChanged, this, [this]() { updatePreview(); });

    connect(fromSelectionBtn, &QPushButton::clicked, this, &WebSlicesDialog::addFromSelection);
    connect(addBtn, &QPushButton::clicked, this, &WebSlicesDialog::addNumeric);
    connect(m_removeButton, &QPushButton::clicked, this, &WebSlicesDialog::removeSelected);
    connect(m_exportButton, &QPushButton::clicked, this, &WebSlicesDialog::exportAll);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_list, &QListWidget::itemSelectionChanged, this, [this]() {
        const bool has = !selectedSliceId().isEmpty();
        m_removeButton->setEnabled(has);
        m_exportButton->setEnabled(!m_doc.webSlices().empty());
        if (has) {
            const QString id = selectedSliceId();
            for (const auto& slice : m_doc.webSlices()) {
                if (slice.id == id) {
                    if (m_nameEdit)
                        m_nameEdit->setText(slice.name);
                    const int idx = m_formatCombo->findData(slice.exportFormat);
                    if (idx >= 0)
                        m_formatCombo->setCurrentIndex(idx);
                    if (m_xSpin && m_ySpin && m_wSpin && m_hSpin) {
                        const QSignalBlocker b1(m_xSpin), b2(m_ySpin), b3(m_wSpin), b4(m_hSpin);
                        m_xSpin->setValue(qRound(slice.rect.x()));
                        m_ySpin->setValue(qRound(slice.rect.y()));
                        m_wSpin->setValue(qRound(slice.rect.width()));
                        m_hSpin->setValue(qRound(slice.rect.height()));
                    }
                    updatePreview();
                    break;
                }
            }
        }
    });

    refreshList();
}

QString WebSlicesDialog::tr(const char* key, const QString& fallback) const
{
    return m_i18n ? m_i18n->t("editor", QStringLiteral("webSlices.") + QLatin1String(key))
                  : fallback;
}

void WebSlicesDialog::refreshList()
{
    m_list->clear();
    for (const auto& slice : m_doc.webSlices()) {
        auto* item = new QListWidgetItem(QStringLiteral("%1 — %2×%3 em (%4,%5) [%6]")
                .arg(slice.name.isEmpty() ? slice.id : slice.name)
                .arg(slice.rect.width()).arg(slice.rect.height())
                .arg(slice.rect.x()).arg(slice.rect.y())
                .arg(slice.exportFormat.toUpper()));
        item->setData(Qt::UserRole, slice.id);
        m_list->addItem(item);
    }
    m_removeButton->setEnabled(false);
    m_exportButton->setEnabled(!m_doc.webSlices().empty());
    updatePreview();
}

QString WebSlicesDialog::selectedSliceId() const
{
    QListWidgetItem* item = m_list->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void WebSlicesDialog::updatePreview()
{
    if (!m_preview || m_doc.width() <= 0 || m_doc.height() <= 0)
        return;

    // Documento em miniatura: 320px do lado maior chega para julgar.
    const double scale = std::min(1.0, 320.0 / std::max(m_doc.width(), m_doc.height()));
    const QSize previewSize(std::max(1, qRound(m_doc.width() * scale)),
                            std::max(1, qRound(m_doc.height() * scale)));

    QImage img(previewSize, QImage::Format_ARGB32);
    img.fill(QColor(0x1a, 0x1c, 0x20));
    {
        QPainter painter(&img);
        QTransform toPreview;
        toPreview.scale(scale, scale);
        RenderOptions options;
        options.drawCheckerboard = false;
        options.canvasBorder = Qt::transparent;
        renderDocument(m_doc, &painter, toPreview, options);
    }

    // Pendente = o que os campos descrevem agora.
    QRectF pending;
    if (m_xSpin && m_ySpin && m_wSpin && m_hSpin) {
        pending = QRectF(m_xSpin->value(), m_ySpin->value(),
                         std::max(1, m_wSpin->value()), std::max(1, m_hSpin->value()));
    }

    m_preview->setDocumentImage(img, QSize(m_doc.width(), m_doc.height()));
    m_preview->setSlices(m_doc.webSlices());
    m_preview->setPending(pending);
}

QString WebSlicesDialog::addSliceFromSelection()
{
    QRectF docRect;

    // 1. Tentar pela seleção ativa de pixels (Marquee, Varinha, Tesoura)
    if (!m_doc.pixelSelection().isNull()) {
        const QImage selection = SelectionEngine::normalize(m_doc.pixelSelection());
        const QRect bbox = SelectionEngine::boundingBox(selection);
        if (!bbox.isEmpty()) {
            if (selection.size() == QSize(m_doc.width(), m_doc.height()) || m_selectedLayer.isNull()) {
                // A seleção já está no espaço de coordenadas do documento
                docRect = QRectF(bbox);
            } else {
                // A seleção está no espaço de bitmap da camada
                const Layer* layer = m_doc.findLayer(m_selectedLayer);
                if (layer) {
                    const QRectF layerBounds = layer->contentBounds();
                    if (!layerBounds.isEmpty()) {
                        const qreal sx = layerBounds.width() / std::max(1, selection.width());
                        const qreal sy = layerBounds.height() / std::max(1, selection.height());
                        const QRectF localRect(bbox.x() * sx, bbox.y() * sy,
                                               bbox.width() * sx, bbox.height() * sy);
                        docRect = layer->transform.matrix(layerBounds).mapRect(localRect).normalized();
                    }
                } else {
                    docRect = QRectF(bbox);
                }
            }
        }
    }

    // 2. Se não houver seleção de pixels, usar os limites da camada selecionada
    if ((docRect.isEmpty() || docRect.width() < 1.0 || docRect.height() < 1.0) && !m_selectedLayer.isNull()) {
        const Layer* layer = m_doc.findLayer(m_selectedLayer);
        if (layer) {
            const QRectF layerBounds = layer->contentBounds();
            if (!layerBounds.isEmpty()) {
                docRect = layer->transform.matrix(layerBounds).mapRect(layerBounds).normalized();
            }
        }
    }

    if (docRect.isEmpty() || docRect.width() < 1.0 || docRect.height() < 1.0)
        return {};

    // Mantém dentro do documento
    docRect = docRect.intersected(QRectF(0, 0, m_doc.width(), m_doc.height()));
    if (docRect.isEmpty() || docRect.width() < 1.0 || docRect.height() < 1.0)
        return {};

    WebSlice slice;
    slice.name = m_nameEdit->text().trimmed().isEmpty()
        ? QStringLiteral("slice_%1").arg(m_doc.webSlices().size() + 1)
        : m_nameEdit->text().trimmed();
    slice.rect = docRect;
    slice.kind = SliceKind::Image;
    slice.exportFormat = m_formatCombo->currentData().toString();

    // Sincroniza campos numéricos
    if (m_xSpin && m_ySpin && m_wSpin && m_hSpin) {
        const QSignalBlocker b1(m_xSpin), b2(m_ySpin), b3(m_wSpin), b4(m_hSpin);
        m_xSpin->setValue(qRound(docRect.x()));
        m_ySpin->setValue(qRound(docRect.y()));
        m_wSpin->setValue(qRound(docRect.width()));
        m_hSpin->setValue(qRound(docRect.height()));
    }

    const QString newId = slice.id;   // id ANTES do move
    executeAddWebSlice(m_doc, m_history, std::move(slice));
    refreshList();
    return newId;
}

void WebSlicesDialog::addFromSelection()
{
    addSliceFromSelection();
}

QString WebSlicesDialog::addSliceNumeric(int x, int y, int w, int h,
                                        const QString& format, const QString& name)
{
    const QString trimmed = name.trimmed();
    WebSlice slice;
    slice.name = trimmed.isEmpty()
        ? QStringLiteral("slice_%1").arg(m_doc.webSlices().size() + 1)
        : trimmed;
    slice.rect = QRectF(x, y, std::max(1, w), std::max(1, h));
    slice.kind = SliceKind::Image;
    slice.exportFormat = format.isEmpty() ? QStringLiteral("png") : format;

    const QString newId = slice.id;   // id ANTES do move (std::move esvazia)
    executeAddWebSlice(m_doc, m_history, std::move(slice));
    refreshList();
    return newId;
}

void WebSlicesDialog::addNumeric()
{
    addSliceNumeric(m_xSpin->value(), m_ySpin->value(),
                    m_wSpin->value(), m_hSpin->value(),
                    m_formatCombo->currentData().toString(), m_nameEdit->text());
}

bool WebSlicesDialog::removeSliceById(const QString& id)
{
    if (id.isEmpty())
        return false;
    bool found = false;
    for (const auto& slice : m_doc.webSlices())
        if (slice.id == id) {
            found = true;
            break;
        }
    if (!found)
        return false;
    executeRemoveWebSlice(m_doc, m_history, id);
    refreshList();
    return true;
}

void WebSlicesDialog::removeSelected()
{
    removeSliceById(selectedSliceId());
}

void WebSlicesDialog::exportAll()
{
    const auto slices = m_doc.webSlices();
    if (slices.empty())
        return;

    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("exportTitle", QStringLiteral("Exportar fatias para")));
    if (dir.isEmpty())
        return;

    // Formatos aceites para fatias (whitelist: o formato vem do ficheiro de
    // projeto, que é input não-fiável).
    static const QSet<QString> kSliceFormats = {
        QStringLiteral("png"), QStringLiteral("jpeg"), QStringLiteral("jpg"),
        QStringLiteral("webp"), QStringLiteral("bmp"),
    };

    int exported = 0;
    QStringList failures;
    for (const auto& slice : slices) {
        if (slice.kind != SliceKind::Image)
            continue;
        QString format = slice.exportFormat.toLower();
        if (!kSliceFormats.contains(format))
            format = QStringLiteral("png");
        // O nome da fatia vem do projeto (input não-fiável): sanitizeFileStem
        // remove separadores de path, "..", caracteres de controlo etc., pelo
        // que o ficheiro fica sempre DENTRO do diretório escolhido — antes um
        // nome como "../../x" escapava do diretório (path traversal).
        const QString stem = ExportCoordinator::sanitizeFileStem(
            slice.name.isEmpty() ? slice.id : slice.name, slice.id).left(100);
        const QString fileName = QStringLiteral("%1.%2").arg(stem, format);
        const QString path = QDir(dir).filePath(fileName);
        // Defesa em profundidade: o caminho final tem de ficar dentro de dir.
        if (QFileInfo(path).absolutePath() != QDir(dir).absolutePath()) {
            failures << fileName + QStringLiteral(" (") +
                tr("exportEscapesDir", QStringLiteral("path escapes the export directory")) + QStringLiteral(")");
            continue;
        }
        // Nunca sobrescrever silenciosamente (o export em lote não pedia confirmação).
        if (QFileInfo::exists(path)) {
            failures << fileName + QStringLiteral(" (") +
                tr("exportExists", QStringLiteral("already exists — not overwritten")) + QStringLiteral(")");
            continue;
        }
        QString error;
        if (cc::exportSliceToImage(m_doc, slice.rect, path, format,
                                   format == QLatin1String("jpeg") ? 92 : -1,
                                   1.0, &error)) {
            ++exported;
        } else {
            failures << fileName + (error.isEmpty() ? QString() : QStringLiteral(" (") + error + QStringLiteral(")"));
        }
    }

    QMessageBox box(this);
    box.setWindowTitle(tr("exportDone", QStringLiteral("Exportação de fatias")));
    box.setText(tr("exportSummary", QStringLiteral("%1/%2 slices exported to %3"))
                    .arg(exported).arg(slices.size()).arg(dir));
    if (!failures.isEmpty())
        box.setInformativeText(failures.join(QLatin1Char('\n')));
    box.exec();
}

} // namespace cc
