#include "ui/idlecoach.h"

#include "core/Document.h"
#include "localization/i18nservice.h"

#include <QWidget>

namespace cc {

IdleCoach::IdleCoach(Document* document, I18nService* i18n, QWidget* host,
                     QObject* parent)
    : QObject(parent)
    , m_document(document)
    , m_i18n(i18n)
    , m_host(host)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(45000);
    connect(&m_timer, &QTimer::timeout, this, &IdleCoach::showNow);
}

void IdleCoach::setDocument(Document* document)
{
    m_document = document;
}

void IdleCoach::poke()
{
    m_used = false;
    m_timer.start();
}

void IdleCoach::showNow()
{
    if (m_used)
        return;
    m_used = true;
    emit hint(chooseHint());
}

QString IdleCoach::chooseHint() const
{
    if (!m_i18n)
        return QString();

    // Sem camadas: comecar pelo basico. Com camadas: o passo natural seguinte.
    const bool empty = !m_document || !m_document->rootGroup()
                    || m_document->rootGroup()->children.empty();
    if (empty)
        return m_i18n->t("editor", "idleCoach.empty");
    return m_i18n->t("editor", "idleCoach.working");
}

} // namespace cc
