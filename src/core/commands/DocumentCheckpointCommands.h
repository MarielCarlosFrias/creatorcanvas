#pragma once

#include "core/history/Command.h"

#include <QString>
#include <QUuid>

#include "core/Document.h"

namespace cc {

/// Restaura um checkpoint `Document::DocumentVersion`.
/// Um checkpoint `m_before` é criado no momento da construção para Undo;
/// restaurar checkpoint também é uma única mutação Command.
class RestoreDocumentVersionCommand final : public Command
{
public:
    RestoreDocumentVersionCommand(Document& document, QUuid targetVersion,
                                  QString commandName = QStringLiteral("document.checkpoint.restore"))
        : Command(std::move(commandName))
        , m_document(&document)
        , m_target(std::move(targetVersion))
        , m_before(document.createDocumentVersion(QStringLiteral("Before checkpoint restore")))
    {
    }

    void redo() override
    {
        if (m_document && !m_target.isNull())
            (void)m_document->restoreDocumentVersion(m_target);
    }

    void undo() override
    {
        if (m_document && !m_before.isNull())
            (void)m_document->restoreDocumentVersion(m_before);
    }

    // `m_before` é checkpoint temporário preservado em m_documentVersions;
    // não há asset exclusivo retido fora da Document.

private:
    Document* m_document = nullptr;
    QUuid m_target;
    QUuid m_before;
};

/// Cria checkpoint nomeado sem tocar em pixels/camadas; Undo remove-o.
class CreateDocumentVersionCommand final : public Command
{
public:
    explicit CreateDocumentVersionCommand(Document& document, QString name,
                                          QString description = QString(),
                                          QString commandName = QStringLiteral("document.checkpoint.create"))
        : Command(std::move(commandName))
        , m_document(&document)
        , m_name(std::move(name))
        , m_description(std::move(description))
    {
    }

    void redo() override
    {
        if (!m_document) return;
        // Após Undo, recria payload; id pode mudar.
        m_createdId = m_document->createDocumentVersion(m_name, m_description);
    }

    void undo() override
    {
        if (m_document && !m_createdId.isNull())
            (void)m_document->removeDocumentVersion(m_createdId);
    }

    QUuid createdId() const { return m_createdId; }

private:
    Document* m_document = nullptr;
    QString m_name;
    QString m_description;
    QUuid m_createdId;
};

} // namespace cc
