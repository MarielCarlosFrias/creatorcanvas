#pragma once

#include <QImage>
#include <QMutex>
#include <QString>
#include <atomic>
#include <memory>

namespace cc {

class BackgroundRemoverImpl;

/// Opcoes de refinamento do recorte (matte). Aplicadas sobre a mascara bruta
/// da rede neural para produzir um recorte limpo: sujeito 100% opaco,
/// fundo 100% transparente, borda suavizada e manchas residuais removidas.
struct MatteOptions
{
    float cutLevel = 0.5f;    ///< 0..1 — ponto central do corte (0.5 = padrao)
    float softness = 0.10f;   ///< 0..0.4 — largura da rampa suave na borda
    bool removeSpecks = true; ///< remove manchas/componentes flutuantes
    bool fillHoles = true;    ///< buracos internos do sujeito ficam opacos
    int edgeFeather = 1;      ///< passes de suavizacao 3x3 na borda (0..3)
};

/// Motor de Remocao de Fundo com Inteligencia Artificial (ONNX Runtime / U2-Net).
/// Executa inferencia neural local offline para segmentacao de silhuetas e objetos.
class BackgroundRemover
{
public:
    explicit BackgroundRemover(const QString& modelPath = QString());
    ~BackgroundRemover();

    BackgroundRemover(const BackgroundRemover&) = delete;
    BackgroundRemover& operator=(const BackgroundRemover&) = delete;

    /// Retorna se a sessao do modelo neural foi carregada com sucesso.
    bool isLoaded() const;

    /// Processa uma QImage de entrada e retorna a imagem recortada com canal
    /// alpha transparente. Suporta cancelamento cooperativo. Se rawAlphaOut
    /// nao for nulo, recebe a mascara bruta normalizada (0-255) no tamanho da
    /// entrada — util para re-aplicar o matte sem nova inferencia.
    QImage removeBackground(const QImage& input,
                            const std::atomic<bool>* cancelFlag = nullptr,
                            const MatteOptions& options = {},
                            QImage* rawAlphaOut = nullptr,
                            QString* errorMessage = nullptr);

    /// Re-aplica o refinamento do matte sobre uma mascara bruta ja existente
    /// (sem inferencia). Estatico e barato — permite ajustes ao vivo na UI.
    /// cancelFlag interrompe os loops pesados (flood fill / componentes
    /// conectados) quando o usuario cancela o recorte.
    static QImage applyMatte(const QImage& input, const QImage& rawAlpha,
                             const MatteOptions& options = {},
                             const std::atomic<bool>* cancelFlag = nullptr);

    /// Gera contorno de adesivo (sticker outline) ao redor da silhueta recortada.
    static QImage applyStickerOutline(const QImage& input, int width,
                                      const QColor& color = Qt::white);

    /// Gera sombra projetada suave (drop shadow) sob a silhueta recortada.
    static QImage applyDropShadow(const QImage& input, int offsetX = 4,
                                  int offsetY = 6, int blurRadius = 10,
                                  float opacity = 0.5f);

    /// Detecta a cor predominante nos cantos da imagem (fundo solido).
    static QColor detectCornerColor(const QImage& img);

    /// Remove o fundo por cor alvo com tolerancia, opcao de contiguo as bordas e preservacao de pixel art.
    static QImage removeByColor(const QImage& input, const QColor& targetColor,
                                int tolerance = 10, bool contiguous = false,
                                bool preservePixelArt = true);

    /// Localiza o caminho absoluto para o arquivo de modelo .onnx nos caminhos padrao do sistema.
    static QString findModelPath(const QString& preferredName = QString());

    /// Verifica se ha modelos neurais disponiveis na instalacao.
    static bool isAvailable();

    /// Instância compartilhada cacheada por caminho de modelo: carrega o ONNX
    /// uma única vez e reutiliza a sessão entre chamadas — antes cada clique no
    /// "quick AI" recarregava o modelo (~178 MB no ISNet) do zero. Thread-safe;
    /// inferências na mesma instância são serializadas por mutex interno.
    static std::shared_ptr<BackgroundRemover> sharedInstance(const QString& modelPath = QString());

private:
    std::unique_ptr<BackgroundRemoverImpl> m_impl;
    QString m_loadError;
    mutable QMutex m_runMutex;   // Ort::Session não é thread-safe no Run()
};

} // namespace cc
