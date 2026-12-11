#pragma once

#include <QPointer>
#include <QWidget>
#include <QUuid>

#include "rendering/ChannelView.h"

class QListWidget;
class QListWidgetItem;

namespace cc {

class Document;
class I18nService;

/// Channels panel: choose a channel to render (Composite / Red / Green /
/// Blue / Alpha / Mask) and load saved selections. Mask painting for the
/// selected image mask lives in layer.editMask + quick mask.
class ChannelsPanel final : public QWidget
{
    Q_OBJECT
public:
    explicit ChannelsPanel(I18nService* i18n = nullptr, QWidget* parent = nullptr);

    void setDocument(Document* document);
    void refresh();
    void setCurrentChannel(ChannelView view);
    void setChannelVisibilityMask(int mask);
    int channelVisibilityMask() const { return m_channelVisibility; }

signals:
    void channelSelected(cc::ChannelView view);
    void savedSelectionRequested(const QUuid& id);
    void channelVisibilityToggled(cc::ChannelView channel, bool visible);

public slots:
    void retranslateUi();

private:
    void rebuild();
    void onItemActivated(QListWidgetItem* item);
    void onItemChanged(QListWidgetItem* item);

    I18nService* m_i18n = nullptr;
    // QPointer: se o Document for destruído (closeDocument/troca de tab) o
    // ponteiro anula em vez de ficar dangling.
    QPointer<Document> m_document;
    QListWidget* m_list = nullptr;
    int m_channelVisibility = 15; // mirror of CanvasView::m_channelVisibility
};

} // namespace cc
