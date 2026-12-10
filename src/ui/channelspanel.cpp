#include "channelspanel.h"

#include "core/Document.h"
#include "localization/i18nservice.h"

#include <QListWidget>
#include <QVBoxLayout>

namespace cc {

namespace {
constexpr int kRoleChannel = Qt::UserRole;
constexpr int kRoleSavedId = Qt::UserRole + 1;
constexpr int kRoleSavedSelection = Qt::UserRole + 2;

QString t(I18nService* i18n, const QString& key, const QString& fallback)
{
    return i18n ? i18n->t(QStringLiteral("common"), key) : fallback;
}
} // namespace

ChannelsPanel::ChannelsPanel(I18nService* i18n, QWidget* parent)
    : QWidget(parent)
    , m_i18n(i18n)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    m_list = new QListWidget(this);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(m_list);
    connect(m_list, &QListWidget::itemClicked, this, &ChannelsPanel::onItemActivated);
    if (m_i18n)
        connect(m_i18n, &I18nService::languageChanged, this, &ChannelsPanel::retranslateUi);
    rebuild();
}

void ChannelsPanel::setDocument(Document* document)
{
    m_document = document;
    rebuild();
}

void ChannelsPanel::refresh() { rebuild(); }

void ChannelsPanel::setCurrentChannel(ChannelView view)
{
    if (!m_list) return;
    for (int i = 0; i < m_list->count(); ++i) {
        QListWidgetItem* item = m_list->item(i);
        if (item->data(kRoleSavedSelection).toBool()) continue;
        if (item->data(kRoleChannel).toInt() == static_cast<int>(view)) {
            m_list->blockSignals(true);
            m_list->setCurrentItem(item);
            m_list->blockSignals(false);
            return;
        }
    }
}

void ChannelsPanel::retranslateUi() { rebuild(); }

void ChannelsPanel::rebuild()
{
    if (!m_list) return;
    m_list->blockSignals(true);
    m_list->clear();

    auto addChannel = [this](const QString& label, ChannelView view) {
        auto* item = new QListWidgetItem(label, m_list);
        item->setData(kRoleChannel, static_cast<int>(view));
        item->setData(kRoleSavedSelection, false);
        return item;
    };
    addChannel(t(m_i18n, QStringLiteral("channels.composite"), QStringLiteral("Composite")), ChannelView::Composite);
    addChannel(t(m_i18n, QStringLiteral("channels.red"), QStringLiteral("Red")), ChannelView::Red);
    addChannel(t(m_i18n, QStringLiteral("channels.green"), QStringLiteral("Green")), ChannelView::Green);
    addChannel(t(m_i18n, QStringLiteral("channels.blue"), QStringLiteral("Blue")), ChannelView::Blue);
    addChannel(t(m_i18n, QStringLiteral("channels.alpha"), QStringLiteral("Alpha")), ChannelView::Alpha);
    addChannel(t(m_i18n, QStringLiteral("channels.mask"), QStringLiteral("Mask")), ChannelView::Mask);

    if (m_document && !m_document->savedSelections().empty()) {
        // saved selections (channels-style saved masks)
        for (const SavedSelection& s : m_document->savedSelections()) {
            auto* item = new QListWidgetItem(s.name, m_list);
            item->setData(kRoleSavedSelection, true);
            item->setData(kRoleSavedId, s.id.toString(QUuid::WithoutBraces));
        }
    }
    m_list->blockSignals(false);
}

void ChannelsPanel::onItemActivated(QListWidgetItem* item)
{
    if (!item) return;
    if (item->data(kRoleSavedSelection).toBool()) {
        const QUuid id(item->data(kRoleSavedId).toString());
        if (!id.isNull())
            emit savedSelectionRequested(id);
        return;
    }
    const int which = item->data(kRoleChannel).toInt();
    emit channelSelected(static_cast<ChannelView>(which));
}

} // namespace cc
