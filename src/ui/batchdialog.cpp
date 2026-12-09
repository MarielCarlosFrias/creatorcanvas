#include "batchdialog.h"
#include "localization/i18nservice.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>

namespace cc {

BatchDialog::BatchDialog(I18nService* i18n, QWidget* parent)
    : QDialog(parent)
    , m_i18n(i18n)
{
    setWindowTitle(tr_("batch.title", QStringLiteral("Batch Processing")));
    setMinimumSize(500, 400);
    buildUi();
}

QString BatchDialog::tr_(const QString& key, const QString& fallback) const
{
    return m_i18n ? m_i18n->t("editor", key) : fallback;
}

void BatchDialog::buildUi()
{
    auto* mainLayout = new QVBoxLayout(this);

    // Seção de arquivos de entrada
    auto* inputGroup = new QGroupBox(tr_("batch.inputFiles", QStringLiteral("Input Files")));
    auto* inputLayout = new QVBoxLayout(inputGroup);

    m_inputList = new QListWidget();
    inputLayout->addWidget(m_inputList);

    auto* inputBtnLayout = new QHBoxLayout();
    auto* addBtn = new QPushButton(tr_("batch.addFiles", QStringLiteral("Add Files...")));
    auto* removeBtn = new QPushButton(tr_("batch.removeSelected", QStringLiteral("Remove Selected")));
    inputBtnLayout->addWidget(addBtn);
    inputBtnLayout->addWidget(removeBtn);
    inputBtnLayout->addStretch();
    inputLayout->addLayout(inputBtnLayout);

    connect(addBtn, &QPushButton::clicked, this, &BatchDialog::selectInputFiles);
    connect(removeBtn, &QPushButton::clicked, this, [this](){
        const auto selected = m_inputList->selectedItems();
        for (QListWidgetItem* item : selected) {
            m_inputFiles.removeAll(item->text());
            delete item;
        }
    });

    mainLayout->addWidget(inputGroup);

    // Seção de diretório de saída
    auto* outputGroup = new QGroupBox(tr_("batch.outputDirectory", QStringLiteral("Output Directory")));
    auto* outputLayout = new QHBoxLayout(outputGroup);

    m_outputEdit = new QLineEdit();
    m_outputEdit->setObjectName(QStringLiteral("BatchOutputDirectoryEdit"));
    m_outputEdit->setPlaceholderText(tr_("batch.selectOutputPlaceholder", QStringLiteral("Select output directory...")));
    auto* outputBtn = new QPushButton(tr_("batch.select", QStringLiteral("Select...")));
    outputLayout->addWidget(m_outputEdit);
    outputLayout->addWidget(outputBtn);

    connect(outputBtn, &QPushButton::clicked, this, &BatchDialog::selectOutputDirectory);
    connect(m_outputEdit, &QLineEdit::textChanged, this,
            [this](const QString& text) { m_outputDirectory = text.trimmed(); });

    mainLayout->addWidget(outputGroup);

    // Seção de operações
    auto* opsGroup = new QGroupBox(tr_("batch.operations", QStringLiteral("Operations")));
    auto* opsLayout = new QVBoxLayout(opsGroup);

    m_resizeCheck = new QCheckBox(tr_("batch.resize", QStringLiteral("Resize (width x height)")));
    m_resizeCheck->setObjectName(QStringLiteral("BatchResizeCheck"));
    m_resizeEdit = new QLineEdit("1920x1080");
    m_resizeEdit->setObjectName(QStringLiteral("BatchResizeEdit"));
    m_resizeEdit->setEnabled(false);
    connect(m_resizeCheck, &QCheckBox::toggled, m_resizeEdit, &QLineEdit::setEnabled);
    m_resizeEdit->setAccessibleName(m_resizeCheck->text());
    m_keepAspectCheck = new QCheckBox(
        tr_("batch.keepAspectRatio", QStringLiteral("Keep aspect ratio")));
    m_keepAspectCheck->setObjectName(QStringLiteral("BatchKeepAspectRatio"));
    m_keepAspectCheck->setChecked(true);
    m_keepAspectCheck->setEnabled(false);
    connect(m_resizeCheck, &QCheckBox::toggled,
            m_keepAspectCheck, &QCheckBox::setEnabled);

    m_rotateCheck = new QCheckBox(tr_("batch.rotate", QStringLiteral("Rotate")));
    m_rotateCheck->setObjectName(QStringLiteral("BatchRotateCheck"));
    m_rotateCombo = new QComboBox();
    m_rotateCombo->setObjectName(QStringLiteral("BatchRotateCombo"));
    m_rotateCombo->addItem(
        tr_("batch.rotate90", QStringLiteral("90° clockwise")), QStringLiteral("rotate90"));
    m_rotateCombo->addItem(QStringLiteral("180°"), QStringLiteral("rotate180"));
    m_rotateCombo->addItem(
        tr_("batch.rotate270", QStringLiteral("90° counterclockwise")),
        QStringLiteral("rotate270"));
    m_rotateCombo->setEnabled(false);
    m_rotateCombo->setAccessibleName(m_rotateCheck->text());
    connect(m_rotateCheck, &QCheckBox::toggled, m_rotateCombo, &QComboBox::setEnabled);
    m_flipHorizontalCheck = new QCheckBox(
        tr_("batch.flipHorizontal", QStringLiteral("Flip horizontal")));
    m_flipHorizontalCheck->setObjectName(QStringLiteral("BatchFlipHorizontal"));
    m_flipVerticalCheck = new QCheckBox(
        tr_("batch.flipVertical", QStringLiteral("Flip vertical")));
    m_flipVerticalCheck->setObjectName(QStringLiteral("BatchFlipVertical"));

    m_formatCheck = new QCheckBox(tr_("batch.convert", QStringLiteral("Convert Format")));
    m_formatCheck->setObjectName(QStringLiteral("BatchFormatCheck"));
    m_formatCombo = new QComboBox();
    m_formatCombo->setObjectName(QStringLiteral("BatchFormatCombo"));
    m_formatCombo->addItems({QStringLiteral("PNG"), QStringLiteral("JPEG"),
                             QStringLiteral("WebP"), QStringLiteral("PDF"),
                             QStringLiteral("SVG")});
    m_formatCombo->setEnabled(false);
    connect(m_formatCheck, &QCheckBox::toggled, m_formatCombo, &QComboBox::setEnabled);

    m_qualityCheck = new QCheckBox(tr_("batch.quality", QStringLiteral("JPEG/WebP Quality (0-100)")));
    m_qualityCheck->setObjectName(QStringLiteral("BatchQualityCheck"));
    m_qualityEdit = new QLineEdit("90");
    m_qualityEdit->setObjectName(QStringLiteral("BatchQualityEdit"));
    m_qualityEdit->setEnabled(false);
    connect(m_qualityCheck, &QCheckBox::toggled, m_qualityEdit, &QLineEdit::setEnabled);

    opsLayout->addWidget(m_resizeCheck);
    opsLayout->addWidget(m_resizeEdit);
    opsLayout->addWidget(m_keepAspectCheck);
    auto* rotateLayout = new QHBoxLayout;
    rotateLayout->addWidget(m_rotateCheck);
    rotateLayout->addWidget(m_rotateCombo, 1);
    opsLayout->addLayout(rotateLayout);
    auto* flipLayout = new QHBoxLayout;
    flipLayout->addWidget(m_flipHorizontalCheck);
    flipLayout->addWidget(m_flipVerticalCheck);
    flipLayout->addStretch();
    opsLayout->addLayout(flipLayout);
    opsLayout->addWidget(m_formatCheck);
    opsLayout->addWidget(m_formatCombo);
    opsLayout->addWidget(m_qualityCheck);
    opsLayout->addWidget(m_qualityEdit);

    mainLayout->addWidget(opsGroup);

    // Opções adicionais
    m_overwriteCheck = new QCheckBox(tr_("batch.overwrite", QStringLiteral("Overwrite existing files")));
    mainLayout->addWidget(m_overwriteCheck);

    // Botões de ação
    auto* btnLayout = new QHBoxLayout();
    auto* cancelBtn = new QPushButton(tr_("batch.cancel", QStringLiteral("Cancel")));
    auto* startBtn = new QPushButton(tr_("batch.start", QStringLiteral("Start Processing")));
    startBtn->setDefault(true);
    startBtn->setObjectName(QStringLiteral("BatchStartButton"));
    btnLayout->addStretch();
    btnLayout->addWidget(cancelBtn);
    btnLayout->addWidget(startBtn);

    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(startBtn, &QPushButton::clicked, this, &BatchDialog::startBatch);

    mainLayout->addLayout(btnLayout);
}

void BatchDialog::selectInputFiles()
{
    auto files = QFileDialog::getOpenFileNames(
        this,
        tr_("batch.selectImages", QStringLiteral("Select Images")),
        QString(),
        tr_("batch.imagesFilter", QStringLiteral("Images (*.png *.jpg *.jpeg *.webp *.bmp *.psd *.svg)"))
    );
    
    addInputFiles(files);
}

void BatchDialog::addInputFiles(const QStringList& files)
{
    for (const auto& f : files) {
        if (!m_inputFiles.contains(f)) {
            m_inputFiles.append(f);
            m_inputList->addItem(f);
        }
    }
}

void BatchDialog::selectOutputDirectory()
{
    auto dir = QFileDialog::getExistingDirectory(
        this,
        tr_("batch.selectOutput", QStringLiteral("Select Output Directory")),
        m_outputDirectory
    );
    
    if (!dir.isEmpty()) {
        m_outputDirectory = dir;
        m_outputEdit->setText(dir);
    }
}

void BatchDialog::startBatch()
{
    const auto invalid = [this](const QString& key, const QString& fallback,
                                QWidget* focus = nullptr) {
        QMessageBox::warning(this, tr_("batch.title", QStringLiteral("Batch Processing")),
                             tr_(key, fallback));
        if (focus)
            focus->setFocus();
    };

    if (m_inputFiles.isEmpty()) {
        invalid(QStringLiteral("batch.validation.inputs"),
                QStringLiteral("Add at least one input file."));
        return;
    }
    if (m_outputDirectory.isEmpty()) {
        invalid(QStringLiteral("batch.validation.output"),
                QStringLiteral("Choose an output directory."), m_outputEdit);
        return;
    }
    const QFileInfo outputInfo(m_outputDirectory);
    if (!outputInfo.exists() || !outputInfo.isDir()) {
        invalid(QStringLiteral("batch.validation.outputInvalid"),
                QStringLiteral("The output directory does not exist or is not a folder."),
                m_outputEdit);
        return;
    }

    m_operations.clear();
    m_resizeSize = {};
    m_keepAspectRatio = true;
    m_outputFormat.clear();
    m_outputQuality = -1;
    if (m_resizeCheck->isChecked()) {
        const QRegularExpression re(QStringLiteral("^\\s*(\\d+)\\s*[xX×]\\s*(\\d+)\\s*$"));
        const auto match = re.match(m_resizeEdit->text());
        if (!match.hasMatch()) {
            invalid(QStringLiteral("batch.validation.resize"),
                    QStringLiteral("Enter dimensions as width x height, for example 1920x1080."),
                    m_resizeEdit);
            return;
        }
        const QSize requested(match.captured(1).toInt(), match.captured(2).toInt());
        if (requested.width() < 1 || requested.height() < 1) {
            invalid(QStringLiteral("batch.validation.resize"),
                    QStringLiteral("Enter dimensions as width x height, for example 1920x1080."),
                    m_resizeEdit);
            return;
        }
        m_resizeSize = requested;
        m_keepAspectRatio = m_keepAspectCheck->isChecked();
        m_operations.append("resize");
    }
    if (m_rotateCheck->isChecked())
        m_operations.append(m_rotateCombo->currentData().toString());
    if (m_flipHorizontalCheck->isChecked())
        m_operations.append(QStringLiteral("flip-horizontal"));
    if (m_flipVerticalCheck->isChecked())
        m_operations.append(QStringLiteral("flip-vertical"));
    if (m_formatCheck->isChecked()) {
        m_outputFormat = m_formatCombo->currentText().toLower().toUtf8();
        if (m_outputFormat == "jpeg")
            m_outputFormat = "jpg";
        m_operations.append("convert");
    }
    if (m_qualityCheck->isChecked()) {
        if (!m_formatCheck->isChecked()
            || (m_outputFormat != "jpg" && m_outputFormat != "webp")) {
            invalid(QStringLiteral("batch.validation.qualityFormat"),
                    QStringLiteral("Quality requires Convert Format with JPEG or WebP selected."),
                    m_formatCheck->isChecked()
                        ? static_cast<QWidget*>(m_formatCombo)
                        : static_cast<QWidget*>(m_formatCheck));
            return;
        }
        bool valid = false;
        const int quality = m_qualityEdit->text().toInt(&valid);
        if (!valid || quality < 0 || quality > 100) {
            invalid(QStringLiteral("batch.validation.quality"),
                    QStringLiteral("Enter a quality between 0 and 100."), m_qualityEdit);
            return;
        }
        m_outputQuality = quality;
        m_operations.append("quality");
    }
    if (m_operations.isEmpty()) {
        invalid(QStringLiteral("batch.validation.operations"),
                QStringLiteral("Choose at least one operation."));
        return;
    }

    m_overwriteExisting = m_overwriteCheck->isChecked();
    accept();
}


QStringList BatchDialog::inputFiles() const
{
    return m_inputFiles;
}

QString BatchDialog::outputDirectory() const
{
    return m_outputDirectory;
}

QStringList BatchDialog::operations() const
{
    return m_operations;
}

QSize BatchDialog::resizeSize() const { return m_resizeSize; }
bool BatchDialog::keepAspectRatio() const { return m_keepAspectRatio; }
QByteArray BatchDialog::outputFormat() const { return m_outputFormat; }
int BatchDialog::outputQuality() const { return m_outputQuality; }

bool BatchDialog::overwriteExisting() const
{
    return m_overwriteExisting;
}

} // namespace cc
