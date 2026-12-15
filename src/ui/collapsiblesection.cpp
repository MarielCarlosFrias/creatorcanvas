#include "collapsiblesection.h"
#include "themeicons.h"

#include <QEvent>
#include <QToolButton>
#include <QVBoxLayout>
#include <QFrame>
#include <QTimer>

namespace cc {

CollapsibleSection::CollapsibleSection(const QString& title, bool expanded, QWidget* parent)
    : QWidget(parent)
    , m_expanded(expanded)
    , m_title(title)
{
    m_mainLayout = new QVBoxLayout(this);
    m_mainLayout->setContentsMargins(0, 2, 0, 4);
    m_mainLayout->setSpacing(2);

    m_headerButton = new QToolButton(this);
    m_headerButton->setObjectName(QStringLiteral("CollapsibleHeaderButton"));
    m_headerButton->setCheckable(true);
    m_headerButton->setChecked(expanded);
    m_headerButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_headerButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_headerButton->setIconSize(QSize(12, 12));

    connect(m_headerButton, &QToolButton::toggled, this, &CollapsibleSection::setExpanded);

    m_contentArea = new QWidget(this);
    m_contentArea->setVisible(expanded);

    m_mainLayout->addWidget(m_headerButton);
    m_mainLayout->addWidget(m_contentArea);

    updateHeader();
}

void CollapsibleSection::setTitle(const QString& title)
{
    m_title = title;
    updateHeader();
    // Título elidido em painéis estreitos continua legível no hover (F8).
    if (m_headerButton)
        m_headerButton->setToolTip(title);
}

QString CollapsibleSection::title() const
{
    return m_title;
}

void CollapsibleSection::setExpanded(bool expanded)
{
    if (m_expanded == expanded && m_contentArea->isVisible() == expanded)
        return;

    m_expanded = expanded;
    if (m_headerButton->isChecked() != expanded) {
        const bool prev = m_headerButton->blockSignals(true);
        m_headerButton->setChecked(expanded);
        m_headerButton->blockSignals(prev);
    }

    m_contentArea->setVisible(expanded);
    updateHeader();
    emit toggled(expanded);
}

void CollapsibleSection::setContentLayout(QLayout* layout)
{
    if (!layout)
        return;
    layout->setContentsMargins(4, 4, 4, 4);
    m_contentArea->setLayout(layout);
}

void CollapsibleSection::updateHeader()
{
    m_headerButton->setIcon(m_expanded ? ThemeIcons::iconChevronDown() : ThemeIcons::iconChevronRight());
    elideHeaderTitle();
}

void CollapsibleSection::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    // A largura do botão só estabiliza DEPOIS do layout: elidir já.
    QTimer::singleShot(0, this, [this] { elideHeaderTitle(); });
}

void CollapsibleSection::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    QTimer::singleShot(0, this, [this] { elideHeaderTitle(); });
}

void CollapsibleSection::elideHeaderTitle()
{
    if (!m_headerButton)
        return;
    // Ícone + margens do botão: reserva ~28px; resto para o título elidido.
    const int avail = std::max(0, m_headerButton->width() - 28);
    m_headerButton->setText(avail > 4
        ? m_headerButton->fontMetrics().elidedText(m_title, Qt::ElideRight, avail)
        : m_title);
    m_headerButton->setToolTip(m_title);
}

void CollapsibleSection::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)
        updateHeader();
}

} // namespace cc
