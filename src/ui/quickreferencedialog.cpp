#include "ui/quickreferencedialog.h"

#include "localization/i18nservice.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace cc {

QuickReferenceDialog::QuickReferenceDialog(I18nService* i18n, QWidget* parent)
    : QDialog(parent)
    , m_i18n(i18n)
{
    setObjectName(QStringLiteral("QuickReferenceDialog"));
    setMinimumSize(520, 480);
    resize(600, 560);

    auto* outer = new QVBoxLayout(this);
    m_titleLabel = new QLabel(this);
    m_titleLabel->setObjectName(QStringLiteral("SectionLabel"));
    outer->addWidget(m_titleLabel);

    m_groups = new QVBoxLayout();
    outer->addLayout(m_groups);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    outer->addWidget(buttons);

    if (m_i18n)
        connect(m_i18n, &I18nService::languageChanged,
                this, &QuickReferenceDialog::retranslateUi);
    retranslateUi();
}

void QuickReferenceDialog::addGroup(QVBoxLayout* layout, const QString& title,
                                    const QStringList& rows)
{
    auto* header = new QLabel(title, this);
    header->setObjectName(QStringLiteral("QuickRefHeader"));
    layout->addWidget(header);
    for (const QString& row : rows) {
        auto* label = new QLabel(row, this);
        label->setObjectName(QStringLiteral("QuickRefRow"));
        label->setWordWrap(true);
        layout->addWidget(label);
    }
}

void QuickReferenceDialog::retranslateUi()
{
    if (!m_i18n) {
        setWindowTitle(QStringLiteral("Quick Reference"));
        return;
    }
    setWindowTitle(m_i18n->t("editor", "quickRef.title"));

    // Reconstrói os grupos: o idioma pode ter mudado.
    while (QLayoutItem* item = m_groups->takeAt(0)) {
        delete item->widget(); // remove de imediato (não apenas deleteLater)
        delete item;
    }

    auto row = [this](const char* key) {
        return m_i18n->t("editor", QStringLiteral("quickRef.") + QLatin1String(key));
    };

    addGroup(m_groups, m_i18n->t("editor", "quickRef.basics"), {
        row("row.open"),
        row("row.save"),
        row("row.palette"),
        row("row.undo"),
        row("row.zoom"),
    });
    addGroup(m_groups, m_i18n->t("editor", "quickRef.tools"), {
        row("row.toolSelect"),
        row("row.toolBrush"),
        row("row.toolText"),
        row("row.toolCrop"),
        row("row.toolWand"),
        row("row.toolLasso"),
        row("row.toolGroups"),
        row("row.toolContext"),
    });
    addGroup(m_groups, m_i18n->t("editor", "quickRef.manage"), {
        row("row.duplicate"),
        row("row.group"),
        row("row.hideLayer"),
        row("row.moveLayer"),
    });
    addGroup(m_groups, m_i18n->t("editor", "quickRef.export"), {
        row("row.quickExport"),
        row("row.exportDialog"),
    });
}

} // namespace cc
