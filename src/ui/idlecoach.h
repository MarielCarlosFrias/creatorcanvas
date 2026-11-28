#pragma once

#include <QObject>
#include <QTimer>

class QWidget;

namespace cc {

class Document;
class I18nService;

/// Sugestao proativa para quem trava: 45 s no editor sem tocar em nada e
/// recebe UMA dica de proximo passo (nao repete enquanto nao houver
/// interaccao).
class IdleCoach final : public QObject
{
    Q_OBJECT

public:
    IdleCoach(Document* document, I18nService* i18n, QWidget* host,
              QObject* parent = nullptr);

    /// Documento actual (a dica depende de haver camadas ou nao).
    void setDocument(Document* document);

    /// Reinicia a espera (chamar em qualquer interaccao do utilizador).
    void poke();
    /// Mostra a dica imediatamente (usado pelos testes).
    void showNow();

signals:
    /// Texto da dica a apresentar (a MainWindow mostra na barra de estado).
    void hint(const QString& text);

private:
    QString chooseHint() const;

    Document* m_document = nullptr;
    I18nService* m_i18n = nullptr;
    QWidget* m_host = nullptr;
    QTimer m_timer;
    bool m_used = false;
};

} // namespace cc
