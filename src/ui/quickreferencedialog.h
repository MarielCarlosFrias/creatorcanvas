#pragma once

#include <QDialog>

class QLabel;
class QVBoxLayout;

namespace cc {

class I18nService;

/// Referência rápida de uma página: os atalhos e gestos essenciais,
/// agrupados, para quem está a começar. Abre por Help ▸ Quick Reference
/// (F1) ou pela barra de dicas.
class QuickReferenceDialog final : public QDialog
{
    Q_OBJECT

public:
    QuickReferenceDialog(I18nService* i18n, QWidget* parent = nullptr);
    ~QuickReferenceDialog() override = default;

private:
    void addGroup(QVBoxLayout* layout, const QString& title,
                  const QStringList& rows);
    void retranslateUi();

    I18nService* m_i18n = nullptr;
    QLabel* m_titleLabel = nullptr;
    QVBoxLayout* m_groups = nullptr;
};

} // namespace cc
