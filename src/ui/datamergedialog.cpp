#include "datamergedialog.h"

#include "localization/i18nservice.h"
#include "services/DataMerge.h"

#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace cc {

DataMergeDialog::DataMergeDialog(QWidget* parent, I18nService* i18n)
    : QDialog(parent)
    , m_i18n(i18n)
{
    setWindowTitle(trText("dataMerge.title", QStringLiteral("Data Merge")));
    setMinimumSize(760, 560);

    auto* layout = new QVBoxLayout(this);

    auto* templateLabel = new QLabel(trText("dataMerge.templateLabel", QStringLiteral("Template")), this);
    m_template = new QPlainTextEdit(this);
    m_template->setPlaceholderText(trText("dataMerge.templatePlaceholder", QString()));
    m_template->setPlainText(trText("dataMerge.sampleTemplate", QString()));
    layout->addWidget(templateLabel);
    layout->addWidget(m_template, 2);

    auto* csvLabel = new QLabel(trText("dataMerge.csvLabel", QStringLiteral("CSV data")), this);
    m_csv = new QPlainTextEdit(this);
    m_csv->setPlaceholderText(trText("dataMerge.csvPlaceholder", QString()));
    m_csv->setPlainText(trText("dataMerge.sampleCsv", QString()));
    layout->addWidget(csvLabel);
    layout->addWidget(m_csv, 2);

    auto* outputLabel = new QLabel(trText("dataMerge.outputLabel", QStringLiteral("Output")), this);
    m_output = new QPlainTextEdit(this);
    m_output->setReadOnly(true);
    m_output->setPlaceholderText(trText("dataMerge.outputPlaceholder", QString()));
    layout->addWidget(outputLabel);
    layout->addWidget(m_output, 3);

    auto* statusRow = new QHBoxLayout;
    m_status = new QLabel(this);
    m_loadButton = new QPushButton(trText("dataMerge.loadCsv", QStringLiteral("Load CSV...")), this);
    m_renderButton = new QPushButton(trText("dataMerge.render", QStringLiteral("Render")), this);
    m_clearButton = new QPushButton(trText("dataMerge.clear", QStringLiteral("Clear")), this);
    statusRow->addWidget(m_status, 1);
    statusRow->addWidget(m_loadButton);
    statusRow->addWidget(m_clearButton);
    statusRow->addWidget(m_renderButton);
    layout->addLayout(statusRow);

    connect(m_renderButton, &QPushButton::clicked, this, &DataMergeDialog::renderMerge);
    connect(m_clearButton, &QPushButton::clicked, this, &DataMergeDialog::clear);
    connect(m_loadButton, &QPushButton::clicked, this, &DataMergeDialog::loadCsv);
}

QString DataMergeDialog::trText(const char* key, const QString& fallback) const
{
    return m_i18n ? m_i18n->t("editor", key) : fallback;
}

QString DataMergeDialog::mergedOutput() const
{
    return m_output ? m_output->toPlainText() : QString();
}

QString DataMergeDialog::statusText() const
{
    return m_status ? m_status->text() : QString();
}

void DataMergeDialog::setTemplateText(const QString& text)
{
    if (m_template)
        m_template->setPlainText(text);
}

void DataMergeDialog::setCsvText(const QString& text)
{
    if (m_csv)
        m_csv->setPlainText(text);
}

void DataMergeDialog::renderMerge()
{
    if (!m_template || !m_csv || !m_output || !m_status)
        return;

    const DataMergeResult result = mergeCsv(m_template->toPlainText(),
                                           m_csv->toPlainText().toUtf8(), true);
    m_lastMergeOk = result.ok;
    if (result.ok) {
        m_output->setPlainText(result.outputs.join(QStringLiteral("\n\n")));
        m_status->setText(trText("dataMerge.rendered", QStringLiteral("Rendered %1 outputs"))
                              .arg(result.outputs.size()));
    } else {
        m_output->clear();
        QStringList errors = result.errors;
        if (errors.isEmpty())
            errors << trText("dataMerge.failed", QStringLiteral("Could not render data merge"));
        m_status->setText(errors.join(QStringLiteral("\n")));
    }
}

void DataMergeDialog::clear()
{
    if (m_template)
        m_template->clear();
    if (m_csv)
        m_csv->clear();
    if (m_output)
        m_output->clear();
    if (m_status)
        m_status->clear();
    m_lastMergeOk = false;
}

void DataMergeDialog::loadCsv()
{
    if (!m_csv)
        return;
    const QString path = QFileDialog::getOpenFileName(
        this, trText("dataMerge.loadCsv", QStringLiteral("Load CSV...")), QString(),
        trText("dataMerge.csvFilter", QStringLiteral("CSV files (*.csv);;All files (*)")));
    if (path.isEmpty())
        return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (m_status)
            m_status->setText(trText("dataMerge.cannotRead", QStringLiteral("CSV file cannot be read")));
        return;
    }
    const QByteArray bytes = file.readAll();
    m_csv->setPlainText(QString::fromUtf8(bytes));
}

} // namespace cc
